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

#ifndef EgtbGenDb_h
#define EgtbGenDb_h

#include <mutex>
#include <thread>

#include "fegtb/fegtbdb.h"

#include "xq/xqchasejudge.h"

#include "threadmng.h"
#include "egtbgenfile.h"
#include "obj.h"
#include "genlib.h"


extern int MaxGenExtraThreads;

namespace fegtb {

class NameRecord {
public:
    std::string name;
    std::string sortingSides[2];
    std::string attackerSides[2];

#ifdef _FELICITY_XQ_
    std::string allSides[2];
#endif
    
    int pieceCount[2][10], pawnCount[2];
    
    EgtbType type = EgtbType::dtm;
    bool ok = false;
    
    NameRecord() { }
    
    NameRecord(const std::string& name) {
        ok = parse(name);
    }
    
    bool isValid() const;
    static bool isValid(const std::string& name);
    
    bool isBothArmed() const;
    bool hasAttackers() const;

    /// for sorting
    bool isSmaller(const NameRecord& other) const;
    
    bool isLimited() const;
    
    std::string getSubfolder() const;
    
private:
    bool parse(const std::string& _name);
};


/// The positions on the current path of a perpetual chase search: a few dozen at most (the chase search stops at
/// DRAW_LEN / 3), so a linear scan of a vector beats std::set's tree, and nothing is allocated per insert.
/// Same answers as a set: has(), insert(), erase(), size()
class PerpPathSet {
public:
    PerpPathSet(i64 first) { v.reserve(64); v.push_back(first); }
    bool has(i64 x) const {
        for (auto y : v) {
            if (y == x) return true;
        }
        return false;
    }
    void insert(i64 x) { if (!has(x)) v.push_back(x); }
    void erase(i64 x) {
        for (size_t i = 0; i < v.size(); i++) {
            if (v[i] == x) { v.erase(v.begin() + i); return; }
        }
    }
    size_t size() const { return v.size(); }
private:
    std::vector<i64> v;
};


class EgtbGenDb : public EgtbDb, public ThreadMng {
    
public:
    static DataItemMode dataItemMode;
    /// codebook cells: 1 = -cb (always), -1 = -nocb (never), 0 = when 2-byte items
    /// do not fit the free memory
    static int codebookMode;
    static bool twoBytes; // per item
    static  bool useTempFiles;
    static bool useBackward;
    static bool verifyMode;
    static i64 maxEndgameSize;

    /// -perplimit N (xiangqi): the most nodes one start of the perpetual check/chase search may
    /// take. Past it the generator prints the endgame, the lap and the start position and exits
    /// with code 3, writing nothing: a probe for search explosions. 0 (the default) = no limit and
    /// no counting
    static i64 perpNodeLimit;
    /// -perpskip: a check-search or chase-search start that passes perpNodeLimit is left out (its positions stay as the
    /// propagation and the other starts make them) instead of ending the generation; each is printed
    /// ("PERPETUATION SKIPPED") so the endgames with skipped starts are known
    static bool perpSkip;

    /// -perpfen FEN [-perplap L] [-perptime S] (xiangqi): a probe of
    /// ONE start. The generation runs as usual up to lap L (default 1) of the perpetuation; there,
    /// instead of the whole lap, only the start FEN (side to move = the side the search starts
    /// from) is searched, single-threaded, with no node limit, for at most S seconds (default 1800),
    /// printing its nodes, the time and the nodes per depth every 2^26 nodes. Then the program exits,
    /// writing nothing: code 0 if the search ended, 4 if the time ran out
    static bool perpChasePrune;   /// the chase search stays inside perpetual_chase_filter's cells; -nochaseprune: off (comparisons)
    static std::string perpProbeFen;
    static int perpProbeLap;
    static i64 perpProbeSeconds;
    bool perpProbeRunning = false;
    std::chrono::milliseconds::rep perpProbeTime0 = 0;
    void perpetuation_probe_one();
    void perpetuation_probe_print(EgtbGenThreadRecord& rcd, const std::string& msg);

    /// -perpcheck old|fast|cmp (xiangqi): the perpetual-check search. fast (default,
    /// perpcheck.h), old (perpetual_check_evasion), cmp (both
    /// for every start; uses the old result, prints PERPCHECK DIFF lines and a count per lap)
    enum { PERPCHECK_FAST = 0, PERPCHECK_OLD = 1, PERPCHECK_CMP = 2 };
    static int perpCheckMode;
    /// -perpchecklen N (xiangqi): at most N positions on a line of the check
    /// search (old and fast), as the chase search has (DRAW_LEN / 3). Default DRAW_LEN (120, the 60-move rule):
    /// deeper lines (thousands of positions in krknbb) overflow the stack and make a lap
    /// take hours. 0 = no limit
    static i64 perpCheckLen;
    static std::atomic<i64> perpCmpStarts, perpCmpDiffs;
    std::vector<std::map<i64, banksia::Side>> perpetual_check_search(EgtbGenThreadRecord& rcd, i64 idx, banksia::Side side);
    i32 pc_node(EgtbGenThreadRecord& rcd, i64 idx, banksia::Side side, bool attack);
    bool pc_memo_fail(PerpCheckCache& c, i32 ni, bool ec);
    void pc_attractor(EgtbGenThreadRecord& rcd, banksia::Side startSide);
    void pc_attractor_backward(EgtbGenThreadRecord& rcd, banksia::Side startSide);
    bool pc_memo_success(PerpCheckCache& c, i32 ni, bool ec);
    void pc_reach(PerpCheckCache& c, const std::vector<u8>* keep);
    void pc_refine(EgtbGenThreadRecord& rcd);
    void pc_success(PerpCheckCache& c, i32 ni, bool ec, size_t mark);
    bool pc_attr_cut(PerpCheckCache& c, i32 ni, bool ec);
    bool pc_depth_cut(PerpCheckCache& c, i32 ni, bool ec, size_t d);
    void pc_fail(PerpCheckCache& c, i32 ni, i64 idx, bool ec, size_t mark);
    bool pc_attack(EgtbGenThreadRecord& rcd, i64 idx, banksia::Side side, bool ec, bool collect, int depth);
    bool pc_evasion(EgtbGenThreadRecord& rcd, i64 idx, banksia::Side side, bool ec, bool collect, int depth);

    /// -subram GB: memory for holding big sub-endgames whole. -1 (the
    /// default) = automatic: the free RAM when an endgame starts, less its own buffers and 3 GB;
    /// 0 = never (every sub-endgame of EGTB_SMART_MODE_THRESHOLD indexes or
    /// more is read block by block, under its side lock, at every probe)
    static i64 subRamBytes;

    /// Hold whole (EgtbFile::holdWhole) the sub-endgames of `name` that are kept block by block,
    /// largest first, as long as they fit in the budget; ownBytes is what the endgame itself is
    /// going to use. Prints what it did. Before the threads start: it frees buffers
    void holdSubsWhole(const std::string& name, i64 ownBytes);

protected:
    EgtbGenFile* egtbFile = nullptr;
    
    void showData(const std::string& msg, i64 idx, banksia::Side side = banksia::Side::none, bool withChildren = true);
    void showData(const std::string& msg);

    std::vector<i64> setBufScore(EgtbGenThreadRecord&, i64 idx, int score, banksia::Side side);
    
public:
    virtual bool compress(std::string folder, const std::string& endgameName, bool includingSubEndgames, bool compress);
    
    bool verifyData(const std::vector<std::string>& nameVec);
    
    
    bool verifyData_thread(int threadIdx, EgtbFile* pEgtbFile);
    bool verifyData(EgtbFile* pEgtbFile);

    /// -vbyside: verify side by side even when the endgame would fit whole (tests). Without it
    /// verifyData(EgtbFile*) goes side by side by itself when both sides whole do not fit the free memory
    static bool verifyBySide;

    /// memory -v needs for the endgame itself: both sides whole, or, side by side, one side whole
    static i64 verifyWholeBytes(EgtbFile* egtbFile, bool bySide);

    /// verifyData(EgtbFile*) helpers: preload a copy held whole (both sides, or only onlySide), and one
    /// verifying run over all indexes (what = text added to the progress lines)
    static bool loadWholeForVerify(EgtbFile& dest, EgtbFile* egtbFile, banksia::Side onlySide);
    bool verifyDataRun(EgtbFile* egtbFile, const std::string& what);
    
    virtual bool verifyKeys(const std::string& name, EgtbType egtbType) const;
    
    bool verifyIndexes(const std::vector<std::string>& endgameNames) const;
    
    bool gen_all(std::string folder, const std::string& name, EgtbType egtbType, CompressMode compressMode);
    
    static void showSubTables(const std::string& name, EgtbType egtbType);
    static void showSubTables(const std::vector<std::string>& egNames, EgtbType egtbType);
    
    void showStats(const std::vector<std::string>& egNames);

    static void showIntestingSubTables(EgtbType egtbType);
    
    static void showStringWithCurrentTime(const std::string& msg);
    
    
    static std::vector<std::string> parseName(const std::string& name, bool includeSubs = true);
    
    static std::vector<std::string> parseNames(const std::vector<std::string>& names);
    
    void createStatsFiles();
    
    std::vector<std::string> showMissing(const std::string& startName) const;
    
    bool compare(EgtbFile* egtbFile0, EgtbFile* egtbFile1) const;
    void compare(EgtbGenDb& otherEgtbGenFileMng, std::string endgameName, bool isExact);
    
    void createTestEPD(const std::string& path, int countPerEndgame = 10);
    void testEPD(const std::string& path);
    
protected:
    
    /// For debugging purposes
    void changeOneThread();

    void writeLog();
    
    virtual bool compressEndgame(EgtbGenFile* egtbFile, std::string writtenfolder, CompressMode compressMode);
    
    virtual bool gen_single(int egtbidx, const std::string& folder, const std::string& name, EgtbType egtbType, CompressMode compressMode);
    
    
    bool gen_finish(const std::string& folder, CompressMode compressMode, bool needVerify = true);
    
    void gen_finish_adjust_scores();
    
    
public:
    void gen_forward(const std::string& folder);
    
protected:
    void gen_forward_thread_init(int threadIdx);
    void gen_forward_thread(int threadIdx, int sd, int fly);
    int  gen_forward_probe(GenBoard& board, i64 idx, banksia::Side side, bool setup = true);
    
    
public:
    void gen_backward(const std::string& folder);
    void gen_backward_thread(int threadIdx, int ply, int sd, int phase);
    
    void gen_fillCapturesAfterGenerating();
    int gen_probeByChildren(EgtbBoard& board, banksia::Side side, bool debugging = false);
protected:
    void gen_backward_thread_init(int threadIdx);
    int  gen_backward_probe(GenBoard& board, i64 idx, banksia::Side side);
    int  gen_backward_probe(GenBoard& board, i64 idx, banksia::Side side, std::vector<banksia::MoveFull>& moves);
    
#ifdef _FELICITY_CHESS_
    /// En passant. A double push from position pIdx (side sideP to
    /// move) to cIdx after which the opponent may capture en passant. The child is really "cIdx plus
    /// those captures": its score is max(score of cIdx, score), or score alone when the opponent has
    /// no other legal move (other == 0). score is the opponent's best en passant capture, from the
    /// opponent's side and one ply nearer to zero (EgtbDb::getScoreEnpassantCaptures).
    struct EpEdge {
        i64 pIdx, cIdx;
        int score;
        int8_t sideP, other;

        bool operator<(const EpEdge& o) const {
            if (pIdx != o.pIdx) return pIdx < o.pIdx;
            if (sideP != o.sideP) return sideP < o.sideP;
            return cIdx < o.cIdx;
        }
    };
    std::vector<EpEdge> epEdges; /// sorted, read-only after the init loop
    std::vector<std::vector<EpEdge>> epEdgeThreadVecs; /// one per thread, while the init loop runs
    int curPly = 0; /// the ply of the main loop, for gen_backward_probe

    static bool isDoublePush(const banksia::MoveFull& move) {
        return move.piece.type == banksia::PAWN && std::abs(move.from - move.dest) == 16;
    }
    const EpEdge* findEpEdge(i64 pIdx, banksia::Side sideP, i64 cIdx) const;
    int epEdgeScore(int childScore, const EpEdge& e) const;
    i64 gen_backward_epTriggers(EgtbGenThreadRecord& rcd, int ply);
#endif

#ifdef _FELICITY_FLIP_MAP_
private:
    mutable std::mutex flipIdxMapMutex;
    std::unordered_map<i64, i64> flipIdxMap;
    void gen_backward_thread_init_flipMap(int threadIdx);
#endif

    i64 getFlipIdx(EgtbGenThreadRecord&, i64 idx) const;

#ifdef _FELICITY_XQ_
private:
    
    void perpetuation_debug();

    void perpetuation_process();
    i64 perpetuation_detect();
    void perpetuation_resolve_caps();
    void perpetuation_repair();
    int perpetuation_children_value(GenBoard& board, i64 idx, banksia::Side side);
    int perpLap = 0;
    void perpetuation_count(EgtbGenThreadRecord& rcd, int depth);
    void perpetuation_start(EgtbGenThreadRecord& rcd, banksia::Side side);
    void perpetuation_end(EgtbGenThreadRecord& rcd);
void perpetuation_propaganda(int lap);
    
    void perpetuation_thread_detect_checkchase(int threadIdx);
    void perpetuation_fill(EgtbGenThreadRecord& rcd, std::vector<std::map<i64, banksia::Side>>& v, const banksia::Side side, bool check);
    
    void perpetuation_thread_detect_check(int threadIdx);
    void perpetuation_thread_detect_chase(int threadIdx);
    void perpetuation_thread_propaganda(int threadIdx, int ply, int sd, int phase);
    void perpetuation_thread_propaganda_init(int threadIdx, int lap);
    
    std::pair<int, i64> perpetual_check_probe(EgtbGenThreadRecord&, const banksia::Hist&, bool drawIfNotIncheck);
    
    std::vector<std::map<i64, banksia::Side>> perpetual_check_evasion(EgtbGenThreadRecord& rcd, const i64 idx, const banksia::Side side, const i64 startIdx, std::unordered_map<i64, int>&, int ply, bool evasion_checking);

    std::vector<std::map<i64, banksia::Side>> perpetual_check_attack(EgtbGenThreadRecord& rcd, const i64 idx, const banksia::Side side, const i64 startIdx, std::unordered_map<i64, int>&, int ply, bool evasion_checking);

    
    
    std::pair<int, i64> perpetual_chase_probe(EgtbGenThreadRecord&, const banksia::Hist&);

    /// A set of (index, side) cells, one bit each, in pages made when first used: the cells are few and clustered,
    /// a whole bitmap would be 2.2 GB for the largest 1-1 endgames
    struct CellSet {
        static constexpr i64 PageBits = 1 << 12;
        std::vector<std::atomic<std::atomic<u64>*>> pages;
        void init(i64 cells) { clear(); pages = std::vector<std::atomic<std::atomic<u64>*>>((cells * 2 + PageBits - 1) / PageBits); }
        void clear() { for (auto && p : pages) delete[] p.load(); pages.clear(); }
        ~CellSet() { clear(); }
        static i64 key(i64 idx, int sd) { return idx * 2 + sd; }
        bool has(i64 k) const {
            auto p = pages[k / PageBits].load(std::memory_order_acquire);
            return p && ((p[k % PageBits / 64].load(std::memory_order_relaxed) >> (k & 63)) & 1);
        }
        void add(i64 k) {
            auto& slot = pages[k / PageBits];
            auto p = slot.load(std::memory_order_acquire);
            if (!p) {
                auto n = new std::atomic<u64>[PageBits / 64];
                for (auto i = 0; i < PageBits / 64; i++) n[i].store(0, std::memory_order_relaxed);
                if (slot.compare_exchange_strong(p, n)) p = n; else delete[] n;
            }
            p[k % PageBits / 64].fetch_or(u64(1) << (k & 63), std::memory_order_relaxed);
        }
        /// frees the pages without a cell (one thread only)
        void compact() {
            for (auto && slot : pages) {
                auto p = slot.load();
                auto used = !p;
                for (auto i = 0; !used && i < PageBits / 64; i++) used = p[i].load(std::memory_order_relaxed) != 0;
                if (!used) { delete[] p; slot.store(nullptr); }
            }
        }
        void remove(i64 k) { pages[k / PageBits].load()[k % PageBits / 64].fetch_and(~(u64(1) << (k & 63)), std::memory_order_relaxed); }
    };
    CellSet chaseCells;
    bool chaseCellsOn = false;
    void perpetual_chase_filter();
    bool perpetual_chase_chaser_stays(EgtbGenThreadRecord&, banksia::Side side, bool first);
    bool perpetual_chase_chased_stays(GenBoard& board, i64 idx, banksia::Side side);

    std::vector<std::map<i64, banksia::Side>> perpetual_chase_evasion(EgtbGenThreadRecord& rcd, const i64 idx, const banksia::Side side, const i64 startIdx, PerpPathSet&, banksia::XqChaseJudge&);

    std::vector<std::map<i64, banksia::Side>> perpetual_chase_attack(EgtbGenThreadRecord& rcd, const i64 idx, const banksia::Side side, const i64 startIdx, PerpPathSet&, banksia::XqChaseJudge&);

    int perpetuation_propaganda_probe(GenBoard& board, banksia::Side side);

#endif
    
private:
    std::string gen_folder;
    std::atomic<bool> verifyDataOK { true }; /// written by the verifying threads
    std::atomic<i64> verifyPerpDistanceCnt { 0 }; /// perpetual values whose distance differs from the children's
    /// side by side verifying (verifyData(EgtbFile*)): -1 = both sides at once (the endgame held whole);
    /// else only this side is checked, read from verifyOwnFile (block by block, with per-block locks),
    /// while the file the threads get holds the other side whole (the side every non-capture child is on)
    int verifyOnlySide = -1;
    EgtbFile* verifyOwnFile = nullptr;
    
    /// for report/log purposes
    std::string startTimeString;
    std::chrono::milliseconds::rep time_start, time_completed, time_start_verify, total_elapsed_gen = 0, total_elapsed_verify = 0, elapsed_gen = 0, elapsed_verify = 0;

#ifdef _FELICITY_XQ_
    std::chrono::milliseconds::rep time_perpetuation = 0, elapsed_perpetuation = 0, total_elapsed_perpetuation = 0;
    
    i64 chase_atk_cnt, chase_evasion_cnt, chase_len_max;
    void printChaseStats();


#endif
};


} // namespace fegtb

#endif /* EgtbGenDb_h */
