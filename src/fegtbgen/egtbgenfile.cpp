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
#include <atomic>
#include <limits>
#include <algorithm>
#include <mutex>

#include "fegtb/fegtb.h"
#include "fegtb/fegtbio.h"
#include "base/comm.h"

#include "egtbgenfile.h"
#include "egtbgendb.h"
#include "compresslib.h"
#include "genlib.h"

std::mutex printMutex;

using namespace fegtb;
using namespace banksia;

extern const int pieceValForOrdering[7];

#define COPYRIGHT       "Copyright 2024 by Felicity EGTB"

#define SAMPLE_CNT 10

#ifdef _FELICITY_CHESS_
static const int firstWidth = 22;
#else
static const int firstWidth = 28;
#endif


void printFormatedString(std::ostringstream& stringStream, const std::string& s0, const std::string& s1)
{
    stringStream << std::left << std::setw(firstWidth) << s0 << ": " << s1 << std::endl;
}

void printSamples(std::ostringstream& stringStream, EgtbFile* egtbFile, const std::string& msg, const std::unordered_map<i64, int>& sampleMap)
{
    if (sampleMap.empty()) {
        return;
    }
    
    stringStream << "\n\n" << msg << ":\n";
    
    GenBoard board;
    for(auto && p : sampleMap) {
        auto idx = p.first;
        auto sd = p.second;
        
        auto ok = egtbFile->setupBoard(board, idx, FlipMode::none, Side::white); assert(ok);
        board.side = static_cast<Side>(sd);
        static_cast<banksia::BoardCore&>(board)._setFenComplete(); /// protected in ChessBoard

        stringStream << board.getFen() << std::endl;
    }
}

void addSamples(std::unordered_map<i64, int>& sampleMap, i64 idx, int sd)
{
    assert(idx >= 0 && (sd == 0 || sd == 1));
    
    if (sampleMap.size() >= SAMPLE_CNT) {
        if (rand() & 0xf) {
            return;
        }
        auto p = std::next(sampleMap.begin(), rand() % SAMPLE_CNT);
        sampleMap.erase(p);
    }

    sampleMap[idx] = sd;
}

void EgtbFileStats::createStats(EgtbFile* egtbFile, bool pickSamples)
{
    assert(egtbFile);
    
    /// make sure the endgame is loaded
    egtbFile->getScore(0, Side::white);
    egtbFile->getScore(0, Side::black);

    name = egtbFile->getName();
    size = egtbFile->getSize();
    isBothArmed = egtbFile->isBothArmed();

    /// By all threads, with the same result as a single loop, samples included. The counts do
    /// not depend on the order. The samples do:
    /// addSamples() draws rand() once a map is full, and a map is cleared when a new best score
    /// turns up. So the threads only collect, per piece and in order, the positions that may reach
    /// a map - a win at least as good as every win before it in the piece (a superset of those at
    /// least as good as every one before it in the endgame), every perpetual check or chase, and a
    /// forward perpetuation at least as long as every one before it in the piece - and the pieces
    /// are then replayed in order, one thread, with the code of a single loop
    struct Event {
        i64 idx;
        int sd, score;
    };
    struct Piece {
        i64 fromIdx = 0;
        i64 validCnt[2] = { 0, 0 }, wdl[2][3] = {{0, 0, 0}, {0, 0, 0}};
#ifdef _FELICITY_XQ_
        i64 perpetuals[2][4] = {{ 0, 0, 0, 0 }, { 0, 0, 0, 0 } }, perpCnt = 0, perpLeadingCnt[2] = { 0, 0 };
#endif
        std::vector<Event> events;
    };
    std::vector<Piece> pieces;
    std::mutex piecesMutex;

    ThreadMng mng;
    mng.parallelRanges(size, [&](int, i64 fromIdx, i64 toIdx) {
        Piece pc;
        pc.fromIdx = fromIdx;
        int bestWin[2] = { EGTB_SCORE_MATE, EGTB_SCORE_MATE };
        i64 bestLead = 0;
        for(i64 idx = fromIdx; idx < toIdx; idx++) {
            int scores[2] = {
                egtbFile->getScore(idx, Side::black),
                egtbFile->getScore(idx, Side::white)
            };

            for (auto sd = 0; sd < 2; sd++) {
                auto score = scores[sd];
                if (score == EGTB_SCORE_ILLEGAL) {
                    continue;
                }
                pc.validCnt[sd]++;
                if (score == EGTB_SCORE_DRAW) {
                    pc.wdl[sd][1]++;
#ifdef _FELICITY_XQ_
                } else if (EgtbFile::isPerpetualScore(score)) {
                    pc.perpCnt++;
                    auto ascore = std::abs(score);
                    if (ascore == EGTB_SCORE_PERPETUAL_CHECK || ascore == EGTB_SCORE_PERPETUAL_CHASE) {
                        /// check won, check lost, chase won, chase lost: the order print() reads. Until 2026-12-30
                        /// check won, chase won, check lost, chase lost was stored, so the .txt files' split was wrong
                        auto k = ascore == EGTB_SCORE_PERPETUAL_CHECK ? 0 : 2;
                        if (score < 0) k++;
                        pc.perpetuals[sd][k]++;
                        if (pickSamples) {
                            pc.events.push_back({ idx, sd, score });
                        }
                    } else {
                        auto k = score < 0 ? 0 : 1;
                        pc.perpLeadingCnt[k]++;
                        auto m = EGTB_SCORE_PERPETUAL_CHASE - ascore; assert(m > 0 && m <= 120);
                        if (m >= bestLead) {
                            bestLead = m;
                            pc.events.push_back({ idx, sd, score });
                        }
                    }
#endif
                } else if (score <= EGTB_SCORE_MATE) {
                    if (score > 0) {
                        pc.wdl[sd][0]++;
                        if (score <= bestWin[sd]) {
                            bestWin[sd] = score;
                            pc.events.push_back({ idx, sd, score });
                        }
                    } else pc.wdl[sd][2]++;
                }
            }
        }
        std::lock_guard<std::mutex> lock(piecesMutex);
        pieces.push_back(std::move(pc));
    }, std::max(1, MaxGenExtraThreads + 1));

    std::sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.fromIdx < b.fromIdx; });

    for (auto&& pc : pieces) {
        for (auto sd = 0; sd < 2; sd++) {
            validCnt[sd] += pc.validCnt[sd];
            for (auto k = 0; k < 3; k++) {
                wdl[sd][k] += pc.wdl[sd][k];
            }
#ifdef _FELICITY_XQ_
            for (auto k = 0; k < 4; k++) {
                perpetuals[sd][k] += pc.perpetuals[sd][k];
            }
            perpLeadingCnt[sd] += pc.perpLeadingCnt[sd];
#endif
        }
#ifdef _FELICITY_XQ_
        perpCnt += pc.perpCnt;
#endif

        /// the replay: the branches of the old loop that touched the maps, minCells, perpLeadingMax
        for (auto&& e : pc.events) {
            auto score = e.score, sd = e.sd;
            auto idx = e.idx;
#ifdef _FELICITY_XQ_
            if (EgtbFile::isPerpetualScore(score)) {
                auto ascore = std::abs(score);
                if (ascore == EGTB_SCORE_PERPETUAL_CHECK || ascore == EGTB_SCORE_PERPETUAL_CHASE) {
                    auto t = ascore == EGTB_SCORE_PERPETUAL_CHECK ? 0 : 1;
                    addSamples(perpSampleMaps[t], idx, sd);
                } else {
                    auto m = EGTB_SCORE_PERPETUAL_CHASE - ascore;
                    if (m > perpLeadingMax) {
                        perpLeadingMax = m;
                        perpLeadingSampleMap.clear();
                    }
                    if (perpLeadingMax == m && pickSamples) {
                        addSamples(perpLeadingSampleMap, idx, sd);
                    }
                }
                continue;
            }
#endif
            if (minCells[sd] > score) {
                minCells[sd] = score;
                sampleMaps[sd].clear();
            }

            if (minCells[sd] == score && pickSamples) {
                addSamples(sampleMaps[sd], idx, sd);
            }
        }
    }
}

std::string EgtbFileStats::createStatsString(EgtbFile* egtbFile)
{
    assert(egtbFile);
    createStats(egtbFile);
    
    std::ostringstream stringStream;
    
    printFormatedString(stringStream, "Name", name);

    std::string s = std::to_string(size) + " (each side)";

    printFormatedString(stringStream, "Total positions", s);

    if (size <= 0) {
        return stringStream.str();
    }
    i64 total = validCnt[0] + validCnt[1];
    /// divisors, never zero (an endgame may have no legal position for a side)
    i64 totalDiv = std::max<i64>(1, total), validDiv[2] = { std::max<i64>(1, validCnt[0]), std::max<i64>(1, validCnt[1]) };
    
    s = std::to_string(total) + " (" + std::to_string(total * 50 / size) + "%, 2 sides)";
    printFormatedString(stringStream, "Legal positions", s);

    auto draws = wdl[0][1] + wdl[1][1];
    s = std::to_string(draws) + " (" + std::to_string(draws * 100 / totalDiv) + "% of legals)";
    printFormatedString(stringStream, "Total draws", s);

#ifdef _FELICITY_XQ_
    if (perpCnt > 0) {
        auto d = draws + perpCnt;
        s = std::to_string(d) + " (" + std::to_string(d * 100 / totalDiv) + "% of legals)";
        printFormatedString(stringStream, "Draws + perpetuations", s);
    }
#endif

    for(auto sd = 1; sd >= 0; sd--) {
        i64 w = wdl[sd][0] * 100 / validDiv[sd];
        s = std::to_string(w) + "%";
        if (w == 0 && wdl[sd][0] > 0) {
            s += " (" + std::to_string(wdl[sd][0]) + ")";
        }
        s += ", " + std::to_string(wdl[sd][1] * 100 / validDiv[sd]) + "%";

        if (wdl[sd][2] || isBothArmed) {
            s += ", " + std::to_string(wdl[sd][2] * 100 / validDiv[sd]) + "%";
        }
        
        printFormatedString(stringStream, std::string(sd == W ? "White" : "Black") + " to move (WDL)", s);

#ifdef _FELICITY_XQ_
        if (perpCnt > 0) {
            s = std::to_string(perpetuals[sd][0]) + ", " + std::to_string(perpetuals[sd][1]);
            printFormatedString(stringStream, " perpetual checks (WL)", s);

            s = std::to_string(perpetuals[sd][2]) + ", " + std::to_string(perpetuals[sd][3]);
            printFormatedString(stringStream, " perpetual chases (WL)", s);
        }
#endif
        if (minCells[sd] != EGTB_SCORE_MATE) {
            assert(minCells[sd] > 0);
            auto mDtm = abs(EGTB_SCORE_MATE - minCells[sd]);
            s = std::to_string(mDtm);
            printFormatedString(stringStream, " max winning DTM", s);
        }
    }

#ifdef _FELICITY_XQ_
    if (perpCnt > 0) {
        auto checks = perpetuals[0][0] + perpetuals[0][1] + perpetuals[1][0] + perpetuals[1][1];
        auto chases = perpetuals[0][2] + perpetuals[0][3] + perpetuals[1][2] + perpetuals[1][3];
        
        auto d = draws + perpCnt;

        s = std::to_string(perpCnt) + ", "
            + std::to_string(perpCnt * 100 / std::max<i64>(1, d)) + "% of draws + perpetuations. #checks: "
            + std::to_string(checks) + ", #chases: " + std::to_string(chases);
        printFormatedString(stringStream, "Total perpetuations", s);
        
        if (perpLeadingCnt[0] + perpLeadingCnt[1]) {
            s = std::to_string(perpLeadingCnt[0] + perpLeadingCnt[1])
            + ", #wins: " + std::to_string(perpLeadingCnt[1]) + ", #losses: " + std::to_string(perpLeadingCnt[0]);
            printFormatedString(stringStream, "Total forward perpetuations", s);

            printFormatedString(stringStream, "Max forward distance", std::to_string(perpLeadingMax));
        }
    }
#endif

    /// Examples
    printSamples(stringStream, egtbFile, "Samples of max DTM for White", sampleMaps[W]);

    printSamples(stringStream, egtbFile, "Samples of max DTM for Black", sampleMaps[B]);

#ifdef _FELICITY_XQ_
    printSamples(stringStream, egtbFile, "Samples of perpetual checks", perpSampleMaps[0]);
    printSamples(stringStream, egtbFile, "Samples of perpetual chases", perpSampleMaps[1]);

    printSamples(stringStream, egtbFile, "Samples of max forward perpetuations", perpLeadingSampleMap);
#endif
    
    return stringStream.str();
}




EgtbGenFile::~EgtbGenFile()
{
    removeFlagBuffer();
    codebookFree();
}


void EgtbGenFile::setName(const std::string& s)
{
    header->setName(s);
}


void EgtbGenFile::addProperty(uint addprt) {
    header->addProperty(addprt);
}

void EgtbGenFile::create(const std::string& name, EgtbType _egtbType, u32 order) {
    if (header == nullptr) {
        header = new EgtbFileHeader();
    }
    header->reset();

    egtbType = _egtbType;

    loadStatus = EgtbLoadStatus::loaded;

    header->setOrder(order);
    
    if (EgtbGenDb::twoBytes) {
        header->addProperty(EGTB_PROP_2BYTES);
        assert(isTwoBytes());
    }

    setName(name);

    auto sz = setupIdxComputing(name, order); //, getVersion());
    setSize(sz); assert(sz);
    
    for(auto k = FirstAttacker; k < PAWN; k++) {
        if (pieceCount[B][k] > 0) {
            bothArmed = true;
            break;
        }
    }
}


bool EgtbGenFile::saveHeader(std::ofstream& outfile) const {
    if (outfile.write(header->getData(), header->headerSize())) {
        return true;
    }

    std::cerr << "Error: can't save header" << std::endl;
    return false;
}

void EgtbGenFile::fillBufs(int score)
{
    char cell = codebook ? (char)codebookCode(score) : scoreToCell(score);
    for(auto sd = 0; sd < 2; sd++) {
        if (pBuf[sd])
            std::memset(pBuf[sd], cell, size);
    }
}

int EgtbGenFile::getBufScoreSlow(i64 idx, Side side)
{
    assert (idx < getSize());
    
    auto sd = static_cast<int>(side);

    if (isTwoBytes()) {
        
        assert(idx >= startpos[sd] && idx < endpos[sd]);
        const i16 * p = (const i16 * )pBuf[sd];
        i16 score = p[idx - startpos[sd]];
        return score;
    }
    
    char cell = pBuf[sd][idx - startpos[sd]];
    return cellToScore(cell);
}

i64 EgtbGenFile::traceIdx = -1;
i64 EgtbGenFile::traceIdx2 = -1;
std::string EgtbGenFile::traceStage;

bool EgtbGenFile::setBufScoreSlow(i64 idx, int score, Side side)
{
    if (idx == traceIdx || idx == traceIdx2) {
        /// -trace IDX: every write to one index, with the stage the generator is in
        std::cout << "TRACE idx " << idx << " side " << (side == Side::white ? "w" : "b") << ": "
                  << getBufScore(idx, side) << " -> " << score << " (" << traceStage << ")" << std::endl;
    }

    if (isTwoBytes()) {
        return setBuf2Bytes(idx, score, side);
    }

    if (codebook) {
        auto c = codebookCode(score);
        if (c == CbEscape) {
            /// the score first, then the byte that sends a reader to it
            codebookOverflowPut(idx, side, score);
        }
        return setBuf(idx, (char)c, side);
    }
    return setBuf(idx, scoreToCell(score), side);
}

/// Codebook cells (egtbgenfile.h)
i64 EgtbGenFile::codebookOverflowMB = 2048;
int EgtbGenFile::codebookMaxCodes = 251;

void EgtbGenFile::codebookInit()
{
    codebookFree();
    codebook = true;
    cbOvfScores = 0;
    cbCode.reset(new std::atomic<i16>[2 * CbScoreOffset + 1]);
    for (auto i = 0; i < 2 * CbScoreOffset + 1; i++) {
        cbCode[i].store(-1, std::memory_order_relaxed);
    }
    for (auto i = 0; i < 256; i++) {
        cbScore[i].store(EGTB_SCORE_MISSING, std::memory_order_relaxed);
    }
    /// the fixed codes: the same as the 1-byte cells
    const int fixedScore[] = { EGTB_SCORE_ILLEGAL, EGTB_SCORE_UNSET, EGTB_SCORE_MISSING, EGTB_SCORE_DRAW };
    const int fixedCode[] = { TB_ILLEGAL, TB_UNSET, TB_MISSING, TB_DRAW };
    for (auto i = 0; i < 4; i++) {
        cbScore[fixedCode[i]].store(fixedScore[i], std::memory_order_relaxed);
        cbCode[fixedScore[i] + CbScoreOffset].store((i16)fixedCode[i], std::memory_order_relaxed);
    }
    cbUsed = 4;
    cbNext = 0;
    std::atomic_thread_fence(std::memory_order_release);
}

u8 EgtbGenFile::codebookCode(int score)
{
    assert(score >= -CbScoreOffset && score <= CbScoreOffset);
    auto& slot = cbCode[score + CbScoreOffset];
    auto c = slot.load(std::memory_order_acquire);
    if (c >= 0) {
        return static_cast<u8>(c);
    }
    if (c == CbSlotOverflow) {
        return CbEscape;   /// no lock: this score lives in the overflow table
    }
    std::lock_guard<std::mutex> lock(cbMutex);
    c = slot.load(std::memory_order_acquire);
    if (c >= 0) {
        return static_cast<u8>(c);
    }
    if (c == CbSlotOverflow) {
        return CbEscape;
    }
    /// the next free code, skipping the fixed ones; CbEscape (255) is not a score
    while (cbNext < CbEscape && (cbNext <= TB_MISSING || cbNext == TB_DRAW)) {
        cbNext++;
    }
    if (cbNext >= CbEscape || cbUsed - 4 >= codebookMaxCodes) {
        /// all 251 codes (or -cbcodes N, for tests) are given out: this score and every later new one go to the overflow table
        if (cbOvfScores == 0) {
            std::cout << "\tcodebook cells: the 251 codes are given out (score " << score
                      << "); cells of new scores go to the overflow table (" << codebookOverflowMB << " MB at most)" << std::endl;
        }
        cbOvfScores++;
        slot.store(CbSlotOverflow, std::memory_order_release);
        return CbEscape;
    }
    c = static_cast<i16>(cbNext++);
    cbScore[c].store(score, std::memory_order_release);   /// the score first, then the code that names it
    slot.store(c, std::memory_order_release);
    cbUsed++;
    return static_cast<u8>(c);
}

std::string EgtbGenFile::getCodebookTmpFileName(const std::string& folder) const
{
    return getTmpFileName(folder, Side::white) + ".cbk";
}

std::string EgtbGenFile::getCodebookOverflowTmpFileName(const std::string& folder) const
{
    return getTmpFileName(folder, Side::white) + ".cbo";
}

/// Overflow table of the codebook cells (egtbgenfile.h, docs/CodebookCells.md). One 8-byte word per escaped
/// cell: key = idx * 2 + side + 1 (1 .. 2^35 for the largest endgames) in the high 48 bits, the score in the low
/// 16. Open addressing, linear probing, no deletion: a cell that gets a coded score again keeps a stale word,
/// never read since its byte is no longer CbEscape. Lock-free: an empty word is taken with a CAS, a word of the
/// same key is overwritten (the last writer wins, as with the plain byte writes of the cells).
void EgtbGenFile::codebookOverflowAlloc()
{
    std::lock_guard<std::mutex> lock(cbOvfAllocMutex);
    if (cbOvf.load()) {
        return;
    }
    u64 words = 1;
    auto maxWords = (u64)std::max<i64>(1, codebookOverflowMB) * 1024 * 1024 / sizeof(u64);
    while (words * 2 <= maxWords) words *= 2;
    /// calloc: the pages are zero and are taken from the OS when first touched
    auto p = (std::atomic<u64>*)calloc(words, sizeof(u64));
    if (!p) {
        std::cerr << "FATAL ERROR: codebook cells (-cb): " << getName() << ": cannot allocate the overflow table ("
                  << words * sizeof(u64) / (1024 * 1024) << " MB)" << std::endl;
        std::cout.flush();
        std::_Exit(7);
    }
    cbOvfMask = words - 1;
    cbOvfCount = 0;
    cbOvf.store(p, std::memory_order_release);   /// the mask first, then the table that needs it
}

void EgtbGenFile::codebookFree()
{
    if (auto p = cbOvf.load()) {
        free((void*)p);
        cbOvf = nullptr;
    }
    cbOvfMask = 0;
    cbOvfCount = 0;
}

void EgtbGenFile::codebookOverflowPut(i64 idx, Side side, int score)
{
    auto tab = cbOvf.load(std::memory_order_acquire);
    if (!tab) {
        codebookOverflowAlloc();
        tab = cbOvf.load(std::memory_order_acquire);
    }
    const u64 key = (u64)idx * 2 + (u64)static_cast<int>(side) + 1;
    const u64 word = (key << 16) | (u16)(i16)score;
    for (u64 h = cbOvfHash(key) & cbOvfMask, probes = 0; probes <= cbOvfMask; h = (h + 1) & cbOvfMask, probes++) {
        auto e = tab[h].load(std::memory_order_acquire);
        if (e == 0) {
            if (tab[h].compare_exchange_strong(e, word, std::memory_order_acq_rel)) {
                auto n = ++cbOvfCount;
                /// 3/4 full: probing gets long and the table would soon fill; stop with the code the driver knows
                if ((u64)n * 4 > (cbOvfMask + 1) * 3) {
                    std::cerr << "FATAL ERROR: codebook cells (-cb): " << getName() << ": the overflow table is full ("
                              << n << " cells, " << (cbOvfMask + 1) * sizeof(u64) / (1024 * 1024)
                              << " MB). Give it more with -cbovf MB, or generate it without -cb (2 bytes per item)." << std::endl;
                    std::cout.flush();
                    std::_Exit(7);
                }
                return;
            }
            /// taken meanwhile: e holds the new word, fall through and look at it
        }
        if ((e >> 16) == key) {
            tab[h].store(word, std::memory_order_release);
            return;
        }
    }
    std::cerr << "FATAL ERROR: codebook cells (-cb): " << getName() << ": the overflow table is full" << std::endl;
    std::cout.flush();
    std::_Exit(7);
}

int EgtbGenFile::codebookOverflowGet(i64 idx, Side side) const
{
    const u64 key = (u64)idx * 2 + (u64)static_cast<int>(side) + 1;
    if (auto tab = cbOvf.load(std::memory_order_acquire)) {
        for (u64 h = cbOvfHash(key) & cbOvfMask, probes = 0; probes <= cbOvfMask; h = (h + 1) & cbOvfMask, probes++) {
            auto e = tab[h].load(std::memory_order_acquire);
            if (e == 0) {
                break;
            }
            if ((e >> 16) == key) {
                return (int)(i16)(u16)(e & 0xffff);
            }
        }
    }
    /// cannot happen: the word is stored before the escape byte
    assert(false);
    return EGTB_SCORE_MISSING;
}

char EgtbGenFile::scoreToCell(int score) {
    switch (score) {
        case EGTB_SCORE_DRAW:
            return TB_DRAW;
        case EGTB_SCORE_MISSING:
            return TB_MISSING;
        case EGTB_SCORE_ILLEGAL:
            return TB_ILLEGAL;
        case EGTB_SCORE_UNSET:
            return TB_UNSET;

        default:
            break;
    }

    if (score <= EGTB_SCORE_MATE) {
        auto mi = (EGTB_SCORE_MATE - abs(score)) / 2;
        
        if (!isScoreFit1Byte(score)) {
            std::lock_guard<std::mutex> thelock(printMutex);
            std::cerr << "FATAL ERROR: overflown score: " << score << ". Please use 2 bytes per item (param: -2)." << std::endl;
            exit(-1);
        }

        auto k = mi + (score > 0 ? TB_START_MATING : TB_START_LOSING);
        assert(k >= 0 && k < 255);

        return (char)k;
    }

    assert(false);
    return 0;
}


bool EgtbGenFile::createBuffersForGenerating() {
    memMode = EgtbMemMode::all;
    auto sz = getSize();
    auto bufSz = sz;
    if (isTwoBytes()) {
        bufSz += bufSz;
    }
    if (codebook) {
        assert(!isTwoBytes());
        std::cout << "\tcodebook cells (-cb): 1 byte per position and side, " << GenLib::formatString(2 * sz)
                  << " bytes for both sides" << std::endl;
    }

    bool r = createBuf(bufSz, Side::black) && createBuf(bufSz, Side::white);
    startpos[0] = startpos[1] = 0;
    endpos[0] = endpos[1] = sz;
    return r;
}


std::string EgtbGenFile::createStatsString()
{
    return createStatsString(this);
}

std::string EgtbGenFile::createStatsString(EgtbFile* egtbFile)
{
    assert(egtbFile);
 
    EgtbFileStats stats;
    return stats.createStatsString(egtbFile);
}

void EgtbGenFile::createStatsFile()
{
    auto str = createStatsString();
    auto statsFileName = getPath(Side::black);
    auto pos = statsFileName.find_last_of(".");
    if (pos != std::string::npos) {
        statsFileName = statsFileName.substr(0, pos);
    }
    statsFileName = statsFileName.substr(0, statsFileName.length() - 2) + ".txt"; /// 2 is the length of ".b"

    std::remove(statsFileName.c_str());
    GenLib::writeTextFile(statsFileName, str);
}

std::string EgtbGenFile::createFileName(const std::string& folderName, const std::string& name, EgtbType egtbType, Side side, bool compressed)
{
    auto t = static_cast<int>(egtbType);
    const char* ext = EgtbFile::egtbFileExtensions[t];
    auto theName = name;
    toLower(theName);
    return folderName + STRING_PATH_SLASH + theName + (side == Side::black ? ".b" : ".w") + ext;
}

bool EgtbGenFile::existFileName(const std::string& folderName, const std::string& name, EgtbType egtbType, Side side, bool compressed)
{
    if (side == Side::none) {
        return GenLib::existFile(createFileName(folderName, name, egtbType, Side::white, compressed).c_str()) &&
            GenLib::existFile(createFileName(folderName, name, egtbType, Side::black, compressed).c_str());
    }
    return GenLib::existFile(createFileName(folderName, name, egtbType, side, compressed).c_str());
}

static i64 totalSize = 0, illegalCnt = 0, drawCnt = 0, compressedUndeterminedCnt = 0;

bool EgtbGenFile::saveFile(const std::string& folder, Side side, CompressMode compressMode)
{
    if (codebook) {
        return saveFileCodebook(folder, side, compressMode);
    }
    assert(compressMode != compress_none);
    auto sd = static_cast<int>(side);

    assert(sd == 0 || sd == 1);
    auto compress = compressMode != CompressMode::compress_none;
    auto thePath = createFileName(folder, getName(), getEgtbType(), side, compress);

    setPath(thePath, side);
    std::ofstream outfile (thePath, std::ofstream::binary);
    outfile.seekp(0);

    auto oldProperty = header->getProperty();

    if (compress) {
        header->addProperty(EGTB_PROP_COMPRESSED);
    } else {
        header->setProperty(header->getProperty() & ~EGTB_PROP_COMPRESSED);
    }

    header->setProperty(header->getProperty() & ~EGTB_PROP_NEW);
    header->setProperty(header->getProperty() & ~(EGTB_PROP_LARGE_COMPRESSTABLE_B | EGTB_PROP_LARGE_COMPRESSTABLE_W));
    
    if (compressMode == CompressMode::compress_optimizing) {
        header->addProperty(EGTB_PROP_COMPRESS_OPTIMIZED);
    } else {
        header->setProperty(header->getProperty() & ~EGTB_PROP_COMPRESS_OPTIMIZED);
    }

    header->setOnlySide(side);

    header->setCopyright(COPYRIGHT);
    header->resetSignature();

    auto r = true;

    if (outfile) {
        auto size = getSize();
        auto bufSz = size;
        if (isTwoBytes()) bufSz += bufSz;

        if (compress) {
            totalSize += size;
            /// TODO
            auto blocksize = getCompressBlockSize();
            auto blockNum = (int)((bufSz + blocksize - 1) / blocksize);
            assert(blockNum > 0);

            /// 5 bytes per item
            u8* blocktable = (u8*)malloc(blockNum * 5 + 64);
            i64 compBufSz = bufSz + 2 * blockNum + 2 * blocksize;
            char *compBuf = (char *)malloc(compBufSz);

            /*
             * Convert all illegal to previous one to improve compress ratio
             */
            if (compressMode == CompressMode::compress_optimizing) {
                
                auto sameLastCell = false;
                auto lastScore = 0;
                for (i64 i = 0; i < size; i++) {
                    auto score = getScore(i, side);
                    if (score == EGTB_SCORE_ILLEGAL) {
                        auto b = true;
                        if (!sameLastCell && i + 1 < size) {
                            auto score2 = getScore(i + 1, side);
                            if (score2 != EGTB_SCORE_ILLEGAL) {
                                score = score2;
                                b = false;
                            }
                        }
                        if (b) {
                            sameLastCell = true;
                            score = lastScore;
                        }
                        setBufScore(i, score, side);
                    } else {
                        sameLastCell = lastScore == score;
                    }
                    
                    lastScore = score;
                }
            }

            int64_t compSz = CompressLib::compressAllBlocks(blocksize, blocktable, compBuf, (char*)pBuf[sd], bufSz);
            assert(compSz < bufSz);

            if (compSz > bufSz || compSz > EGTB_LARGE_COMPRESS_SIZE) {
                std::cerr << "\nError: cannot compress compSz (" << compSz << " > size (" << size << ")\n";
                exit(-1);
            }

            auto bytePerItem = 4;

            if (compSz > EGTB_SMALL_COMPRESS_SIZE) {
                bytePerItem = 5;
                assert(EgtbFile::getBlockTableItem(blocktable, 5, blockNum - 1) == compSz);

                header->addProperty(EGTB_PROP_LARGE_COMPRESSTABLE_B << sd);
                std::cout << "NOTE: Using 5 bytes per item for compress table\n\n";
            } else {
                assert(EgtbFile::getBlockTableItem(blocktable, 4, blockNum - 1) == compSz);
            }

            auto blockTableSize = blockNum * bytePerItem;

            if (r && !saveHeader(outfile)) {
                r = false;
            }
            
            if (r && !outfile.write ((char*)blocktable, blockTableSize)) {
                r = false;
            }

            assert(compBuf);
            if (r && compBuf && !egtbWrite(outfile, (char*)compBuf, compSz)) { /// in pieces (fegtbio.h)
                r = false;
                std::cerr << "\nError: cannot save compBuf compSz=" << compSz << std::endl;
            }

            if (blocktable) {
                free(blocktable);
            }
            if (compBuf) {
                free(compBuf);
            }

        } else
        if (!saveHeader(outfile) || !egtbWrite(outfile, pBuf[sd], bufSz)) {
            r = false;
            std::cerr << "\nError: cannot save header or buf for sd=" << sd << std::endl;
        }
    }

    header->setProperty(oldProperty);

    if (outfile) {
        outfile.close();
    }

    return r;
}


/// Save one side of a codebook endgame in the usual format (1 or 2 bytes per item, codebookOut2Bytes), block by
/// block: the bytes of each block are made from the codes when the block is compressed, so no buffer of the
/// whole side in the output format is needed (an 8.95 G endgame in 2-byte items would need 17.9 GB for it), and
/// the compressed blocks are kept one by one, not in a buffer as large as the side. Same bytes as saveFile.
bool EgtbGenFile::saveFileCodebook(const std::string& folder, Side side, CompressMode compressMode)
{
    assert(compressMode != compress_none);
    auto sd = static_cast<int>(side);
    auto thePath = createFileName(folder, getName(), getEgtbType(), side, true);
    setPath(thePath, side);

    auto oldProperty = header->getProperty();

    /// the same preparation of the header as saveFile
    header->addProperty(EGTB_PROP_COMPRESSED);
    header->setProperty(header->getProperty() & ~EGTB_PROP_NEW);
    header->setProperty(header->getProperty() & ~(EGTB_PROP_LARGE_COMPRESSTABLE_B | EGTB_PROP_LARGE_COMPRESSTABLE_W));
    if (compressMode == CompressMode::compress_optimizing) {
        header->addProperty(EGTB_PROP_COMPRESS_OPTIMIZED);
    } else {
        header->setProperty(header->getProperty() & ~EGTB_PROP_COMPRESS_OPTIMIZED);
    }
    header->setOnlySide(side);
    header->setCopyright(COPYRIGHT);
    header->resetSignature();

    auto size = getSize();
    totalSize += size;

    /// the same "illegal -> a neighbour's value" pass as saveFile, on the codes
    if (compressMode == CompressMode::compress_optimizing) {
        auto sameLastCell = false;
        auto lastScore = 0;
        for (i64 i = 0; i < size; i++) {
            auto score = getBufScore(i, side);
            if (score == EGTB_SCORE_ILLEGAL) {
                auto b = true;
                if (!sameLastCell && i + 1 < size) {
                    auto score2 = getBufScore(i + 1, side);
                    if (score2 != EGTB_SCORE_ILLEGAL) {
                        score = score2;
                        b = false;
                    }
                }
                if (b) {
                    sameLastCell = true;
                    score = lastScore;
                }
                setBufScore(i, score, side);
            } else {
                sameLastCell = lastScore == score;
            }
            lastScore = score;
        }
    }

    /// the output format from here on (the header is written with it)
    if (codebookOut2Bytes) {
        header->addProperty(EGTB_PROP_2BYTES);
    } else {
        header->setProperty(header->getProperty() & ~EGTB_PROP_2BYTES);
    }
    auto two = codebookOut2Bytes;
    i64 bufSz = two ? size * 2 : size;

    auto blocksize = getCompressBlockSize();
    auto blockNum = (int)((bufSz + blocksize - 1) / blocksize);
    u8* blocktable = (u8*)malloc(blockNum * 5 + 64);
    std::vector<std::string> blocks;

    const char* codes = pBuf[sd];
    /// an escaped cell's score is in the overflow table (CodebookCells.md)
    auto codeScoreAt = [&](i64 idx) {
        auto c = (u8)codes[idx];
        return c == CbEscape ? codebookOverflowGet(idx, side) : codebookScore(c);
    };
    auto fill = [&](i64 from, char* dst, int len) {
        if (two) {
            assert((from & 1) == 0 && (len & 1) == 0);
            auto p = (i16*)dst;
            for (i64 i = 0; i < len / 2; i++) {
                p[i] = (i16)codeScoreAt(from / 2 + i);
            }
        } else {
            for (i64 i = 0; i < len; i++) {
                dst[i] = scoreToCell(codeScoreAt(from + i));
            }
        }
    };
    auto compSz = CompressLib::compressAllBlocksFn(blocksize, blocktable, blocks, bufSz, fill);

    auto r = true;
    if (compSz > bufSz || compSz > EGTB_LARGE_COMPRESS_SIZE) {
        std::cerr << "\nError: cannot compress compSz (" << compSz << " > size (" << size << ")\n";
        exit(-1);
    }
    auto bytePerItem = 4;
    if (compSz > EGTB_SMALL_COMPRESS_SIZE) {
        bytePerItem = 5;
        header->addProperty(EGTB_PROP_LARGE_COMPRESSTABLE_B << sd);
        std::cout << "NOTE: Using 5 bytes per item for compress table\n\n";
    }

    std::ofstream outfile(thePath, std::ofstream::binary);
    if (!outfile || !saveHeader(outfile) || !outfile.write((char*)blocktable, blockNum * bytePerItem)) {
        r = false;
    }
    for (auto && b : blocks) {
        if (!r) break;
        if (!b.empty() && !egtbWrite(outfile, b.data(), (i64)b.size())) {
            r = false;
            std::cerr << "\nError: cannot write a block of " << thePath << std::endl;
        }
    }
    free(blocktable);
    header->setProperty(oldProperty);
    if (outfile) {
        outfile.close();
    }
    return r;
}

void EgtbGenFile::checkAndConvert2bytesTo1() {
    if (codebook) {
        /// the saved format: 2 bytes per item if any score does not fit the 1-byte cell, the same test
        /// and message as for 2-byte items. The buffers stay as they are (saveFileCodebook converts)
        std::atomic<int> perp { 0 }, big { 0 };
        parallelRanges(getSize(), [&](int, i64 fromIdx, i64 toIdx) {
            for (i64 idx = fromIdx; idx < toIdx && !perp && !big; ++idx) {
                for (auto sd = 0; sd < 2; sd++) {
                    auto score = getBufScore(idx, static_cast<Side>(sd));
#ifdef _FELICITY_XQ_
                    if (EgtbFile::isPerpetualScore(score)) { perp = 1; return; }
#endif
                    if (!isScoreFit1Byte(score)) { big = 1; return; }
                }
            }
        }, std::max(1, MaxGenExtraThreads + 1));
        codebookOut2Bytes = perp || big;
        std::cout << "\t\tcodebook cells: " << codebookUsed() << " codes used";
        if (cbOvf.load()) {
            std::cout << ", " << codebookOverflowScores() << " more scores in the overflow table, "
                      << codebookOverflowCount() << " words of it taken";
        }
        std::cout << "; saved with "
                  << (codebookOut2Bytes ? "2 bytes per item" : "1 byte per item") << std::endl;
        return;
    }
    if (!isTwoBytes()) {
        return;
    }

    const auto threads = std::max(1, MaxGenExtraThreads + 1);

    /// Check the scores of both sides, winning and losing ones have different ranges. By all
    /// threads, and the message is the one a single loop prints: the
    /// first position (index, then side) that needs 2 bytes decides it. Pieces are handed out in
    /// increasing order, so once one is found a thread skips every piece after it
    const i64 none = std::numeric_limits<i64>::max();
    std::atomic<i64> firstPerp { none }, firstBig { none };
    auto lowerTo = [](std::atomic<i64>& a, i64 v) {
        for (auto cur = a.load(); v < cur && !a.compare_exchange_weak(cur, v); ) {}
    };
    parallelRanges(getSize(), [&](int, i64 fromIdx, i64 toIdx) {
        for(i64 idx = fromIdx; idx < toIdx; ++idx) {
            if (idx * 2 > std::min(firstPerp.load(), firstBig.load())) {
                return;
            }
            for(auto sd = 0; sd < 2; sd++) {
                auto score = getBufScore(idx, static_cast<Side>(sd));
#ifdef _FELICITY_XQ_
                if (EgtbFile::isPerpetualScore(score)) {
                    lowerTo(firstPerp, idx * 2 + sd);
                    return;
                }
#endif
                if (!isScoreFit1Byte(score)) {
                    lowerTo(firstBig, idx * 2 + sd);
                    return;
                }
            }
        }
    }, threads);

    if (firstPerp.load() != none || firstBig.load() != none) {
        if (firstPerp.load() < firstBig.load()) {
            std::cout << "\t\tconfirmed: 2 bytes per item because of perpetual scores." << std::endl;
        } else {
            std::cout << "\t\tconfirmed: 2 bytes per item." << std::endl;
        }
        return;
    }

    std::cout << "\t\t2 bytes redundant. Converting into 1 byte per item." << std::endl;

    /// Convert into 1 byte
    header->setProperty(header->getProperty() & ~EGTB_PROP_2BYTES);
    assert(!isTwoBytes());

    /// In place: the cell of index i (byte i) is written over the first half of the 2-byte item of
    /// index i / 2. A single loop going up from 0 never writes over an item not read yet.
    /// By all threads, in rounds [L, 2L) for L = 1, 2, 4...: a round writes bytes [L, 2L), which
    /// held the items of [L/2, L) (converted in the round before), and reads bytes [2L, 4L), which
    /// nothing has written yet. So no thread reads what another writes, and the cells are the ones
    /// of the single loop
    auto convertRange = [&](i64 fromIdx, i64 toIdx) {
        for(i64 idx = fromIdx; idx < toIdx; ++idx) {
            for(auto sd = 0; sd < 2; sd++) {
                i16* p = (i16*)pBuf[sd];
                i16 score = p[idx];
                setBufScore(idx, score, static_cast<Side>(sd));
            }
        }
    };
    const auto sz = getSize();
    convertRange(0, std::min<i64>(1, sz));
    for (i64 L = 1; L < sz; L += L) {
        auto end = std::min<i64>(sz, L + L);
        if (end - L < 1024 * 1024) {
            convertRange(L, end);
        } else {
            parallelRanges(end - L, [&](int, i64 fromIdx, i64 toIdx) {
                convertRange(L + fromIdx, L + toIdx);
            }, threads);
        }
    }

    std::cout << "\tconverted into 1 byte per item." << std::endl;
}

void EgtbGenFile::convert1byteTo2() {
    if (isTwoBytes()) {
        return;
    }
    
    for(auto sd = 0; sd < 2; sd++) {
        auto side = static_cast<Side>(sd);
        auto p = (i16*)malloc(getSize() * 2 + 64);
        if (p == nullptr) {
            std::cerr << "Error: cannot allocate memory" << std::endl;
            exit(-1);
        }
        for(i64 idx = 0; idx < getSize(); ++idx) {
            auto score = getScore(idx, side);
            p[idx] = score;
        }
        
        free(pBuf[sd]);
        pBuf[sd] = (char*)p;
    }

    header->setProperty(header->getProperty() | EGTB_PROP_2BYTES);
    assert(isTwoBytes());

    std::cout << "\t\tConverted into 2 bytes per item." << std::endl;
}

bool EgtbGenFile::verifyIndex(int threadIdx, i64 idx) {
    auto& rcd = threadRecordVec.at(threadIdx);
    assert(rcd.board);
    
    auto bit = verifyIndex(*rcd.board, idx);
    
    /// ok if it cannot setup board or the board is valid and key is correct
    auto ok = bit == 0 || (bit & Verify_bit_valid);
    if (ok) {
        rcd.cnt++;
        if (bit & Verify_bit_valid) {
            rcd.changes++;
        }
    } else {
        std::lock_guard<std::mutex> thelock(printMutex);
        auto idx2 = getIdx(*rcd.board).key;
        std::string s = "FAILED verifyKey, key: " + std::to_string(idx);
        if (bit & Verify_bit_bad_flip) {
            s += ", flip error";
        }
        rcd.board->printOut(s);
        
        idx2 = getIdx(*rcd.board).key;

        if (!setupBoard(*rcd.board, idx, FlipMode::none, Side::white)) {
            std::cout << "Wrong" << std::endl;
        }
        
        s += ", idx2=" + std::to_string(idx2);
        rcd.board->printOut(s);
        
        if (bit & Verify_bit_bad_flip) {
            auto flip = rcd.board->needSymmetryFlip();
            if (flip != FlipMode::none) {
                rcd.board->flip(flip);

                auto fidx2 = getIdx(*rcd.board).key;
                rcd.board->printOut("Flipped once, flipped idx2: " + std::to_string(fidx2));
                if (fidx2 != idx) {
                    auto flip3 = rcd.board->needSymmetryFlip();
                    if (flip3 != FlipMode::none) {
                        rcd.board->flip(flip3);
                        auto idx3 = getIdx(*rcd.board).key;
                        rcd.board->printOut("Flipped twice, flipped idx3: " + std::to_string(idx3));
                    }
                }
            }
        }

    }

    assert(ok);
    return ok;
}


bool EgtbGenFile::verifyIndexes_thread(int threadIdx) {
    auto& rcd = threadRecordVec.at(threadIdx);
    if (!rcd.board) {
        rcd.createBoards();
    }

    for(i64 idx = rcd.fromIdx; idx < rcd.toIdx && rcd.ok; idx++) {
        if (!verifyIndex(threadIdx, idx)) {
            assert(false);
            setAllThreadNotOK();
            return false;
        }
    }
    return true;
}

i64 totalConflictLocCnt = 0, totalFacingCnt = 0, allSize = 0;

bool EgtbGenFile::verifyIndexes()
{
    setupThreadRecords(getSize());
    resetAllThreadRecordCounters();

    std::vector<std::thread> threadVec;
    for (auto i = 1; i < threadRecordVec.size(); ++i) {
        threadVec.push_back(std::thread(&EgtbGenFile::verifyIndexes_thread, this, i));
    }
    verifyIndexes_thread(0);
    
    for (auto && t : threadVec) {
        t.join();
    }
    
    i64 cnt = 0, validCnt = 0;
    for(auto && rcd : threadRecordVec) {
        cnt += rcd.cnt;
        validCnt += rcd.changes;
    }
    
    auto r = allThreadOK();
    if (r) {
        std::cout << "    passed: " << getName() << ", size: " << getSize() << ", verified " << cnt << ", valid keys: " << validCnt << std::endl;
    } else {
        std::cerr << "    FAILED: " << getName() << std::endl;
    }

    return r;
}



int EgtbGenFile::verifyIndex(GenBoard& board, i64 idx) const
{
    /// It is considered OK if it cann't setup the board
    if (!setupBoard(board, idx, FlipMode::none, Side::white)) {
        return 0;
    }
    
    auto bit = Verify_bit_setupOK;
    if (board.isValid() && getIdx(board).key == idx) {
        auto flip = board.needSymmetryFlip();
        if (flip != FlipMode::none) {
            board.flip(flip);
            auto idx2 = getIdx(board).key;
            
            if (idx2 != idx) {
                auto flip2 = board.needSymmetryFlip();
                if (flip2 == FlipMode::none) {
                    bit |= Verify_bit_bad_flip;
                    return bit;
                } else {
                    board.flip(flip2);
                    auto idx3 = getIdx(board).key;
                    
                    if (idx != idx3) {
                        bit |= Verify_bit_bad_flip;
                        return bit;
                    }
                }
            }
        }
        bit |= Verify_bit_valid;
    }
    
    return bit;
}

/**
 Simple function to test the consistancy and correctness of keys, using only one (main) thread
  For faster, using multi threads, use functions in generator code
 */
bool EgtbGenFile::verifyIndexes(bool printRandom) const
{
    GenBoard board;
    
    auto sz = getSize();
    std::cout << "Verifying Keys for " << getName() << ", size: " << sz << std::endl;

    int64_t cnt = 0;
    
    for (int64_t idx = 0; idx < sz; ++idx) {
        auto ok = verifyIndex(board, idx);

        if (ok) {
            cnt++;
        }
        
        auto prt = !ok || (printRandom && rand() % 500000 == 0);
        if (prt) {
            auto msg = std::string("idx: ") + std::to_string(idx);
            board.printOut(msg);
        }
        if (!ok) {
            std::cout << "The board is invalid or not matched keys, idx = " << idx << std::endl;
            return false;
        }
    }
    
    std::cout << " passed. Valid keys: " << cnt << std::endl;

    return true;
}



void EgtbGenFile::createFlagBuffer() {
    removeFlagBuffer();
    auto flagLen = getSize() / 2 + 16;
    flags = new std::atomic<uint8_t>[flagLen];
    for(i64 i = 0; i < flagLen; i++) {
        flags[i].store(0);
    }
}


void EgtbGenFile::removeFlagBuffer()
{
    if (flags) {
        delete [] flags;
        flags = nullptr;
    }
}

void EgtbGenFile::clearSideFlags() {
    if (flags) {
        auto flagLen = getSize() / 2 + 16;
        for (i64 i = 0; i < flagLen; i++) {
            flags[i].fetch_and(uint8_t(0xCC)); /// bits 2,3 and 6,7: the capture marks of both sides
        }
    }
}

void EgtbGenFile::clearFlagBuffer() {
    if (flags) {
        auto flagLen = getSize() / 2 + 16;
        for(i64 i = 0; i < flagLen; i++) {
            flags[i].store(0);
        }
    }
}

