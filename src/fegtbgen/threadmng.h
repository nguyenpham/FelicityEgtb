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

#ifndef ThreadMng_h
#define ThreadMng_h

#include <stdio.h>
#include <vector>
#include <map>
#include <atomic>
#include <deque>
#include <utility>
#include <thread>
#include <algorithm>

#include "defs.h"
#include "genboard.h"
#include "fegtb/fegtb.h"
#include "perpcheck.h"
#include <memory>

namespace fegtb {

class EgtbGenThreadRecord {
public:
    int threadIdx = 0;
    i64 fromIdx = 0, toIdx = 0, changes = 0, cnt = 0, n = 0;
    std::atomic<bool> ok { true }; /// may be cleared by other threads
    
    GenBoard *board = nullptr,  *board2 = nullptr;

    /// Move lists reused by the hot loops of the backward generator. A fresh std::vector per
    /// position meant a heap allocation per position (the move generator reserves 250 moves).
    std::vector<banksia::MoveFull> moves;

    /// Perpetual check/chase search with -perplimit (xiangqi): the
    /// nodes of the current start, and per lap the starts, the nodes and the largest start
    i64 perpNodes = 0, perpStarts = 0, perpNodesTotal = 0, perpNodesMax = 0;
    /// per lap: nodes and milliseconds of the check and of the chase searches (-perplimit runs)
    std::atomic<i64> perpCheckNodes { 0 }, perpChaseNodes { 0 }, perpCheckMs { 0 }, perpChaseMs { 0 }; std::atomic<i64> perpAttrCnt { 0 }, perpAttrStates { 0 }, perpAttrMs { 0 };
    std::string perpStartFen, perpMaxFen;
    /// -perpskip: the fast check search of the current start passed -perplimit and is being unwound
    /// (perpCheckSearching: inside it, the only search that can be unwound); starts skipped this lap
    bool perpSkipNow = false, perpCheckSearching = false, perpChaseSearching = false;   /// perpChaseSearching: inside the chase search of a start (also unwound)
    i64 perpSkips = 0;
    /// -perpfen probe: nodes entered at each depth (positions on the path), the deepest depth
    std::vector<i64> perpDepthNodes;
    int perpDepthMax = 0;
    /// the fast perpetual-check search (perpcheck.h), made on first use
    std::unique_ptr<PerpCheckCache> perpCheck;

    /// Move buffers of the perpetual check/chase searches, one per depth, reused, so gen(side) does not
    /// return a new vector of 250 reserved moves at every node. A deque, so that the buffer of a
    /// depth stays where it is while deeper ones are added
    std::deque<std::vector<banksia::MoveFull>> perpMoves;
    std::deque<std::vector<std::pair<i64, banksia::MoveFull>>> perpLists;
    std::vector<banksia::MoveFull>& perpMoveBuf(size_t depth) {
        while (perpMoves.size() <= depth) {
            perpMoves.emplace_back();
            perpMoves.back().reserve(128);
        }
        auto& v = perpMoves[depth];
        v.clear();
        return v;
    }
    std::vector<std::pair<i64, banksia::MoveFull>>& perpListBuf(size_t depth) {
        while (perpLists.size() <= depth) {
            perpLists.emplace_back();
        }
        auto& v = perpLists[depth];
        v.clear();
        return v;
    }

    EgtbGenThreadRecord() {}
    EgtbGenThreadRecord(int _threadIdx, i64 _fromIdx, i64 _toIdx) {
        threadIdx = _threadIdx; fromIdx = _fromIdx; toIdx = _toIdx;
    }

    /// The record owns its boards: it can be moved (e.g. by std::vector) but not copied
    EgtbGenThreadRecord(const EgtbGenThreadRecord&) = delete;
    EgtbGenThreadRecord& operator=(const EgtbGenThreadRecord&) = delete;

    EgtbGenThreadRecord(EgtbGenThreadRecord&& other) noexcept {
        *this = std::move(other);
    }

    EgtbGenThreadRecord& operator=(EgtbGenThreadRecord&& other) noexcept {
        if (this != &other) {
            deleteBoards();
            threadIdx = other.threadIdx; fromIdx = other.fromIdx; toIdx = other.toIdx;
            changes = other.changes; cnt = other.cnt; n = other.n; ok = other.ok.load();
            board = other.board; board2 = other.board2;
            other.board = other.board2 = nullptr;
            moves = std::move(other.moves);
            perpCheck = std::move(other.perpCheck);
        }
        return *this;
    }
    
    ~EgtbGenThreadRecord() {
        deleteBoards();
    }

    void resetCounters() {
        changes = 0; cnt = 0; ok = true;
        perpNodes = perpStarts = perpNodesTotal = perpNodesMax = 0;
        perpCheckNodes = perpChaseNodes = perpCheckMs = perpChaseMs = 0; perpAttrCnt = perpAttrStates = perpAttrMs = 0;
        perpStartFen.clear(); perpMaxFen.clear();
        perpSkipNow = perpCheckSearching = perpChaseSearching = false; perpSkips = 0;
    }

    void createBoards() {
        if (!board) {
            board = new GenBoard();
            assert(!board2);
            board2 = new GenBoard();
        }
    }
    
private:
    void deleteBoards() {
        if (board) {
            delete board;
            board = nullptr;
        }
        if (board2) {
            delete board2;
            board2 = nullptr;
        }

    }
    
};


class ThreadMng {
public:
    std::vector<EgtbGenThreadRecord> threadRecordVec;

    void setupThreadRecords(i64 size);

    /// Dynamic ranges. The work per index is very uneven (chase searches cluster,
    /// illegal regions cost nothing), so the threads take pieces of DynChunk indexes from a
    /// shared counter until none is left instead of one fixed slice each.
    /// resetDynamicRanges() before starting the threads of a pass, nextRange() in them.
    /// The pieces are even, like fixed slices would be: the flag buffer keeps two indexes per byte.
    static const i64 DynChunk = 64 * 1024;
    std::atomic<i64> dynNext { 0 };
    i64 dynSize = 0;

    void resetDynamicRanges(i64 size) {
        dynSize = size;
        dynNext = 0;
    }

    bool nextRange(i64& fromIdx, i64& toIdx) {
        fromIdx = dynNext.fetch_add(DynChunk);
        if (fromIdx >= dynSize) {
            return false;
        }
        toIdx = std::min(dynSize, fromIdx + DynChunk);
        return true;
    }

    /// fn(threadIdx, fromIdx, toIdx) for all of [0, size), by every thread of threadRecordVec
    /// (at least one), each taking pieces of DynChunk. For simple passes over the buffers that
    /// were single-threaded: no two threads see the same index (or flag byte), so the result is
    /// what the serial loop gave whenever each index is handled on its own.
    /// threads > 0: that many threads instead (an object whose records are not set up, e.g. an
    /// EgtbGenFile while saving); fn must not use threadRecordVec then
    template <class Fn>
    void parallelRanges(i64 size, Fn fn, int threads = 0) {
        resetDynamicRanges(size);
        auto worker = [&](int threadIdx) {
            i64 fromIdx, toIdx;
            while (nextRange(fromIdx, toIdx)) {
                fn(threadIdx, fromIdx, toIdx);
            }
        };
        auto n = std::max<int>(1, threads > 0 ? threads : (int)threadRecordVec.size());
        std::vector<std::thread> threadVec;
        for (auto i = 1; i < n; ++i) {
            threadVec.emplace_back(worker, i);
        }
        worker(0);
        for (auto&& t : threadVec) {
            t.join();
        }
    }

    i64 allThreadChangeCount() const {
        i64 changes = 0;
        for(auto && rcd : threadRecordVec) {
            changes += rcd.changes;
        }
        return changes;
    }
    
    void setAllThreadNotOK() {
        for(auto && rcd : threadRecordVec) {
            rcd.ok = false;
        }
    }
    
    bool allThreadOK() const {
        for(auto && rcd : threadRecordVec) {
            if (!rcd.ok) {
                return false;
            }
        }
        return true;
    }
    
    void resetAllThreadRecordCounters() {
        for(auto && rcd : threadRecordVec) {
            rcd.resetCounters();
        }
    }
    
};

} // namespace fegtb

#endif /* ThreadMng_h */
