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
#include "base/comm.h"

using namespace fegtb;
using namespace banksia;

extern bool check2Flip;
bool check2Flip = true;

static const int debugIdx = -10;
static const Side debugSide = Side::black; // Side::white;

void EgtbGenDb::gen_backward_thread_init(int threadIdx)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    assert(rcd.fromIdx < rcd.toIdx);
    assert(!rcd.board);
    rcd.createBoards();

    /// Init loop, in pieces from a shared counter: captures probe the
    /// sub-endgames, and the cost per index changes a lot from region to region
    i64 dynFrom, dynTo;
    while (nextRange(dynFrom, dynTo))
    for (auto idx = dynFrom; idx < dynTo; idx++) {
        if (!egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white)
#ifdef _FELICITY_XQ_
            || !rcd.board->isLegal() /// don't need to check legal for chess variant
#endif
            ) {
            egtbFile->setBufScore(idx, EGTB_SCORE_ILLEGAL, Side::black);
            egtbFile->setBufScore(idx, EGTB_SCORE_ILLEGAL, Side::white);
            
            continue;
        }

        assert(rcd.board->isValid());
        
#ifdef _FELICITY_FLIP_MAP_
        if (check2Flip) {
            std::lock_guard<std::mutex> thelock(flipIdxMapMutex);
            if (flipIdxMap.find(idx) == flipIdxMap.end()) {
                auto flip = rcd.board->needSymmetryFlip();
                if (flip != FlipMode::none) {
                    rcd.board2->clone(rcd.board);
                    rcd.board2->flip(flip);
                    assert(rcd.board2->isValid());
                    auto sIdx = egtbFile->getKey(*rcd.board2).key; assert(sIdx >= 0);
                    
                    if (idx != sIdx) {
                        flipIdxMap[idx] = sIdx;
                        flipIdxMap[sIdx] = idx;
                    }
                }
            }
        }
#endif

        bool inchecks[] = {
            rcd.board->isIncheck(Side::black),
            rcd.board->isIncheck(Side::white)
        };
        
        for (auto sd = 0; sd < 2; sd++) {
            auto side = static_cast<Side>(sd);
            auto xsd = 1 - sd;
            auto bestScore = EGTB_SCORE_UNSET;
            auto legalCount = 0, capCnt = 0;

            auto d = idx == debugIdx; // && side == Side::black;

            if (inchecks[xsd]) {
                bestScore = EGTB_SCORE_ILLEGAL;
            } else {
                Hist hist;
                auto xside = getXSide(side);
                
                rcd.moves.clear();
                rcd.board->gen(rcd.moves, side);
                for(auto && move : rcd.moves) {
                    if (legalCount > 0 && !move.hasPromotion() && rcd.board->isEmpty(move.dest)
#ifdef _FELICITY_CHESS_
                        && !isDoublePush(move) /// it may allow an en passant capture
#endif
                        ) {
                        continue;
                    }
                    rcd.board->make(move, hist);
                    
                    if (!rcd.board->isIncheck(side)) {
                        legalCount++;
                        
                        if (!hist.cap.isEmpty() || move.hasPromotion()) {
                            capCnt++;
                            int score;
                            if (!hist.cap.isEmpty() && !rcd.board->hasAttackers()) {
                                score = EGTB_SCORE_DRAW;
                            } else {
                                /// probe a sub-endgame for score
                                score = getScore(*rcd.board, xside);
                                
                                if (score == EGTB_SCORE_MISSING) {
                                    std::lock_guard<std::mutex> thelock(printMutex);
                                    rcd.board->printOut("Error: missing endgame for probing below board:");
                                    /// exit() from a worker thread would run static destructors while other
                                    /// threads still work (crash), terminate immediately instead
                                    std::cout.flush();
                                    std::cerr.flush();
                                    std::_Exit(-1);
                                }
                            }
                            
                            assert(score != EGTB_SCORE_UNSET);
                            EgtbFile::pickBestFromRivalScore(bestScore, score);
                        }
#ifdef _FELICITY_CHESS_
                        else if (isDoublePush(move) && rcd.board->getEnpassant() > 0) {
                            /// en passant: the opponent's en passant
                            /// captures lead into smaller endgames, probed now like any capture
                            int epCnt, otherCnt;
                            auto score = getScoreEnpassantCaptures(*rcd.board, xside, epCnt, otherCnt);
                            if (epCnt) {
                                if (score == EGTB_SCORE_MISSING) {
                                    std::lock_guard<std::mutex> thelock(printMutex);
                                    rcd.board->printOut("Error: missing endgame for an en passant capture below board:");
                                    std::cout.flush();
                                    std::cerr.flush();
                                    std::_Exit(-1);
                                }
                                auto ep = rcd.board->getEnpassant();
                                rcd.board->setEnpassant(-1);
                                auto cIdx = egtbFile->getIdx(*rcd.board).key; assert(cIdx >= 0);
                                rcd.board->setEnpassant(ep);

                                EpEdge e;
                                e.pIdx = idx; e.cIdx = cIdx; e.score = score;
                                e.sideP = static_cast<int8_t>(sd); e.other = otherCnt > 0;
                                epEdgeThreadVecs.at(threadIdx).push_back(e);

                                if (!otherCnt) {
                                    /// the captures are the only replies: the move is worth them,
                                    /// a constant, as a capture is
                                    capCnt++;
                                    EgtbFile::pickBestFromRivalScore(bestScore, score);
                                }
                            }
                        }
#endif
                    }
                    rcd.board->takeBack(hist);
                }
                
                if (legalCount > 0) {
                    if (capCnt > 0) {
                        egtbFile->flag_set_cap(idx, side);
                    }
                } else {
#ifdef _FELICITY_CHESS_
                    bestScore = inchecks[sd] ? -EGTB_SCORE_MATE : EGTB_SCORE_DRAW;
#else
                    bestScore = -EGTB_SCORE_MATE;
#endif
                }
            } /// if (inchecks

            {
#ifdef _FELICITY_FLIP_MAP_
                std::lock_guard<std::mutex> thelock(flipIdxMapMutex);
#endif
                auto vec = setBufScore(rcd, idx, bestScore, side);
                
                if (capCnt > 0) {
                    assert(legalCount > 0);
                    egtbFile->flag_set_cap(idx, side);
                    if (vec.size() > 1) {
                        egtbFile->flag_set_cap(vec[1], side);
                    }
                }

                if (idx == debugIdx || vec.back() == debugIdx) {
                    std::string s = std::string("Inited data, vec=") + std::to_string(vec.front())
                    + ", " + std::to_string(vec.back());
                    showData(s, debugIdx, side, false);
                }
                
            }
        } /// for sd

    } /// for idx
} /// gen_backward_thread_init


int EgtbGenDb::gen_backward_probe(GenBoard& board, i64 idx, Side side)
{
    std::vector<MoveFull> moves;
    return gen_backward_probe(board, idx, side, moves);
}

/// moves: a vector kept by the caller, so probing a position doesn't allocate
int EgtbGenDb::gen_backward_probe(GenBoard& board, i64 idx, Side side, std::vector<MoveFull>& moves)
{
    auto ok = egtbFile->setupBoard(board, idx, FlipMode::none, Side::white);
    assert(ok);
    
    auto legalCount = 0, unsetCount = 0;
    auto bestScore = EGTB_SCORE_UNSET, capScore = EGTB_SCORE_UNSET;

    auto xside = getXSide(side);

    Hist hist;
    moves.clear();
    board.gen(moves, side);
    for(auto && move : moves) {
        board.make(move, hist);
        if (!board.isIncheck(side)) {
            legalCount++;
            
            int score;
#ifdef _FELICITY_CHESS_
            const EpEdge* e = nullptr;
            if (hist.cap.isEmpty() && !move.hasPromotion() && isDoublePush(move) && !epEdges.empty()) {
                auto ep = board.getEnpassant();
                board.setEnpassant(-1);
                e = findEpEdge(idx, side, egtbFile->getIdx(board).key);
                board.setEnpassant(ep);
            }
            if (e && e->other) {
                auto idx2 = e->cIdx;
                score = egtbFile->flag_is_cap(idx2, xside) ? EGTB_SCORE_UNSET : egtbFile->getBufScore(idx2, xside);
                score = epEdgeScore(score, *e);
            } else if (hist.cap.isEmpty() && !move.hasPromotion() && !e) {
#else
            if (hist.cap.isEmpty() && !move.hasPromotion()) {
#endif
                auto idx2 = egtbFile->getIdx(board).key;
                if (egtbFile->flag_is_cap(idx2, xside)) {
                    score = EGTB_SCORE_UNSET;
                } else {
                    score = egtbFile->getBufScore(idx2, xside);
                }
            } else { /// capture or promotion (or a double push answered by en passant captures only), the value is probed already
                if (capScore == EGTB_SCORE_UNSET && egtbFile->flag_is_cap(idx, side)) {
                    capScore = egtbFile->getBufScore(idx, side);
                    
                    /// Special increase
                    capScore = EgtbFile::revertScore(capScore, -1);

                }
                score = capScore;
            }
            
            if (score == EGTB_SCORE_UNSET) {
                unsetCount++;
            } else {
                EgtbFile::pickBestFromRivalScore(bestScore, score);
            }
        }
        board.takeBack(hist);
        
        if (unsetCount) {
            return EGTB_SCORE_UNSET;
        }
    }
    
    if (legalCount == 0) {
        board.printOut("Error");
    }
    assert(legalCount > 0 && unsetCount == 0);
    return bestScore;
}



void EgtbGenDb::gen_backward_thread(int threadIdx, int ply, int sd, int phase)
{
    /// In phase 0, all position with curMate will be considered
    auto curMate = EGTB_SCORE_MATE - ply;
    if ((ply & 1) == 0) {
        curMate = -curMate;
    }
    
    auto fillScore = -curMate + (curMate > 0 ? +1 : -1);
    
    auto& rcd = threadRecordVec.at(threadIdx); assert(rcd.board && rcd.board2);
    
    const auto side = static_cast<Side>(sd), xside = getXSide(side);

    i64 dynFrom, dynTo; /// dynamic pieces
    while (nextRange(dynFrom, dynTo))
    for (auto idx = dynFrom; idx < dynTo; idx++) {
        if (phase == 0) {
            auto oScore = egtbFile->getBufScore(idx, side);
            
            /// The position has capture values, not last one
            auto is_cap = egtbFile->flag_is_cap(idx, side);
            if (is_cap) {
                if (fillScore == oScore) {
                    auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
                    auto idx2 = getFlipIdx(rcd, idx);
                    if (fillScore > 0) {
                        egtbFile->setBufScore(idx, fillScore, side);
                        egtbFile->flag_clear_cap(idx, side);
                        if (idx2 >= 0) {
                            egtbFile->setBufScore(idx2, fillScore, side);
                            egtbFile->flag_clear_cap(idx2, side);
                        }
                        rcd.changes++;

                    } else {
                        egtbFile->flag_set_side(idx, side);
                        if (idx2 >= 0) {
                            egtbFile->flag_set_side(idx2, side);
                        }
                        if (idx == debugIdx || idx2 == debugIdx) {
                            std::cout << "IMHERE 2, set side flag at " << idx
                            << ", ply = " << ply
                            << ", idx = " << idx
                            << ", idx2 = " << idx2 << std::endl;
                            rcd.board->printOut("IMHERE 2");
                        }
                    }


                } else if (curMate == oScore && curMate > 0) {

                    /// setBufScore(rcd, ...) writes the mirror found from rcd.board, which must hold this
                    /// position, not the last one set up in this thread (PerpetualCheckSearch.md 8.9)
                    auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
                    auto vec = setBufScore(rcd, idx, curMate, side);
                    assert(vec.size() > 0 && vec.size() <= 2);
                    egtbFile->flag_clear_cap(idx, side);
                    if (vec.size() > 1) {
                        egtbFile->flag_clear_cap(vec[1], side);
                    }
                    rcd.changes++;
                    
                    if (vec.front() == debugIdx || vec.back() == debugIdx) {
                        std::cout << "IMHERE 4, curMate = " << curMate << std::endl;
                    }
                }
                continue;
            }
            
            /// In phase 0, consider only positions with curMate
            if (oScore != curMate
                || (oScore == EGTB_SCORE_ILLEGAL && egtbFile->getBufScore(idx, xside) == EGTB_SCORE_ILLEGAL)) {
                continue;
            }
            
            auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white);
            
            if (!ok) {
                std::cout << "Something WRONG, idx=" << idx
                << ", oScore=" << oScore
                << ", xScore=" << egtbFile->getBufScore(idx, xside)
                << std::endl;
            }
            assert(ok);
            
            /// Retrive the parents' positions of the current board, using quiet-backward move generator
            Hist hist;
            rcd.board->gen_backward_quiet(rcd.moves, xside);
            for(auto && move : rcd.moves) {
                
                rcd.board->make(move, hist); assert(hist.cap.isEmpty());
                
                if (!rcd.board->isIncheck(side)) {
#ifdef _FELICITY_CHESS_
                    /// clear enpassant, it is not for backward move
                    rcd.board->setEnpassant(-1);
#endif
                    
                    assert(rcd.board->isValid());
                    
                    auto rIdx = egtbFile->getIdx(*rcd.board).key; assert(rIdx >= 0);
                    
                    auto rScore = egtbFile->getBufScore(rIdx, xside);
                    
#ifdef _FELICITY_CHESS_
                    /// The parent's move is a double push the current side may answer en passant:
                    /// the child is worth max(curMate, the captures)
                    if (isDoublePush(move) && !epEdges.empty()) {
                        auto e = findEpEdge(rIdx, xside, idx);
                        if (e && (!e->other || (fillScore > 0 && e->score > curMate))) {
                            /// no other reply: the init loop took it as a capture. A loss the captures
                            /// improve: the child is worth the captures, gen_backward_epTriggers
                            rcd.board->takeBack(hist);
                            continue;
                        }
                    }
#endif
                    /// Winning score will be filled right now (they are parents's positions of the given one)
                    if (fillScore > 0) {
                        if(rScore == EGTB_SCORE_ILLEGAL) {
                        } else {
                            if (rScore == EGTB_SCORE_UNSET
                                || rScore == fillScore
                                || EgtbFile::isSmallerScore(rScore, fillScore)
                                || egtbFile->flag_is_cap(rIdx, xside)
                                ) {
                                auto vec = setBufScore(rcd, rIdx, fillScore, xside);
                                assert(vec.size() > 0 && vec.size() <= 2);
                                egtbFile->flag_clear_cap(rIdx, xside);
                                if (vec.size() > 1) {
                                    egtbFile->flag_clear_cap(vec[1], xside);
                                }
                                rcd.changes++;
                                
                                if (vec.front() == debugIdx || vec.back() == debugIdx
                                    ) {
                                    std::cout << "IMHERE 8, fillScore = " << fillScore
                                    << ", vec sz=" << vec.size()
                                    << ", rIdx=" << rIdx
                                    << ", idx2=" << vec.back()
                                    << ", rScore=" << rScore
                                    << std::endl;
                                    
                                    showData("IMHERE 8, fillScore", debugIdx, debugSide, true);

                                }
                                
                            }
                        }
                        
                    } else if (rScore == EGTB_SCORE_UNSET || egtbFile->flag_is_cap(rIdx, xside)) {
                        /// Losing positions, mark them to consider later in phase 1
                        egtbFile->flag_set_side(rIdx, xside);
                        
                        auto sIdx = getFlipIdx(rcd, rIdx);
                        if (sIdx >= 0) {
                            egtbFile->flag_set_side(sIdx, xside);
                        }
                        
                        if (rIdx == debugIdx || sIdx == debugIdx) {
                            std::cout << "IMHERE 9, set side flag at " << idx
                            << ", ply = " << ply
                            << ", rIdx = " << rIdx
                            << ", sIdx = " << sIdx << std::endl;
                            rcd.board->printOut("IMHERE 9");
                        }
                    }
                }
                
                rcd.board->takeBack(hist);
            }
            
            /// phase == 1
        } else if (egtbFile->flag_is_side(idx, side)) {
            /// phase 1 - work with marked positions only, they are lossing ones
            /// those positions have at least one lossing child but they may have
            /// better choices/children to draw or win back. We need to probe fully
            
            auto bestScore = gen_backward_probe(*rcd.board, idx, side, rcd.moves);
            

            if (bestScore != EGTB_SCORE_UNSET) {
                auto vec = setBufScore(rcd, idx, bestScore, side);
                assert(vec.size() > 0 && vec.size() <= 2);
                egtbFile->flag_clear_cap(idx, side);
                if (vec.size() > 1) {
                    egtbFile->flag_clear_cap(vec[1], side);
                }
                rcd.changes++;

                if (vec.front() == debugIdx || vec.back() == debugIdx) {
                    std::cout
                    << "IMHERE 16, bestScore = " << bestScore
                    << ", idx = " << idx
                    << ", fillScore = " << fillScore
                    << std::endl;
                    showData("IMHERE 16", debugIdx, debugSide, true);
                }
            }
        }
    }
}


#ifdef _FELICITY_CHESS_
const EgtbGenDb::EpEdge* EgtbGenDb::findEpEdge(i64 pIdx, Side sideP, i64 cIdx) const
{
    EpEdge key;
    key.pIdx = pIdx; key.cIdx = cIdx; key.sideP = static_cast<int8_t>(sideP);
    auto it = std::lower_bound(epEdges.begin(), epEdges.end(), key);
    if (it != epEdges.end() && it->pIdx == pIdx && it->sideP == key.sideP && it->cIdx == cIdx) {
        return &(*it);
    }
    return nullptr;
}

/// The score of the child of an en passant edge (side to move: the opponent), from childScore, the
/// working score of the position without the en passant square (UNSET while unknown)
int EgtbGenDb::epEdgeScore(int childScore, const EpEdge& e) const
{
    assert(e.other);
    if (childScore == EGTB_SCORE_UNSET) {
        /// Still unknown, so it is not a win of at most curPly plies: then the en passant captures,
        /// when they win within that many plies, are the better reply (wins are set in that order)
        if (e.score > 0 && e.score <= EGTB_SCORE_MATE && EGTB_SCORE_MATE - e.score <= curPly) {
            return e.score;
        }
        return EGTB_SCORE_UNSET;
    }
    assert(std::abs(childScore) <= EGTB_SCORE_MATE);
    return std::max(childScore, e.score);
}

/// The en passant edges whose child becomes known at this ply because of its captures, not of its
/// own score (which gen_backward_thread handles):
/// - captures that lose in exactly `ply` plies, and the child without them loses sooner: the child
///   loses in `ply` plies, the parent wins one ply later (filled now, like phase 0 does);
/// - captures that win in exactly `ply` plies: unless the child without them wins sooner, the child
///   wins in `ply` plies, so the parent is marked for phase 1, which probes it (epEdgeScore).
i64 EgtbGenDb::gen_backward_epTriggers(EgtbGenThreadRecord& rcd, int ply)
{
    auto curMate = EGTB_SCORE_MATE - ply;
    if ((ply & 1) == 0) {
        curMate = -curMate;
    }
    auto fillScore = -curMate + (curMate > 0 ? +1 : -1);

    i64 changes = 0;
    for (auto&& e : epEdges) {
        if (!e.other || e.score != curMate) {
            continue;
        }
        auto sideP = static_cast<Side>(e.sideP), sideC = getXSide(sideP);
        auto rScore = egtbFile->getBufScore(e.pIdx, sideP);
        auto rIsCap = egtbFile->flag_is_cap(e.pIdx, sideP);
        if (rScore == EGTB_SCORE_ILLEGAL) {
            continue;
        }

        if (fillScore > 0) {
            auto cScore = egtbFile->flag_is_cap(e.cIdx, sideC) ? EGTB_SCORE_UNSET : egtbFile->getBufScore(e.cIdx, sideC);
            if (cScore == EGTB_SCORE_UNSET || cScore > e.score) {
                continue; /// the child is worth its own score, not yet known or better
            }
            if (rScore == EGTB_SCORE_UNSET || rScore == fillScore
                || EgtbFile::isSmallerScore(rScore, fillScore) || rIsCap) {
                auto ok = egtbFile->setupBoard(*rcd.board, e.pIdx, FlipMode::none, Side::white); assert(ok);
                auto vec = setBufScore(rcd, e.pIdx, fillScore, sideP);
                for (auto&& i : vec) {
                    egtbFile->flag_clear_cap(i, sideP);
                }
                changes++;
            }
        } else if (rScore == EGTB_SCORE_UNSET || rIsCap) {
            egtbFile->flag_set_side(e.pIdx, sideP);
        }
    }
    return changes;
}

void EgtbGenDb::gen_fillCapturesAfterGenerating()
{
    /// each index on its own: all threads
    parallelRanges(egtbFile->getSize(), [&](int, i64 fromIdx, i64 toIdx) {
        for(i64 idx = fromIdx; idx < toIdx; idx++) {
            for(auto sd = 0; sd < 2; sd++) {
                auto side = static_cast<Side>(sd);
                if (egtbFile->flag_is_cap(idx, side)) {
                    egtbFile->setBufScore(idx, EGTB_SCORE_UNSET, side);
                }
            }
        }
    });
}
#else

/*
 It is similar to EgtbDb::probeByChildren, except it won't work with cap-flag
 */
int EgtbGenDb::gen_probeByChildren(EgtbBoard& board, Side side, bool debugging)
{
    auto bestScore = EGTB_SCORE_UNSET, legalCount = 0, unsetCount = 0;
    auto xside = getXSide(side);

    if (debugging) {
        board.printOut("EgtbGenDb::gen_probeByChildren, debugging, side=" + side2String(side, false));
    }
    Hist hist;
    for(auto && move : board.gen(side)) {
        board.make(move, hist);
        
        if (!board.isIncheck(side)) {
            legalCount++;

            int score;
            i64 sIdx = -1;
            
            if (hist.cap.isEmpty() && !move.hasPromotion()) {     /// score from current working buffers
                auto r = egtbFile->getIdx(board);
                auto xs = r.flipSide ? side : xside;
                sIdx = r.key;
                if (egtbFile->flag_is_cap(sIdx, xs)) {
                    score = EGTB_SCORE_UNSET;
                } else {
                    score = egtbFile->getScore(r.key, xs, false);
                }
            } else if (!board.hasAttackers()) {
                score = EGTB_SCORE_DRAW;
            } else {            /// probe from a sub-endgame
                score = getScore(board, xside);
                if (score == EGTB_SCORE_MISSING) {
                    board.printOut("Missing endgame for probling the board:");
                    exit(-1);
                }
            }
            
            if (!EgtbFile::pickBestFromRivalScore(bestScore, score)) {
                unsetCount++;
                bestScore = EGTB_SCORE_UNSET;
            }
            
            if (debugging) {
                board.printOut("after a move=" + board.toString(move)
                               + ", sIdx=" + std::to_string(sIdx)
                               + ", score=" + std::to_string(score)
                               + ", bestScore=" + std::to_string(bestScore)
                               + ", unsetCount=" + std::to_string(unsetCount));
            }
        }
        board.takeBack(hist);

        if (unsetCount && !debugging) {
            return EGTB_SCORE_UNSET;
        }
    }
    
    if (legalCount == 0) {
#ifdef _FELICITY_CHESS_
        bestScore = board.isIncheck(side) ? -EGTB_SCORE_MATE : EGTB_SCORE_DRAW;
#else
        bestScore = -EGTB_SCORE_MATE;
#endif
    }

    if (debugging) {
        std::cout << "Debugging completed, bestScore=" << bestScore << ", legalCount=" << legalCount << std::endl;
    }
    
    return unsetCount ? EGTB_SCORE_UNSET : bestScore;
}

void EgtbGenDb::gen_fillCapturesAfterGenerating()
{
    GenBoard board;
    auto changCnt = 1;
    while (changCnt > 0) {
        changCnt = 0;

        /// The pass itself stays serial and in the same order: a position may read the score
        /// given to one before it in this very pass. All threads collect, in order, the few
        /// indexes with a cap flag and a perpetual score, and the pass looks at them only. Same
        /// result as walking every index: this loop clears cap flags and never sets one, so no
        /// position joins the list during a pass, and each is checked again (flag and score) when
        /// its turn comes
        std::vector<std::pair<i64, i64>> pieces; /// (fromIdx, which list) so they can be put in order
        std::mutex piecesMutex;
        std::vector<std::vector<std::pair<i64, int>>> pieceLists;
        parallelRanges(egtbFile->getSize(), [&](int, i64 fromIdx, i64 toIdx) {
            std::vector<std::pair<i64, int>> v;
            for(i64 idx = fromIdx; idx < toIdx; idx++) {
                for(auto sd = 0; sd < 2; sd++) {
                    auto side = static_cast<Side>(sd);
                    if (egtbFile->flag_is_cap(idx, side) && EgtbFile::isPerpetualScore(egtbFile->getBufScore(idx, side))) {
                        v.emplace_back(idx, sd);
                    }
                }
            }
            if (!v.empty()) {
                std::lock_guard<std::mutex> lock(piecesMutex);
                pieces.emplace_back(fromIdx, (i64)pieceLists.size());
                pieceLists.push_back(std::move(v));
            }
        });
        std::sort(pieces.begin(), pieces.end());

        for (auto&& piece : pieces) {
            for (auto&& cand : pieceLists[(size_t)piece.second]) {
                auto idx = cand.first;
                auto sd = cand.second;
                auto side = static_cast<Side>(sd);
                if (!egtbFile->flag_is_cap(idx, side)) {
                    continue;
                }

                auto score = egtbFile->getBufScore(idx, side);
                /// Wining perpetual captures now become officially scores since there are no better options
                
                if (!EgtbFile::isPerpetualScore(score)) {
                    continue;
                }
                
                auto ok = egtbFile->setupBoard(board, idx, FlipMode::none, Side::white);
                assert(ok);
                
                auto sc = gen_probeByChildren(board, side);
                if (sc != EGTB_SCORE_UNSET) {
                    egtbFile->setBufScore(idx, sc, side);
                    egtbFile->flag_clear_cap(idx, side);
                    changCnt++;
                    
                    auto flip = board.needSymmetryFlip();
                    if (flip != FlipMode::none) {
                        board.flip(flip);
                        auto idx2 = egtbFile->getIdx(board).key;
                        if (idx != idx2) {
                            egtbFile->setBufScore(idx2, sc, side);
                            egtbFile->flag_clear_cap(idx2, side);
                        }
                    }
                }
            }
        }
    }
    
    /// each index on its own: all threads
    parallelRanges(egtbFile->getSize(), [&](int, i64 fromIdx, i64 toIdx) {
        for(i64 idx = fromIdx; idx < toIdx; idx++) {
            for(auto sd = 0; sd < 2; sd++) {
                auto side = static_cast<Side>(sd);
                if (egtbFile->flag_is_cap(idx, side)) {
                    egtbFile->setBufScore(idx, EGTB_SCORE_UNSET, side);
                    egtbFile->flag_clear_cap(idx, side);
                }
            }
        }
    });
}

#endif

/// Using backward move-generator
void EgtbGenDb::gen_backward(const std::string& folder)
{
    if (egtbVerbose) {
        std::cout << "\tGenerate backwardly!" << std::endl;
    }
    egtbFile->createFlagBuffer();
    
#ifdef _FELICITY_CHESS_
    check2Flip = egtbFile->getName().find('p') == std::string::npos;
#endif
    
#ifdef _FELICITY_FLIP_MAP_
    flipIdxMap.clear();
#endif

    auto ply = 0, mPly = 0;
    auto side = Side::black;
    
    if (egtbFile->readFromTmpFiles(folder, ply, mPly)) {
        std::cout << "\treadFromTmpFiles Success" << std::endl;
        
#ifdef _FELICITY_FLIP_MAP_
        if (check2Flip) {
            std::vector<std::thread> threadVec;
            for (auto i = 1; i < threadRecordVec.size(); ++i) {
                threadVec.push_back(std::thread(&EgtbGenDb::gen_backward_thread_init_flipMap, this, i));
            }
            
            gen_backward_thread_init_flipMap(0);
            
            for (auto && t : threadVec) {
                t.join();
            }
            threadVec.clear();
            
            std::cout << "flipIdxMap.size=" << flipIdxMap.size() << std::endl;
        }
#endif
        return;
    } else {
        ply = 0; mPly = 0;
    }
    
    
    /// Init loop
    if (ply == 0) {
#ifdef _FELICITY_CHESS_
        epEdges.clear();
        epEdgeThreadVecs.assign(threadRecordVec.size(), std::vector<EpEdge>());
#endif
        resetDynamicRanges(egtbFile->getSize());
        std::vector<std::thread> threadVec;
        for (auto i = 1; i < threadRecordVec.size(); ++i) {
            threadVec.push_back(std::thread(&EgtbGenDb::gen_backward_thread_init, this, i));
        }
        
        gen_backward_thread_init(0);
        
        for (auto && t : threadVec) {
            t.join();
        }
        threadVec.clear();
        
#ifdef _FELICITY_CHESS_
        for (auto&& v : epEdgeThreadVecs) {
            epEdges.insert(epEdges.end(), v.begin(), v.end());
        }
        epEdgeThreadVecs.clear();
        std::sort(epEdges.begin(), epEdges.end());
        if (egtbVerbose || !epEdges.empty()) {
            std::cout << "\tdouble pushes answered by en passant: " << epEdges.size() << std::endl;
        }
#endif
        /// remove buffers of all sub-endgames since they have been probed already, to save RAM
        removeAllProbedBuffers();
        
        /// Calculate ply for starting
        ply = mPly = 0;
        auto maxScore = EGTB_SCORE_UNSET, minScore = EGTB_SCORE_UNSET;

        /// the smallest and largest scores, by all threads: min and max do
        /// not depend on the order
        {
            std::mutex m;
            parallelRanges(egtbFile->getSize(), [&](int, i64 fromIdx, i64 toIdx) {
                auto mx = EGTB_SCORE_UNSET, mn = EGTB_SCORE_UNSET;
                for(i64 idx = fromIdx; idx < toIdx; idx++) {
                    for(auto sd = 0; sd < 2; sd++) {
                        auto score = abs(egtbFile->getBufScore(idx, static_cast<Side>(sd)));
#ifdef _FELICITY_CHESS_
                        if (score > EGTB_SCORE_DRAW && score <= EGTB_SCORE_MATE)
#else
                        if (score > EGTB_SCORE_PERPETUAL_ABOVE && score <= EGTB_SCORE_MATE)
#endif
                        {
                            mn = mn == EGTB_SCORE_UNSET ? score : std::min(mn, score);
                            mx = mx == EGTB_SCORE_UNSET ? score : std::max(mx, score);
                        }
                    }
                }
                if (mx != EGTB_SCORE_UNSET) {
                    std::lock_guard<std::mutex> lock(m);
                    minScore = minScore == EGTB_SCORE_UNSET ? mn : std::min(minScore, mn);
                    maxScore = maxScore == EGTB_SCORE_UNSET ? mx : std::max(maxScore, mx);
                }
            });
        }
        
        if (maxScore <= EGTB_SCORE_MATE && minScore <= EGTB_SCORE_MATE) {
            auto p0 = EGTB_SCORE_MATE - std::min(maxScore, minScore);
            auto p1 = EGTB_SCORE_MATE - std::max(maxScore, minScore);
            mPly = std::max(p0, p1);
            if (mPly == EGTB_SCORE_MATE) mPly = ply;
        }
#ifdef _FELICITY_CHESS_
        /// the en passant triggers must be reached too
        for (auto&& e : epEdges) {
            if (e.other && e.score != EGTB_SCORE_DRAW) {
                mPly = std::max(mPly, EGTB_SCORE_MATE - std::abs(e.score));
            }
        }
#endif
        
        assert(ply >= 0 && ply <= mPly && mPly < EGTB_SCORE_MATE);
        
        if (egtbVerbose) {
            std::cout << "\tInit for backward successfully." << std::endl;
        }
    }
    
#ifdef _FELICITY_FLIP_MAP_
    std::cout << "flipIdxMap, sz=" << flipIdxMap.size()
    << ", flip debugIdx = " << getFlipIdx(debugIdx)
    << std::endl;
#endif
    
    const auto tInitEnd = GenLib::now();
    showData("After init", debugIdx, Side::none, false);

    /// Main loops
    i64 totalChangeCnt = 0;
    
    for(auto tryCnt = 2; tryCnt > 0; ply++, side = getXSide(side)) {
        
        assert(ply < 1000);
        
        resetAllThreadRecordCounters();
        
        /// Clear all side-marks (by all threads)
        parallelRanges(egtbFile->getSize() / 2 + 1, [&](int, i64 fromIdx, i64 toIdx) {
            for(i64 idx = fromIdx; idx < toIdx; idx++) {
                egtbFile->flags[idx] &= ~(3 | 3 << 4);
            }
        });

#ifdef _FELICITY_CHESS_
        curPly = ply;
        threadRecordVec.front().changes += gen_backward_epTriggers(threadRecordVec.front(), ply);
#endif
        
        /// Fill positions by two phrases and two sides, we should not combine them info one to avoid being
        /// conflicted on writting between threads
        /// phase 0: fill winning positions, mark losing positions by retro/backward moves
        /// phase 1: probe and fill marked positions
        for(auto phase = 0; phase < 2; phase++) {
            for(auto sd = 0; sd < 2; sd++) {

                resetDynamicRanges(egtbFile->getSize());
                std::vector<std::thread> threadVec;
                for (auto i = 1; i < threadRecordVec.size(); ++i) {
                    threadVec.push_back(std::thread(&EgtbGenDb::gen_backward_thread, this, i, ply, sd, phase));
                }
                gen_backward_thread(0, ply, sd, phase);
                
                for (auto && t : threadVec) {
                    t.join();
                }
            }
        }
        
        auto callLoopChangeCnt = allThreadChangeCount();
        totalChangeCnt += callLoopChangeCnt;
        
        if (callLoopChangeCnt == 0) {
            if (ply > mPly) {
                tryCnt--;
            }
        } else {
            tryCnt = 2;
        }
    }
    
    showData("after gen_backward_thread, before filling", debugIdx, Side::none, false);

    /// All posible positions are generated , now fill the rest
    gen_fillCapturesAfterGenerating();

    showData("Finishing, after filling", debugIdx, Side::none, false);

    if (egtbVerbose) {
        std::cout << "\tCompleted main loops." << std::endl;
    }
    
    auto tw = GenLib::now();
    std::cout << "\tbackward generation in " << (tw - time_start) / 1000.0 << " s (init " << (tInitEnd - time_start) / 1000.0 << " s), plies: " << ply << std::endl;
    egtbFile->writeTmpFiles(folder, ply, mPly);
    std::cout << "\twriteTmpFiles in " << (GenLib::now() - tw) / 1000.0 << " s." << std::endl;
}

#ifdef _FELICITY_FLIP_MAP_
        
void EgtbGenDb::gen_backward_thread_init_flipMap(int threadIdx)
{
    auto& rcd = threadRecordVec.at(threadIdx);
    assert(rcd.fromIdx < rcd.toIdx);
    assert(!rcd.board);
    rcd.createBoards();
    
    /// Init loop
    for (auto idx = rcd.fromIdx; idx < rcd.toIdx; idx++) {
        int scores[2] = {
            egtbFile->getBufScore(idx, Side::black),
            egtbFile->getBufScore(idx, Side::white)
        };
        
        if (scores[0] == EGTB_SCORE_ILLEGAL && scores[1] == EGTB_SCORE_ILLEGAL) {
            continue;
        }
        
        {
            std::lock_guard<std::mutex> thelock(flipIdxMapMutex);
            if (getFlipIdx(idx) >= 0) {
                continue;
            }
        }
        
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok);
        
        auto flip = rcd.board->needSymmetryFlip();
        if (flip == FlipMode::none) {
            continue;
        }
        rcd.board->flip(flip);
        auto sIdx = egtbFile->getKey(*rcd.board).key; assert(sIdx >= 0);
        
        if (idx != sIdx) {
            std::lock_guard<std::mutex> thelock(flipIdxMapMutex);
            flipIdxMap[idx] = sIdx;
            flipIdxMap[sIdx] = idx;
        }
        
    } /// for idx
}
#endif
