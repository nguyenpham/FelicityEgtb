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

#include <thread>

#include "fegtb/fegtb.h"
#include "fegtb/fegtbio.h"
#include "base/comm.h"

#include "egtbgenfile.h"
#include "egtbgendb.h"
#include "compresslib.h"
#include "genlib.h"

extern std::mutex printMutex;

using namespace fegtb;
using namespace banksia;

static const int TmpHeaderSize = 16;
static const i16 TmpHeaderSign = 2345;
static const i16 TmpHeaderSign2 = 2346;

struct TmpHeader {
    i16 sign;
    i16 loop;
    u32 checksum;
    char resert[16];
};


std::string EgtbGenFile::getTmpFileName(const std::string& folder, Side side) const {
    return createFileName(folder, getName(), EgtbType::tmp, side, false);
}

std::string EgtbGenFile::getFlagTmpFileName(const std::string& folder) const {
    auto fileName = getTmpFileName(folder, Side::white);
    fileName = fileName.substr(0, fileName.length() - 5) + "f.tmt";
    return fileName;
}


bool EgtbGenFile::readFromTmpFiles(const std::string& folder, int& ply, int& mPly)
{
    /// codebook cells (-cb): the codes mean nothing without the codebook, saved beside the temp files.
    /// Temp files of the other kind (codes vs cells) are not used: the run starts again
    {
        std::ifstream cb(getCodebookTmpFileName(folder), std::ios::binary);
        if (codebook != (bool)cb) {
            return false;
        }
        if (codebook) {
            int table[256];
            if (!cb.read((char*)table, sizeof(table))) {
                return false;
            }
            codebookInit();
            for (auto c = 0; c < 256; c++) {
                if (table[c] == EGTB_SCORE_MISSING || c == TB_ILLEGAL || c == TB_UNSET || c == TB_MISSING || c == TB_DRAW) {
                    continue;
                }
                cbScore[c].store(table[c], std::memory_order_relaxed);
                cbCode[table[c] + CbScoreOffset].store((i16)c, std::memory_order_relaxed);
                cbUsed++;
                cbNext = std::max(cbNext, c + 1);
            }
            std::atomic_thread_fence(std::memory_order_release);

            /// the overflow table (CodebookCells.md): its words, if any cell was escaped
            std::ifstream ovf(getCodebookOverflowTmpFileName(folder), std::ios::binary);
            if (ovf) {
                u64 n = 0;
                if (!ovf.read((char*)&n, sizeof(n))) {
                    return false;
                }
                std::vector<u64> words(std::min<u64>(n, 1u << 20));
                for (u64 done = 0; done < n; ) {
                    auto k = std::min<u64>(n - done, words.size());
                    if (!ovf.read((char*)words.data(), (std::streamsize)(k * sizeof(u64)))) {
                        return false;
                    }
                    for (u64 i = 0; i < k; i++) {
                        auto key = (words[i] >> 16) - 1;
                        codebookOverflowPut((i64)(key >> 1), static_cast<Side>(key & 1), (int)(i16)(u16)(words[i] & 0xffff));
                    }
                    done += k;
                }
                /// all codes were given out when it was written
                cbNext = CbEscape;
            }
        }
    }
    ply = readFromTmpFile(folder, Side::black);
    mPly = readFromTmpFile(folder, Side::white);
    return ply >= 0 && mPly >= 0 && (flags == nullptr || readFlagTmpFile(folder));
}

bool EgtbGenFile::writeTmpFiles(const std::string& folder, int ply, int mPly)
{
    if (codebook) {
        int table[256];
        for (auto c = 0; c < 256; c++) table[c] = codebookScore((u8)c);
        std::ofstream cb(getCodebookTmpFileName(folder), std::ios::binary | std::ios::trunc);
        if (!cb.write((const char*)table, sizeof(table))) {
            return false;
        }
        /// the overflow table: a count, then its non-empty words (stale ones too, harmless)
        auto ovfName = getCodebookOverflowTmpFileName(folder);
        std::remove(ovfName.c_str());
        if (auto tab = cbOvf.load()) {
            std::ofstream ovf(ovfName, std::ios::binary | std::ios::trunc);
            u64 n = 0;
            for (u64 h = 0; h <= cbOvfMask; h++) n += tab[h].load() != 0;
            if (!ovf.write((const char*)&n, sizeof(n))) {
                return false;
            }
            std::vector<u64> words;
            words.reserve(1u << 20);
            for (u64 h = 0; h <= cbOvfMask; h++) {
                auto e = tab[h].load();
                if (e) words.push_back(e);
                if (words.size() == words.capacity() || (h == cbOvfMask && !words.empty())) {
                    if (!ovf.write((const char*)words.data(), (std::streamsize)(words.size() * sizeof(u64)))) {
                        return false;
                    }
                    words.clear();
                }
            }
        }
    }
    return writeTmpFile(folder, Side::black, ply)
    && writeTmpFile(folder, Side::white, mPly)
    && (flags == nullptr || writeFlagTmpFile(folder))
    ;
}

int EgtbGenFile::readFromTmpFile(const std::string& folder, Side side)
{
    auto sz = getSize();
    auto bufsz = sz;
    if (isTwoBytes()) bufsz += bufsz;

    auto sd = static_cast<int>(side);
    if (!pBuf[sd]) {
        createBuf(bufsz, side);
    }
    assert(pBuf[sd]);

    return readFromTmpFile(folder, side, 0, sz, pBuf[sd]);
}

/// The checksum of the words [from, to) of p, from is a multiple of 4 (the shift starts at 0)
static u32 checksumPart(const u32* p, i64 from, i64 to)
{
    u32 checksum = 0;
    unsigned shift = 0;
    for (auto i = from; i < to; i++) {
        checksum += (p[i] << shift);
        shift += 8;
        if (shift == 32) {
            shift = 0;
        }
    }
    return checksum;
}

u32 EgtbGenFile::checksum(void* data, i64 len) const
{
    assert(data && len > 0);

    /// By all threads: the shift of a word depends only on its index
    /// modulo 4 and the sum is modulo 2^32, so the parts (each starting at a multiple of 4
    /// words) add up to the value of a single loop
    auto n = (i64)(len / sizeof(u32));
    const u32* p = (const u32*)data;
    auto threads = (i64)std::max(1, MaxGenExtraThreads + 1);
    if (threads == 1 || n < 4 * 1024 * 1024) {
        return checksumPart(p, 0, n);
    }

    std::vector<u32> parts((size_t)threads, 0);
    std::vector<std::thread> threadVec;
    for (i64 t = 0; t < threads; t++) {
        auto from = (n * t / threads) & ~3LL;
        auto to = t + 1 == threads ? n : ((n * (t + 1) / threads) & ~3LL);
        threadVec.emplace_back([=, &parts]() { parts[(size_t)t] = checksumPart(p, from, to); });
    }
    u32 checksum = 0;
    for (i64 t = 0; t < threads; t++) {
        threadVec[(size_t)t].join();
        checksum += parts[(size_t)t];
    }
    return checksum;
}

int EgtbGenFile::readFromTmpFile(const std::string& folder, Side side, i64 fromIdx, i64 toIdx, char * toBuf)
{
    assert(toBuf);
    auto fromOfs = fromIdx, toOfs = toIdx;
    if (isTwoBytes()) {
        fromOfs += fromOfs;
        toOfs += toOfs;
    }
    i64 bufsz = toOfs - fromOfs;
    if (bufsz <= 0) {
        return -1;
    }

    auto fileName = getTmpFileName(folder, side);

    std::ifstream file(fileName.c_str(), std::ios::binary);

    if (!file) {
        if (egtbVerbose)
            printf("Not found temp file %s\n", fileName.c_str());
        return -1;
    }

    TmpHeader tmpHeader;
    file.seekg(0);
    i16 sign = flags == nullptr ? TmpHeaderSign : TmpHeaderSign2;
    bool ok = file.read((char *)&tmpHeader, TmpHeaderSize) && tmpHeader.sign == sign && tmpHeader.loop >= 0;

    if (ok) {
        file.seekg((i64)(TmpHeaderSize + fromOfs));
        /// in pieces: one read over 2 GB reads nothing (fegtbio.h); a short file is an error
        ok = egtbRead(file, toBuf, bufsz);
    }

    if (!ok) {
        if (egtbVerbose) {
            std::cerr << "Error: cannot read tmp file: " << fileName << ", sd: " << side2String(side, false) << std::endl;
        }
        file.close();
        return -1;
    }

    auto sd = static_cast<int>(side);
    startpos[sd] = fromIdx;
    endpos[sd] = toIdx;

    file.close();
    
    if (fromIdx == 0 && toIdx == getSize()) {
        auto sum = checksum(pBuf[sd], bufsz);
        if (tmpHeader.checksum != sum) {
            std::cerr << "Error: checksum failed for temp file side " << side2String(side, false) << ". Ignored that file." << std::endl;
            return -1;
        }
    }
    return tmpHeader.loop;
}

bool EgtbGenFile::readFlagTmpFile(const std::string& folder)
{
    assert(flags);

    auto fileName = getFlagTmpFileName(folder);

    auto bufsz = (getSize() + 1) / 2;
    std::ifstream file(fileName.c_str(), std::ios::binary);

    if (!file) {
        if (egtbVerbose)
            std::cerr << "Not found temp file " << fileName << std::endl;
        return false;
    }

    TmpHeader tmpHeader;
    file.seekg(0);
    bool ok = file.read((char *)&tmpHeader, TmpHeaderSize) && tmpHeader.sign == TmpHeaderSign2;

    if (ok) {
        file.seekg((i64)(TmpHeaderSize));
        ok = egtbRead(file, (char*)flags, bufsz); /// std::atomic<uint8_t> has the layout of uint8_t
    }

    if (!ok) {
        if (egtbVerbose)
            std::cerr << "Error: cannot read data for flags with temp file " << fileName << std::endl;
        file.close();
        return false;
    }

    file.close();

    auto sum = checksum((void*)flags, bufsz);
    if (tmpHeader.checksum != sum) {
        if (egtbVerbose)
            std::cerr << "Error: cannot read data for flags (checksum failed) with temp file " << fileName << std::endl;
        return false;
    }

    return true;
}

bool EgtbGenFile::writeFlagTmpFile(const std::string& folder)
{
    auto bufsz = (getSize() + 1) / 2;

    auto fileName = getFlagTmpFileName(folder);

    std::ofstream outfile(fileName.c_str(), std::ios::binary);

    if (!outfile) {
        std::cerr << "Error: cannot open to write temp file " << fileName << std::endl;
        return false;
    }

    TmpHeader tmpHeader;
    tmpHeader.sign = TmpHeaderSign2;
    tmpHeader.checksum = checksum((void*)flags, bufsz);
    outfile.seekp(0);

    if (outfile.write((char *)&tmpHeader, TmpHeaderSize) && egtbWrite(outfile, (char*)flags, bufsz)) {
        outfile.close();
        if (egtbVerbose)
            std::cout << "Successfully save to flag tmp, file: " << fileName << std::endl;
        return true;
    }

    std::cerr << "Error: cannot write flag tmp file " << fileName << std::endl;
    outfile.close();
    return false;
}



bool EgtbGenFile::writeTmpFile(const std::string& folder, Side side, int loop)
{
    auto sd = static_cast<int>(side);
    auto sz = getSize(), bufSz = sz;
    if (isTwoBytes()) bufSz += bufSz;

    assert(pBuf[sd]);

    auto fileName = getTmpFileName(folder, side);
    std::ofstream outfile(fileName.c_str(), std::ios::binary);

    if (egtbVerbose) {
        std::cout << "writeTmpFile, starting sd: " << sd << ", bufsz: " << GenLib::formatString(bufSz) << std::endl;
    }
    
    if (!outfile) {
        printf("EgtbFileWriter::writeTmpFile, Error: Cannot open file %s\n", fileName.c_str());
        return false;
    }

    TmpHeader tmpHeader;
    i16 sign = flags == nullptr ? TmpHeaderSign : TmpHeaderSign2;
    tmpHeader.sign = sign;
    tmpHeader.loop = loop;
    tmpHeader.checksum = checksum(pBuf[sd], bufSz);

    outfile.seekp(0);

    /// in pieces: ONE write of more than 2 GB never returns (MinGW libstdc++, fegtbio.h)
    if (outfile.write((char *)&tmpHeader, TmpHeaderSize) &&
        egtbWrite(outfile, pBuf[sd], bufSz)) {
        outfile.close();
        if (egtbVerbose)
            std::cout << "Successfully save to tmp sd " << sd << ", at " << loop << ", file: " << fileName << std::endl;
        return true;
    }

    printf("EgtbFileWriter::writeTmpFile Error: cannot write data, sd=%d, %s\n", sd, fileName.c_str());
    outfile.close();
    return false;
}

void EgtbGenFile::removeTmpFiles(const std::string& folder) const
{
    for(int sd = 0; sd < 2; sd++) {
        auto fileName = getTmpFileName(folder, static_cast<Side>(sd));
        std::remove(fileName.c_str());
    }
    auto fileName = getFlagTmpFileName(folder);
    std::remove(fileName.c_str());
    fileName = getCodebookTmpFileName(folder);
    std::remove(fileName.c_str());
    fileName = getCodebookOverflowTmpFileName(folder);
    std::remove(fileName.c_str());
}
