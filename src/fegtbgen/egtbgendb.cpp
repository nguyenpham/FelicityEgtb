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

DataItemMode EgtbGenDb::dataItemMode = DataItemMode::two;
int EgtbGenDb::codebookMode = 0;
bool EgtbGenDb::twoBytes = false; // per item
bool EgtbGenDb::useTempFiles = false;
bool EgtbGenDb::useBackward = true;
bool EgtbGenDb::verifyMode = true;
i64 EgtbGenDb::perpNodeLimit = 0;
bool EgtbGenDb::perpSkip = false;
bool EgtbGenDb::perpChasePrune = true;
std::string EgtbGenDb::perpProbeFen;
int EgtbGenDb::perpProbeLap = 1;
i64 EgtbGenDb::perpProbeSeconds = 1800;
i64 EgtbGenDb::maxEndgameSize = -1;
i64 EgtbGenDb::subRamBytes = -1;
bool EgtbGenDb::verifyBySide = false;

#ifdef _FELICITY_CHESS_
static const std::string pieceSorting = "0987654321";

#else

static const std::string pieceSorting = "09218765430";

#endif

////////////////////////////////////////////
bool NameRecord::parse(const std::string& _name)
{
    memset(pieceCount, 0, sizeof(pieceCount));
    
    name = _name;
    type = EgtbType::dtm;
    pawnCount[0] = pawnCount[1] = 0; /// for Chess only
    sortingSides[0] = sortingSides[1] = "";
    attackerSides[0] = attackerSides[1] = "";

    auto prevCh = '9';
    for(auto i = 0, sd = W; i < name.size(); i++) {
        char ch = name[i];
        auto type = GenLib::charactorToPieceType(ch);
        if (type == EMPTY) {
            std::cerr << "Error: don't know the charactor " << ch << " in name " << name << std::endl;
            return false;
        }
        
        auto t = static_cast<int>(type);

        auto c = pieceSorting[t];

        if (type == KING) {
            prevCh = c;
            if (i > 0) {
                sd = B;
            }
            pieceCount[sd][t]++;
            continue;
        }

        pieceCount[sd][t]++;
        
        if (prevCh < c) {
            return false;
        }
        sortingSides[sd] += c;
        prevCh = c;

#ifdef _FELICITY_CHESS_
        if (type == static_cast<int>(PieceType::pawn)) {
            pawnCount[sd]++;
        }
        attackerSides[sd] += c;
#else
        if (t >= ROOK) {
            attackerSides[sd] += c;
        }
        allSides[sd] += c;
#endif
    }
    
#ifdef _FELICITY_CHESS_
    /// EgtbKey::getKey and EgtbFile::setupBoard support up to 4 pieces of the same type for a side
    for(auto sd = 0; sd < 2; sd++) {
        for(auto t = QUEEN; t <= PAWN; t++) {
            if (pieceCount[sd][t] > 4) {
                return false;
            }
        }
    }

    /// Check promotion exceed the limit
    if (name.size() > 6) {
        int promotionCnt[2] = { 0, 0 };
        for(auto sd = 0; sd < 2; sd++) {
            for(auto t = QUEEN; t < PAWN; t++) {
                auto m = t == QUEEN ? 1 : 2;
                if (pieceCount[sd][t] > m) {
                    if (pieceCount[sd][t] > m + 8) {
                        return false;
                    }
                    promotionCnt[sd] += pieceCount[sd][t] - m;
                }
            }
        }
        
        if (promotionCnt[0] + pieceCount[0][PAWN] > 8 || promotionCnt[1] + pieceCount[1][PAWN] > 8) {
            return false;
        }
    }
#endif

#ifdef _FELICITY_XQ_
    /// Index spaces for 3 Pawns exist only when they are the first attackers (EGTB_IDX_PPP_HALF),
    /// 3 Pawns with other attackers (EGTB_IDX_PPP_FULL) and 4-5 Pawns are not supported yet
    {
        int otherAttackers[2] = { 0, 0 };
        for(auto sd = 0; sd < 2; sd++) {
            for(auto t = ROOK; t < PAWN; t++) {
                otherAttackers[sd] += pieceCount[sd][t];
            }
        }
        for(auto sd = 0; sd < 2; sd++) {
            auto pawns = pieceCount[sd][PAWN];
            if (pawns > 3) {
                return false;
            }
            if (pawns == 3) {
                /// the white side is written first in names
                auto before = sd == W ? otherAttackers[W] : otherAttackers[W] + pieceCount[W][PAWN] + otherAttackers[B];
                if (before > 0) {
                    return false;
                }
            }
        }
    }
#endif
    
    return pieceCount[0][KING] == 1 && pieceCount[1][KING] == 1
    && !sortingSides[W].empty()
    && sortingSides[W] >= sortingSides[B]
    
#ifdef _FELICITY_CHESS_
#else
    && attackerSides[0].size() + attackerSides[1].size()
#endif
//    && !isLimited()
    ;
}

bool NameRecord::isLimited() const
{
#ifdef _FELICITY_CHESS_
    /// No limit for chess
    return false;
#else
    /// Don't count endgames:
    /// - B has attackers
    /// - W has two attackers with a Rook
    return false;
#endif
}

bool NameRecord::isValid() const
{
    return ok;
}

bool NameRecord::isValid(const std::string& name)
{
    NameRecord record(name);
    return record.isValid();
}

bool NameRecord::isBothArmed() const
{
    return !sortingSides[W].empty() && !sortingSides[B].empty();
}

bool NameRecord::hasAttackers() const
{
    return !sortingSides[W].empty();
}

bool NameRecord::isSmaller(const NameRecord& other) const
{
#ifdef _FELICITY_XQ_
    auto all = allSides[W].size() + allSides[B].size();
    auto all_o = other.allSides[W].size() + other.allSides[B].size();
    
    if (all != all_o) {
        return all < all_o;
    }
#endif
    
    auto attackers = attackerSides[W].size() + attackerSides[B].size();
    auto attackers_o = other.attackerSides[W].size() + other.attackerSides[B].size();
    
    if (attackers != attackers_o) {
        return attackers < attackers_o;
    }
    
#ifdef _FELICITY_CHESS_
    auto pawns1 = pawnCount[0] + pawnCount[1];
    auto pawns2 = other.pawnCount[0] + other.pawnCount[1];
    if (pawns1 < pawns2) {
        return true;
    }
    if (pawns1 > pawns2) {
        return false;
    }
    
    if (sortingSides[W].size() != other.sortingSides[W].size()) {
        return sortingSides[W].size() < other.sortingSides[W].size();
    }

    if (sortingSides[W] != other.sortingSides[W]) {
        return sortingSides[W] < other.sortingSides[W];
    }
    
    return sortingSides[B] < other.sortingSides[B];

#else
    if (attackerSides[W] != other.attackerSides[W]) {
        return attackerSides[W] < other.attackerSides[W];
    }

    if (attackerSides[B] != other.attackerSides[B]) {
        return attackerSides[B] < other.attackerSides[B];
    }
    
    if (sortingSides[W].size() != other.sortingSides[W].size()) {
        return sortingSides[W].size() < other.sortingSides[W].size();
    }

    if (sortingSides[B].size() != other.sortingSides[B].size()) {
        return sortingSides[B].size() < other.sortingSides[B].size();
    }

    if (sortingSides[W] != other.sortingSides[W]) {
        return sortingSides[W] < other.sortingSides[W];
    }
    
    return sortingSides[B] < other.sortingSides[B];

#endif
}

std::string NameRecord::getSubfolder() const
{
    if (attackerSides[0].empty() || attackerSides[1].empty()) {
        return std::to_string(attackerSides[0].size() + attackerSides[1].size());
    }
    return std::to_string(attackerSides[W].size()) + "-" + std::to_string(attackerSides[B].size());
}

/// Gen a single endgame
bool EgtbGenDb::gen_single(int egtbidx, const std::string& folder, const std::string& name, EgtbType egtbType, CompressMode compressMode)
{
    time_start = GenLib::now();
    
    /// Detect size of each item
    switch (EgtbGenDb::dataItemMode) {
        case DataItemMode::one:
            EgtbGenDb::twoBytes = false;
            break;
        case DataItemMode::two:
            EgtbGenDb::twoBytes = true;
            break;
            
        default:
        {
            
            break;
        }
    }
    
    assert(egtbFile == nullptr);
    egtbFile = new EgtbGenFile();
    egtbFile->create(name, egtbType);
    
    auto sz = egtbFile->getSize();

    /// Codebook cells: -cb always, -nocb never; otherwise when the 2-byte items
    /// (4 bytes per index for both sides, + 0.5 for the flags) do not fit the free memory
    if (codebookMode > 0 || (codebookMode == 0 && egtbFile->isTwoBytes()
                             && (long double)sz * 4.5 + 2.0 * 1024 * 1024 * 1024 > (long double)GenLib::freePhysicalMemory())) {
        egtbFile->getHeader()->setProperty(egtbFile->getHeader()->getProperty() & ~EGTB_PROP_2BYTES);
        egtbFile->codebookInit();
        if (codebookMode == 0) {
            std::cout << "\tcodebook cells: 2-byte items need " << GenLib::formatString((i64)(sz * 4.5))
                      << " bytes, more than the free memory" << std::endl;
        }
    }

    auto bufsz = sz * 2;
    if (egtbFile->isTwoBytes()) bufsz += bufsz;
    if (useBackward) bufsz += sz / 2;
    
    startTimeString = GenLib::currentTimeDate();
    
    std::string msg = std::to_string(egtbidx + 1)
    + ") Start generating " + name
    + ", " + GenLib::formatString(sz)
    + (egtbFile->isTwoBytes() ? ", 2 bytes/item" : egtbFile->codebook ? ", codebook cells" : "")
    + ", main mem sz: " + GenLib::formatString(bufsz);
    showStringWithCurrentTime(msg);

    /// big sub-endgames whole, so the threads probe them without locks;
    /// after removeAllProbedBuffers (end of the init loop) they are read again when probed next.
    /// First let go of what the previous endgame of this session still holds (its sub-endgames,
    /// loaded again by its perpetuation and verification), so the free memory is measured clean
    removeAllProbedBuffers();
    holdSubsWhole(name, bufsz);

    egtbFile->createBuffersForGenerating();
    assert(egtbFile->isValidHeader());
    
    setupThreadRecords(egtbFile->getSize());
    
    if (useBackward) {
        gen_backward(folder);
    } else {
        gen_forward(folder);
    }
    
    auto r = gen_finish(folder, compressMode, verifyMode);
    if (r) {
        auto elapsed = GenLib::now() - time_start;

        std::string msg = "\tGenerated successfully " + name + ", elapsed " + GenLib::formatPeriod(int(elapsed / 1000)) + ",";
        showStringWithCurrentTime(msg);
        std::cout << std::endl;
    }
    return r;
}

bool EgtbGenDb::gen_finish(const std::string& folder, CompressMode compressMode, bool needVerify)
{
#ifdef _FELICITY_XQ_
    perpetuation_process();
#endif
    
    gen_finish_adjust_scores();

    assert(egtbFile->isValidHeader());
    egtbFile->getHeader()->addSide(Side::white);
    egtbFile->getHeader()->addSide(Side::black);

    time_completed = GenLib::now();
    elapsed_gen = time_completed - time_start;
    total_elapsed_gen += elapsed_gen;
    
    if (egtbVerbose) {
        std::cout << "Completed generating " << egtbFile->getName() << ", elapse: " << GenLib::formatPeriod(int(elapsed_gen / 1000)) << ", speed: " << GenLib::formatSpeed((int)(egtbFile->getSize() * 1000 / std::max(1, int(elapsed_gen)))) << std::endl;
    }

    addEgtbFile(egtbFile);

    /// Verify
    elapsed_verify = 0;
    if (needVerify) {
        if (!verifyData(egtbFile)) {
            std::cerr << "Error: verify FAILED for " << egtbFile->getName() << std::endl;
            exit(1);
            return false;
        }
        
        elapsed_verify = GenLib::now() - time_completed;
        total_elapsed_verify += elapsed_verify;
    }
    

    {
        auto t0 = GenLib::now();
        egtbFile->checkAndConvert2bytesTo1();
        std::cout << "\t2-byte check/convert in " << (GenLib::now() - t0) / 1000.0 << " s" << std::endl;
    }

    std::cout << "Total time, generating: " << GenLib::formatPeriod(int(total_elapsed_gen / 1000));
    
#ifdef _FELICITY_XQ_
    if (total_elapsed_perpetuation > 0) {
        std::cout << ", perpetuating: " << GenLib::formatPeriod(int(total_elapsed_perpetuation / 1000));
    }
#endif
    std::cout << ", verifying: " << GenLib::formatPeriod(int(total_elapsed_verify / 1000)) << std::endl;

    std::cout << "\tSaving..." << std::endl;
    auto t0 = GenLib::now();
    if (egtbFile->saveFile(folder, compressMode)) {
        auto t1 = GenLib::now();
        egtbFile->createStatsFile();
        if (egtbFile->codebook) {
            /// From here on the endgame is a sub-endgame of the next ones, read again from its files when
            /// its buffers are dropped (removeAllProbedBuffers): leave codebook mode, take the files' format
            egtbFile->removeBuffers();
            egtbFile->codebookFree();   /// the overflow table (CodebookCells.md)
            egtbFile->codebook = false;
            if (egtbFile->codebookOut2Bytes) {
                egtbFile->getHeader()->addProperty(EGTB_PROP_2BYTES);
            }
        }
        auto t2 = GenLib::now();
        /// where the end of an endgame goes: compressing + writing, stats
        std::cout << "\tsaved in " << (t1 - t0) / 1000.0 << " s, stats file in " << (t2 - t1) / 1000.0 << " s" << std::endl;
        writeLog();

        /// The endgame is saved, so its working files are not needed any more. They are large
        /// (all xiangqi endgames with one attacker leave 8.5 GB of *_tmp/*.tmt next to
        /// 400 MB of data). They exist so an interrupted endgame can continue, which is why they
        /// are removed only after a successful save.
        egtbFile->removeTmpFiles(folder);
        egtbFile = nullptr; /// not delete it because it has been added to the system
        return true;
    }

    std::cerr << "Error: Can't save files. UNSUCCESSFULLY " << egtbFile->getName() << std::endl;
    exit(-1);
    return false;
}

void EgtbGenDb::writeLog()
{
    static bool newSection = true;
    std::string str;
    
    if (newSection) {
        newSection = false;
        str += "\n====== New session, cores: " + std::to_string(MaxGenExtraThreads + 1) + " ======\n";
    }
    str += "\n" + egtbFile->getName()
    + "\n\tsize: " + std::to_string(egtbFile->getSize())
    + "\n\tstart: " + startTimeString
    + "\n\tgen elapsed: " + GenLib::formatPeriod(int(elapsed_gen / 1000));
    
    
#ifdef _FELICITY_XQ_
    if (elapsed_perpetuation > 0) {
        str += "\n\tperpetuation elapsed: " + GenLib::formatPeriod(int(elapsed_perpetuation / 1000));
    }
#endif

    str += "\n\tverify elapsed: " + GenLib::formatPeriod(int(elapsed_verify / 1000))
    + "\n\ttotal gen elapsed: " + GenLib::formatPeriod(int(total_elapsed_gen / 1000));
    
    
#ifdef _FELICITY_XQ_
    if (total_elapsed_perpetuation > 0) {
        str += "\n\ttotal perpetuation elapsed: " + GenLib::formatPeriod(int(total_elapsed_perpetuation / 1000));
    }
#endif
    
    str += "\n\ttotal verify elapsed: " + GenLib::formatPeriod(int(total_elapsed_verify / 1000))
    ;
    

    auto logPath = gen_folder + "gen.log";
    GenLib::appendStringToFile(logPath, str);
}

void EgtbGenDb::gen_finish_adjust_scores()
{
    /// Clean and show some results
    std::atomic<int> maxDTM { 0 };
    std::atomic<i64> unset { 0 };

    /// each index on its own: all threads
    parallelRanges(egtbFile->getSize(), [&](int, i64 fromIdx, i64 toIdx) {
        int mx = 0;
        i64 u = 0;
        for (auto sd = 0; sd < 2; sd++) {
            auto side = static_cast<Side>(sd);
            for (i64 idx = fromIdx; idx < toIdx; idx++) {
                auto score = egtbFile->getScore(idx, side, false); /// held whole: no lock needed
                if (score == EGTB_SCORE_UNSET) {
                    u++;
                    egtbFile->setBufScore(idx, EGTB_SCORE_DRAW, side);

                } else if (score != EGTB_SCORE_DRAW && abs(score) <= EGTB_SCORE_MATE
#ifdef _FELICITY_XQ_
                           && !EgtbFile::isPerpetualScore(score)
#endif
                           ) { /// ignore draws, illegal, perpetual...
                    mx = std::max(mx, EGTB_SCORE_MATE - abs(score));
                }
            }
        }
        unset += u;
        for (auto cur = maxDTM.load(); mx > cur && !maxDTM.compare_exchange_weak(cur, mx); ) {}
    });

    if (egtbVerbose) {
        auto sz = egtbFile->getSize();
        std::cout << "Size: " << sz
        << std::endl;
        
        std::cout << "Stats:\n" << egtbFile->createStatsString() << std::endl;
    }
    /// the header field has only one byte
    egtbFile->getHeader()->setDtm_max(std::min(maxDTM.load(), 255));
}

bool EgtbGenDb::gen_all(std::string folder, const std::string& name, EgtbType egtbType, CompressMode compressMode)
{
    std::cout << "Missing endgames, they will be generated:\n";

    std::vector<std::string> vec = showMissing(name);

    if (!folder.empty()) {
        GenLib::createFolder(folder);
        folder += STRING_PATH_SLASH;
    }
    gen_folder = folder;

    if (vec.empty()) {
        std::cout << "No missing endgames for " << name << std::endl;
        return true;
    }
    
    std::cout << "New session, #cores: " << (MaxGenExtraThreads + 1) << std::endl;

    for(auto egtbidx = 0; egtbidx < vec.size(); egtbidx++) {
        auto aName = vec.at(egtbidx);
        
        auto p = nameMap.find(aName);
        if (p != nameMap.end()) {
            continue;
        }

        NameRecord nameRecord(aName);
        
        auto writtingFolder = folder + nameRecord.getSubfolder();
        GenLib::createFolder(writtingFolder);


        if (!gen_single(egtbidx, writtingFolder, aName, egtbType, compressMode)) {
            std::cerr << "ERROR: generating UNSUCCESSFULLY " << aName << std::endl;
            exit(-1);
            break;
        }
        removeAllProbedBuffers();
    }
        

    std::cout << "Generating ENDED for " << name << std::endl;
    return true;
}


std::vector<std::string> createTestEPDVec(EgtbFile* egtbFile, int countPerEndgame)
{
    std::vector<std::string> epdVec;
    std::set<u64> idSet;
    
    /// for loading data
    egtbFile->getScore(1, Side::white, false);
    
    countPerEndgame = (int)std::min<i64>((i64)countPerEndgame, egtbFile->getSize() / 10);
    
    std::cout << "name: " << egtbFile->getName() << ", sz: " << egtbFile->getSize() << std::endl;
    
    EgtbBoard board;
    
    while(epdVec.size() < countPerEndgame) {

        /// generate idx randomly
        i64 idx = -1;
        for (auto i = 0; i < 1000; i++) {
            auto idx2 = GenLib::rand64() % egtbFile->getSize();
            if (idSet.find(idx2) == idSet.end()) {
                idSet.insert(idx2);
                idx = idx2;
                break;
            }
        }
        
        if (idx < 0) {
            break;
        }

        if (egtbFile->setupBoard(board, idx, FlipMode::none, Side::white)) {
            
            auto r = egtbFile->getIdx(board);
            auto scoreW = egtbFile->getScore(r.key, Side::white, false);
            auto scoreB = egtbFile->getScore(r.key, Side::black, false);
            
            if (scoreW > EGTB_SCORE_MATE || scoreB > EGTB_SCORE_MATE) {
                continue;
            }

            
            auto epdString = board.getFen(false, -1, -1)
            + " id " + std::to_string(r.key)
            + "; c0 \"" + egtbFile->getName()
            + "\"; c1 \"scores=" + std::to_string(scoreW)
            + "," + std::to_string(scoreB)
            + "\""
            ;
            epdVec.push_back(epdString);
        }
        
    }
    
    egtbFile->removeBuffers();

    if (epdVec.size() < countPerEndgame) {
        std::cout << " -> smaller than the request: " << epdVec.size() << std::endl;
    }
    
    return epdVec;
}

void EgtbGenDb::createTestEPD(const std::string& path, int countPerEndgame)
{
    std::cout << "Create samples and save to epd file " << path << std::endl;

    std::ofstream file;
    file.open(path, std::ios::out | std::ios::app);

    for(auto && egtbFile : egtbFileVec) {
        auto vec = createTestEPDVec(egtbFile, countPerEndgame);
        for(auto && s : vec) {
            file << s << "\n";
        }
    }

    file.close();
}

void EgtbGenDb::testEPD(const std::string& path)
{
    std::ifstream file (path); //file just has some sentences
    if (!file) {
        std::cout << "unable to open file" << std::endl;
        return;
    }
    
    std::cout << "Load and test with epd file " << path << std::endl;
    
    EgtbBoard board;
    std::string line;
    int sucCnt = 0, wrongCnt = 0;
    while (getline (file, line))
    {
        auto vec = splitString(line, ';');
        if (vec.size() < 3 || vec[2].find("c1") == std::string::npos) {
            continue;
        }
        board.setFen(vec[0]);
        if (!board.isValid()) {
            continue;
        }
        
        auto egtbFile = getEgtbFile(board);
        if (!egtbFile) {
            continue;
        }

        egtbFile->checkToLoadHeaderAndTables(Side::none);

        auto r = egtbFile->getIdx(board);

        auto scoreW = egtbFile->getScore(r.key, Side::white, false);
        auto scoreB = egtbFile->getScore(r.key, Side::black, false);
        
        auto name = GenLib::extractBetweenString(vec[1]); /// name of endgame
        auto scores = GenLib::extractBetweenString(vec[2]); /// scores=21,0 (white, black scores)
        
        auto sss = splitString(scores, '=');
        if (sss.size() != 2) {
            continue;
        }
        
        sss = splitString(sss[1], ',');
        if (sss.size() != 2) {
            continue;
        }
        
        auto scoreW_ = std::stoi(sss[0]);
        auto scoreB_ = std::stoi(sss[1]);

        if (scoreW == scoreW_ && scoreB == scoreB_) {
            sucCnt++;
        } else {
            wrongCnt++;
            std::cerr << "Wrong " << line << std::endl;
            
            if (wrongCnt > 5000) {
                std::cerr << "Too many error, stopped!" << std::endl;
                return;
            }
        }
    }
    std::cout << "Test DONE! successful count: " << sucCnt << ", fail Count: " << wrongCnt << std::endl;
}


#ifdef _FELICITY_FLIP_MAP_
i64 EgtbGenDb::getFlipIdx(EgtbGenThreadRecord& rcd, i64 idx) const
{
    auto p = flipIdxMap.find(idx);
    return p == flipIdxMap.end() ? -1 : p->second;
}
#else

i64 EgtbGenDb::getFlipIdx(EgtbGenThreadRecord& rcd, i64 idx) const
{
    assert(egtbFile);
    auto flip = rcd.board->needSymmetryFlip();
    
    if (flip != FlipMode::none) {
        rcd.board2->clone(rcd.board);
        rcd.board2->flip(flip);
        assert(rcd.board2->isValid());
        auto sIdx = egtbFile->getIdx(*rcd.board2).key; assert(sIdx >= 0);

        if (idx != sIdx) {
            return sIdx;
        }
    }

    return -1;
}
#endif
