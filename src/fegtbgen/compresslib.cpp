/**
 This file is part of Felicity Egtb, distributed under MIT license.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all
 copies or substantial portions of the Software.
 */

#include <algorithm>
#include <vector>
#include <thread>
#include <atomic>
#include <cstring>
#include <assert.h>
#include <iostream>     // std::cout
#include <fstream>      // std::ifstream

#include "compresslib.h"
#include "threadmng.h"

#include "3rdparty/lzma/7zTypes.h"
#include "3rdparty/lzma/LzmaDec.h"
#include "3rdparty/lzma/LzmaEnc.h"

int compressBuf(const char* inputBuf, int inputLength, char* outputBuf);

using namespace fegtb;

#define GZIP_ENCODING    16

static void * _allocForLzma(ISzAllocPtr, size_t size) { return malloc(size); }
static void _freeForLzma(ISzAllocPtr, void *addr) { free(addr); }
static ISzAlloc _szAllocForLzma = { _allocForLzma, _freeForLzma };

static const Byte lzmaPropData[5] = { 93, 0, 0, 0, 1 };

/// Items of 5-byte block tables are not aligned, access them byte by byte (little endian).
/// Writing uses 8 bytes: next items are written later and the buffers have extra space
static void writeLargeItem(u8* p, i64 v) {
    for(auto i = 0; i < 8; i++, v >>= 8) {
        p[i] = u8(v & 0xff);
    }
}

static i64 readLargeItem(const u8* p) {
    i64 v = 0;
    for(auto i = 4; i >= 0; i--) {
        v = (v << 8) | p[i];
    }
    return v;
}

/// One LZMA encoder per thread, kept for all its blocks.
/// LzmaEncode() creates an encoder, encodes and destroys it: with the 16 MB dictionary that is a
/// ~128 MB binary-tree buffer and a hash table allocated, cleared and freed for every 4 KB block,
/// and many threads queue on the heap lock. LzmaEnc_MemEncode() on a kept
/// encoder re-initialises all its state (LzmaEnc_MemPrepare -> LzmaEnc_AllocAndInit: LzmaEnc_Init,
/// the prices, nowPos64, and the match finder through needInit), and the match finder keeps its
/// buffers while their size does not change - the same bytes as LzmaEncode().
struct LzmaEncoderHolder {
    CLzmaEncHandle handle = nullptr;
    ~LzmaEncoderHolder() {
        if (handle) {
            LzmaEnc_Destroy(handle, &_szAllocForLzma, &_szAllocForLzma);
        }
    }
};
static thread_local LzmaEncoderHolder lzmaEncoder;

int CompressLib::compressLzma(char *dest, const char *src, int slen) {
    /// set up properties
    CLzmaEncProps props;
    LzmaEncProps_Init(&props);

    props.level = 9;
    props.dictSize = 1 << 24;
    props.writeEndMark = 0;

    /// prepare space for the encoded properties
    SizeT propsSize = 5;
    Byte propsEncoded[5];

    SizeT outputSize64 = (SizeT)(slen * 1.5);
    if (outputSize64 < 1024) {
        outputSize64 = 1024;
    }

    if (!lzmaEncoder.handle) {
        lzmaEncoder.handle = LzmaEnc_Create(&_szAllocForLzma);
        if (!lzmaEncoder.handle) {
            return -1;
        }
    }
    auto enc = lzmaEncoder.handle;
    int lzmaStatus = LzmaEnc_SetProps(enc, &props);
    if (lzmaStatus == SZ_OK) {
        lzmaStatus = LzmaEnc_WriteProperties(enc, propsEncoded, &propsSize);
    }
    if (lzmaStatus == SZ_OK) {
        lzmaStatus = LzmaEnc_MemEncode(enc, (Byte *)dest, &outputSize64, (const Byte *)src, slen,
                                       0, NULL, &_szAllocForLzma, &_szAllocForLzma);
    }

    assert(lzmaStatus == SZ_OK && propsSize == LZMA_PROPS_SIZE);
    assert(memcmp(lzmaPropData, propsEncoded, LZMA_PROPS_SIZE) == 0);

    if (lzmaStatus == SZ_OK) {
        int dlen = (int)outputSize64;

#ifdef TEST_DECOMPRESS
        char *tmpBuf = (char*)malloc(slen * 3);
        auto k = decompressLzma(tmpBuf, slen, dest, dlen);
        assert(k == slen);
        free(tmpBuf);
#endif
        return dlen;
    }

    return -1;
}


int CompressLib::decompressLzma(char *dst, int uncompresslen, const char *src, int slen) {
    SizeT srcLen = slen; // - LZMA_PROPS_SIZE;
    SizeT dstLen = uncompresslen;
    ELzmaStatus lzmaStatus;

    SRes res = LzmaDecode(
                          (Byte *)dst, &dstLen,
                          (const Byte *)src, &srcLen,
                          lzmaPropData, LZMA_PROPS_SIZE,
                          LZMA_FINISH_ANY, //LZMA_FINISH_END,
                          &lzmaStatus, &_szAllocForLzma
                          );

    return res == SZ_OK ? (int)dstLen : -1;
}


///////
extern int MaxGenExtraThreads;

void compressABlock(int threadIdx, int blockIdx, char *dest, int* compSz, const char *src, int srcSize)
{
    assert(srcSize > 0 && src && dest && compSz);
    *compSz = CompressLib::compress(dest, src, srcSize); assert(*compSz > 0);
}

#define MAX_THREAD_NUM	300
i64 CompressLib::compressAllBlocks(int blockSize, u8* blocktable, char *dest, const char *src, i64 slen) {
    assert(blockSize > 128 && blocktable && dest && src && slen > 0);
    assert(EGTB_SMALL_COMPRESS_SIZE + 1 == EGTB_UNCOMPRESS_BIT);
	assert(MaxGenExtraThreads < MAX_THREAD_NUM);

    if (MaxGenExtraThreads == 0) {
        return compressAllBlocksSingleThread(blockSize, blocktable, dest, src, slen);
    }

    /// A pool of threads takes blocks from a shared counter, so no core waits for the slowest
    /// block of a group.
    ///
    /// Each block i is first written to its own slot, dest + i * blockSize: the encoded block when
    /// it is 128+ bytes smaller than the block, else the block itself, so it always
    /// fits the slot. Then one pass in order moves the slots down next to each other; a block only
    /// moves to lower addresses (the blocks before it are not larger than their slots) and never
    /// over a slot not moved yet. The bytes are those of a single-threaded loop: LZMA encodes each
    /// block on its own. dest holds bufSz + 2 * blocksize at least
    /// (EgtbGenFile::saveFile), which is more than blocknum * blockSize.
    const auto blocknum = (slen + blockSize - 1) / blockSize;
    std::vector<int> slotSizes((size_t)blocknum, 0);
    std::vector<char> slotRaw((size_t)blocknum, 0);
    std::atomic<i64> nextBlock { 0 };

    auto worker = [&]() {
        char* tmpBuf = (char *)malloc(blockSize * 3 / 2 + 1024);
        assert(tmpBuf);
        for (i64 i; (i = nextBlock.fetch_add(1)) < blocknum; ) {
            const char *s = src + i * blockSize;
            auto curBlockSize = (int)std::min<i64>(slen - i * blockSize, (i64)blockSize); assert(curBlockSize > 0);
            auto compSz = CompressLib::compress(tmpBuf, s, curBlockSize); assert(compSz > 0);
            char* slot = dest + i * blockSize;
            if (compSz > 0 && compSz + 128 < curBlockSize) {
                memcpy(slot, tmpBuf, compSz);
                slotSizes[(size_t)i] = compSz;
            } else {
                memcpy(slot, s, curBlockSize);
                slotSizes[(size_t)i] = curBlockSize;
                slotRaw[(size_t)i] = 1;
            }
        }
        free(tmpBuf);
    };

    {
        auto n = (int)std::min<i64>(MaxGenExtraThreads + 1, blocknum);
        std::vector<std::thread> threadVec;
        for (auto t = 1; t < n; ++t) {
            threadVec.emplace_back(worker);
        }
        worker();
        for (auto && t : threadVec) {
            t.join();
        }
    }

    char *p = dest;
    for (i64 i = 0; i < blocknum; i++) {
        char* slot = dest + i * blockSize;
        auto sz = slotSizes[(size_t)i];
        if (p != slot) {
            memmove(p, slot, sz);
        }
        p += sz;
        i64 flag = slotRaw[(size_t)i] ? EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE : 0; // EGTB_UNCOMPRESS_BIT;
        auto end = (i64)(p - dest); assert(end < EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE);
        writeLargeItem(blocktable + 5 * i, end | flag);
    }

    i64 compressedLen = (i64)(p - dest); assert(compressedLen > 0);

    /// Can be a small one
    if (compressedLen <= EGTB_SMALL_COMPRESS_SIZE) {
        u32* tb = (u32*)blocktable;
        for (auto i = 0; i < blocknum; i++) {
            auto b = readLargeItem(blocktable + 5 * i);
            auto sz = b & EGTB_LARGE_COMPRESS_SIZE; assert(sz < EGTB_SMALL_COMPRESS_SIZE);
            u32 flag = (b & EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE) != 0 ? EGTB_UNCOMPRESS_BIT : 0;
            tb[i] = (u32)sz | flag;
        }
    }

    return compressedLen;
}

////////////////
i64 CompressLib::compressAllBlocksFn(int blockSize, u8* blocktable, std::vector<std::string>& blocks, i64 slen,
                                     const std::function<void(i64, char*, int)>& fill)
{
    assert(blockSize > 128 && blocktable && slen > 0);
    const auto blocknum = (slen + blockSize - 1) / blockSize;
    blocks.assign((size_t)blocknum, std::string());
    std::vector<char> slotRaw((size_t)blocknum, 0);
    std::atomic<i64> nextBlock { 0 };

    auto worker = [&]() {
        std::vector<char> src((size_t)blockSize + 64);
        std::vector<char> tmp((size_t)blockSize * 3 / 2 + 1024);
        for (i64 i; (i = nextBlock.fetch_add(1)) < blocknum; ) {
            auto curBlockSize = (int)std::min<i64>(slen - i * blockSize, (i64)blockSize); assert(curBlockSize > 0);
            fill(i * blockSize, src.data(), curBlockSize);
            auto compSz = CompressLib::compress(tmp.data(), src.data(), curBlockSize); assert(compSz > 0);
            if (compSz > 0 && compSz + 128 < curBlockSize) {     /// the rule of compressAllBlocks
                blocks[(size_t)i].assign(tmp.data(), (size_t)compSz);
            } else {
                blocks[(size_t)i].assign(src.data(), (size_t)curBlockSize);
                slotRaw[(size_t)i] = 1;
            }
        }
    };
    {
        auto n = (int)std::min<i64>(MaxGenExtraThreads + 1, blocknum);
        std::vector<std::thread> threadVec;
        for (auto t = 1; t < n; ++t) {
            threadVec.emplace_back(worker);
        }
        worker();
        for (auto && t : threadVec) {
            t.join();
        }
    }

    i64 end = 0;
    for (i64 i = 0; i < blocknum; i++) {
        end += (i64)blocks[(size_t)i].size();
        i64 flag = slotRaw[(size_t)i] ? EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE : 0;
        assert(end < EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE);
        writeLargeItem(blocktable + 5 * i, end | flag);
    }
    auto compressedLen = end; assert(compressedLen > 0);
    if (compressedLen <= EGTB_SMALL_COMPRESS_SIZE) {
        u32* tb = (u32*)blocktable;
        for (auto i = 0; i < blocknum; i++) {
            auto b = readLargeItem(blocktable + 5 * i);
            auto sz = b & EGTB_LARGE_COMPRESS_SIZE; assert(sz < EGTB_SMALL_COMPRESS_SIZE);
            u32 flag = (b & EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE) != 0 ? EGTB_UNCOMPRESS_BIT : 0;
            tb[i] = (u32)sz | flag;
        }
    }
    return compressedLen;
}

////////////////
i64 CompressLib::compressAllBlocksSingleThread(int blocksize, u8* blocktable, char *dest, const char *src, i64 slen) {
    assert(blocksize > 128 && blocktable && dest && src && slen > 0);
    assert(EGTB_SMALL_COMPRESS_SIZE + 1 == EGTB_UNCOMPRESS_BIT);
    
#ifdef TEST_DECOMPRESS
    char* tmpbuf = (char *)malloc(blocksize * 3);
#endif
    
    const char *s = src;
    char *p = dest;
    auto blocknum = (slen + blocksize - 1) / blocksize;
    for (auto i = 0; i < blocknum; i++) {
        
        i64 flag = 0;
        auto left = slen - (i64)(s - src);
        
        auto curBlockSize = (int)std::min<i64>(left, (i64)blocksize); assert(curBlockSize > 0);
        
        auto compSz = compress(p, s, curBlockSize); assert(compSz > 0);
        if (compSz > 0 && compSz + 128 < curBlockSize) {
            
#ifdef TEST_DECOMPRESS
            auto x = decompress(tmpbuf, curBlockSize, p, compSz);
            assert(x > 0 && x == curBlockSize);
            assert(memcmp(s, tmpbuf, curBlockSize) == 0);
#endif
            p += compSz;
        } else {
            memcpy(p, s, curBlockSize);
            p += curBlockSize;
            flag = EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE; // EGTB_UNCOMPRESS_BIT;
        }
        
        s += blocksize;
        
        auto sz = (i64)(p - dest); assert(sz < EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE);
        writeLargeItem(blocktable + 5 * i, sz | flag);
    }
    
    i64 compressedLen = (i64)(p - dest); assert(compressedLen > 0);
    
    // Can be a small one
    if (compressedLen <= EGTB_SMALL_COMPRESS_SIZE) {
        u32* tb = (u32*)blocktable;
        for (auto i = 0; i < blocknum; i++) {
            auto b = readLargeItem(blocktable + 5 * i);
            auto sz = b & EGTB_LARGE_COMPRESS_SIZE; assert(sz < EGTB_SMALL_COMPRESS_SIZE);
            u32 flag = (b & EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE) != 0 ? EGTB_UNCOMPRESS_BIT : 0;
            tb[i] = (u32)sz | flag;
        }
    }
    
#ifdef TEST_DECOMPRESS
    free(tmpbuf);
    
    // test decompress
    tmpbuf = (char *)malloc(slen * 2);
    i64 k = decompressAllBlocks(blocksize, (int)blocknum, blocktable, tmpbuf, slen, dest, compressedLen);
    assert(k == slen);
    free(tmpbuf);
#endif
    
    return compressedLen;
}

i64 CompressLib::decompressAllBlocks(int blocksize, int blocknum, int fromBlockIdx, int toBlockIdx, u8* blocktable, char *dest, i64 uncompressedlen, const char *src, i64 slen) {
    assert(slen > 0 && uncompressedlen >= slen);
    assert(fromBlockIdx >= 0 && fromBlockIdx < toBlockIdx && toBlockIdx <= blocknum);

    int blockTableItemSize = slen > EGTB_SMALL_COMPRESS_SIZE ? 5 : 4;

    auto *s = src;
    auto startDest = dest;

    if (fromBlockIdx > 0) {
        for(auto i = 0; i < fromBlockIdx; i++) {
            int blocksz;
            if (blockTableItemSize == 4) {
                const u32* p = (u32*)blocktable;
                blocksz = (p[i] & EGTB_SMALL_COMPRESS_SIZE) - (i == 0 ? 0 : (p[i - 1] & EGTB_SMALL_COMPRESS_SIZE));
            } else {
                const u8* p = blocktable + i * blockTableItemSize;
                i64 sz1 = readLargeItem(p) & EGTB_LARGE_COMPRESS_SIZE;
                i64 sz0 = i == 0 ? 0 : (readLargeItem(p - blockTableItemSize) & EGTB_LARGE_COMPRESS_SIZE);
                blocksz = (int)(sz1 - sz0);
            }
            assert(blocksz > 0 && blocksz <= blocksize);
            s += blocksz;
            startDest += blocksize;
        }
    }

    auto *p = startDest;

    for(auto i = fromBlockIdx; i < toBlockIdx; i++) {
        bool uncompressed = false;
        int blocksz;
        if (blockTableItemSize == 4) {
            const u32* p = (u32*)blocktable;
            blocksz = (p[i] & EGTB_SMALL_COMPRESS_SIZE) - (i == 0 ? 0 : (p[i - 1] & EGTB_SMALL_COMPRESS_SIZE));
            uncompressed = (p[i] & EGTB_UNCOMPRESS_BIT) != 0;
        } else {
            const u8* p = blocktable + i * blockTableItemSize;
            i64 sz1 = readLargeItem(p) & EGTB_LARGE_COMPRESS_SIZE;
            i64 sz0 = i == 0 ? 0 : (readLargeItem(p - blockTableItemSize) & EGTB_LARGE_COMPRESS_SIZE);
            blocksz = (int)(sz1 - sz0);
            uncompressed = (readLargeItem(p) & EGTB_UNCOMPRESS_BIT_FOR_LARGE_COMPRESSTABLE) != 0;
        }

        if (uncompressed) {
            assert(i + 1 == blocknum || blocksz == blocksize);
            memcpy(p, s, blocksz);
            p += blocksz;
        } else {
            // Size of uncompressed data (dest, not src)
            auto left = uncompressedlen - (i64)(p - dest); assert(left > 0);
            auto curBlockSize = (int)std::min<i64>(left, (i64)blocksize);

            auto originSz = decompress((char*)p, curBlockSize, s, blocksz);
            assert(originSz == curBlockSize || (i + 1 == blocknum && originSz > 0));
            p += originSz;
        }
        s += blocksz;
    }

    auto len = (i64)(p - startDest);
    assert(len > 0 && len <= (toBlockIdx - fromBlockIdx) * blocksize);
    return len;
}

i64 CompressLib::decompressAllBlocks(int blocksize, int blocknum, u8* blocktable, char *dest, i64 uncompressedlen, const char *src, i64 slen) {
    assert(blocksize > 0 && blocknum > 0 && blocktable && dest && uncompressedlen > 0 && src && slen > 0);
    auto len = decompressAllBlocks(blocksize, blocknum, 0, blocknum, blocktable, dest, uncompressedlen, src, slen);
    assert(uncompressedlen == len);
    return len;
}

i64 decompressAllBlockSizes[20];

void call_decompressAllBlocks(int threadIdx, int blocksize, int blocknum, int fromBlockIdx, int toBlockIdx, u8* blocktable, char *dest, i64 uncompressedlen, const char *src, i64 slen) {
    auto sz = CompressLib::decompressAllBlocks(blocksize, blocknum, fromBlockIdx, toBlockIdx, blocktable, dest, uncompressedlen, src, slen);
    assert(sz > 0 && sz <= uncompressedlen);
    decompressAllBlockSizes[threadIdx] = sz;
}

i64 CompressLib::decompressAllBlocks(int numExtraThreads, int blocksize, int blocknum, u8* blocktable, char *dest, i64 uncompressedlen, const char *src, i64 slen) {
    /// decompressAllBlockSizes has only 20 items
    numExtraThreads = std::min(numExtraThreads, (int)(sizeof(decompressAllBlockSizes) / sizeof(decompressAllBlockSizes[0])) - 1);
    if (numExtraThreads <= 0 || slen < 2 * 1024 * 1024) {
        return decompressAllBlocks(blocksize, blocknum, blocktable, dest, uncompressedlen, src, slen);
    }

    memset(decompressAllBlockSizes, 0, sizeof(decompressAllBlockSizes));

    std::vector<std::thread> threadVec;
    int bsz = blocknum / (numExtraThreads + 1);

    for (auto i = 0; i < numExtraThreads; ++i) {
        int fromIdx = bsz * (i + 1);
        int toIdx = i + 1 == numExtraThreads ? blocknum : (fromIdx + bsz);
        threadVec.push_back(std::thread(call_decompressAllBlocks, i + 1, blocksize, blocknum,
                                        fromIdx, toIdx,
                                        blocktable, dest, uncompressedlen, src, slen));
    }

    auto sz = decompressAllBlocks(blocksize, blocknum, 0, bsz, blocktable, dest, uncompressedlen, src, slen);
    decompressAllBlockSizes[0] = sz;

    for (auto && t : threadVec) {
        t.join();
    }
    threadVec.clear();

    i64 total = 0;
    for (auto i = 0; i <= numExtraThreads; ++i) {
        total += decompressAllBlockSizes[i];
    }
    assert(total == uncompressedlen);

    return total;
}


