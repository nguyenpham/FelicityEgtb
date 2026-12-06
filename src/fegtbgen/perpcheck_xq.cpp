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

/// The fast perpetual-check search. What it does and why it gives the same answer as
/// perpetual_check_evasion/perpetual_check_attack: perpcheck.h.

#include "egtbgendb.h"
#include "base/comm.h"
#include "genboard.h"
#include <set>

#ifdef _FELICITY_XQ_

using namespace fegtb;
using namespace banksia;

/// -perpcheck old|fast|cmp
int EgtbGenDb::perpCheckMode = EgtbGenDb::PERPCHECK_FAST;
i64 PerpCheckCache::AttractorAfter = 100000;
i64 PerpCheckCache::Pass2Budget = 1 << 22;
bool PerpCheckCache::AttractorForward = false;
bool PerpCheckCache::DepthCut = true;
int PerpCheckCache::MemoSlots = 8;
size_t PerpCheckCache::KeepBytes = size_t(256) << 20;
size_t PerpCheckCache::StartBytes = size_t(2048) << 20;
i64 PerpCheckCache::TotalLimit = 0;
i64 PerpCheckCache::TotalMargin = i64(3) << 30;
bool PerpCheckCache::TotalLimitByHand = false;
int PerpCheckCache::Threads = 1;

size_t PerpCheckCache::bytes() const
{
    return nodes.capacity() * sizeof(Node) + children.capacity() * sizeof(i64)
        + memos.capacity() * sizeof(Memo) + deps.capacity() * sizeof(i64)
        + smemos.capacity() * sizeof(SMemo) + proofs.capacity() * sizeof(i64) + proofScratch.capacity() * sizeof(i64)
        + depScratch.capacity() * sizeof(i64) + log.capacity() * sizeof(i32) + logged.capacity()
        + lIndex.capacity() * sizeof(i32) + lNodes.capacity() * sizeof(i32) + lEdges.capacity() * sizeof(std::pair<i32, i32>)
        + reach.capacity() * sizeof(u64) + loggedBits.capacity() * sizeof(u64)
        + inAttr.capacity() + attrRank.capacity() * sizeof(i32) + attrDist.capacity()
        + keys.capacity() * sizeof(i64) + vals.capacity() * sizeof(i32) + stamps.capacity() * sizeof(u32)
        + pathKeys.capacity() * sizeof(i64) + pathDepths.capacity() * sizeof(i32) + depthMark.capacity() * sizeof(u32);
}
i64 EgtbGenDb::perpCheckLen = DRAW_LEN; /// 120 positions, the 60-move rule
std::atomic<i64> EgtbGenDb::perpCmpStarts { 0 }, EgtbGenDb::perpCmpDiffs { 0 };

/// The children of a position, made once per start: what the old search learns at each visit
/// from the moves, the in-check tests and the probes. Same classification, in the same words:
///  attack (the checking side to move), each move, probe with drawIfNotIncheck:
///    score <= draw (incl. a quiet move: "draw") -> the line fails here, whatever the path
///    UNSET or perpetual: a Pawn's forward move -> fails; else a child (the side in check to move)
///  evasion (the side in check to move), each move, probe:
///    UNSET or a negative perpetual (not a Pawn's forward move) -> a child, with "gives check"
///    else a win for the side in check (score < draw) -> fails here
///  A capture into a sub-endgame position with a perpetual score is a known value, a leaf, in both
///  searches. So a child without an index cannot happen; the "unsupported" path (hand the start
///  back to the old search when the answer depends on such a child) stays only as a safety net and
///  is counted.
i32 EgtbGenDb::pc_node(EgtbGenThreadRecord& rcd, i64 idx, Side side, bool attack)
{
    auto& c = *rcd.perpCheck;
    auto key = idx * 2 + static_cast<int>(side);
    auto f = c.find(key);
    if (f >= 0) {
        return f;
    }

    PerpCheckCache::Node node;
    node.childFrom = static_cast<u32>(c.children.size());

    auto& board = *rcd.board;
    auto ok = egtbFile->setupBoard(board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
    board._setFenComplete(); /// the piece indexes: the move generator needs them
#ifdef PERPCHECK_DEBUG
    {
        auto rec = egtbFile->getIdx(board);
        if (rec.key != idx || rec.flipSide || board.isIncheck(getXSide(side))) {
            std::lock_guard<std::mutex> thelock(printMutex);
            std::cout << "PCDEBUG idx " << idx << " -> " << rec.key << " flip " << rec.flipSide << " side " << (int)side
                      << " attack " << attack << " xincheck " << board.isIncheck(getXSide(side)) << " " << board.getFen() << std::endl;
        }
    }
#endif

    auto xside = getXSide(side);
    Hist hist;
    auto& moves = c.moveBuf;
    moves.clear(); /// gen appends
    board.gen(moves, side);
    for (auto && move : moves) {
        board.make(move, hist);
        auto r = perpetual_check_probe(rcd, hist, attack);
        auto score = r.first;
        auto pawnForward = move.piece.type == static_cast<int>(PieceType::pawn) && abs(move.dest - move.from) == 9;

        if (attack) {
            if (score <= EGTB_SCORE_DRAW) {
                node.localFail = 1;
            } else if (r.second < 0) {
                /// a capture into a sub-endgame position lost for the checking side: not followed
            } else if (score == EGTB_SCORE_UNSET || EgtbFile::isPerpetualScore(score)) {
                if (pawnForward) {
                    node.localFail = 1;
                } else if (r.second < 0) {
                    node.unsupported = 1;
                } else {
                    c.children.push_back(r.second);
                }
            }
        } else {
            if (r.second < 0 && EgtbFile::isPerpetualScore(score)) {
                /// a capture into a sub-endgame position the checking side loses: an escape
                if (score < 0) {
                    node.localFail = 1;
                }
            } else if (score == EGTB_SCORE_UNSET || (EgtbFile::isPerpetualScore(score) && score < 0)) {
                if (!pawnForward) {
                    if (r.second < 0) {
                        node.unsupported = 1;
                    } else {
                        auto givesCheck = board.isIncheck(xside) ? 1 : 0;
                        c.children.push_back(r.second * 2 + givesCheck);
                    }
                }
            } else if (score < EGTB_SCORE_DRAW) {
                node.localFail = 1;
            }
        }
        board.takeBack(hist);
        if (node.localFail) {
            break;
        }
    }

    if (node.localFail) {
        c.children.resize(node.childFrom);
        node.unsupported = 0; /// it fails before any child is followed: nothing to hand back
    }
    node.childCnt = static_cast<u32>(c.children.size()) - node.childFrom;
    if (attack && !node.localFail && !node.unsupported && node.childCnt == 0) {
        /// no checking move at all: the old search returns an empty result (no line), a failure
        node.localFail = 1;
    }

    node.isAttack = attack ? 1 : 0;
    node.idx = idx;
    auto ni = static_cast<i32>(c.nodes.size());
    c.nodes.push_back(node);
    c.insert(key, ni);
    c.built++;
    if ((c.nodes.size() & 0xffff) == 0 && !rcd.perpSkipNow) {
        /// perpcheck.h, 12: this start's cache is too big; 13: all the caches together are, and this one
        /// is above its share
        auto b = c.report();
        auto overStart = b > PerpCheckCache::StartBytes;
        auto overTotal = !overStart && PerpCheckCache::TotalLimit > 0
            && PerpCheckCache::TotalBytes.load() > PerpCheckCache::TotalLimit && b > PerpCheckCache::fairShare();
        if (overStart || overTotal) {
            std::lock_guard<std::mutex> thelock(printMutex);
            std::cout << "PERPETUATION MEMORY: " << egtbFile->getName() << ", lap " << perpLap;
            if (overStart) {
                std::cout << ", a start's cache passed " << (PerpCheckCache::StartBytes >> 20) << " MB";
            } else {
                std::cout << ", all caches " << (PerpCheckCache::TotalBytes.load() >> 20) << " MB passed "
                          << (PerpCheckCache::TotalLimit >> 20) << " MB, this one " << (b >> 20) << " MB above its share "
                          << (PerpCheckCache::fairShare() >> 20) << " MB";
            }
            std::cout << " (" << c.nodes.size() << " positions): " << rcd.perpStartFen;
            if (perpSkip && rcd.perpCheckSearching) {
                std::cout << ", left out (-perpskip)" << std::endl;
                rcd.perpSkipNow = true;    /// unwinds at the next expanded node, then skipped() leaves the start out
            } else {
                std::cout << ", the run ends (exit 5)" << std::endl;
                std::cout.flush();
                std::_Exit(5);
            }
        }
    }
    return ni;
}

/// A remembered failure of node ni for this evasion_checking that holds on the current line: all its
/// dependencies are on the line. A failure with evasion_checking false holds for true too (true only
/// turns the line's end into a failure). The dependencies go to depScratch for the caller.
bool EgtbGenDb::pc_memo_fail(PerpCheckCache& c, i32 ni, bool ec)
{
    for (int e = ec ? 1 : 0; e >= 0; e--) {
        for (auto m = c.nodes[ni].memo[e]; m >= 0; m = c.memos[m].next) {
            auto& memo = c.memos[m];
            if (perpCheckLen > 0 && c.path.size() < memo.depth) {
                continue;   /// found with less room left than now: may not hold here
            }
            auto ok = true;
            for (u32 i = 0; i < memo.depCnt; i++) {
                if (!c.onPath(c.deps[memo.depFrom + i])) {
                    ok = false;
                    break;
                }
            }
            if (ok) {
                for (u32 i = 0; i < memo.depCnt; i++) {
                    c.depScratch.push_back(c.deps[memo.depFrom + i]);
                }
                c.memoHits++;
                return true;
            }
        }
    }
    return false;
}

/// The failure of node idx is returned: keep in depScratch[mark..] only the dependencies that are
/// still on the line above it (the node itself and its own sub-line are gone or will be pushed again
/// when it is visited again), without duplicates, and remember the failure with them.
void EgtbGenDb::pc_fail(PerpCheckCache& c, i32 ni, i64 idx, bool ec, size_t mark)
{
    auto w = mark;
    /// dedupe in O(n): each dependency is on the line, at its own depth
    if (c.depthMark.size() < c.path.size()) c.depthMark.resize(c.path.size() * 2, 0);
    if (++c.depthStamp == 0) { std::fill(c.depthMark.begin(), c.depthMark.end(), 0); c.depthStamp = 1; }
    for (auto i = mark; i < c.depScratch.size(); i++) {
        auto d = c.depScratch[i];
        if (d == idx || d == c.startIdx) {
            continue;
        }
        auto dp = c.pathDepth(d);
        if (dp < 0 || c.depthMark[dp] == c.depthStamp) {
            continue;
        }
        c.depthMark[dp] = c.depthStamp;
        c.depScratch[w++] = d;
    }
    c.depScratch.resize(w);

    auto cnt = static_cast<u32>(w - mark);
    c.memoStores++;
    auto& head = c.nodes[ni].memo[ec ? 1 : 0];
    /// the list of this node and evasion_checking (perpcheck.h, 11): find its oldest memo and the one before
    i32 last = -1, beforeLast = -1;
    int len = 0;
    for (auto m = head; m >= 0; m = c.memos[m].next) {
        beforeLast = last; last = m; len++;
    }
    if (len >= PerpCheckCache::MemoSlots && last >= 0) {
        /// full: the oldest one makes room, moved to the front
        if (beforeLast >= 0) {
            c.memos[beforeLast].next = -1;
            c.memos[last].next = head;
            head = last;
        }
        auto& memo = c.memos[last];
        memo.depth = static_cast<u32>(c.path.size());
        if (memo.depCap >= cnt) {
            memo.depCnt = cnt;
            std::copy(c.depScratch.begin() + mark, c.depScratch.end(), c.deps.begin() + memo.depFrom);
            return;
        }
        if (c.deps.size() + cnt <= PerpCheckCache::MaxDeps) {
            memo.depFrom = static_cast<u32>(c.deps.size());
            memo.depCnt = memo.depCap = cnt;
            c.deps.insert(c.deps.end(), c.depScratch.begin() + mark, c.depScratch.end());
            return;
        }
        /// no room for its dependencies: drop it (memos are optional), then the reset below
        head = c.memos[last].next;
    }
    if (c.deps.size() + cnt > PerpCheckCache::MaxDeps) {
        /// bounded memory: forget every memo (the search stays exact, only slower)
        for (auto && node : c.nodes) {
            node.memo[0] = node.memo[1] = -1;
        }
        c.memos.clear();
        c.deps.clear();
        c.memoResets++;
    }
    PerpCheckCache::Memo memo;
    memo.depFrom = static_cast<u32>(c.deps.size());
    memo.depCnt = memo.depCap = cnt;
    memo.depth = static_cast<u32>(c.path.size());
    auto& head2 = c.nodes[ni].memo[ec ? 1 : 0];   /// the reset may have cleared it
    memo.next = head2;
    c.deps.insert(c.deps.end(), c.depScratch.begin() + mark, c.depScratch.end());
    head2 = static_cast<i32>(c.memos.size());
    c.memos.push_back(memo);
}

/// A remembered success of node ni that holds on the current line (perpcheck.h, 7): none of its proof's
/// positions is on the line (and, with -perpchecklen, the line is not longer than when it was found).
/// A success with ec true also holds for ec false. Its proof goes to proofScratch for the caller.
bool EgtbGenDb::pc_memo_success(PerpCheckCache& c, i32 ni, bool ec)
{
    for (int e = 1; e >= (ec ? 1 : 0); e--) {
        auto m = c.nodes[ni].smemo[e];
        if (m < 0) continue;
        auto& sm = c.smemos[m];
        if (perpCheckLen > 0 && c.path.size() > sm.depth) continue;
        auto ok = true;
        for (u32 i = 0; i < sm.cnt; i++) {
            if (c.onPath(c.proofs[sm.from + i])) { ok = false; break; }
        }
        if (ok) {
            c.proofScratch.insert(c.proofScratch.end(), c.proofs.begin() + sm.from, c.proofs.begin() + sm.from + sm.cnt);
            c.smemoHits++;
            return true;
        }
    }
    return false;
}

/// Node ni succeeded (yes/no pass) with its proof in proofScratch[mark..]: dedupe it, store it when small
void EgtbGenDb::pc_success(PerpCheckCache& c, i32 ni, bool ec, size_t mark)
{
    auto w = mark;
    auto unknown = false;
    auto self = c.nodes[ni].idx;
    for (auto i = mark; i < c.proofScratch.size(); i++) {
        auto d = c.proofScratch[i];
        if (d == -2) { unknown = true; continue; }
        if (d == self || d == c.startIdx) continue;
        auto dup = false;
        for (auto j = mark; j < w; j++) if (c.proofScratch[j] == d) { dup = true; break; }
        if (!dup) c.proofScratch[w++] = d;
        if (w - mark > PerpCheckCache::MaxProof) { unknown = true; break; }
    }
    if (unknown) {
        c.proofScratch.resize(mark);
        c.proofScratch.push_back(-2);
        return;
    }
    c.proofScratch.resize(w);
    auto cnt = static_cast<u32>(w - mark);
    c.smemoStores++;
    auto slot = c.nodes[ni].smemo[ec ? 1 : 0];
    if (slot >= 0 && c.smemos[slot].cap >= cnt) {
        auto& sm = c.smemos[slot];
        sm.cnt = cnt; sm.depth = static_cast<u32>(c.path.size());
        std::copy(c.proofScratch.begin() + mark, c.proofScratch.end(), c.proofs.begin() + sm.from);
        return;
    }
    if (c.proofs.size() + cnt > PerpCheckCache::MaxDeps) {
        for (auto && node : c.nodes) node.smemo[0] = node.smemo[1] = -1;
        c.smemos.clear(); c.proofs.clear();
        c.memoResets++;
    }
    PerpCheckCache::SMemo sm;
    sm.from = static_cast<u32>(c.proofs.size());
    sm.cnt = sm.cap = cnt;
    sm.depth = static_cast<u32>(c.path.size());
    c.proofs.insert(c.proofs.end(), c.proofScratch.begin() + mark, c.proofScratch.end());
    c.nodes[ni].smemo[ec ? 1 : 0] = static_cast<i32>(c.smemos.size());
    c.smemos.push_back(sm);
}

/// The attractor of the start (perpcheck.h, 5). States: node * 2 + evasion_checking, reached from
/// (start, 1) by the moves the search follows (children). Every success of the search is a finite
/// tree whose lines all end back at the start, with each attack state having all its children in the
/// tree and each evasion state one: so a state of a success is in the least fixpoint below, whatever the
/// line. A state outside it fails on every line.
///   attack state in:  no local failure, a child at least, the start as a child only if !ec, all its
///                     other children in
///   evasion state in: no local failure, one child (not the start) in
void EgtbGenDb::pc_attractor(EgtbGenThreadRecord& rcd, Side startSide)
{
    if (!PerpCheckCache::AttractorForward) {
        pc_attractor_backward(rcd, startSide);
        return;
    }
    auto& c = *rcd.perpCheck;
    c.attrBackward = false;
    auto attrT0 = GenLib::now();
    auto xs = getXSide(startSide);
    auto s0 = pc_node(rcd, c.startIdx, startSide, false);

    std::vector<u8> seen;
    std::vector<i32> states, edgeFrom, edgeTo;
    auto visit = [&](i32 st) {
        if ((size_t)st >= seen.size()) seen.resize(std::max<size_t>(st + 1, seen.size() * 2), 0);
        if (!seen[st]) { seen[st] = 1; states.push_back(st); }
    };
    visit(s0 * 2 + 1);

    for (size_t q = 0; q < states.size(); q++) {
        auto st = states[q];
        auto ni = st >> 1; auto ec = st & 1;
        auto node = c.nodes[ni]; /// a copy: pc_node may grow the vector
        if (node.localFail) {
            continue;
        }
        for (u32 i = 0; i < node.childCnt; i++) {
            auto v = c.children[node.childFrom + i];
            i32 t;
            if (node.isAttack) {
                if (v == c.startIdx) continue;   /// the line's end, no state
                t = pc_node(rcd, v, startSide, false) * 2 + ec;
            } else {
                auto a = v >> 1;
                if (a == c.startIdx) continue;   /// always skipped by the search
                t = pc_node(rcd, a, xs, true) * 2 + (ec && (v & 1));
            }
            edgeFrom.push_back(st); edgeTo.push_back(t);
            visit(t);
        }
    }

    auto n = c.nodes.size() * 2;
    seen.resize(n, 0);
    /// predecessors (CSR) and, for attack states, how many children are not in yet
    std::vector<i32> predStart(n + 1, 0), preds(edgeFrom.size()), need(n, 0);
    for (size_t i = 0; i < edgeTo.size(); i++) { predStart[edgeTo[i] + 1]++; need[edgeFrom[i]]++; }
    for (size_t i = 0; i < n; i++) predStart[i + 1] += predStart[i];
    {
        auto pos = predStart;
        for (size_t i = 0; i < edgeTo.size(); i++) preds[pos[edgeTo[i]]++] = edgeFrom[i];
    }

    c.attrRank.assign(n, 0x7fffffff);
    c.attrDist.assign(n, 255);       /// a state's layer (perpcheck.h, 10): set when it joins
    c.inAttr.assign(n, 0);           /// 0: not reached from the start, 2: reached, out, 1: in
    for (auto st : states) c.inAttr[st] = 2;
    std::vector<u8> eligible(n, 0);
    std::vector<i32> queue;
    for (auto st : states) {
        auto& node = c.nodes[st >> 1];
        auto ec = st & 1;
        if (node.localFail) continue;
        if (node.isAttack) {
            auto hasStart = false;
            for (u32 i = 0; i < node.childCnt; i++) {
                if (c.children[node.childFrom + i] == c.startIdx) hasStart = true;
            }
            if (hasStart && ec) continue;         /// back at the start while checked all along: fails
            eligible[st] = 1;
            if (need[st] == 0) { c.inAttr[st] = 1; c.attrDist[st] = 0; queue.push_back(st); }
        } else {
            eligible[st] = 1;
            /// a capture the old search follows with idx -1 (unsupported): it may succeed there
            if (node.unsupported) { c.inAttr[st] = 1; c.attrDist[st] = 0; queue.push_back(st); }
        }
    }
    for (size_t q = 0; q < queue.size(); q++) {
        auto st = queue[q];
        c.attrRank[st] = static_cast<i32>(q);
        /// FIFO: the layers along the queue never go down, so the child that makes an attack state join is
        /// its farthest one and the first child of an evasion state its nearest (perpcheck.h, 10)
        auto next = static_cast<u8>(std::min(255, c.attrDist[st] + 1));
        for (auto i = predStart[st]; i < predStart[st + 1]; i++) {
            auto p = preds[i];
            if (c.inAttr[p] == 1 || !eligible[p]) continue;
            if (c.nodes[p >> 1].isAttack) {
                if (--need[p] > 0) continue;
            }
            c.inAttr[p] = 1;
            c.attrDist[p] = next;
            queue.push_back(p);
        }
    }

    /// the attractor's positions and the moves between them (both ec merged: a superset is safe), for
    /// the reach bitsets of the pass 2 shortcut
    c.lNodes.clear(); c.lEdges.clear();
    {
        std::vector<u8> isL(c.nodes.size(), 0);
        for (auto st : queue) {
            auto ni = st >> 1;
            if (!isL[ni]) { isL[ni] = 1; c.lNodes.push_back(ni); }
        }
        for (size_t i = 0; i < edgeFrom.size(); i++) {
            if (c.inAttr[edgeFrom[i]] == 1 && c.inAttr[edgeTo[i]] == 1) {
                c.lEdges.push_back(std::make_pair(edgeFrom[i] >> 1, edgeTo[i] >> 1));
            }
        }
    }
    pc_reach(c, nullptr);

    c.attrNodes = c.nodes.size();
    c.attrStates = states.size();
    c.attrIn = queue.size();
    c.attractorDone = true;
    rcd.perpAttrCnt++; rcd.perpAttrStates += static_cast<i64>(states.size()); rcd.perpAttrMs += GenLib::now() - attrT0;
}

/// The reach bitsets (perpcheck.h, 6) over the attractor's positions, only those with keep[ni] set when
/// keep is given (pc_refine: the ones that can succeed at all). Then what is logged already.
void EgtbGenDb::pc_reach(PerpCheckCache& c, const std::vector<u8>* keep)
{
    c.lIndex.assign(c.nodes.size(), -1);
    if (c.lNodes.size() > PerpCheckCache::MaxReach) {
        /// the bitsets cost (positions)^2 / 64 words: too big, no shortcut (exact either way, only slower)
        c.lWords = 0; c.reach.clear(); c.loggedBits.clear();
        return;
    }
    i32 cnt = 0;
    for (auto ni : c.lNodes) {
        if (!keep || (*keep)[ni]) c.lIndex[ni] = cnt++;
    }
    c.lWords = (static_cast<size_t>(cnt) + 63) / 64;
    c.reach.assign(static_cast<size_t>(cnt) * c.lWords, 0);
    c.loggedBits.assign(c.lWords, 0);
    for (i32 k = 0; k < cnt; k++) {
        c.reach[(size_t)k * c.lWords + (k >> 6)] |= u64(1) << (k & 63);
    }
    std::vector<std::vector<i32>> succ(cnt);
    for (auto && e : c.lEdges) {
        auto a = c.lIndex[e.first], b = c.lIndex[e.second];
        if (a >= 0 && b >= 0) succ[a].push_back(b);
    }
    for (auto changed = true; changed; ) {
        changed = false;
        for (auto k = cnt; k-- > 0; ) {
            auto r = &c.reach[(size_t)k * c.lWords];
            for (auto b : succ[k]) {
                auto rb = &c.reach[(size_t)b * c.lWords];
                for (size_t w = 0; w < c.lWords; w++) {
                    auto x = r[w] | rb[w];
                    if (x != r[w]) { r[w] = x; changed = true; }
                }
            }
        }
    }
    for (auto ni : c.log) {
        if ((size_t)ni < c.lIndex.size() && c.lIndex[ni] >= 0) {
            auto k = c.lIndex[ni];
            c.loggedBits[k >> 6] |= u64(1) << (k & 63);
        }
    }
}

/// Before pass 2 (the line holds only the start): which attractor positions can succeed at all? Each is
/// asked the yes/no question on the most permissive line (the start and itself, ec false): adding
/// positions to a line or making ec true only removes successes. One that fails there is never logged,
/// so it leaves the reach bitsets and the shortcut fires more often. Exact.
void EgtbGenDb::pc_refine(EgtbGenThreadRecord& rcd)
{
    auto& c = *rcd.perpCheck;
    if (c.lNodes.size() > PerpCheckCache::MaxReach) {
        return;
    }
    std::vector<u8> keep(c.nodes.size(), 0);
    auto xs = getXSide(c.startSide);
    auto lNodes = c.lNodes; /// a copy: the searches below may add nodes
    for (auto ni : lNodes) {
        auto idx = c.nodes[ni].idx;
        if (idx == c.startIdx) { keep[ni] = 1; continue; }
        auto attack = c.nodes[ni].isAttack != 0;
        auto dm = c.depScratch.size(), pm = c.proofScratch.size();
        c.pushPath(idx);
        auto r = attack ? pc_attack(rcd, idx, xs, false, false, 2) : pc_evasion(rcd, idx, c.startSide, false, false, 2);
        c.popPath();
        c.depScratch.resize(dm); c.proofScratch.resize(pm);
        if (c.fallback) return;
        if (r) keep[ni] = 1; else c.refineOut++;
    }
    keep.resize(c.nodes.size(), 0);
    pc_reach(c, &keep);
}

/// The same least fixpoint as pc_attractor, made backward from the start: retro moves
/// (gen_backward_quiet, as the propagation uses) from each state that joins, so only the attractor and the
/// states next to it are touched, not everything reachable from the start. Every edge found backward is
/// checked against the forward children cache (the child must be in the parent's list, with its "gives
/// check" bit), so the edges are exactly the search's. The fixpoint does not need reachability: a success
/// of the search is a finite tree whose states all satisfy the rules, whatever the graph around them.
void EgtbGenDb::pc_attractor_backward(EgtbGenThreadRecord& rcd, Side startSide)
{
    auto& c = *rcd.perpCheck;
    auto attrT0 = GenLib::now();
    auto xs = getXSide(startSide);
    auto& board = *rcd.board2;
    c.attrBackward = true;

    std::vector<i32> need;          /// per attack state: children (not the start) not in yet; -1 unknown, -2 never
    std::vector<i32> queue;
    c.inAttr.assign(c.nodes.size() * 2 + 2, 0);
    c.attrRank.assign(c.nodes.size() * 2 + 2, 0x7fffffff);
    c.attrDist.assign(c.nodes.size() * 2 + 2, 255);
    auto ensure = [&](size_t st) {
        if (st >= c.inAttr.size()) {
            auto n = std::max(st + 1, c.inAttr.size() * 2);
            c.inAttr.resize(n, 0);
            c.attrRank.resize(n, 0x7fffffff);
            c.attrDist.resize(n, 255);
        }
        if (st >= need.size()) need.resize(std::max(st + 1, need.size() * 2 + 64), -1);
    };
    /// dist: the state's layer (perpcheck.h, 10). FIFO: the layers along the queue never go down, so the
    /// child that makes an attack state join is its farthest one and the first child of an evasion state
    /// its nearest: 1 + the layer of the state being processed
    auto join = [&](i32 st, int dist) {
        ensure(st);
        if (c.inAttr[st] == 1) return;
        c.inAttr[st] = 1;
        c.attrRank[st] = static_cast<i32>(queue.size());
        c.attrDist[st] = static_cast<u8>(std::min(255, dist));
        queue.push_back(st);
    };
    i64 touched = 0;
    /// the predecessors of idx: the positions before a quiet move of mover (other not in check there)
    std::vector<i64> predIdx;
    auto preds = [&](i64 idx, Side mover, Side other) {
        predIdx.clear();
        auto ok = egtbFile->setupBoard(board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
        board._setFenComplete();
        Hist hist;
        auto moves = board.gen_backward_quiet(mover);
        for (auto && move : moves) {
            board.make(move, hist);
            if (!board.isIncheck(other) && board.isValid()) {
                auto k = egtbFile->getIdx(board).key;
                if (k >= 0) predIdx.push_back(k);
            }
            board.takeBack(hist);
        }
    };
    /// attack state (ai, ec) loses one child that is not in yet; joins when none is left
    auto attackChildIn = [&](i32 ai, int ec, int dist) {
        auto st = ai * 2 + ec;
        ensure(st);
        if (c.inAttr[st] == 1 || need[st] == -2) return;
        if (need[st] == -1) {
            auto& n = c.nodes[ai];
            if (n.localFail) { need[st] = -2; return; }
            i32 cnt = 0;
            auto hasStart = false;
            for (u32 i = 0; i < n.childCnt; i++) {
                if (c.children[n.childFrom + i] == c.startIdx) hasStart = true; else cnt++;
            }
            if (hasStart && ec) { need[st] = -2; return; }   /// back at the start while checked all along
            need[st] = cnt + (n.unsupported ? 0 : 0);
        }
        if (--need[st] <= 0) join(st, dist);
    };
    auto childOf = [&](i32 parent, i64 childIdx, bool evasionParent, int& gc) {
        auto& n = c.nodes[parent];
        for (u32 i = 0; i < n.childCnt; i++) {
            auto v = c.children[n.childFrom + i];
            if (evasionParent) {
                if ((v >> 1) == childIdx) { gc = static_cast<int>(v & 1); return true; }
            } else if (v == childIdx) {
                return true;
            }
        }
        return false;
    };

    /// the attack states with the start as a child (the line's end): they join with ec 0 when the start is
    /// their only child, else wait for their other children
    preds(c.startIdx, xs, startSide);
    auto first = predIdx;
    for (auto a : first) {
        auto ai = pc_node(rcd, a, xs, true);
        touched++;
        int gc;
        if (c.nodes[ai].localFail || !childOf(ai, c.startIdx, false, gc)) continue;
        auto st = ai * 2;
        ensure(st);
        if (need[st] == -1) {
            auto& n = c.nodes[ai];
            i32 cnt = 0;
            for (u32 i = 0; i < n.childCnt; i++) if (c.children[n.childFrom + i] != c.startIdx) cnt++;
            need[st] = cnt;
        }
        if (need[st] == 0) join(st, 0);
    }
    /// unsupported (a capture followed with idx -1 by the old search; cannot happen since §5): treat as in
    for (size_t ni = 0; ni < c.nodes.size(); ni++) {
        if (c.nodes[ni].unsupported && !c.nodes[ni].isAttack && !c.nodes[ni].localFail) {
            join(static_cast<i32>(ni) * 2, 0); join(static_cast<i32>(ni) * 2 + 1, 0);
        }
    }

    for (size_t q = 0; q < queue.size(); q++) {
        if (rcd.perpSkipNow) {
            break;      /// the start is being left out (memory, perpcheck.h 12): its result is dropped anyway
        }
        auto st = queue[q];
        auto ni = st >> 1;
        auto ec = st & 1;
        auto idx = c.nodes[ni].idx;
        auto next = c.attrDist[st] + 1;
        if (c.nodes[ni].isAttack) {
            if (idx == c.startIdx) continue;     /// an evasion never follows a move to the start's index
            /// evasion parents: the side in check moved into this attack position
            preds(idx, startSide, xs);
            auto ps = predIdx;
            for (auto e : ps) {
                auto ei = pc_node(rcd, e, startSide, false);
                touched++;
                int gc = 0;
                if (c.nodes[ei].localFail || !childOf(ei, idx, true, gc)) continue;
                for (int ecE = 0; ecE < 2; ecE++) {
                    if (((ecE && gc) ? 1 : 0) == ec) join(ei * 2 + ecE, next);
                }
            }
        } else {
            if (idx == c.startIdx) continue;     /// for an attack parent the start is the line's end, not a child
            /// attack parents: the checking side moved into this evasion position
            preds(idx, xs, startSide);
            auto ps = predIdx;
            for (auto a : ps) {
                auto ai = pc_node(rcd, a, xs, true);
                touched++;
                int gc;
                if (c.nodes[ai].localFail || !childOf(ai, idx, false, gc)) continue;
                attackChildIn(ai, ec, next);
            }
        }
    }

    /// the attractor's positions and the moves between them, for the reach bitsets (pc_reach)
    c.lNodes.clear(); c.lEdges.clear();
    {
        std::vector<u8> isL(c.nodes.size(), 0);
        for (auto st : queue) {
            auto ni = st >> 1;
            if (!isL[ni]) { isL[ni] = 1; c.lNodes.push_back(ni); }
        }
        for (auto st : queue) {
            auto ni = st >> 1;
            auto ec = st & 1;
            auto& n = c.nodes[ni];
            for (u32 i = 0; i < n.childCnt; i++) {
                auto v = c.children[n.childFrom + i];
                i32 ci; size_t cst;
                if (n.isAttack) {
                    if (v == c.startIdx) continue;
                    ci = c.find(v * 2 + static_cast<int>(startSide));
                    if (ci < 0) continue;
                    cst = static_cast<size_t>(ci) * 2 + ec;
                } else {
                    if ((v >> 1) == c.startIdx) continue;
                    ci = c.find((v >> 1) * 2 + static_cast<int>(xs));
                    if (ci < 0) continue;
                    cst = static_cast<size_t>(ci) * 2 + ((ec && (v & 1)) ? 1 : 0);
                }
                if (cst < c.inAttr.size() && c.inAttr[cst] == 1) c.lEdges.push_back(std::make_pair(ni, ci));
            }
        }
    }
    pc_reach(c, nullptr);

    c.attrNodes = c.nodes.size();
    c.attrStates = touched;
    c.attrIn = static_cast<i64>(queue.size());
    c.attractorDone = true;
    rcd.perpAttrCnt++; rcd.perpAttrStates += touched; rcd.perpAttrMs += GenLib::now() - attrT0;
}

/// A state outside the attractor fails on every line
bool EgtbGenDb::pc_attr_cut(PerpCheckCache& c, i32 ni, bool ec)
{
    if (!c.attractorDone) {
        return false;
    }
    if (c.attrBackward) {
        /// the backward attractor is the whole least fixpoint: every state of it was built while making it,
        /// so a state not marked in (a node made later included) is out
        auto st = static_cast<size_t>(ni) * 2 + (ec ? 1 : 0);
        if (st < c.inAttr.size() && c.inAttr[st] == 1) {
            return false;
        }
        c.attrCuts++;
        return true;
    }
    if ((size_t)ni >= c.attrNodes) {
        return false;
    }
    auto a = c.inAttr[ni * 2 + (ec ? 1 : 0)];
    if (a != 2) {
        if (a == 0) c.attrUnseen++; /// must not happen: every state the search visits is reached
        return false;
    }
    c.attrCuts++;
    return true;
}

/// The depth-aware cut (perpcheck.h, 10): state (ni, ec) entered with d positions on the line (itself
/// included) cannot get back to the start within the line limit, on any line. Only a state in the attractor
/// has its layer; one outside is cut by pc_attr_cut anyway. Needs no dependency: a failure from it holds on
/// every line at least that long, which is what the failure memo's depth already says
bool EgtbGenDb::pc_depth_cut(PerpCheckCache& c, i32 ni, bool ec, size_t d)
{
    if (!PerpCheckCache::DepthCut || perpCheckLen <= 0 || !c.attractorDone) {
        return false;
    }
    auto st = static_cast<size_t>(ni) * 2 + (ec ? 1 : 0);
    if (st >= c.attrDist.size() || st >= c.inAttr.size() || c.inAttr[st] != 1) {
        return false;
    }
    if (static_cast<i64>(d) + c.attrDist[st] >= perpCheckLen) {
        c.depthCuts++;
        return true;
    }
    return false;
}

/// The exact pass 2 has expanded more than Pass2Budget nodes, its yes/no questions included (perpcheck.h, 9):
/// stop it, the start is collected again in the first-proof mode. Every caller returns at once on pass2Abort,
/// before any memo is written, so an aborted question never leaves a wrong failure behind
static inline bool pc_pass2_over(PerpCheckCache& c)
{
    if (c.pass2Count && ++c.pass2Nodes > PerpCheckCache::Pass2Budget) {
        c.pass2Abort = true;
        return true;
    }
    return false;
}

/// The checking side (side) to move at idx. True: every checking move keeps the perpetual (old:
/// a non-empty result). collect: also log the positions of the lines (pass 2)
bool EgtbGenDb::pc_attack(EgtbGenThreadRecord& rcd, i64 idx, Side side, bool ec, bool collect, int depth)
{
    auto& c = *rcd.perpCheck;
    if (!c.attractorDone && ++c.searched > PerpCheckCache::AttractorAfter) {
        pc_attractor(rcd, c.startSide);
        if (c.fallback || c.pass2Abort) {
            return false;
        }
    }
    auto ni = pc_node(rcd, idx, side, true);
    {
        auto& node = c.nodes[ni];
        if (node.localFail) {
            return false;
        }
    }
    if (pc_attr_cut(c, ni, ec) || pc_depth_cut(c, ni, ec, c.path.size())) {
        return false;
    }
    if (perpCheckLen > 0 && (i64)c.path.size() >= perpCheckLen) {
        return false;   /// -perpchecklen: the line is full (the old search: empty result at entry)
    }
    if (pc_memo_fail(c, ni, ec)) {
        return false;
    }
    if (collect && c.reachLogged(ni)) {
        /// pass 2: nothing new can be logged below (perpcheck.h, 6): the yes/no answer is enough
        c.shortcuts++;
        auto pm = c.proofScratch.size();
        auto r = pc_attack(rcd, idx, side, ec, false, depth);
        c.proofScratch.resize(pm);
        return r;
    }
    if (!collect && pc_memo_success(c, ni, ec)) {
        return true;
    }
    if (collect) {
        /// pass 2: only a node that succeeds can add positions (a failure drops what was logged below
        /// it): ask the memoized yes/no question first, collect only below a success
        auto pm = c.proofScratch.size();
        auto b = pc_attack(rcd, idx, side, ec, false, depth);
        c.proofScratch.resize(pm);
        if (!b || c.fallback) {
            return false;
        }
        if (c.s2b && c.isLogged(ni)) {
            return true;    /// first-proof mode: its proof is logged already
        }
    }
    if (pc_pass2_over(c)) {
        return false;
    }
    /// -perplimit / -perpfen count the nodes expanded here, not the ones cut or answered by a memo at entry
    perpetuation_count(rcd, depth);
    if (rcd.perpSkipNow) {
        c.pass2Abort = true;   /// -perpskip: unwind (every caller returns on pass2Abort before writing a memo)
        return false;
    }
    auto pmark = c.proofScratch.size();

    auto mark = c.depScratch.size();
    auto logMark = c.log.size();
    auto from = c.nodes[ni].childFrom, cnt = c.nodes[ni].childCnt;
    auto xside = getXSide(side);

    /// the line's end and the repetitions first, as the old search does in its first loop
    for (u32 i = 0; i < cnt; i++) {
        auto e = c.children[from + i];
        if (e == c.startIdx) {
            if (ec) {          /// back at the start, but the side in check checked all along
                pc_fail(c, ni, idx, ec, mark);
                return false;
            }
        } else if (c.onPath(e)) {   /// a repetition of another position of the line
            c.depScratch.push_back(e);
            pc_fail(c, ni, idx, ec, mark);
            return false;
        }
    }

    /// every child must hold: look for a cheap failure first (the order of the children does not change
    /// the answer of an "all"): one that fails whatever the line, or a remembered failure
    for (u32 i = 0; i < cnt; i++) {
        auto e = c.children[from + i];
        if (e == c.startIdx) {
            continue;
        }
        auto ci = pc_node(rcd, e, xside, false);
        if (c.nodes[ci].localFail || pc_attr_cut(c, ci, ec) || pc_depth_cut(c, ci, ec, c.path.size() + 1)) {
            pc_fail(c, ni, idx, ec, mark);
            return false;
        }
        c.pushPath(e);  /// the child's dependencies are checked with it on the line, as when visited
        auto m = pc_memo_fail(c, ci, ec);
        c.popPath();
        if (m) {
            pc_fail(c, ni, idx, ec, mark);
            return false;
        }
    }

    for (u32 i = 0; i < cnt; i++) {
        auto e = c.children[from + i];
        if (e == c.startIdx) {
            continue;
        }
        c.pushPath(e);
        auto r = pc_evasion(rcd, e, xside, ec, collect, depth + 1);
        c.popPath();
        if (c.fallback || c.pass2Abort) {
            return false;
        }
        if (!r) {
            c.logTruncate(logMark);
            c.proofScratch.resize(pmark);
            pc_fail(c, ni, idx, ec, mark);
            return false;
        }
        if (!collect) {
            c.proofScratch.push_back(e);
        }
    }

    if (c.nodes[ni].unsupported) {
        /// all the other children hold: the answer depends on the capture the old search follows with
        /// idx -1. Hand the start back (a failing child above would have decided without it)
        c.fallback = true; c.fallbackWhy = "attack, all other children hold";
        return false;
    }
    c.depScratch.resize(mark);
    if (collect) {
        c.logPush(ni);
    } else {
        pc_success(c, ni, ec, pmark);
    }
    return true;
}

/// The side in check (side) to move at idx. True: some evasion leads into a perpetual (old: a
/// non-empty result) and none escapes to a win
bool EgtbGenDb::pc_evasion(EgtbGenThreadRecord& rcd, i64 idx, Side side, bool ec, bool collect, int depth)
{
    auto& c = *rcd.perpCheck;
    if (!c.attractorDone && ++c.searched > PerpCheckCache::AttractorAfter) {
        pc_attractor(rcd, c.startSide);
        if (c.fallback || c.pass2Abort) {
            return false;
        }
    }
    auto ni = pc_node(rcd, idx, side, false);
    {
        auto& node = c.nodes[ni];
        if (node.unsupported && collect && !node.localFail) {
            /// pass 2 would need the positions of the old search's idx -1 lines: hand the start back
            c.fallback = true; c.fallbackWhy = "evasion in pass 2";
            return false;
        }
        if (node.localFail) {
            return false;
        }
    }
    if (pc_attr_cut(c, ni, ec) || pc_depth_cut(c, ni, ec, c.path.size())) {
        return false;
    }
    if (pc_memo_fail(c, ni, ec)) {
        return false;
    }
    if (collect && c.reachLogged(ni)) {
        /// pass 2: nothing new can be logged below (perpcheck.h, 6): the yes/no answer is enough
        c.shortcuts++;
        auto pm = c.proofScratch.size();
        auto r = pc_evasion(rcd, idx, side, ec, false, depth);
        c.proofScratch.resize(pm);
        return r;
    }
    if (!collect && pc_memo_success(c, ni, ec)) {
        return true;
    }
    if (collect) {
        /// pass 2: only a node that succeeds can add positions (a failure drops what was logged below
        /// it): ask the memoized yes/no question first, collect only below a success
        auto pm = c.proofScratch.size();
        auto b = pc_evasion(rcd, idx, side, ec, false, depth);
        c.proofScratch.resize(pm);
        if (!b || c.fallback) {
            return false;
        }
        if (c.s2b && c.isLogged(ni)) {
            return true;    /// first-proof mode: its proof is logged already
        }
    }
    if (pc_pass2_over(c)) {
        return false;
    }
    /// -perplimit / -perpfen count the nodes expanded here, not the ones cut or answered by a memo at entry
    perpetuation_count(rcd, depth);
    if (rcd.perpSkipNow) {
        c.pass2Abort = true;   /// -perpskip: unwind (every caller returns on pass2Abort before writing a memo)
        return false;
    }
    auto pmark = c.proofScratch.size();

    auto mark = c.depScratch.size();
    auto from = c.nodes[ni].childFrom, cnt = c.nodes[ni].childCnt;
    auto xside = getXSide(side);
    auto any = false;

    /// pass 1 with the attractor: try the evasions closest to the start first (an "any": the order does
    /// not change the answer). Pass 2 visits them all, in move order
    auto ordered = (!collect || c.s2b) && c.attractorDone && cnt > 1;
    size_t orderMark = c.orderBuf.size();
    if (ordered) {
        for (u32 i = 0; i < cnt; i++) {
            auto v = c.children[from + i];
            auto a = v >> 1;
            i32 rank = 0x7fffffff;
            if (a != c.startIdx) {
                auto ci = c.find(a * 2 + static_cast<int>(xside));
                if (ci >= 0 && (size_t)ci < c.attrNodes) {
                    rank = c.attrRank[ci * 2 + ((ec && (v & 1)) ? 1 : 0)];
                }
            }
            c.orderBuf.push_back(std::make_pair(rank, i));
        }
        std::sort(c.orderBuf.begin() + orderMark, c.orderBuf.end());
    }
    for (u32 k = 0; k < cnt; k++) {
        auto i = ordered ? c.orderBuf[orderMark + k].second : k;
        auto v = c.children[from + i];
        auto a = v >> 1;
        auto givesCheck = (v & 1) != 0;
        if (a == c.startIdx) {      /// on the line from the start: always skipped, not a dependency
            continue;
        }
        if (c.onPath(a)) {          /// skipped because it is on the line: a dependency
            c.depScratch.push_back(a);
            continue;
        }
        c.pushPath(a);
        auto r = pc_attack(rcd, a, xside, ec && givesCheck, collect, depth + 1);
        c.popPath();
        if (c.fallback || c.pass2Abort) {
            return false;
        }
        if (r) {
            any = true;
            if (!collect) {
                c.proofScratch.push_back(a);
                break;
            }
            if (c.s2b) {
                break;      /// first-proof mode: one evasion is enough
            }
        }
    }
    c.orderBuf.resize(orderMark);

    if (any) {
        c.depScratch.resize(mark);
        if (collect) {
            c.logPush(ni);
        } else {
            pc_success(c, ni, ec, pmark);
        }
        return true;
    }
    if (c.nodes[ni].unsupported) {
        /// no other child holds: the answer depends on the capture the old search follows with idx -1
        c.fallback = true; c.fallbackWhy = "evasion, no other child holds";
        return false;
    }
    pc_fail(c, ni, idx, ec, mark);
    return false;
}

/// Same result as perpetual_check_evasion(rcd, idx, side, idx, {idx: 0}, 1, true), as a set of
/// one-position maps (perpetuation_fill only needs the positions and their sides). The board is set up
/// at idx again at the end (the chase search that may follow starts from it).
std::vector<std::map<i64, Side>> EgtbGenDb::perpetual_check_search(EgtbGenThreadRecord& rcd, i64 idx, Side side)
{
    auto old = [&]() {
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
        rcd.board->_setFenComplete();
        std::unordered_map<i64, int> idxplyMap { { idx, 0 } };
        return perpetual_check_evasion(rcd, idx, side, idx, idxplyMap, 1, true);
    };

    if (perpCheckMode == PERPCHECK_OLD) {
        return old();
    }

    if (!rcd.perpCheck) {
        rcd.perpCheck = std::make_unique<PerpCheckCache>();
    }
    auto& c = *rcd.perpCheck;
    c.clear();
    c.startIdx = idx;
    c.startSide = side;
    c.pushPath(idx);
    c.pass2Abort = false; c.pass2Count = false; c.s2b = false;

    /// -perpskip: a start past -perplimit is unwound (perpetuation_count sets perpSkipNow, the nodes return
    /// through pass2Abort) and left out: an empty result, as "no perpetual check" for this start
    rcd.perpSkipNow = false;
    rcd.perpCheckSearching = perpSkip;
    auto skipped = [&]() {
        rcd.perpCheckSearching = false;
        if (!rcd.perpSkipNow) return false;
        rcd.perpSkipNow = false;
        c.pass2Abort = false; c.pass2Count = false; c.s2b = false;
        c.logTruncate(0); c.depScratch.clear(); c.proofScratch.clear();
        rcd.perpSkips++;
        auto ok = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok); (void)ok;
        rcd.board->_setFenComplete();
        std::lock_guard<std::mutex> thelock(printMutex);
        std::cout << "PERPETUATION SKIPPED: " << egtbFile->getName() << ", lap " << perpLap << ", a start passed "
                  << perpNodeLimit << " nodes: " << rcd.perpStartFen << " (pass " << c.pass << ")" << std::endl;
        return true;
    };

    c.pass = 1;
    auto ok = pc_evasion(rcd, idx, side, true, false, 1);
    if (skipped()) {
        return {};
    }
    rcd.perpCheckSearching = perpSkip;
    if (ok && !c.fallback) {
        c.pass = 2;
        c.logTruncate(0); c.depScratch.clear();
        if (c.attractorDone) {
            pc_refine(rcd);
            if (skipped()) {
                return {};
            }
            rcd.perpCheckSearching = perpSkip;
        }
        c.pass2Nodes = 0; c.pass2Abort = false; c.s2b = false;
        c.pass2Count = true;
        auto ok2 = pc_evasion(rcd, idx, side, true, true, 1);
        c.pass2Count = false;
        if (skipped()) {
            return {};
        }
        rcd.perpCheckSearching = perpSkip;
        if (c.pass2Abort && !c.fallback) {
            /// too many lines to collect: the first-proof mode (perpcheck.h, 9)
            c.pass2Abort = false;
            c.s2b = true;
            c.s2bStarts++;
            c.logTruncate(0); c.depScratch.clear();
            ok2 = pc_evasion(rcd, idx, side, true, true, 1);
            c.s2b = false;
            if (skipped()) {
                return {};
            }
        }
        assert(ok2 || c.fallback); (void)ok2;
    }
    rcd.perpCheckSearching = false;   /// the old search below cannot be unwound: past the limit it ends the run

    std::vector<std::map<i64, Side>> rVec;
    if (c.fallback) {
        c.fallbacks++;
        return old();
    }

    auto ok3 = egtbFile->setupBoard(*rcd.board, idx, FlipMode::none, Side::white); assert(ok3); (void)ok3;
    rcd.board->_setFenComplete();

    if (ok) {
        auto xs = getXSide(side);
        for (auto ni : c.log) {
            std::map<i64, Side> m;
            m[c.nodes[ni].idx] = c.nodes[ni].isAttack ? xs : side;
            rVec.push_back(m);
        }
    }

    if (perpCheckMode == PERPCHECK_CMP) {
        auto oldVec = old();
        std::set<std::pair<i64, int>> a, b;
        for (auto && m : rVec) for (auto && p : m) a.insert(std::make_pair(p.first, static_cast<int>(p.second)));
        for (auto && m : oldVec) for (auto && p : m) b.insert(std::make_pair(p.first, static_cast<int>(p.second)));
        perpCmpStarts++;
        if (a != b) {
            perpCmpDiffs++;
            std::lock_guard<std::mutex> thelock(printMutex);
            std::cout << "PERPCHECK DIFF: " << egtbFile->getName() << ", lap " << perpLap << ", idx " << idx
                      << ", side " << static_cast<int>(side) << ", " << rcd.board->getFen()
                      << ": fast " << a.size() << " positions, old " << b.size() << std::endl;
        }
        return oldVec;
    }
    return rVec;
}

#endif /// _FELICITY_XQ_
