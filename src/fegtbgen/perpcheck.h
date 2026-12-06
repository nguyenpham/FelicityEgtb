/**
 This file is part of Felicity Egtb, distributed under MIT license.

 Copyright (c) 2019-2026 Nguyen Hong Pham (github@nguyenpham)
 */

#ifndef FEGTB_PERPCHECK_H
#define FEGTB_PERPCHECK_H

/// The fast perpetual-check search (xiangqi).
///
/// The old search (perpetual_check_evasion / perpetual_check_attack) walks every line from a
/// start: it generates the moves, makes them, tests "in check" and probes the table (and the
/// sub-endgames for captures) at every visit of every position, and keeps no memory between
/// visits. The fast one gives the same answer with:
///   1. a per-start cache of each position's children: move generation, the in-check tests and the
///      probes run once per position, then the search walks indexes only, no board;
///   2. the positions of the current line in a small filter + vector (the line is a few dozen deep);
///   3. a yes/no pass first (stop at the first line that works, at the first child that fails),
///      and only if the start succeeds a second pass that collects the positions of all the lines;
///   4. a memo of failures with their path dependencies: a failure that was caused by positions
///      of the current line being on the line (the "dependencies") holds again on any later line
///      that contains all of them. Adding positions to the line only turns successes into failures,
///      never the other way round, so the memo is exact.
/// All of it is per start and per thread: cleared (by a stamp, in O(1)) when a new start begins.

#include <vector>
#include <string>
#include <cstdint>
#include <algorithm>
#include <utility>
#include <atomic>
#include "defs.h"
#include "base/base.h"

namespace fegtb {

class PerpCheckCache {
public:
    /// a position of the search: idx + the side to move (attacker or the side in check)
    struct Node {
        i64 idx = -1;
        u32 childFrom = 0, childCnt = 0;
        u8 localFail = 0;      /// fails whatever the line: a move to a draw/better (attacker),
                               /// an escape to a win (the side in check), a Pawn's forward move (attacker)
        u8 isAttack = 0;       /// the checking side to move (else: the side in check)
        u8 unsupported = 0;    /// a capture into a sub-endgame with a perpetual score: the old search
                               /// follows it with idx -1; the fast one hands the start back to the old one
        i32 memo[2] = { -1, -1 }; /// failure memo per evasion_checking (0/1): index into memos
        i32 smemo[2] = { -1, -1 };/// success memo per evasion_checking: index into smemos
    };
    /// 7. success memo (pass 1 / yes-no answers): a success holds again on any line that contains none of
    ///    the positions of its proof (the children it followed, all the way down). The proof is kept up to
    ///    MaxProof positions; a bigger one (or an unknown one, marked -2 in proofScratch) is not stored
    struct SMemo {
        u32 from = 0, cnt = 0, cap = 0, depth = 0;
    };
    std::vector<SMemo> smemos;
    std::vector<i64> proofs, proofScratch;
    i64 smemoHits = 0, smemoStores = 0;
    static constexpr size_t MaxProof = 256;
    struct Memo {
        u32 depFrom = 0, depCnt = 0, depCap = 0; /// the dependencies, in deps (room for depCap)
        u32 depth = 0;   /// -perpchecklen: the line length when it failed (holds when the line is as long or longer)
        i32 next = -1;   /// the next (older) memo of the same node and evasion_checking
    };
    /// 11. failure memos per node and evasion_checking, newest first (-perpmemos N, default 8). With one, the
    ///     failures of different lines through a position kept replacing each other (krbknabb: 5.6 G stores,
    ///     17 K memos alive). Each memo is exact on its own, so keeping more only adds hits. When the list is
    ///     full the oldest is replaced and moved to the front
    static int MemoSlots;

    /// 12. memory. The vectors keep their capacity across starts (clear() only resets them), so each thread
    ///     used to hold the peak of its largest start: 32 threads x ~1.3 GB made kraabkcabb (1.75 G indexes)
    ///     reach 42 GB and end with bad_alloc. bytes() is the cache's footprint (capacities of
    ///     the big vectors). After a start a cache above KeepBytes is freed (perpetuation_xq.cpp), and a start
    ///     whose cache passes StartBytes (-perpcachemb, default 2048) is treated as past -perplimit: left
    ///     out with -perpskip, else the run ends with exit 5 ("PERPETUATION MEMORY") instead of a crash
    static size_t KeepBytes, StartBytes;
    size_t bytes() const;

    /// 13. memory of all threads together. 12 bounds one cache, but 32 threads x StartBytes (64 GB) is
    ///     more than the machine: kraabkcabb ended with bad_alloc three times, at
    ///     34% of lap 1 where many hard starts sit side by side. Each cache reports its bytes() into
    ///     TotalBytes (report(), at the same checks as 12, and after each start); TotalLimit is set when
    ///     the perpetuation starts: the caches already alive + the free physical memory - TotalMargin
    ///     (-perpcachetotalmb N sets it by hand). When the total passes it, a start whose cache is above
    ///     its fair share (TotalLimit / threads) is treated like one past StartBytes (left out with
    ///     -perpskip, else exit 5). The caches at or below their share cannot pass the limit together, so
    ///     the big ones give way and the run goes on
    /// (inline: the destructor below uses it, and the chess build, which has no perpcheck_xq.cpp, includes this
    /// header through threadmng.h; defined in the .cpp it left every chess program unlinkable)
    inline static std::atomic<i64> TotalBytes { 0 };
    static i64 TotalLimit, TotalMargin;
    static bool TotalLimitByHand;
    static int Threads;
    size_t reported = 0;
    size_t report() {
        auto b = bytes();
        TotalBytes += static_cast<i64>(b) - static_cast<i64>(reported);
        reported = b;
        return b;
    }
    static size_t fairShare() {
        return TotalLimit > 0 ? static_cast<size_t>(TotalLimit / std::max(1, Threads)) : ~size_t(0);
    }
    ~PerpCheckCache() {
        TotalBytes -= static_cast<i64>(reported);
    }

    std::vector<Node> nodes;
    std::vector<i64> children;   /// attack nodes: child idx; evasion nodes: idx << 1 | gives check
    std::vector<Memo> memos;
    std::vector<i64> deps;       /// the dependency lists of the memos

    /// scratch of the search: the dependencies of the failure being returned, the positions of the
    /// lines being collected (pass 2)
    std::vector<i64> depScratch;
    /// pass 2: the positions of the successful lines, each once (node indexes; logged[] marks them).
    /// The log is only ever cut back from its end, so "already logged" is safe to skip
    std::vector<i32> log;
    std::vector<u8> logged;
    void logPush(i32 ni) {
        if ((size_t)ni >= logged.size()) logged.resize(std::max<size_t>(ni + 1, logged.size() * 2), 0);
        if (logged[ni]) return;
        logged[ni] = 1;
        log.push_back(ni);
        if ((size_t)ni < lIndex.size() && lIndex[ni] >= 0) {
            auto k = lIndex[ni];
            loggedBits[k >> 6] |= (u64(1) << (k & 63));
        }
    }
    void logTruncate(size_t mark) {
        while (log.size() > mark) {
            auto ni = log.back();
            log.pop_back();
            logged[ni] = 0;
            if ((size_t)ni < lIndex.size() && lIndex[ni] >= 0) {
                auto k = lIndex[ni];
                loggedBits[k >> 6] &= ~(u64(1) << (k & 63));
            }
        }
    }
    /// 6. pass 2 shortcut: every attractor position reachable from node ni is logged already, so its
    ///    subtree cannot add a position: a yes/no answer is enough (pass 1 style)
    std::vector<i32> lIndex;       /// node -> index among the attractor's positions, -1 if none
    std::vector<i32> lNodes;       /// the attractor's positions (nodes)
    std::vector<std::pair<i32, i32>> lEdges; /// moves between them
    i64 refineOut = 0;             /// attractor positions that cannot succeed on any line (pc_refine)
    size_t lWords = 0;
    std::vector<u64> reach;        /// per attractor position: the attractor positions reachable from it
    std::vector<u64> loggedBits;
    i64 shortcuts = 0;
    static constexpr size_t MaxReach = 16384;
    /// 9. pass 2 budget: past Pass2Budget expanded nodes pass 2 starts again in "first proof" mode:
    ///    an evasion stops at its first successful child and a position already
    ///    logged is not expanded again, so only the positions of one proof are filled; the propagation and the
    ///    next lap fill the rest. Exact pass 2 for every start that stays under the budget.
    ///    Every node pass 2 expands counts, the ones of the yes/no questions it asks at each node included
    ///    (pass2Count is on only during the exact pass 2, not in pc_refine nor in the first-proof mode):
    ///    those questions are where pass 2 explodes, on evasion children that pass 1 never had to try
    static i64 Pass2Budget;
    bool s2b = false, pass2Abort = false, pass2Count = false;
    i64 pass2Nodes = 0, s2bStarts = 0;
    bool isLogged(i32 ni) const { return (size_t)ni < logged.size() && logged[ni]; } /// no reach bitsets (nor pc_refine) above this many attractor positions
    bool reachLogged(i32 ni) const {
        if ((size_t)ni >= lIndex.size() || lIndex[ni] < 0) return false;
        auto r = &reach[(size_t)lIndex[ni] * lWords];
        for (size_t w = 0; w < lWords; w++) {
            if (r[w] & ~loggedBits[w]) return false;
        }
        return true;
    }

    /// the current line, and a hash set of it (idx -> depth): check lines thousands of positions
    /// deep (krknbb) make a linear scan of the line O(line) per lookup
    std::vector<i64> path;
    std::vector<i64> pathKeys = std::vector<i64>(256, -1);
    std::vector<i32> pathDepths = std::vector<i32>(256, 0);
    std::vector<u32> depthMark;     /// pc_fail: dedupe by depth
    u32 depthStamp = 0;

    /// counters (per start, summed by the caller if wanted)
    i64 built = 0, memoHits = 0, memoStores = 0, memoResets = 0, fallbacks = 0;
    /// the most dependency entries kept (per thread, 8 bytes each); past it all memos are dropped
    static constexpr size_t MaxDeps = size_t(1) << 24;
    bool fallback = false;
    std::string fallbackWhy;
    i64 startIdx = -1;
    banksia::Side startSide = banksia::Side::white;

    /// 5. the attractor of the start (pc_attractor): the states (node * 2 + evasion_checking) from which
    ///    the start can be reached the way a line must reach it, ignoring repetitions (least fixpoint:
    ///    an attack state when all its children are in it, an evasion state when one is). A state
    ///    outside it fails on every line: exact cut. Made once per start, after AttractorAfter nodes
    bool attractorDone = false;
    size_t attrNodes = 0;
    std::vector<u8> inAttr;
    std::vector<i32> attrRank;   /// order of joining (lower: closer to the start); pass 1 tries evasions by it
    /// 10. the depth-aware cut (with the line limit, -perpchecklen): attrDist is a state's layer in the
    ///    breadth-first fixpoint, i.e. the min-max number of moves back to the start (an attack state: 1 + the
    ///    largest of its children's, an evasion state: 1 + the smallest; an attack state whose only child is
    ///    the start: 0). Repetitions are ignored, so it is a lower bound of what every success needs: a state
    ///    entered with d positions on the line (itself included) fails when d + attrDist >= the limit.
    ///    Exact (it cuts only states that fail on every line of that length), one byte per state, saturated
    ///    at 255 (a smaller value only cuts less)
    std::vector<u8> attrDist;
    int pass = 0;
    std::vector<std::pair<i32, u32>> orderBuf;
    i64 searched = 0, attrStates = 0, attrIn = 0, attrCuts = 0, attrUnseen = 0, depthCuts = 0;
    static i64 AttractorAfter; /// -perpattr N (default 100000; 0: at once, for tests)
    static bool AttractorForward; /// -perpattrfwd: the forward attractor (reachable states first), for tests
    static bool DepthCut;      /// 10. on by default; -perpnodepthcut turns it off (tests)
    bool attrBackward = false;
    std::vector<banksia::MoveFull> moveBuf;

    void clear() {
        if (++stamp == 0) {
            std::fill(stamps.begin(), stamps.end(), 0);
            stamp = 1;
        }
        used = 0;
        nodes.clear(); children.clear(); memos.clear(); deps.clear();
        smemos.clear(); proofs.clear(); proofScratch.clear();
        depScratch.clear(); orderBuf.clear();
        for (auto ni : log) logged[ni] = 0;
        log.clear();
        lIndex.clear(); reach.clear(); loggedBits.clear(); lWords = 0; lNodes.clear(); lEdges.clear();
        while (!path.empty()) popPath();
        fallback = false;
        attractorDone = false; attrNodes = 0; searched = 0;
    }

    /// node of key (idx * 2 + side), -1 if not built
    i32 find(i64 key) const {
        if (keys.empty()) return -1;
        auto mask = keys.size() - 1;
        for (auto h = hashKey(key) & mask; ; h = (h + 1) & mask) {
            if (stamps[h] != stamp) return -1;
            if (keys[h] == key) return vals[h];
        }
    }

    void insert(i64 key, i32 nodeIdx) {
        if ((used + 1) * 2 > keys.size()) {
            grow();
        }
        auto mask = keys.size() - 1;
        auto h = hashKey(key) & mask;
        while (stamps[h] == stamp) h = (h + 1) & mask;
        stamps[h] = stamp; keys[h] = key; vals[h] = nodeIdx;
        used++;
    }

    /// depth of idx on the line (its index in path), -1 if not on it
    i32 pathDepth(i64 idx) const {
        auto mask = pathKeys.size() - 1;
        for (auto h = hashPath(idx) & mask; ; h = (h + 1) & mask) {
            if (pathKeys[h] == idx) return pathDepths[h];
            if (pathKeys[h] < 0) return -1;
        }
    }
    bool onPath(i64 idx) const {
        return pathDepth(idx) >= 0;
    }
    void pushPath(i64 idx) {
        if ((path.size() + 1) * 4 > pathKeys.size()) {
            growPath();
        }
        auto d = static_cast<i32>(path.size());
        path.push_back(idx);
        auto mask = pathKeys.size() - 1;
        auto h = hashPath(idx) & mask;
        while (pathKeys[h] >= 0 && pathKeys[h] != idx) h = (h + 1) & mask;
        if (pathKeys[h] < 0) { pathKeys[h] = idx; pathDepths[h] = d; }   /// a position is on a line once
    }
    void popPath() {
        auto idx = path.back();
        auto d = static_cast<i32>(path.size()) - 1;
        path.pop_back();
        auto mask = pathKeys.size() - 1;
        auto h = hashPath(idx) & mask;
        while (pathKeys[h] != idx) {
            if (pathKeys[h] < 0) return;
            h = (h + 1) & mask;
        }
        if (pathDepths[h] != d) return;   /// not the entry of this push
        /// delete with backward shift (linear probing, no tombstones)
        pathKeys[h] = -1;
        for (auto j = (h + 1) & mask; pathKeys[j] >= 0; j = (j + 1) & mask) {
            auto home = hashPath(pathKeys[j]) & mask;
            /// move j back to h when its home is not in the cyclic range (h, j]
            auto between = (h <= j) ? (home > h && home <= j) : (home > h || home <= j);
            if (!between) {
                pathKeys[h] = pathKeys[j]; pathDepths[h] = pathDepths[j];
                pathKeys[j] = -1;
                h = j;
            }
        }
    }

private:
    std::vector<i64> keys;
    std::vector<i32> vals;
    std::vector<u32> stamps;
    u32 stamp = 1;
    size_t used = 0;

    static size_t hashKey(i64 key) {
        auto x = static_cast<uint64_t>(key) * 0x9E3779B97F4A7C15ULL;
        return static_cast<size_t>(x >> 20);
    }
    static size_t hashPath(i64 idx) {
        auto x = static_cast<uint64_t>(idx) * 0x9E3779B97F4A7C15ULL;
        return static_cast<size_t>(x >> 24);
    }
    void growPath() {
        std::vector<i64> keysOld; keysOld.swap(pathKeys);
        std::vector<i32> depOld; depOld.swap(pathDepths);
        auto sz = keysOld.size() * 2;
        pathKeys.assign(sz, -1); pathDepths.assign(sz, 0);
        auto mask = sz - 1;
        for (size_t i = 0; i < keysOld.size(); i++) {
            if (keysOld[i] < 0) continue;
            auto h = hashPath(keysOld[i]) & mask;
            while (pathKeys[h] >= 0) h = (h + 1) & mask;
            pathKeys[h] = keysOld[i]; pathDepths[h] = depOld[i];
        }
    }

    void grow() {
        std::vector<i64> oldKeys; std::vector<i32> oldVals; std::vector<u32> oldStamps;
        oldKeys.swap(keys); oldVals.swap(vals); oldStamps.swap(stamps);
        auto oldStamp = stamp;
        auto sz = std::max<size_t>(1 << 12, oldKeys.size() * 2);
        keys.assign(sz, 0); vals.assign(sz, 0); stamps.assign(sz, 0);
        stamp = 1; used = 0;
        for (size_t i = 0; i < oldKeys.size(); i++) {
            if (oldStamps[i] == oldStamp) insert(oldKeys[i], oldVals[i]);
        }
    }
};

} // namespace fegtb

#endif
