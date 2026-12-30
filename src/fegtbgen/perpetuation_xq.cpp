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

#include "egtbgendb.h"
#include <limits>
#include "base/comm.h"
#include "genboard.h"

#ifdef _DEBUG_PRINT_
extern bool debug_print;
#endif

#ifdef _FELICITY_XQ_

using namespace fegtb;
using namespace banksia;

extern bool check2Flip;
static i64 debugIdx = 768389; // 588400; //-10;
static Side debugSide = Side::white;

static i64 debugCnt = 0;

std::string toResultString(const Result& result);


/// A probe of a sub-endgame that returns EGTB_SCORE_MISSING although the file exists is a failed
/// block allocation (EgtbFile::readBuf: malloc) when the system runs out of virtual memory (commit limit):
/// krabbkcabb died after 23.6 h in lap 3 with "missing endagme for probing" (exit -1) just as Windows logged
/// "low virtual memory" (event 2004). Try again for up to 10 minutes before giving up, so a short shortage
/// (another program's peak) does not throw a whole endgame away.
template <class F>
static int scoreRetryMissing(F probe)
{
    auto score = probe();
    for (int i = 0; i < 20 && score == EGTB_SCORE_MISSING; i++) {
        std::this_thread::sleep_for(std::chrono::seconds(30));
        score = probe();
    }
    return score;
}

void EgtbGenDb::printChaseStats()
{
    std::cout << "\tchase_atk_cnt: " << chase_atk_cnt
        << ", evasion_cnt: " << chase_evasion_cnt
        << ", len_max: " << chase_len_max << std::endl;
}

void EgtbGenDb::showData(const std::string& msg)
{
}

void EgtbGenDb::perpetuation_process()
{
    elapsed_perpetuation = 0;
    if (!egtbFile->isBothArmed()) {
        if (egtbVerbose) {
            std::cout << "\tone side not armed!" << std::endl;
        }
        return;
    }
    
#ifdef _FELICITY_FLIP_MAP_
    assert(!flipIdxMap.empty());
#endif
    
    chase_atk_cnt = chase_evasion_cnt = chase_len_max = 0;
    
    showStringWithCurrentTime("\tperpetuation process");
    
    time_perpetuation = GenLib::now();
    
#ifdef _DEBUG_PRINT_
    debug_print = false;
#endif

    egtbFile->clearFlagBuffer();

    for (auto lap = 0; ; lap++) {
        perpLap = lap;
        if (!perpProbeFen.empty() && lap == perpProbeLap) {
            perpetuation_probe_one(); /// exits
        }
        EgtbGenFile::traceStage = "lap " + std::to_string(lap) + " detect";
        /// perpcheck.h, 13: what the check-search caches of all threads may use together in this lap: those
        /// alive now (kept from the last lap) + the free memory - a margin, unless -perpcachetotalmb set it
        PerpCheckCache::Threads = std::max<int>(1, static_cast<int>(threadRecordVec.size()));
        if (!PerpCheckCache::TotalLimitByHand) {
            auto free = GenLib::freePhysicalMemory();
            PerpCheckCache::TotalLimit = free > 0
                ? std::max<i64>(i64(1) << 30, PerpCheckCache::TotalBytes.load() + free - PerpCheckCache::TotalMargin)
                : 0;   /// unknown: only the per-start bound
        }
        if (lap == 0 && PerpCheckCache::TotalLimit > 0) {
            std::cout << "\tperpetuation: check-search caches of all threads up to " << (PerpCheckCache::TotalLimit >> 20)
                      << " MB (" << (PerpCheckCache::fairShare() >> 20) << " MB per thread when that is reached)" << std::endl;
        }
        auto changes = perpetuation_detect();
        std::cout << "\tperpetuation_process, lap = " << lap << ", changes = " << changes << std::endl;
        /// lap 0 always propagates: its init gives the positions whose best capture leads into a
        /// sub-endgame with a perpetual value their values. They were reset to UNSET after the backward
        /// generation (gen_fillCapturesAfterGenerating), so an endgame without a loop of its own (kcaknbb)
        /// would keep them UNSET and they would become draws.
        if (changes == 0 && lap > 0) {
            break;
        }

#ifdef _DEBUG_PRINT_
        printChaseStats();
#endif
        showData("Before propaganda", debugIdx, debugSide, false);
        
        perpetuation_propaganda(lap);
    }
    
    perpetuation_resolve_caps();
    perpetuation_repair();

    {
        /// All done, get some stats, by all threads; the index is 64-bit, past 2^31 indexes
        std::atomic<i64> check_win { 0 }, check_lose { 0 }, chase_win { 0 }, chase_lose { 0 };
        parallelRanges(egtbFile->getSize(), [&](int, i64 fromIdx, i64 toIdx) {
            i64 cw = 0, cl = 0, hw = 0, hl = 0;
            for (auto idx = fromIdx; idx < toIdx; idx++) {
                for (auto sd = 0; sd < 2; sd++) {
                    auto score = egtbFile->getBufScore(idx, static_cast<Side>(sd));

                    if (score == EGTB_SCORE_PERPETUAL_CHECK) cw++;
                    else if (score == -EGTB_SCORE_PERPETUAL_CHECK) cl++;
                    if (score == EGTB_SCORE_PERPETUAL_CHASE) hw++;
                    else if (score == -EGTB_SCORE_PERPETUAL_CHASE) hl++;
                }
            }
            check_win += cw; check_lose += cl; chase_win += hw; chase_lose += hl;
        });
        
        if (egtbVerbose) {
            std::cout << "\tperpetuation_process DONE. #check "
            << "wins: " << check_win << ", losses: " << check_lose
            << "; chase wins: " << chase_win << ", losses: " << chase_lose
            << "; total: " << check_win + check_lose + chase_win + chase_lose
            << std::endl;
        } else {
            auto checks = check_win + check_lose;
            auto chases = chase_win + chase_lose;
            if (checks + chases > 0) {
                std::cout << "\t#perpetual checks: " << checks << ", chases: " << chases << std::endl;
            }
        }
        
    }
    EgtbGenFile::traceStage = "after the perpetuation";
    elapsed_perpetuation = GenLib::now() - time_perpetuation;
    total_elapsed_perpetuation += elapsed_perpetuation;
    
    if (egtbVerbose) {
        std::cout << "\tcompleted perpetuation process " << egtbFile->getName() << ", elapse: " << GenLib::formatPeriod(int(elapsed_perpetuation / 1000))
        << std::endl;
    }
}

/// After the last lap: the positions that still carry a capture
/// mark. The propagation init gives an UNSET position whose best capture leads to a perpetual value a
/// provisional value (that capture's) and the mark; the propagation replaces it when all children are known.
/// When some quiet child stays UNSET (it becomes a draw at the end), the provisional value stays.
/// Here each one gets the value of all its children, an UNSET child counting as the draw it becomes;
/// repeated until nothing changes (a marked child can change too).
void EgtbGenDb::perpetuation_resolve_caps()
{
    std::vector<std::pair<i64, int>> caps;
    for (i64 idx = 0; idx < egtbFile->getSize(); idx++) {
        for (auto sd = 0; sd < 2; sd++) {
            if (egtbFile->flag_is_cap(idx, static_cast<Side>(sd))) {
                caps.push_back(std::make_pair(idx, sd));
            }
        }
    }
    if (caps.empty()) {
        return;
    }
    auto& rcd = threadRecordVec.at(0);
    rcd.createBoards();
    i64 changed = 0, passes = 0;
    for (auto again = true; again && passes < 1000; passes++) {
        again = false;
        for (auto && p : caps) {
            auto idx = p.first;
            auto side = static_cast<Side>(p.second), xside = getXSide(side);
            auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
            rcd.board->_setFenComplete();

            auto bestScore = EGTB_SCORE_UNSET;
            Hist hist;
            for (auto && move : rcd.board->gen(side)) {
                rcd.board->make(move, hist);
                if (!rcd.board->isIncheck(side)) {
                    int score;
                    if (hist.cap.isEmpty()) {
                        score = egtbFile->getBufScore(egtbFile->getIdx(*rcd.board).key, xside);
                    } else if (rcd.board->hasAttackers()) {
                        score = getScore(*rcd.board, xside);
                    } else {
                        score = EGTB_SCORE_DRAW;
                    }
                    if (score == EGTB_SCORE_UNSET) {
                        score = EGTB_SCORE_DRAW;   /// it becomes a draw (gen_finish_adjust_scores)
                    }
                    EgtbFile::pickBestFromRivalScore(bestScore, score);   /// rule 120: too long -> draw
                }
                rcd.board->takeBack(hist);
            }
            if (bestScore == EGTB_SCORE_UNSET) {
                continue;   /// no legal move: cannot happen for a marked position (it has a capture)
            }
            if (egtbFile->getBufScore(idx, side) != bestScore) {
                setBufScore(rcd, idx, bestScore, side);
                changed++;
                again = true;
            }
        }
    }
    for (auto && p : caps) {
        auto side = static_cast<Side>(p.second);
        egtbFile->flag_clear_cap(p.first, side);
    }
    std::cout << "	perpetuation: " << caps.size() << " capture-marked positions resolved, " << changed
              << " values changed, " << passes << " passes" << std::endl;
}

/// The value of (idx, side) by its children, as the verifier counts it (EgtbDb::probeByChildren with
/// the 60-move rule), except that an UNSET child counts as the draw it becomes (gen_finish_adjust_scores).
/// UNSET when the position has no legal move
int EgtbGenDb::perpetuation_children_value(GenBoard& board, i64 idx, Side side)
{
    auto xside = getXSide(side);
    auto ok = egtbFile->setupBoard(board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
    board._setFenComplete();
    auto bestScore = EGTB_SCORE_UNSET;
    Hist hist;
    for (auto && move : board.gen(side)) {
        board.make(move, hist);
        if (!board.isIncheck(side)) {
            int score;
            if (hist.cap.isEmpty()) {
                score = egtbFile->getBufScore(egtbFile->getIdx(board).key, xside);
            } else if (board.hasAttackers()) {
                score = scoreRetryMissing([&]() { return getScore(board, xside); });
            } else {
                score = EGTB_SCORE_DRAW;
            }
            if (score == EGTB_SCORE_UNSET) {
                score = EGTB_SCORE_DRAW;
            }
            EgtbFile::pickBestFromRivalScore(bestScore, score);
        }
        board.takeBack(hist);
    }
    return bestScore;
}

/// After the caps are resolved: values that no longer agree with their children.
/// Found by kraakcaabb (verification failed at idx 31770824 White: data 8185, children 0). Lap 0's
/// propagation (ply 1, phase 1) gave White 8185 from a Black child that then held a capture mark's
/// provisional value (-8186: Black's best capture). Such a value is only a lower bound for Black (a quiet
/// move may do better), and perpetuation_resolve_caps later gave that child its real value, a draw. The
/// propagation only ever raises a winner's value and resolve_caps re-evaluates only the marked positions,
/// so nothing went back to the parent, and the verifier failed on it.
/// Here, the same rule as the verifier: a position whose value is a "toward" perpetual value (not an exact
/// cycle value 8198/8199, not a mate value) or a draw/UNSET, and that does not match its children's value
/// (EgtbFile::matchChilrenScore; a perpetual distance with the same result is accepted, as the verifier
/// does), gets its children's value; then its parents are looked at again, until nothing changes. The
/// seeds: every "toward" value, and the parents of every perpetual loss (a parent that should win from it).
/// A table that passes the verifier has no such position, so its bytes do not change
void EgtbGenDb::perpetuation_repair()
{
    EgtbGenFile::traceStage = "perpetuation repair";
    auto fixable = [](int score) {
        return score == EGTB_SCORE_UNSET || score == EGTB_SCORE_DRAW || EgtbFile::isPerpetualForwardScore(score);
    };
    auto consistent = [](int score, int childrenScore) {
        if (childrenScore == EGTB_SCORE_UNSET) {
            return true;  /// no legal move: not this pass's business
        }
        if (score == EGTB_SCORE_UNSET) {
            score = EGTB_SCORE_DRAW;
        }
        if (EgtbFile::matchChilrenScore(score, childrenScore)) {
            return true;
        }
        return EgtbFile::isPerpetualScore(score) && EgtbFile::isPerpetualScore(childrenScore)
            && (score > 0) == (childrenScore > 0);
    };

    for (auto && r : threadRecordVec) {
        r.createBoards();
    }

    /// seeds, by all threads (reading only)
    std::mutex seedMutex;
    std::vector<i64> seeds;   /// idx * 2 + side
    parallelRanges(egtbFile->getSize(), [&](int threadIdx, i64 fromIdx, i64 toIdx) {
        auto& rcd = threadRecordVec.at(threadIdx);
        std::vector<i64> local;
        Hist hist;
        for (auto idx = fromIdx; idx < toIdx; idx++) {
            for (auto sd = 0; sd < 2; sd++) {
                auto score = egtbFile->getBufScore(idx, static_cast<Side>(sd));
                if (!EgtbFile::isPerpetualScore(score)) {
                    continue;
                }
                auto side = static_cast<Side>(sd), xside = getXSide(side);
                if (EgtbFile::isPerpetualForwardScore(score)
                    && !consistent(score, perpetuation_children_value(*rcd.board2, idx, side))) {
                    local.push_back(idx * 2 + sd);
                }
                if (score > 0) {
                    continue;
                }
                /// a perpetual loss for side: its parents (xside to move) should be at least that win
                auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
                rcd.board->_setFenComplete();
                for (auto && move : rcd.board->gen_backward_quiet(xside)) {
                    rcd.board->make(move, hist);
                    if (!rcd.board->isIncheck(side)) {
                        auto rIdx = egtbFile->getIdx(*rcd.board).key;
                        if (rIdx >= 0) {
                            auto rScore = egtbFile->getBufScore(rIdx, xside);
                            if (rScore != EGTB_SCORE_ILLEGAL && fixable(rScore)
                                && !consistent(rScore, perpetuation_children_value(*rcd.board2, rIdx, xside))) {
                                local.push_back(rIdx * 2 + static_cast<int>(xside));
                            }
                        }
                    }
                    rcd.board->takeBack(hist);
                }
            }
        }
        if (!local.empty()) {
            std::lock_guard<std::mutex> thelock(seedMutex);
            seeds.insert(seeds.end(), local.begin(), local.end());
        }
    });

    if (seeds.empty()) {
        return;
    }

    /// the work list, one thread (few positions)
    auto& rcd = threadRecordVec.at(0);
    std::vector<i64> work(seeds.begin(), seeds.end());
    i64 changed = 0, unfixable = 0, steps = 0;
    Hist hist;
    while (!work.empty() && steps < (i64(1) << 32)) {
        steps++;
        auto key = work.back();
        work.pop_back();
        auto idx = key >> 1;
        auto side = static_cast<Side>(key & 1), xside = getXSide(side);
        auto score = egtbFile->getBufScore(idx, side);
        if (score == EGTB_SCORE_ILLEGAL || !fixable(score)) {
            continue;
        }
        auto best = perpetuation_children_value(*rcd.board2, idx, side);
        if (consistent(score, best)) {
            continue;
        }
        if (best != EGTB_SCORE_DRAW && !EgtbFile::isPerpetualScore(best)) {
            /// a mate value by the children for a draw / perpetual position: not made by the perpetuation
            if (++unfixable <= 5) {
                std::lock_guard<std::mutex> thelock(printMutex);
                std::cout << "\tperpetuation repair: not changed, idx " << idx << ", side " << (int)side
                          << ", value " << score << ", children " << best << std::endl;
            }
            continue;
        }
        if (changed < 5) {
            std::lock_guard<std::mutex> thelock(printMutex);
            std::cout << "\tperpetuation repair: idx " << idx << ", side " << (int)side << ": " << score << " -> " << best << std::endl;
        }
        /// (PerpetualCheckSearch.md 8.9) rcd.board must hold THIS position before setBufScore(rcd, ...):
        /// it also writes the left-right mirror, found by getFlipIdx() from rcd.board. Before, the board still
        /// held the previous work item's position, so the value went into the mirror of THAT position (kraknn:
        /// White's 9973 at idx 3932339 overwritten with another position's 0; krknna the same way)
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
        rcd.board->_setFenComplete();
        setBufScore(rcd, idx, best, side);
        changed++;

        /// its parents may depend on it
        for (auto && move : rcd.board->gen_backward_quiet(xside)) {
            rcd.board->make(move, hist);
            if (!rcd.board->isIncheck(side)) {
                auto rIdx = egtbFile->getIdx(*rcd.board).key;
                if (rIdx >= 0) {
                    work.push_back(rIdx * 2 + static_cast<int>(xside));
                }
            }
            rcd.board->takeBack(hist);
        }
    }
    std::cout << "\tperpetuation repair: " << seeds.size() << " positions did not match their children, "
              << changed << " values changed, " << unfixable << " left (mate values), " << steps << " steps" << std::endl;
}

/// -perplimit: called on entry of each of the four search functions
/// depth = the positions on the current path (1 at the start)
void EgtbGenDb::perpetuation_count(EgtbGenThreadRecord& rcd, int depth)
{
    if (perpNodeLimit <= 0) {
        return;
    }
    if (perpProbeRunning) {
        /// -perpfen: no limit; nodes per depth, a report every 2^26 nodes, stop at the time limit
        ++rcd.perpNodes;
        if (depth >= (int)rcd.perpDepthNodes.size()) {
            rcd.perpDepthNodes.resize(depth + 1, 0);
        }
        rcd.perpDepthNodes[depth]++;
        if (depth > rcd.perpDepthMax) {
            rcd.perpDepthMax = depth;
        }
        if ((rcd.perpNodes & ((1LL << 26) - 1)) == 0) {
            perpetuation_probe_print(rcd, "progress");
            if (GenLib::now() - perpProbeTime0 >= perpProbeSeconds * 1000) {
                perpetuation_probe_print(rcd, "TIME OUT, the search has not ended");
                std::cout.flush();
                std::_Exit(4);
            }
        }
        return;
    }
    if (++rcd.perpNodes > perpNodeLimit) {
        if (perpSkip && (rcd.perpCheckSearching || rcd.perpChaseSearching)) {
            rcd.perpSkipNow = true;   /// the fast check search / the chase search unwinds and leaves this start out
            return;
        }
        {
            std::lock_guard<std::mutex> thelock(printMutex);
            std::cout << "PERPETUATION EXPLOSION: " << egtbFile->getName() << ", lap " << perpLap
                      << ", a start passed " << perpNodeLimit << " nodes: " << rcd.perpStartFen
                      << ", after " << (GenLib::now() - time_perpetuation) / 1000 << " s" << std::endl;
        }
        std::cout.flush();
        std::cerr.flush();
        std::_Exit(3); /// other threads are still searching: no clean shutdown, nothing is written
    }
}

void EgtbGenDb::perpetuation_start(EgtbGenThreadRecord& rcd, Side side)
{
    if (perpNodeLimit > 0) {
        rcd.perpNodes = 0;
        rcd.perpStartFen = rcd.board->getFen();
        /// name the side the search starts with. setupBoard places the pieces but does not set
        /// board.side, so the FEN's side letter would be whatever the board had before
        auto p = rcd.perpStartFen.find(" w ");
        if (p == std::string::npos) {
            p = rcd.perpStartFen.find(" b ");
        }
        if (p != std::string::npos) {
            rcd.perpStartFen[p + 1] = side == Side::black ? 'b' : 'w';
        }
    }
}

void EgtbGenDb::perpetuation_end(EgtbGenThreadRecord& rcd)
{
    if (perpNodeLimit > 0) {
        rcd.perpStarts++;
        rcd.perpNodesTotal += rcd.perpNodes;
        if (rcd.perpNodes > rcd.perpNodesMax) {
            rcd.perpNodesMax = rcd.perpNodes;
            rcd.perpMaxFen = rcd.perpStartFen;
        }
    }
}

void EgtbGenDb::perpetuation_probe_print(EgtbGenThreadRecord& rcd, const std::string& msg)
{
    auto ms = GenLib::now() - perpProbeTime0;
    std::lock_guard<std::mutex> thelock(printMutex);
    std::cout << "PERPFEN " << msg << ": nodes " << rcd.perpNodes << ", " << ms / 1000 << " s, "
              << (ms > 0 ? rcd.perpNodes / ms * 1000 : 0) << " nodes/s, deepest " << rcd.perpDepthMax
              << ", nodes per depth:";
    for (size_t d = 1; d < rcd.perpDepthNodes.size(); d++) {
        std::cout << " " << d << ":" << rcd.perpDepthNodes[d];
    }
    if (rcd.perpCheck && perpCheckMode != PERPCHECK_OLD) {
        auto& c = *rcd.perpCheck;
        std::cout << " | fast: pass " << c.pass << ", line positions logged " << c.log.size() << ", pass-2 shortcuts " << c.shortcuts << ", first-proof starts " << c.s2bStarts << ", never succeed " << c.refineOut << ", positions " << c.built << ", memo stores " << c.memoStores << ", hits " << c.memoHits << ", success memo stores " << c.smemoStores << ", hits " << c.smemoHits
                  << ", memos " << c.memos.size() << ", deps " << c.deps.size() << ", resets " << c.memoResets
                  << ", attractor " << (c.attractorDone ? "states " + std::to_string(c.attrStates) + " in " + std::to_string(c.attrIn) : std::string("not made"))
                  << ", cuts " << c.attrCuts << ", depth cuts " << c.depthCuts << ", unseen " << c.attrUnseen
                  << ", handed back " << c.fallbacks << (c.fallback ? " (this start: " + c.fallbackWhy + ")" : std::string());
    }
    std::cout << std::endl;
}

/// -perpfen: search one start of lap perpProbeLap the way perpetuation_thread_detect_checkchase
/// would (check search if the other side is ILLEGAL, i.e. the side to move is in check; then the chase
/// search), on the table as it is at the start of that lap, single-threaded, then exit (writing nothing)
void EgtbGenDb::perpetuation_probe_one()
{
    auto& rcd = threadRecordVec.at(0);
    rcd.createBoards();

    rcd.board->setFen(perpProbeFen);
    auto side = rcd.board->side;
    auto idx = egtbFile->getIdx(*rcd.board).key;
    if (idx < 0 || (side != Side::white && side != Side::black)) {
        std::cout << "PERPFEN error: cannot index the FEN (or no side to move): " << perpProbeFen << std::endl;
        std::_Exit(5);
    }
    /// the board the generator searches from: set up from the index, as in the lap
    auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
    rcd.board->_setFenComplete();

    int scores[2] = { egtbFile->getBufScore(idx, Side::black), egtbFile->getBufScore(idx, Side::white) };
    bool caps[2] = { egtbFile->flag_is_cap(idx, Side::black), egtbFile->flag_is_cap(idx, Side::white) };
    auto sd = static_cast<int>(side);
    if (scores[sd] == EGTB_SCORE_ILLEGAL && scores[1 - sd] != EGTB_SCORE_ILLEGAL) {
        side = getXSide(side);
        sd = 1 - sd;
        std::cout << "PERPFEN: the FEN's side to move is illegal here; searching the other side, "
                  << (side == Side::white ? "White" : "Black") << std::endl;
    }
    auto incheck = rcd.board->isIncheck(side);
    std::cout << "PERPFEN " << egtbFile->getName() << ", lap " << perpLap << ", " << perpProbeFen
              << ": idx " << idx << ", board " << rcd.board->getFen() << ", in check " << incheck
              << ", scores black " << scores[0] << " white " << scores[1]
              << ", cap flags " << caps[0] << " " << caps[1]
              << ", time limit " << perpProbeSeconds << " s" << std::endl;

    if (!(scores[sd] == EGTB_SCORE_UNSET || EgtbFile::isPerpetualForwardScore(scores[sd]) || caps[sd])) {
        std::cout << "PERPFEN: this start is not searched in this lap (its score is set)" << std::endl;
        std::_Exit(0);
    }

    perpNodeLimit = std::numeric_limits<i64>::max(); /// counting on, no limit
    perpProbeRunning = true;

    if (scores[1 - sd] == EGTB_SCORE_ILLEGAL) {
        assert(incheck);
        rcd.perpNodes = 0; rcd.perpDepthNodes.clear(); rcd.perpDepthMax = 0;
        perpProbeTime0 = GenLib::now();
        auto v = perpetual_check_search(rcd, idx, side);
        std::string extra;
        if (rcd.perpCheck && perpCheckMode != PERPCHECK_OLD) {
            auto& c = *rcd.perpCheck;
            extra = " (fast search: positions cached " + std::to_string(c.built) + ", memo failures "
                + std::to_string(c.memos.size()) + ", memo hits " + std::to_string(c.memoHits)
                + ", handed back to the old search " + std::to_string(c.fallbacks) + ")";
        }
        perpetuation_probe_print(rcd, "check search ENDED, " + std::to_string(v.size()) + " lines found" + extra);
        if (!v.empty()) {
            std::_Exit(0); /// the lap would fill these and not try the chase
        }
    }

    rcd.perpNodes = 0; rcd.perpDepthNodes.clear(); rcd.perpDepthMax = 0;
    perpProbeTime0 = GenLib::now();
    PerpPathSet idxSet(idx);
    XqChaseJudge xqChaseJudge;
    auto v = perpetual_chase_evasion(rcd, idx, side, idx, idxSet, xqChaseJudge);
    perpetuation_probe_print(rcd, "chase search ENDED, " + std::to_string(v.size()) + " lines found");
    std::cout.flush();
    std::_Exit(0);
}

i64 EgtbGenDb::perpetuation_detect()
{
    if (egtbVerbose) {
        std::cout << "\tperpetuation_detect checks & chases BEGIN" << std::endl;
    }

    if (perpChasePrune) {
        perpetual_chase_filter();
    }
    
    resetAllThreadRecordCounters();
    resetDynamicRanges(egtbFile->getSize());

    std::vector<std::thread> threadVec;
    for (auto i = 1; i < threadRecordVec.size(); ++i) {
        threadVec.push_back(std::thread(&EgtbGenDb::perpetuation_thread_detect_checkchase, this, i));
    }

    /// -perplimit runs: a progress line every minute while the lap runs, from its own thread
    /// so that a thread busy with one long start does not hide it
    std::atomic<bool> lapDone { false };
    std::thread monitor;
    if (perpNodeLimit > 0) {
        monitor = std::thread([this, &lapDone]() {
            auto last = GenLib::now();
            while (!lapDone) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                if (lapDone || GenLib::now() - last < 60000) continue;
                last = GenLib::now();
                i64 cn = 0, hn = 0, cms = 0, hms = 0, an = 0, ams = 0;
                for (auto && r : threadRecordVec) {
                    cn += r.perpCheckNodes; hn += r.perpChaseNodes; cms += r.perpCheckMs; hms += r.perpChaseMs;
                    an += r.perpAttrCnt; ams += r.perpAttrMs;
                }
                std::lock_guard<std::mutex> thelock(printMutex);
                std::cout << "\tperpetuation lap " << perpLap << " progress: "
                          << std::min(dynNext.load(), dynSize) * 100 / std::max<i64>(1, dynSize)
                          << "% of the indexes taken; finished starts: check " << cn << " nodes " << cms / 1000
                          << " thread-s, chase " << hn << " nodes " << hms / 1000 << " thread-s; attractors " << an
                          << " (" << ams / 1000 << " thread-s); after " << (GenLib::now() - time_perpetuation) / 1000
                          << " s" << std::endl;
            }
        });
    }

    perpetuation_thread_detect_checkchase(0);

    for (auto && t : threadVec) {
        t.join();
    }
    threadVec.clear();
    lapDone = true;
    if (monitor.joinable()) {
        monitor.join();
    }

    chaseCells.clear();
    chaseCellsOn = false;

    auto changeCnt = allThreadChangeCount();
    if (egtbVerbose) {
        std::cout << "\tperpetuation_detect END, changeCnt=" << changeCnt << std::endl;
    }

    if (perpCheckMode == PERPCHECK_CMP) {
        std::cout << "\tPERPCHECK CMP lap " << perpLap << ": check starts compared " << perpCmpStarts
                  << ", different " << perpCmpDiffs << std::endl;
    }

    if (perpNodeLimit > 0) {
        i64 starts = 0, nodes = 0, maxNodes = 0;
        std::string maxFen;
        for (auto && rcd : threadRecordVec) {
            starts += rcd.perpStarts;
            nodes += rcd.perpNodesTotal;
            if (rcd.perpNodesMax > maxNodes) {
                maxNodes = rcd.perpNodesMax;
                maxFen = rcd.perpMaxFen;
            }
        }
        std::cout << "\tperpetuation search, lap " << perpLap << ": starts " << starts << ", nodes " << nodes
                  << ", largest start " << maxNodes << " nodes (" << maxFen << ")";
        i64 cn = 0, hn = 0, cms = 0, hms = 0;
        for (auto && r : threadRecordVec) {
            cn += r.perpCheckNodes; hn += r.perpChaseNodes; cms += r.perpCheckMs; hms += r.perpChaseMs;
        }
        i64 an = 0, as = 0, ams = 0;
        for (auto && r : threadRecordVec) {
            an += r.perpAttrCnt; as += r.perpAttrStates; ams += r.perpAttrMs;
        }
        std::cout << "; check " << cn << " nodes " << cms / 1000 << " thread-s, chase " << hn << " nodes "
                  << hms / 1000 << " thread-s; attractors " << an << ", states " << as << ", " << ams / 1000
                  << " thread-s; first-proof starts (S2b) " << [&]() { i64 n = 0; for (auto && r : threadRecordVec) if (r.perpCheck) n += r.perpCheck->s2bStarts; return n; }()
                  << "; skipped starts " << [&]() { i64 n = 0; for (auto && r : threadRecordVec) n += r.perpSkips; return n; }() << std::endl;
    }

    return changeCnt;
}




//////////////////////////////////////////////////////////////////////////////////////////
/// Check
//////////////////////////////////////////////////////////////////////////////////////////

/// Perpetual checks
void EgtbGenDb::perpetuation_thread_detect_check(int threadIdx)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    rcd.createBoards();
    assert(rcd.fromIdx < rcd.toIdx && rcd.board);
    
    Hist hist;
    
    for (auto idx = rcd.fromIdx; idx < rcd.toIdx; idx++) {
        int scores[2] = {
            egtbFile->getBufScore(idx, Side::black),
            egtbFile->getBufScore(idx, Side::white)
        };
        
        auto d = false;
        
        if ((scores[0] != EGTB_SCORE_UNSET && scores[1] != EGTB_SCORE_UNSET)
            || (scores[0] != EGTB_SCORE_ILLEGAL && scores[1] != EGTB_SCORE_ILLEGAL)) {
            continue;
        }
        
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
        rcd.board->_setFenComplete();
        
        if (d) {
            rcd.board->printOut("board idx=" + std::to_string(idx));
        }

        auto sd = scores[0] == EGTB_SCORE_UNSET ? 0 : 1;
        assert(scores[1 - sd] == EGTB_SCORE_ILLEGAL);
        
        auto side = static_cast<Side>(sd);
        
        assert(rcd.board->isIncheck(side));
        
        std::unordered_map<i64, int> idxplyMap { {idx, 0} };
        auto v = perpetual_check_evasion(rcd, idx, side, idx, idxplyMap, 1, true);
        
        if (d) {
            rcd.board->printOut("perpetuation_thread_detect_check, v sz=" + std::to_string(v.size()));
        }
        
        if (!v.empty()) {
            for(auto && m : v) {
                for(auto && p : m) {
                    auto rIdx = p.first;
                    auto rSide = p.second;
                    
                    auto value = side != rSide ? -EGTB_SCORE_PERPETUAL_CHECK : EGTB_SCORE_PERPETUAL_CHECK;
                    
                    egtbFile->setBufScore(rIdx, value, rSide);
                    auto ok = egtbFile->setupBoard(*rcd.board, rIdx, FlipMode::none, Side::white); assert(ok);
                    
                    auto idx2 = getFlipIdx(rcd, rIdx);
                    if (idx2 >= 0) {
                        assert(rcd.board->needSymmetryFlip() != FlipMode::none);
                        egtbFile->setBufScore(idx2, value, rSide);
                    }
                }
            }
            rcd.changes++;
        }
    } /// for idx
}

/// The side being checked tries to escape
std::vector<std::map<i64, Side>> EgtbGenDb::perpetual_check_evasion(EgtbGenThreadRecord& rcd, const i64 idx, const Side side, const i64 startIdx, std::unordered_map<i64, int>& idxplyMap, int ply, bool evasion_checking)
{
    perpetuation_count(rcd, (int)idxplyMap.size());
assert(rcd.board->isIncheck(side));
    
    Hist hist;

    std::vector<std::map<i64, Side>> rVec;
    auto check = true;

    /// test escape check for the side being checked
    auto& moves = rcd.perpMoveBuf(ply);
    rcd.board->gen(moves, side);
    for(auto && move : moves) {
        rcd.board->make(move, hist);
        
        auto r = perpetual_check_probe(rcd, hist, false);
        
        auto score = r.first;

        /// it has an option to win by letting opposite be perpetuation
        if (r.second < 0 && EgtbFile::isPerpetualScore(score)) {
            /// a capture into a sub-endgame position with a perpetual score: a known value, the line ends
            /// there. A loss for the checking side is an escape to a win
            if (score < 0) {
                check = false;
            }
        } else if (score == EGTB_SCORE_UNSET
            || (EgtbFile::isPerpetualScore(score) && score < 0)) {
            if (idxplyMap.find(r.second) == idxplyMap.end()
                && (move.piece.type != static_cast<int>(PieceType::pawn) || abs(move.dest - move.from) != 9)
                ) {
                assert(r.second >= 0);
                
                auto xside = getXSide(side);
                auto checking = evasion_checking && rcd.board->isIncheck(xside);
                assert(r.second >= 0);
                idxplyMap[r.second] = ply;
                auto v = perpetual_check_attack(rcd, r.second, xside, startIdx, idxplyMap, ply + 1, checking);
                idxplyMap.erase(r.second);
                assert(idxplyMap.find(r.second) == idxplyMap.end());

                if (!v.empty()) {
                    for(auto && m : v) {
                        m[idx] = side;
                        rVec.push_back(m);
                    }
                }
            }
        } else if (score < EGTB_SCORE_DRAW) {   /// winning score
            check = false;
        }

        rcd.board->takeBack(hist);

        if (!check) {
            return std::vector<std::map<i64, Side>>();
        }
    }

    return rVec;
}

std::vector<std::map<i64, Side>> EgtbGenDb::perpetual_check_attack(EgtbGenThreadRecord& rcd, const i64 idx, const Side side, const i64 startIdx, std::unordered_map<i64, int>& idxplyMap, int ply, bool evasion_checking)
{
    perpetuation_count(rcd, (int)idxplyMap.size());
Hist hist;
    auto xside = getXSide(side);

    std::vector<std::map<i64, Side>> rVec;

    /// -perpchecklen N: at most N positions on a line (0: no limit)
    if (perpCheckLen > 0 && (i64)idxplyMap.size() >= perpCheckLen) {
        return rVec;
    }

    auto& list = rcd.perpListBuf(ply);
    auto d = false;

    /// for the side checking
    auto& moves = rcd.perpMoveBuf(ply);
    rcd.board->gen(moves, side);
    for(auto && move : moves) {
        rcd.board->make(move, hist);
        
        auto r = perpetual_check_probe(rcd, hist, true);
        
        auto score = r.first;

        auto check = true;

        if (score <= EGTB_SCORE_DRAW) {         /// not loss scores
            check = false;
        } else if (r.second < 0) {
            /// a capture into a sub-endgame position the checking side loses (a perpetual score > 0 for
            /// the side in check, a known value): a losing move, not followed
        } else if (score == EGTB_SCORE_UNSET
                   || EgtbFile::isPerpetualScore(score)
                   ) {
            assert(rcd.board->isIncheck(xside));
            if (move.piece.type == static_cast<int>(PieceType::pawn) && abs(move.dest - move.from) == 9) {
                check = false;
            } else if (idxplyMap.find(r.second) == idxplyMap.end()) {
                /// verify later
                std::pair<i64, MoveFull> p;
                p.first = r.second;
                p.second = move;
                list.push_back(p);

            } else if (r.second != startIdx) {
                check = false;
            } else {
                /// repetition
                assert(r.second >= 0 && rcd.board->isIncheck(xside));
                
                check = !evasion_checking;
                if (check) {
                    std::map<i64, Side> m;
                    m[idx] = side;
                    rVec.push_back(m);
                }
            }
        }

        rcd.board->takeBack(hist);

        if (!check) {
            return std::vector<std::map<i64, Side>>();
        }
    }
    
    for(auto && m : list) {
        rcd.board->make(m.second, hist);
        assert(idxplyMap.find(m.first) == idxplyMap.end());
        assert(m.first >= 0);
        
        idxplyMap[m.first] = ply;
        auto v = perpetual_check_evasion(rcd, m.first, getXSide(side), startIdx, idxplyMap, ply + 1, evasion_checking);
        idxplyMap.erase(m.first);
        
        rcd.board->takeBack(hist);
        
        if (v.empty()) {
            /// this move is a better alternative -> no chase
            rVec.clear();
            break;
        }
        for(auto && m : v) {
            m[idx] = side;
            rVec.push_back(m);
        }
    }

    return rVec;
}



std::pair<int, i64> EgtbGenDb::perpetual_check_probe(EgtbGenThreadRecord& rcd, const banksia::Hist& hist, bool drawIfNotIncheck)
{
    std::pair<int, i64> r;
    
    auto side = hist.move.piece.side;

    /// illegal move
    if (rcd.board->isIncheck(side)) {
        r.first = EGTB_SCORE_ILLEGAL;
        return r;
    }

    auto xside = getXSide(side);
    if (hist.cap.isEmpty()) {
        r.second = egtbFile->getIdx(*rcd.board).key; assert(r.second >= 0);
        r.first = egtbFile->getBufScore(r.second, xside);

        /// Use for testing escape opptions
        if (r.first == EGTB_SCORE_UNSET && drawIfNotIncheck && egtbFile->getBufScore(r.second, side) != EGTB_SCORE_ILLEGAL) {
            r.first = EGTB_SCORE_DRAW;
        }
    } else {
        r.second = -1;
        if (rcd.board->hasAttackers()) {
            /// probe a sub-endgame for score
            r.first = scoreRetryMissing([&]() { return getScore(*rcd.board, xside); });
            if (r.first == EGTB_SCORE_MISSING) {
                std::lock_guard<std::mutex> thelock(printMutex);
                rcd.board->printOut("Error: missing endagme for probing below board:");
                exit(-1);
            }
            
        } else {
            r.first = EGTB_SCORE_DRAW;
        }
    }

    return r;
}

//////////////////////////////////////////////////////////////////////////////////////////
/// Check & chase
//////////////////////////////////////////////////////////////////////////////////////////
/// Will flip the board
void EgtbGenDb::perpetuation_fill(EgtbGenThreadRecord& rcd, std::vector<std::map<i64, Side>>& v, const Side side, bool check)
{
    for(auto && m : v) {
        for(auto && p : m) {
            auto rIdx = p.first;
            auto rSide = p.second;
            
            int value;
            
            if (check) {
                value = side != rSide ? -EGTB_SCORE_PERPETUAL_CHECK : EGTB_SCORE_PERPETUAL_CHECK;
            } else {
                value = side != rSide ? -EGTB_SCORE_PERPETUAL_CHASE : EGTB_SCORE_PERPETUAL_CHASE;
            }
            
            egtbFile->setBufScore(rIdx, value, rSide);
            egtbFile->flag_clear_cap(rIdx, rSide);

            assert(rcd.board);
            auto ok = egtbFile->setupBoard(*rcd.board, rIdx, FlipMode::none, Side::white); assert(ok);
            
            auto idx2 = getFlipIdx(rcd, rIdx);
            if (idx2 >= 0) {
                assert(rcd.board->needSymmetryFlip() != FlipMode::none);
                egtbFile->setBufScore(idx2, value, rSide);
                egtbFile->flag_clear_cap(idx2, rSide);
            }
        }
    }
}


void EgtbGenDb::perpetuation_thread_detect_checkchase(int threadIdx)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    rcd.createBoards();
    assert(rcd.fromIdx < rcd.toIdx && rcd.board && rcd.board2);

    /// pieces from a shared counter, not the fixed slice rcd.fromIdx..toIdx:
    /// the chase searches cluster in a few regions, so with fixed slices most threads would sit idle
    i64 dynFrom, dynTo;
    while (nextRange(dynFrom, dynTo))
    for (auto idx = dynFrom; idx < dynTo; idx++) {
        int scores[2] = {
            egtbFile->getBufScore(idx, Side::black),
            egtbFile->getBufScore(idx, Side::white)
        };

        /// cap flag is caputre with perpetual scores
        bool caps[2] = {
            egtbFile->flag_is_cap(idx, Side::black),
            egtbFile->flag_is_cap(idx, Side::white)
        };

        auto d = idx == debugIdx;
        if (d) {
            std::cout << std::endl;
        }

        if (scores[0] != EGTB_SCORE_UNSET && !caps[0] && !EgtbFile::isPerpetualForwardScore(scores[0])
            && scores[1] != EGTB_SCORE_UNSET && !caps[1] && !EgtbFile::isPerpetualForwardScore(scores[1])) {
            continue;
        }

        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
        rcd.board->_setFenComplete();

        if (d) {
            showData("perpetuation_thread_detect_checkchase", debugIdx, debugSide, true);
        }

        for(auto sd = 0; sd < 2; ++sd) {
            if (scores[sd] == EGTB_SCORE_UNSET
                || EgtbFile::isPerpetualForwardScore(scores[sd])
                || caps[sd]) {
                auto side = static_cast<Side>(sd);
                std::unordered_map<i64, int> idxplyMap { { idx, 0 } };

                /// check
                if (scores[1 - sd] == EGTB_SCORE_ILLEGAL) {
                    assert(rcd.board->isIncheck(side));

                    perpetuation_start(rcd, side); if (perpNodeLimit > 0) rcd.perpStartFen += " (check search)";
                    auto t0 = perpNodeLimit > 0 ? GenLib::now() : 0;
                    auto v = perpetual_check_search(rcd, idx, side); /// fast or old: -perpcheck
                    perpetuation_end(rcd);
                    /// a big cache is freed, not kept for the next start (perpcheck.h, 12). Its counters go with
                    /// it, so the lap line's fast-search counts (first-proof starts) are a lower bound then
                    /// (kept below a quarter of -perpcachemb too: bytes() counts capacities, so a kept cache
                    /// counts against the next start's limit)
                    /// (and below half the fair share of 13, so the kept caches leave room for the big starts)
                    if (rcd.perpCheck && rcd.perpCheck->report() > std::min({ PerpCheckCache::KeepBytes, PerpCheckCache::StartBytes / 4,
                                                                                PerpCheckCache::fairShare() / 2 })) {
                        rcd.perpCheck.reset();
                    }
                    if (perpNodeLimit > 0) {
                        rcd.perpCheckNodes += rcd.perpNodes;
                        rcd.perpCheckMs += GenLib::now() - t0;
                    }

                    if (!v.empty()) {
                        perpetuation_fill(rcd, v, side, true);
                        rcd.changes++;
                        break;
                    }
                }

                
                /// chase
                if (!chaseCellsOn || perpetual_chase_chased_stays(*rcd.board2, idx, side)) {
                    PerpPathSet idxSet(idx);
                    XqChaseJudge xqChaseJudge;
                    xqChaseJudge.chaser = getXSide(side);

                    perpetuation_start(rcd, side); if (perpNodeLimit > 0) rcd.perpStartFen += " (chase search)";
                    auto t0 = perpNodeLimit > 0 ? GenLib::now() : 0;
                    /// -perpskip: a chase search past -perplimit unwinds (perpetuation_count -> perpSkipNow) and the
                    /// start is left out like a check-search one (PerpetualCheckSearch.md 8.9): no result for it
                    rcd.perpSkipNow = false;
                    rcd.perpChaseSearching = perpSkip && perpNodeLimit > 0;
                    auto v = perpetual_chase_evasion(rcd, idx, side, idx, idxSet, xqChaseJudge);
                    rcd.perpChaseSearching = false;
                    if (rcd.perpSkipNow) {
                        rcd.perpSkipNow = false;
                        rcd.perpSkips++;
                        v.clear();
                        std::lock_guard<std::mutex> thelock(printMutex);
                        std::cout << "PERPETUATION SKIPPED: " << egtbFile->getName() << ", lap " << perpLap << ", a start passed "
                                  << perpNodeLimit << " nodes: " << rcd.perpStartFen << std::endl;
                    }
                    perpetuation_end(rcd);
                    if (perpNodeLimit > 0) {
                        rcd.perpChaseNodes += rcd.perpNodes;
                        rcd.perpChaseMs += GenLib::now() - t0;
                    }

                    if (!v.empty()) {
                        perpetuation_fill(rcd, v, side, false);
                        rcd.changes++;
                    }
                }

            }
        }
    } /// for idx
}



//////////////////////////////////////////////////////////////////////////////////////////
/// Chase
//////////////////////////////////////////////////////////////////////////////////////////
void EgtbGenDb::perpetuation_debug()
{
    std::cout << "perpetuation_debug BEGIN..." << std::endl;
    
    i64 idx = debugIdx;
    auto side = debugSide;
    
    int scores[2] = {
        egtbFile->getBufScore(idx, Side::black),
        egtbFile->getBufScore(idx, Side::white)
    };
    
    auto& rcd = threadRecordVec.at(0);
    rcd.createBoards();

    auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
    rcd.board->_setFenComplete();
    
    rcd.board->printOut("Starting");
    
    auto sd = static_cast<int>(side);
    assert (scores[sd] == EGTB_SCORE_UNSET
            && !egtbFile->flag_is_side(idx, side));

    std::cout << "perpetuation_debug END." << std::endl;

    exit(0);
}

void EgtbGenDb::perpetuation_thread_detect_chase(int threadIdx)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    assert(rcd.fromIdx < rcd.toIdx && rcd.board);

    Hist hist;

    for (auto idx = rcd.fromIdx; idx < rcd.toIdx; idx++) {
        int scores[2] = {
            egtbFile->getBufScore(idx, Side::black),
            egtbFile->getBufScore(idx, Side::white)
        };
                
        if (scores[0] != EGTB_SCORE_UNSET && scores[1] != EGTB_SCORE_UNSET) {
            continue;
        }

        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
        rcd.board->_setFenComplete();
        
        for(auto sd = 0; sd < 2; ++sd) {
            auto side = static_cast<Side>(sd);
            if (scores[sd] == EGTB_SCORE_UNSET
//                && !egtbFile->flag_is_side(idx, side)
                ) {
                                
                PerpPathSet idxSet(idx);
                XqChaseJudge xqChaseJudge;
                xqChaseJudge.chaser = getXSide(side);

                auto v = perpetual_chase_evasion(rcd, idx, side, idx, idxSet, xqChaseJudge);
                
                if (!v.empty()) {
                    perpetuation_fill(rcd, v, side, false);
                    rcd.changes++;
                }
            }
        }
    } /// for idx
}

/*
 * The side tries to escape its pieces from being chased.
 * If it has a chance, it will remain the status of being chased
 * for further moves
 */
std::vector<std::map<i64, Side>> EgtbGenDb::perpetual_chase_evasion(EgtbGenThreadRecord& rcd, const i64 idx, const Side side, const i64 startIdx, PerpPathSet& idxSet, XqChaseJudge& chaseJudge)
{
    perpetuation_count(rcd, (int)idxSet.size());
    
    std::vector<std::map<i64, Side>> rVec;
    if (rcd.perpSkipNow) {
        return rVec;   /// -perpskip: the start is being left out, unwind (its result is dropped)
    }
    
    if (!chaseJudge.addBoard(*rcd.board, side)) {
        chaseJudge.removeLastBoard();
        return rVec;
    }

    auto beingChased = true;

    /// test escape chasing for the side being chased
    Hist hist;
    auto& moves = rcd.perpMoveBuf(chaseJudge.addingCnt);
    rcd.board->gen(moves, side);
    for(auto && move : moves) {
        rcd.board->make(move, hist);
        
        auto r = perpetual_chase_probe(rcd, hist);
        
        auto score = r.first; /// in the view of xside
        
        if (r.second < 0 && EgtbFile::isPerpetualScore(score)) {
            /// a capture into a sub-endgame position with a perpetual score: a known value, the line ends
            /// there. A loss for the chasing side is an escape to a win
            if (score < 0) {
                beingChased = false;
                rVec.clear();
            }
        } else if (score == EGTB_SCORE_UNSET
            || (EgtbFile::isPerpetualScore(score) && score < 0 && score != -EGTB_SCORE_PERPETUAL_CHECK)
            ) {

            if (!idxSet.has(r.second)
                && (move.piece.type != static_cast<int>(PieceType::pawn) || abs(move.dest - move.from) != 9)
                && (!chaseCellsOn || r.second < 0 || chaseCells.has(CellSet::key(r.second, static_cast<int>(getXSide(side)))))
                ) {
                assert(r.second >= 0);
                idxSet.insert(r.second);
                auto v = perpetual_chase_attack(rcd, r.second, getXSide(side), startIdx, idxSet, chaseJudge);
                idxSet.erase(r.second);
                assert(!idxSet.has(r.second));

                if (!v.empty()) {
                    for(auto && m : v) {
                        m[idx] = side;
                        rVec.push_back(m);
                    }
                }
            }

        } else if (score < EGTB_SCORE_DRAW) { /// wining scores
            beingChased = false;
            rVec.clear();
        }

        rcd.board->takeBack(hist);
        
        if (!beingChased) {
            break;
        }
    }

    chaseJudge.removeLastBoard();
    return rVec;
}

/*
 * The side tries to chase some pieces
 * if it has any chance to be win or draw, it will take instead
 */
std::vector<std::map<i64, Side>> EgtbGenDb::perpetual_chase_attack(EgtbGenThreadRecord& rcd, const i64 idx, const Side side, const i64 startIdx, PerpPathSet& idxSet, XqChaseJudge& chaseJudge)
{
    perpetuation_count(rcd, (int)idxSet.size());
    auto d = false;//startIdx == debugIdx;
    if (d) {
        debugCnt++;
    }
    
    std::vector<std::map<i64, Side>> rVec;
    if (rcd.perpSkipNow || idxSet.size() >= DRAW_LEN / 3) {   /// perpSkipNow: -perpskip, unwind
        return rVec;
    }
    
    if (!chaseJudge.addBoard(*rcd.board, side)) {
        chaseJudge.removeLastBoard();
        return rVec;
    }
    
    if (d) {
        rcd.board->printOut("chase_attack in progress, startIdx=" + std::to_string(startIdx) +
                            ", idx=" + std::to_string(idx) + ", side=" + side2String(side, false));
    }
    
    Hist hist;
    auto chasing = true;
    
    /// Find any better alternative moves, before going deeper
    auto& list = rcd.perpListBuf(chaseJudge.addingCnt);
    auto& moves = rcd.perpMoveBuf(chaseJudge.addingCnt);
    rcd.board->gen(moves, side);
    for(auto && move : moves) {
        rcd.board->make(move, hist);
        
        auto r = perpetual_chase_probe(rcd, hist);
        
        auto score = r.first; /// score in xside view
        
        if (score > 0 && EgtbFile::isPerpetualScore(score)) {
            /// a position the chasing side already loses by a perpetual value, in a sub-endgame or in this one (rule D2,
            /// 2026-12-30): a losing move, not followed
        } else if (score == EGTB_SCORE_UNSET
            || (score > 0 && EgtbFile::isPerpetualScore(score))
            ) {
            if (move.piece.type == static_cast<int>(PieceType::pawn) && abs(move.dest - move.from) == 9) {
                chasing = false;
            } else {
                
                /// no repetition - will be visted later in the next step
                if (!idxSet.has(r.second)
                    ) {
                    std::pair<i64, MoveFull> p;
                    p.first = r.second;
                    p.second = move;
                    list.push_back(p);
                } else {
                    /// repetition
                    if (r.second != startIdx) {
                        chasing = false;
                    } else {
                        /// the position is in a repetition -> query chase result
                        /// The verdict must be against SIDE, the chaser of this search. Until 2026-12-30 a verdict
                        /// against either side counted, and tables got false wins and losses
                        assert(chaseJudge.chaser == side);
                        chasing = chaseJudge.isChaseCycle(*rcd.board, getXSide(side));
                        if (chasing) {
                            std::map<i64, Side> m;
                            m[idx] = side;
                            rVec.push_back(m);
                        }
                    }
                }
            }
            
        } else if (score <= EGTB_SCORE_DRAW) {     /// not lossing scores
            chasing = false;
        }
        
        rcd.board->takeBack(hist);
                
        if (!chasing) {
            /// if there is any better alternative/draw -> return empty
            chaseJudge.removeLastBoard();
            return std::vector<std::map<i64, Side>>();
        }
    }

    
    for(auto && m : list) {
        rcd.board->make(m.second, hist);
        assert(!idxSet.has(m.first));
        assert(m.first >= 0);
        
        idxSet.insert(m.first);
        auto v = perpetual_chase_evasion(rcd, m.first, getXSide(side), startIdx, idxSet, chaseJudge);
        idxSet.erase(m.first);
        
        rcd.board->takeBack(hist);
        
        if (v.empty()) {
            /// this move is a better alternative -> no chase
            rVec.clear();
            break;
        }
        for(auto && m : v) {
            m[idx] = side;
            rVec.push_back(m);
        }
    }
    
    chaseJudge.removeLastBoard();
    return rVec;
} /// perpetual_chase_attack

/// The cells where a chase can go on (docs/ChaseSide.md 6), as a fixed point without paths. X = the chaser, Z = the
/// chased side. S = the X-to-move cells the evasion follows, in which every legal move of X
///   - loses (a leaf of perpetual_chase_attack), or
///   - is a quiet move, no pawn advance, into a cell perpetual_chase_attack follows, where Z is not in check, X
///     attacks something and Z has a move into S.
/// perpetual_chase_attack can only succeed in cells of S: a cell outside has a move that ends the chase whatever the line.
/// So the search asks only cells of S and starts only from Z cells with a move into S. A cell taken out never
/// lets another one stay: the order of the threads does not matter. The scores are those at the start of the lap; what
/// a start fills during the lap is seen by the next lap, and the last lap changes nothing.
void EgtbGenDb::perpetual_chase_filter()
{
    auto t0 = GenLib::now();
    chaseCells.init(egtbFile->getSize());
    std::atomic<i64> cnt { 0 };
    for (auto && r : threadRecordVec) {
        r.createBoards();
    }
    parallelRanges(egtbFile->getSize(), [&](int threadIdx, i64 fromIdx, i64 toIdx) {
        auto& rcd = threadRecordVec.at(threadIdx);
        for (auto idx = fromIdx; idx < toIdx; idx++) {
            for (auto sd = 0, ready = 0; sd < 2; ++sd) {
                auto side = static_cast<Side>(sd);
                auto score = egtbFile->getBufScore(idx, side);
                if (score != EGTB_SCORE_UNSET
                    && !(score < 0 && EgtbFile::isPerpetualScore(score) && score != -EGTB_SCORE_PERPETUAL_CHECK)) {
                    continue;
                }
                if (!ready) {
                    egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white);
                    rcd.board->_setFenComplete();
                    ready = 1;
                }
                if (perpetual_chase_chaser_stays(rcd, side, true)) {
                    chaseCells.add(CellSet::key(idx, sd));
                    cnt++;
                }
            }
        }
    });

    auto first = cnt.load();
    auto rounds = 0;
    for (std::atomic<i64> removed { 1 }; cnt > 0 && removed > 0; rounds++) {
        removed = 0;
        parallelRanges(egtbFile->getSize(), [&](int threadIdx, i64 fromIdx, i64 toIdx) {
            auto& rcd = threadRecordVec.at(threadIdx);
            for (auto idx = fromIdx; idx < toIdx; idx++) {
                auto k = CellSet::key(idx, 0);
                if (!chaseCells.pages[k / CellSet::PageBits].load(std::memory_order_acquire)) {
                    idx = std::min(toIdx, (k / CellSet::PageBits + 1) * CellSet::PageBits / 2) - 1;
                    continue;
                }
                for (auto sd = 0; sd < 2; ++sd) {
                    if (!chaseCells.has(k + sd)) {
                        continue;
                    }
                    egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white);
                    rcd.board->_setFenComplete();
                    if (!perpetual_chase_chaser_stays(rcd, static_cast<Side>(sd), false)) {
                        chaseCells.remove(k + sd);
                        removed++;
                    }
                }
            }
        });
        cnt -= removed;
    }
    chaseCells.compact();
    chaseCellsOn = true;
    std::cout << "\tperpetuation chase filter, lap " << perpLap << ": cells " << first << ", after " << rounds << " rounds "
              << cnt << ", " << (GenLib::now() - t0) / 1000 << " s" << std::endl;
}

/// rcd.board = the cell, SIDE = the chaser, to move. first: the conditions that do not depend on S; else only those that do
bool EgtbGenDb::perpetual_chase_chaser_stays(EgtbGenThreadRecord& rcd, const Side side, bool first)
{
    auto xside = getXSide(side);
    Hist hist;
    auto any = false, ok = true;
    auto& moves = rcd.perpMoveBuf(1);
    rcd.board->gen(moves, side);
    for (auto && move : moves) {
        rcd.board->make(move, hist);
        auto r = perpetual_chase_probe(rcd, hist);
        auto score = r.first;   /// in the view of the chased side
        auto perp = EgtbFile::isPerpetualScore(score);

        /// the same cases as in perpetual_chase_attack
        if (score > 0 && perp) {
            /// a losing move
        } else if (score == EGTB_SCORE_UNSET) {
            any = true;
            if (r.second < 0) {
                ok = false;
            } else if (first) {
                ok = (move.piece.type != static_cast<int>(PieceType::pawn) || abs(move.dest - move.from) != 9)
                    && !rcd.board->isIncheck(xside) && !XqChaseList(*rcd.board, side).isEmpty();
            } else {
                ok = perpetual_chase_chased_stays(*rcd.board2, r.second, xside);
            }
        } else if (score <= EGTB_SCORE_DRAW) {
            ok = false;
        }
        rcd.board->takeBack(hist);
        if (!ok) {
            return false;
        }
    }
    return any;
}

/// SIDE, chased and to move at IDX, has a move into the set
bool EgtbGenDb::perpetual_chase_chased_stays(GenBoard& board, i64 idx, const Side side)
{
    egtbFile->setupBoard(board, idx, FlipMode::none, Side::white);
    board._setFenComplete();
    auto xsd = static_cast<int>(getXSide(side));
    static thread_local std::vector<MoveFull> moves;
    moves.clear();
    board.gen(moves, side);
    Hist hist;
    for (auto && move : moves) {
        if (!board.isEmpty(move.dest) || (move.piece.type == static_cast<int>(PieceType::pawn) && abs(move.dest - move.from) == 9)) {
            continue;
        }
        board.make(move, hist);
        auto in = !board.isIncheck(side) && chaseCells.has(CellSet::key(egtbFile->getIdx(board).key, xsd));
        board.takeBack(hist);
        if (in) {
            return true;
        }
    }
    return false;
}

/// return score-idx
std::pair<int, i64> EgtbGenDb::perpetual_chase_probe(EgtbGenThreadRecord& rcd, const banksia::Hist& hist)
{
    std::pair<int, i64> r;
    
    auto side = hist.move.piece.side;
    
    /// illegal move
    if (rcd.board->isIncheck(side)) {
        r.first = EGTB_SCORE_MISSING;
        return r;
    }
    
    auto xside = getXSide(side);
    if (hist.cap.isEmpty()) {
        r.second = egtbFile->getIdx(*rcd.board).key; assert(r.second >= 0);
        r.first = egtbFile->getBufScore(r.second, xside);
    } else { /// capturing
        r.second = -1;
        if (rcd.board->hasAttackers()) {
            /// probe a sub-endgame for score
            r.first = scoreRetryMissing([&]() { return getScore(*rcd.board, xside); });
            if (r.first == EGTB_SCORE_MISSING) {
                std::lock_guard<std::mutex> thelock(printMutex);
                rcd.board->printOut("Error: missing endagme for probing the board:");
                exit(-1);
            }
        } else {
            r.first = EGTB_SCORE_DRAW;
        }
    }

    return r;
}

//////////////////////////////////////////////////////////////////////////////////////////
/// Propaganda
//////////////////////////////////////////////////////////////////////////////////////////

void EgtbGenDb::perpetuation_propaganda(int lap)
{
    resetAllThreadRecordCounters();
    /// the side marks only: the capture marks of lap 0's init stay until their positions are resolved,
    /// so from lap 1 on a provisional capture value (below) keeps its mark
    egtbFile->clearSideFlags();

    /// Init
    {
        EgtbGenFile::traceStage = "lap " + std::to_string(lap) + " propagation init";
        resetDynamicRanges(egtbFile->getSize());
        std::vector<std::thread> threadVec;
        for (auto i = 1; i < threadRecordVec.size(); ++i) {
            threadVec.push_back(std::thread(&EgtbGenDb::perpetuation_thread_propaganda_init, this, i, lap));
        }
        
        perpetuation_thread_propaganda_init(0, lap);
        
        for (auto && t : threadVec) {
            t.join();
        }
        threadVec.clear();
    }

    showData("After perpetuation_thread_propaganda_init", debugIdx, debugSide, false);
    
    auto maxPly = 0;
    for(auto && rcd : threadRecordVec) {
        maxPly = std::max(maxPly, int(rcd.n));
    }
    maxPly++;
    

    i64 allChangeCnt = 0;
    auto side = Side::black;
    for(auto tryCnt = 2, ply = 0; ply < maxPly; ply++, side = getXSide(side)) {
        
        resetAllThreadRecordCounters();

        /// Fill positions by two phrases and two sides, we should not combine them info one to avoid being
        /// conflicted on writting between threads
        /// phase 0: fill winning positions, mark losing positions by retro/backward moves
        /// phase 1: probe and fill marked positions

        for(auto phase = 0; phase < 2; phase++) {
            for(auto sd = 0; sd < 2; sd++) {

                EgtbGenFile::traceStage = "lap " + std::to_string(lap) + " propagation ply " + std::to_string(ply)
                    + " phase " + std::to_string(phase) + " side " + (sd ? "w" : "b");
                resetDynamicRanges(egtbFile->getSize());
                std::vector<std::thread> threadVec;
                for (auto i = 1; i < threadRecordVec.size(); ++i) {
                    threadVec.push_back(std::thread(&EgtbGenDb::perpetuation_thread_propaganda, this, i, ply, sd, phase));
                }
                
                perpetuation_thread_propaganda(0, ply, sd, phase);
                
                for (auto && t : threadVec) {
                    t.join();
                }
                
                showData("After a lap perpetuation_thread_propaganda lap = " + std::to_string(lap), debugIdx, debugSide, true);

            }
        }

        auto changeCnt = allThreadChangeCount();
        allChangeCnt += changeCnt;
            std::cout << " Ply: " << ply << ", perpetuation_propaganda changeCnt = " << changeCnt << std::endl;
        
        /// Go on while a ply still changes something: the values filled at ply p are processed at
        /// ply p + 1, and a ply without changes ends the loop.
        /// Values past DRAW_LEN plies are draws by the 60-move rule (perpetuation_propaganda_probe)
        if (changeCnt > 0 && ply + 1 >= maxPly && maxPly < DRAW_LEN + 4) {
            maxPly++;
        }
    }
    
    showData("After a call perpetuation_thread_propaganda", debugIdx, debugSide, true);

}


void EgtbGenDb::perpetuation_thread_propaganda_init(int threadIdx, int lap)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    assert(rcd.fromIdx < rcd.toIdx && rcd.board);
    rcd.n = 0;

    Hist hist;
    i64 dynFrom, dynTo; /// dynamic pieces
    while (nextRange(dynFrom, dynTo))
    for (auto idx = dynFrom; idx < dynTo; idx++) {
        int scores[2] = {
            egtbFile->getBufScore(idx, Side::black),
            egtbFile->getBufScore(idx, Side::white)
        };
        
        for(auto sd = 0; sd < 2; ++sd) {
            if (!EgtbFile::isPerpetualScore(scores[sd])) {
                continue;
            }
            auto aScore = std::abs(scores[sd]);
            if (aScore < EGTB_SCORE_PERPETUAL_CHASE) {
                auto n = EGTB_SCORE_PERPETUAL_CHASE - aScore;
                assert(n > 0 && n <= DRAW_LEN);
                rcd.n = std::max<i64>(n, rcd.n);
            }
        }
        
        if (lap > 0 ||
            (scores[0] != EGTB_SCORE_UNSET && scores[1] != EGTB_SCORE_UNSET)) {
            continue;
        }
        
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
        
        /// perpetual captures, set flag caps
        for(auto sd = 0; sd < 2; ++sd) {
            if (scores[sd] != EGTB_SCORE_UNSET) {
                continue;
            }
            
            auto side = static_cast<Side>(sd);
            auto xside = static_cast<Side>(1 - sd);
            
            auto bestScore = EGTB_SCORE_UNSET;
            for(auto && move : rcd.board->gen(side)) {
                if (rcd.board->isEmpty(move.dest)) {
                    continue;
                }
                
                rcd.board->make(move, hist);
                assert(!hist.cap.isEmpty());
                if (!rcd.board->isIncheck(side)) {
                    auto score = getScore(*rcd.board, xside);
                    EgtbFile::pickBestFromRivalScore(bestScore, score);
                }
                rcd.board->takeBack(hist);
            }
            
            if (EgtbGenFile::isPerpetualScore(bestScore)) {
                auto vec = setBufScore(rcd, idx, bestScore, side);
                egtbFile->flag_set_cap(idx, side);
                
                if (vec.size() > 1) {
                    egtbFile->flag_set_cap(vec[1], side);
                }
                
                auto aScore = std::abs(bestScore);
                if (aScore < EGTB_SCORE_PERPETUAL_CHASE) {
                    auto n = EGTB_SCORE_PERPETUAL_CHASE - aScore;
                    assert(n > 0 && n <= DRAW_LEN);
                    rcd.n = std::max<i64>(n, rcd.n);
                }

            }
        } /// for sd
    }
}



void EgtbGenDb::perpetuation_thread_propaganda(int threadIdx, int ply, int sd, int phase)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    assert(rcd.fromIdx < rcd.toIdx && rcd.board);
    
    Hist hist;
    
    const auto score_check = EGTB_SCORE_PERPETUAL_CHECK - ply;
    const auto score_chase = EGTB_SCORE_PERPETUAL_CHASE - ply;
    auto fillScore_check = -score_check + 1;
    if (ply == 0) {
        fillScore_check++;
    }
    const auto fillScore_chase = -score_chase + 1;
    
    const auto side = static_cast<Side>(sd), xside = getXSide(side);

    i64 dynFrom, dynTo; /// dynamic pieces
    while (nextRange(dynFrom, dynTo))
    for (auto idx = dynFrom; idx < dynTo; idx++) {

        if (phase == 0) {
            auto oScore = egtbFile->getBufScore(idx, side);
            if (!EgtbFile::isPerpetualScore(oScore)) {
                continue;
            }

            auto aScore = std::abs(oScore);
            
            /// process captures
            if (egtbFile->flag_is_cap(idx, side)) {
                if (aScore == std::abs(fillScore_check) || aScore == std::abs(fillScore_chase)) {
                    auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
                    auto idx2 = getFlipIdx(rcd, idx);
                    
                    if (oScore > 0) {
                        egtbFile->flag_clear_side(idx, side);
                        egtbFile->setBufScore(idx, oScore, side);
                        egtbFile->flag_clear_cap(idx, side);
                        if (idx2 >= 0) {
                            egtbFile->setBufScore(idx2, oScore, side);
                            egtbFile->flag_clear_cap(idx2, side);
                            egtbFile->flag_clear_side(idx2, side);
                        }
                        rcd.changes++;
                    } else {
                        egtbFile->flag_set_side(idx, side);
                        if (idx2 >= 0) {
                            egtbFile->flag_set_side(idx2, side);
                        }
                        
                    }
                } /// if (oScore == fillScore_check
                else if ((score_check == oScore || score_chase == oScore) && oScore > 0)
                {
                    egtbFile->flag_clear_side(idx, side);

                    /// setBufScore(rcd, ...) finds the mirror from rcd.board, which must hold this position,
                    /// not the last one set up in this thread (PerpetualCheckSearch.md 8.9)
                    auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
                    auto vec = setBufScore(rcd, idx, oScore, side);
                    assert(vec.size() > 0 && vec.size() <= 2);
                    egtbFile->flag_clear_cap(idx, side);
                    if (vec.size() > 1) {
                        egtbFile->flag_clear_cap(vec[1], side);
                        egtbFile->flag_clear_side(vec[1], side);
                    }
                    rcd.changes++;
                    
                }
                
                continue;
            }  /// flag_is_cap
            
            /// In phase 0, consider only positions with perpetual check, chase
            if (aScore != score_check && aScore != score_chase) {
                continue;
            }
            
            auto fillScore = aScore == score_check ? fillScore_check : fillScore_chase;
            
            if (oScore != aScore) {
                fillScore = -fillScore;
            }
            
            auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
            
            for(auto && move : rcd.board->gen_backward_quiet(xside)) {
                
                rcd.board->make(move, hist); assert(hist.cap.isEmpty());
                
                if (!rcd.board->isIncheck(side)) {
                    
                    assert(rcd.board->isValid());
                    
                    auto rIdx = egtbFile->getIdx(*rcd.board).key; assert(rIdx >= 0);
                    
                    auto rScore = egtbFile->getBufScore(rIdx, xside);
                    
                    if (rScore != EGTB_SCORE_ILLEGAL) {
                        
                        /// Winning score will be filled right now (they are parents's positions of the given one).
                        /// Not past 120 plies: a longer "toward" value is a draw by the 60-move rule, as the
                        /// probe treats it
                        if (fillScore > 0 && EgtbFile::isPerpetualScoreOver120(fillScore)) {
                        } else if (fillScore > 0) {
                            if (rScore == EGTB_SCORE_UNSET
                                || egtbFile->flag_is_cap(rIdx, xside)
                                || rScore == fillScore
                                || EgtbFile::isSmallerScore(rScore, fillScore)
                                ) {
                                egtbFile->flag_clear_cap(rIdx, xside);
                                egtbFile->flag_clear_side(rIdx, xside);

                                auto vec = setBufScore(rcd, rIdx, fillScore, xside);
                                assert(vec.size() > 0 && vec.size() <= 2);
                                egtbFile->flag_clear_cap(rIdx, xside);
                                if (vec.size() > 1) {
                                    egtbFile->flag_clear_cap(vec[1], xside);
                                    egtbFile->flag_clear_side(vec[1], xside);
                                }
                                rcd.changes++;
                            }
                            
                            
                        } else if (rScore == EGTB_SCORE_UNSET || egtbFile->flag_is_cap(rIdx, xside)) {
                            /// Losing positions, mark them to consider later in phase 1
                            egtbFile->flag_set_side(rIdx, xside);
                            
                            auto sIdx = getFlipIdx(rcd, rIdx);
                            if (sIdx >= 0) {
                                egtbFile->flag_set_side(sIdx, xside);
                            }
                        }
                    } /// if (rScore != EGTB_SCORE_ILLEGAL)
                }
                
                rcd.board->takeBack(hist);
            }
            
            continue;
        } /// if phase == 0
        
        /// phase == 1
        if (!egtbFile->flag_is_side(idx, side)) {
            continue;
        }
        
        /// phase 1 - work with marked positions only, they are lossing ones
        /// those positions have at least one lossing child but they may have
        /// better choices/children to draw or win back. We need to probe fully
        
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
        
        auto bestScore = perpetuation_propaganda_probe(*rcd.board, side);
        
        if (bestScore != EGTB_SCORE_UNSET) {
            egtbFile->flag_clear_side(idx, side);
            
            auto vec = setBufScore(rcd, idx, bestScore, side);
            assert(vec.size() > 0 && vec.size() <= 2);
            egtbFile->flag_clear_cap(idx, side);
            egtbFile->flag_clear_side(idx, side);

            if (vec.size() > 1) {
                egtbFile->flag_clear_cap(vec[1], side);
                egtbFile->flag_clear_side(vec[1], side);
            }
            rcd.changes++;
        }
    }
}

/////////////////////////

int EgtbGenDb::perpetuation_propaganda_probe(GenBoard& board, Side side)
{
    auto legalCount = 0, unsetCount = 0;
    auto bestScore = EGTB_SCORE_UNSET;

    auto xside = getXSide(side);

    Hist hist;
    for(auto && move : board.gen(side)) {
        board.make(move, hist);
        if (!board.isIncheck(side)) {
            legalCount++;
            
            int score;
            if (hist.cap.isEmpty()) {
                auto idx2 = egtbFile->getIdx(board).key;
                score = egtbFile->getBufScore(idx2, xside);
            } else {
                if (board.hasAttackers()) {
                    /// probe a sub-endgame for score
                    score = scoreRetryMissing([&]() { return getScore(board, xside); });
                    if (score == EGTB_SCORE_MISSING) {
                        std::lock_guard<std::mutex> thelock(printMutex);
                        board.printOut("Error: missing endagme for probing below board:");
                        exit(-1);
                    }
                } else {
                    score = EGTB_SCORE_DRAW;
                }
            }
            
            
            if (score == EGTB_SCORE_UNSET) {
                unsetCount++;
            } else {
                if (score <= EGTB_SCORE_MATE && score != EGTB_SCORE_DRAW) {
                    score = -score;
                    if (score == EGTB_SCORE_PERPETUAL_CHECK || score == -EGTB_SCORE_PERPETUAL_CHECK) {
                        if (score > 0) score -= 2;
                        else score += 2;
                    } else {
                        if (score > 0) score -= 1;
                        else score += 1;
                        if (EgtbFile::isPerpetualScoreOver120(score)) {
                            score = EGTB_SCORE_UNSET;
                            unsetCount++;
                        }
                    }
                    
                }
                
                if (score != EGTB_SCORE_UNSET && EgtbFile::isSmallerScore(bestScore, score)) {
                    bestScore = score;
                }
            }
        }
        board.takeBack(hist);
    }

    assert(legalCount > 0);

    if (bestScore > 0 && bestScore <= EGTB_SCORE_MATE) {
        return bestScore;
    }

    return unsetCount ? EGTB_SCORE_UNSET : bestScore;
}

#endif
