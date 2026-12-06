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

#ifndef EgtbFileWriter_h
#define EgtbFileWriter_h

#include <assert.h>
#include <string.h>
#include <fstream>
#include <atomic>
#include <unordered_map>
#include <mutex>
#include <memory>
#include <functional>

#include "fegtb/fegtb.h"
#include "fegtb/fegtbfile.h"
#include "defs.h"
#include "threadmng.h"

extern std::mutex printMutex;

namespace fegtb {

class EgtbGenFile;
class EgtbFileStats;

class EgtbFileStats
{
public:
    i64 validCnt[2] = { 0, 0 };
    i64 wdl[2][3] = {{0, 0, 0}, {0, 0, 0}};
    int minCells[2] = { EGTB_SCORE_MATE, EGTB_SCORE_MATE};

#ifdef _FELICITY_XQ_
    i64 perpetuals[2][4] = {{ 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
    
    std::unordered_map<i64, int> perpSampleMaps[2],
    perpLeadingSampleMap;

    
    i64 perpCnt = 0, perpLeadingCnt[2] = { 0, 0}, perpLeadingMax = 0;
#endif

    std::unordered_map<i64, int> sampleMaps[2];
    
    std::string name;
    i64 size;
    bool isBothArmed;

    std::string createStatsString(EgtbFile* egtbFile);

    void createStats(EgtbFile*, bool pickSamples = true);
};

    class EgtbGenFile : public EgtbFile, public ThreadMng {
    public:
        ~EgtbGenFile();

        static std::string createStatsString(EgtbFile*);
        std::string createStatsString();
        void createStatsFile();

        bool saveFile(const std::string& folder, CompressMode compressMode) {
            return saveFile(folder, banksia::Side::black, compressMode) && saveFile(folder, banksia::Side::white, compressMode);
        }

        void setName(const std::string& s);

        void    setSize(i64 sz) { size = sz; }

        static char scoreToCell(int score);

        /// check if a score (distance to mate) can be stored in one byte: winning cells are
        /// from TB_START_MATING to TB_START_LOSING - 1, losing cells are from TB_START_LOSING to 255
        static bool isScoreFit1Byte(int score) {
            if (score > EGTB_SCORE_MATE || score == EGTB_SCORE_DRAW || score < -EGTB_SCORE_MATE) {
                return true;
            }
            auto mi = (EGTB_SCORE_MATE - abs(score)) / 2;
            return score > 0 ? mi + TB_START_MATING < TB_START_LOSING : mi + TB_START_LOSING <= 255;
        }

        virtual bool isValidHeader() const {
            return header && header->isValid();
        }

        bool    saveFile(const std::string& folder, banksia::Side side, CompressMode compressMode);

        void    checkAndConvert2bytesTo1();
        void    convert1byteTo2();
        
        bool    verifyIndexes();
        bool    verifyIndex(int threadIdx, i64 idx);
        bool    verifyIndexes_thread(int threadIdx);

        bool    createBuffersForGenerating();
        /// codebook cells: the hot path inline (a byte and a table read / a table read and a byte write),
        /// the rest (2-byte items, 1-byte cells, a new code, -trace) out of line
        bool    setBufScore(i64 idx, int score, banksia::Side side) {
            if (codebook && idx != traceIdx && idx != traceIdx2) {
                auto c = cbCode[score + CbScoreOffset].load(std::memory_order_relaxed);
                if (c >= 0) {
                    auto sd = static_cast<int>(side);
                    pBuf[sd][idx - startpos[sd]] = static_cast<char>(c);
                    return true;
                }
            }
            return setBufScoreSlow(idx, score, side);
        }
        bool    setBufScoreSlow(i64 idx, int score, banksia::Side side);
        /// -trace IDX (debugging): print every write to that index, with traceStage
        static i64 traceIdx, traceIdx2;   /// -trace IDX or -trace IDX,IDX2
        static std::string traceStage;
        void    fillBufs(int score);

        int getBufScore(i64 idx, banksia::Side side) {
            if (codebook) {
                auto sd = static_cast<int>(side);
                auto c = static_cast<u8>(pBuf[sd][idx - startpos[sd]]);
                if (c == CbEscape) {
                    return codebookOverflowGet(idx, side);
                }
                return cbScore[c].load(std::memory_order_acquire);
            }
            return getBufScoreSlow(idx, side);
        }
        int getBufScoreSlow(i64 idx, banksia::Side side);

        /// Codebook cells (-cb): one byte per position and side while
        /// generating, whatever the scores. A byte is a code; codeToScore maps it to the score. The codes
        /// of ILLEGAL (0), UNSET (1), MISSING (2) and DRAW (TB_DRAW) are fixed, the other 252 are given out
        /// the first time a score is written. An endgame uses a few hundred different scores at most (mate
        /// distances, the perpetual values and their "toward" distances, which the 60-move rule caps at
        /// 120), so both sides take 2 bytes per index instead of 4 (2-byte items), and nothing else
        /// changes: reads and writes go through getBufScore / setBufScore / cellToScore. The file is saved
        /// in the usual format (1 or 2 bytes per item, the same bytes as without -cb), block by block.
        ///
        /// Overflow (docs/CodebookCells.md, the overflow table): kraabbknaabb and kraabbkcaabb need more than 252
        /// different scores (long mates + perpetual distances of their sub-endgames). Code 255 (CbEscape) is no
        /// longer a score: it says "this cell's score is in the overflow table", a lock-free open-addressing
        /// hash table of one 8-byte word per such cell ((idx * 2 + side + 1) << 16 | 16-bit score). Only the
        /// cells whose score has no code (the scores met after the 251 codes were given out, the rare ones)
        /// take it; every other cell stays one byte. Allocated on first use (-cbovf MB, default 2048).
        static const u8 CbEscape = 255;
        static i64 codebookOverflowMB;
        static int codebookMaxCodes;   /// -cbcodes N (tests): fewer codes than 251, to make the overflow table work
        bool codebook = false;
        void codebookInit();
        void codebookFree();
        u8 codebookCode(int score);
        int codebookScore(u8 code) const { return cbScore[code].load(std::memory_order_acquire); }
        int codebookUsed() const { return cbUsed; }
        i64 codebookOverflowCount() const { return cbOvfCount.load(); }
        int codebookOverflowScores() const { return cbOvfScores; }
        int codebookOverflowGet(i64 idx, banksia::Side side) const;
        void codebookOverflowPut(i64 idx, banksia::Side side, int score);
        virtual int cellToScore(char cell) override {
            if (codebook) {
                /// no index here: an escaped cell cannot be decoded (every reader of a codebook endgame goes
                /// through getBufScore or cellToScoreAt)
                assert(static_cast<u8>(cell) != CbEscape);
                return codebookScore(static_cast<u8>(cell));
            }
            return EgtbFile::cellToScore(cell);
        }
        virtual int cellToScoreAt(char cell, i64 idx, banksia::Side side) override {
            if (codebook && static_cast<u8>(cell) == CbEscape) {
                return codebookOverflowGet(idx, side);
            }
            return cellToScore(cell);
        }
        /// codebook mode: the saved files need 2 bytes per item (a score does not fit the 1-byte cell)
        bool codebookOut2Bytes = false;
        bool saveFileCodebook(const std::string& folder, banksia::Side side, CompressMode compressMode);
        std::string getCodebookTmpFileName(const std::string& folder) const;

        bool    setBuf(i64 idx, char cell, banksia::Side side) {
            auto sd = static_cast<int>(side);
            if (pBuf[sd] && idx >= startpos[sd] && idx < endpos[sd]) {
                pBuf[sd][idx - startpos[sd]] = cell;
                return true;
            }
            return false;
        }

        bool    setBuf2Bytes(i64 idx, int score, banksia::Side side) {
            auto sd = static_cast<int>(side);
            if (pBuf[sd] && idx >= startpos[sd] && idx < endpos[sd]) {
                i16* p = (i16*)pBuf[sd];
                p[idx - startpos[sd]] = i16(score);
                return true;
            }
            return false;
        }

    private:
        static const int CbScoreOffset = 10010;   /// scores -10010..10010 (ILLEGAL 10004 ... UNSET 10007)
        static const i16 CbSlotOverflow = -2;     /// cbCode: this score has no code, its cells are in the overflow table
        std::atomic<int> cbScore[256];
        std::unique_ptr<std::atomic<i16>[]> cbCode;   /// score + CbScoreOffset -> code, -1 none yet
        std::mutex cbMutex;
        int cbUsed = 0, cbNext = 0;
        /// overflow table (CbEscape): cbOvfMask + 1 words, 0 = empty
        std::atomic<std::atomic<u64>*> cbOvf { nullptr };
        u64 cbOvfMask = 0;
        std::atomic<i64> cbOvfCount { 0 };
        int cbOvfScores = 0;   /// scores sent to the table (under cbMutex)
        std::mutex cbOvfAllocMutex;
        void codebookOverflowAlloc();
        static u64 cbOvfHash(u64 key) {
            key ^= key >> 33; key *= 0xff51afd7ed558ccdULL; key ^= key >> 33;
            key *= 0xc4ceb9fe1a85ec53ULL; key ^= key >> 33;
            return key;
        }
    public:
        std::string getCodebookOverflowTmpFileName(const std::string& folder) const;

        static std::string createFileName(const std::string& folderName, const std::string& name, EgtbType egtbType, banksia::Side side, bool compressed);
        static bool existFileName(const std::string& folderName, const std::string& name, EgtbType egtbType, banksia::Side side, bool compressed);

        void    addProperty(uint addprt);

        void    create(const std::string& name, EgtbType = EgtbType::dtm, u32 order = 0);
        bool    saveHeader(std::ofstream& outfile) const;

        virtual std::string toString() const {
            std::ostringstream stringStream;
            stringStream << getName() << ", " << getSize();
            if (header) {
                stringStream << ", ver: " << getVersion() << ", order: " << header->getOrder() << (isCompressed() ? " compressed" : " uncompressed");
            }
            return stringStream.str();
        }

        /// Verify indexes
        bool verifyIndexes(bool printRandom = false) const;
        
    #define Verify_bit_setupOK      1
    #define Verify_bit_valid        (1 << 1)
    #define Verify_bit_bad_flip     (1 << 2)

        int verifyIndex(GenBoard& board, i64 idx) const;


        /// tmp files
        bool readFromTmpFiles(const std::string& folder, int& ply, int& mPly);

        bool writeTmpFiles(const std::string& folder, int ply, int mPly);

        void removeTmpFiles(const std::string& folder) const;

    private:
        std::string getTmpFileName(const std::string& folder, banksia::Side side) const;
        std::string getFlagTmpFileName(const std::string& folder) const;

        u32 checksum(void* data, i64 len) const;
        
        int readFromTmpFile(const std::string& folder, banksia::Side side);
        
        int readFromTmpFile(const std::string& folder, banksia::Side side, i64 fromIdx, i64 toIdx, char * toBuf);
        
        bool writeTmpFile(const std::string& folder, banksia::Side side, int loop);

        bool readFlagTmpFile(const std::string& folder);
        bool writeFlagTmpFile(const std::string& folder);
       

    public:
        void    createFlagBuffer();
        void    removeFlagBuffer();
        void    clearFlagBuffer();
        /// clear the side marks only, keep the capture marks
        void    clearSideFlags();

     
        void flag_clear_side(i64 idx, banksia::Side side) {
            auto sd = static_cast<int>(side);
            assert(idx >= 0 && sd >= 0 && sd <= 1);
            auto f = 1 << (sd + ((idx & 1) ? 4 : 0));
            flags[idx >> 1].fetch_and(uint8_t(~f));
        }
        void flag_set_side(i64 idx, banksia::Side side) {
            auto sd = static_cast<int>(side);
            assert(idx >= 0 && sd >= 0 && sd <= 1);
            auto f = 1 << (sd + ((idx & 1) ? 4 : 0));
            flags[idx >> 1].fetch_or(uint8_t(f));
        }
        bool flag_is_side(i64 idx, banksia::Side side) const {
            auto sd = static_cast<int>(side);
            assert(idx >= 0 && sd >= 0 && sd <= 1);
            auto f = 1 << (sd + ((idx & 1) ? 4 : 0));
            return (flags[idx >> 1].load() & f) != 0;
        }

        void flag_clear_cap(i64 idx, banksia::Side side) {
            auto sd = static_cast<int>(side);
            assert(idx >= 0 && sd >= 0 && sd <= 1);
            auto f = 1 << (sd + ((idx & 1) ? 6 : 2));
            flags[idx >> 1].fetch_and(uint8_t(~f));
        }
        
        void flag_set_cap(i64 idx, banksia::Side side) {
            auto sd = static_cast<int>(side);
            assert(idx >= 0 && sd >= 0 && sd <= 1);
            auto f = 1 << (sd + ((idx & 1) ? 6 : 2));
            flags[idx >> 1].fetch_or(uint8_t(f));
        }
        bool flag_is_cap(i64 idx, banksia::Side side) const {
            auto sd = static_cast<int>(side);
            assert(idx >= 0 && idx < getSize() && sd >= 0 && sd <= 1);
            auto f = 1 << (sd + ((idx & 1) ? 6 : 2));
            return (flags[idx >> 1].load() & f) != 0;
        }

        /// 4 bits per index (side & capture marks of two sides). The backward generator
        /// writes marks of any index from all threads, thus they must be atomic
        std::atomic<uint8_t>* flags = nullptr;
    };

} // namespace fegtb

#endif /* EgtbFileWriter_h */

