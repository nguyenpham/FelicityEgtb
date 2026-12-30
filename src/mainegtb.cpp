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

#include <iostream>
#include <thread>
#include <map>
#include <algorithm>
#include <iomanip>

#include "fegtb/fegtbdb.h"
#include "base/comm.h"

#include "fegtbgen/egtbgendb.h"

#include "fegtbgen/compresslib.h"

#include "xq/xqchasejudge.h"

using namespace fegtb;
using namespace banksia;

void chessDbAnalyse();

void quickTest();
void doResearch();
bool probeFen(EgtbDb&, const std::string& fenString, bool allmovescores);

#ifdef _FELICITY_CHESS_
const int maxAttackers = 5;
#else
const int maxAttackers = 3;
#endif

static void show_usage(std::string name)
{
    /// Basic guides
    std::cerr << "Usage: " << name << " <option>\n"
    << "Options:\n"
    << "  -h          Show this help message\n"
    << "  -core N     Number of cores allowed to use\n"
//    << "\t-ram N\t\tTell program RAM in GB allowed to use\n"
    << "  -n NAME     The endgame name"
#ifdef _FELICITY_CHESS_
    << " (kqrbnp)"
#else
    << " (kabrcnp: for king, advisor, bishop/elephant, rook, cannon, knight, pawn)"
#endif
    << "; could be a number of attackers\n"
    << "  -i           Show info of all existent endgames\n"
    << "  -subinfo     Show sub endgames\n"
	<< "  -fen FEN     FEN string to probe (must be the last option)\n"
    << "  -fenfile F   Text file of FEN strings to probe, one per line\n"
    << "  -allmovescores Print scores of all moves when probing\n"
    << "  -bestline    Print the best line of the -fen position as a PGN game\n"
    << "  -perft N     Run perft to depth N (with -fen for a given position)\n"
    << "  -stats       Show statistics of endgames\n"
    << "  -d FOLDER    Egtb data folder, default is db inside program folder\n"
    << "  -d2 FOLDER   Second egtb data folder, for comparing, converting\n"
    << "  -verbose     Verbose - print more information\n"
    << "\n"
    << "  -g           Generate\n"
    << "  -genforward  Generate using forward move generator (default is backward)\n"
//    << "  -c           Compare (need another folder d2)\n"
//    << "  -maxsize     Max index size of endgames in Giga (\"-maxsize 8\" means 8 G indexes) for generating\n"
//    << "  -minset      Min set of sub endgames for generating / showing\n"
//    << "  -zip         Compress endgames (create .ztb files)\n"
//    << "  -unzip       Uncompress endgames (create .xtb files)\n"
    << "  -v           Verify endgames (exact name or attack pieces such as ch, r-h)\n"
    << "  -vidx        Verify indeces (boards <-> indeces)\n"
    << "  -vbyside     Verify one side at a time, the other side held whole (half the memory); used by\n"
    << "               itself when both sides whole do not fit the free memory\n"
//    << "  -speed       Test speed\n"
    << "  -1           1 byte per item (it fails if the distance to mate is too long)\n"
    << "  -2           2 bytes per item (default, converted to 1 byte if possible)\n"
    << "  -noverify    Turn off verifying\n"
    << "  -cache GB    Memory for decoded blocks of big sub-endgames, all together (default 0.0625)\n"
    << "  -subram GB   Memory for holding big sub-endgames whole, so threads probe them without locks\n"
    << "               (default -1 = free RAM less the endgame's own buffers and 3 GB; 0 = never)\n"
    << "  -perplimit N Xiangqi: exit with code 3, writing nothing, when one start of the perpetual\n"
    << "               check/chase search passes N nodes; print the search's nodes per lap\n"
    << "  -perpfen FEN Xiangqi, with -g: search only this start (quoted FEN, side to move = side\n"
    << "               searched) in lap -perplap L (default 1), no node limit, for -perptime S\n"
    << "               seconds (default 1800); print nodes per depth; exit, writing nothing\n"
    << "  -perpcheck M Xiangqi: perpetual-check search: fast (default), old, or cmp (run both on\n"
    << "               every start, use the old result, print the differences)\n"
    << "  -perpattr N  Xiangqi, fast check search: make the start's attractor after N nodes\n"
    << "               (default 100000; 0 = at once, for tests)\n"
    << "  -cb          codebook cells: 1 byte per position and side while generating, any score\n"
    << "               (2.5 bytes per index with the flags, instead of 4.5); same files. Used by\n"
    << "               itself when 2-byte items do not fit the free memory; -nocb: never\n"
    << "  -cbovf MB    codebook cells: the most memory for the overflow table (default 2048); a cell\n"
    << "               whose score has no code (past 251 different scores) takes 8 bytes there\n"
    << "  -cbcodes N   codebook cells, tests: at most N codes (default 251), the other scores overflow\n"
    << "  -perpchecklen N Xiangqi, check search (old and fast): at most N positions on a line\n"
    << "               (default 120 = DRAW_LEN, the 60-move rule; 0 = no limit)\n"
    << "  -perpmemos N Xiangqi, fast check search: failure memos kept per position (default 8)\n"
    << "  -perpnodepthcut  Xiangqi, fast check search: no depth-aware attractor cut (tests)\n"
    << "  -perpcachemb N  Xiangqi, fast check search: the most one start's cache may use, MB (default 2048);\n"
    << "               past it as past -perplimit (left out with -perpskip, else exit 5)\n"
    << "  -perpcachetotalmb N  Xiangqi, fast check search: the most the caches of all threads may use together,\n"
    << "               MB (default: free memory at each lap - 3 GB); past it a start above its share gives way\n"
    << "  -nochaseprune  Xiangqi, comparisons only: the chase search without its filter (same results, slower)\n"
    << "  -perpskip    Xiangqi, with -perplimit: a check- or chase-search start past the limit is left out\n"
    << "               (printed: PERPETUATION SKIPPED) instead of ending the generation (exit 3)\n"
    << "\n"
    << "Example:\n"
#ifdef _FELICITY_CHESS_
    << "  " << name << " -n krpkp -subinfo\n"
    << "  " << name << " -n kbbkp -d d:\\mainegtb -g\n"
    << "  " << name << " -n 3 -d d:\\mainegtb -g -core 8\n"
    << "  " << name << " -d d:\\mainegtb -fen K7/8/7k/8/8/1Rp5/8/8 w - - 0 2\n"
    << "  " << name << " -n kqrkrn -v\n"
    << "  " << name << " -n 2 -vidx\n"
    << "  " << name << " -n rn -v\n"
    << "  " << name << " -n r-n -v\n"
#else
    << "  " << name << " -n knpaabbkaabb -subinfo\n"
    << "  " << name << " -n 2 -vidx\n"
    << "  " << name << " -n kraabbkaabb -d d:\\mainegtb -g\n"
    << "  " << name << " -n 1 -d d:\\mainegtb -g -core 4\n"
    << "  " << name << " -d d:\\mainegtb -fen 3ak4/4a4/9/9/9/9/n8/3AK4/9/3A5 b 0 0\n"
    << "  " << name << " -n kraaeekaaee -v\n"
    << "  " << name << " -n rn -v\n"
    << "  " << name << " -n r-n -v\n"
#endif
//    << "  " << name << " -n krcpakrc -g -minset\n"
	<< std::endl;
}


static void prePocessName(std::string& endgameName, bool& isExactName)
{
    if (endgameName.empty()) {
        return;
    }
    
    auto k = std::count(endgameName.begin(), endgameName.end(), 'k');
    if (k != 0 && k != 2) {
        endgameName = "";
        return;
    }

    isExactName = k == 2;

#ifdef _FELICITY_CHESS_
    if (k == 0) {
        auto p = endgameName.find('-');
        if (p == std::string::npos) {
            endgameName = "k" + endgameName + "k";
        } else {
            auto s0 = endgameName.substr(0, p);
            auto s1 = endgameName.substr(p + 1);
            endgameName = "k" + s0 + "k" + s1;
        }
    }
#else
    if (k == 0) {
        auto p = endgameName.find('-');
        if (p == std::string::npos) {
            endgameName = "k" + endgameName
            + "aabbkaabb";
        } else {
            auto s0 = endgameName.substr(0, p);
            auto s1 = endgameName.substr(p + 1);
            
            if (!GenLib::isInteger(s0) && !GenLib::isInteger(s1)) {
                endgameName = "k" + s0 + "aabbk" + s1 + "aabb";
            }
        }
    }

    if (endgameName.find('*') != std::string::npos) {
        isExactName = false;
        GenLib::replaceString(endgameName, "*", "aabb");
    }
#endif

}

int main(int argc, char* argv[])
{    
#if defined(_MSC_VER)
	setvbuf(stdout, 0, _IOLBF, 4096);
#endif

        
    static const auto programName = "egtbgen";
    std::cout << "Felicity EGTB generator for " << EGTB_MAJOR_VARIANT
    << ", by Nguyen Hong Pham, version: " << EGTB_VERSION_STRING
    << "\n" << std::endl;

    if (argc < 2) {
        show_usage(programName);
        return 1;
    }
    
    EgtbKey::initOnce();

#ifdef _FELICITY_XQ_
    /// -selftest: the speed-ups that must return exactly what the plain code does
    for (auto i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "-selftest") {
            auto bad = EgtbKey::selfTestDefenceKeys();
            bad += XqBoard::selfTestIncheck(5000000);
            return bad == 0 ? 0 : 1;
        }
    }
#endif
    
    std::map <std::string, std::string> argmap;

    for (auto i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg.empty() || arg.at(0) != '-' || arg == "-h" || arg == "--help") {
            show_usage(programName);
            return 0;
        }
        std::string str = arg;
        auto ok = true;

        /// parametters with following ones
        if (arg == "-core" || arg == "-ram" || arg == "-n" || arg == "-fen" || arg == "-fenfile"
            || arg == "-d" || arg == "-d2" || arg == "-epd"
            || arg == "-test"
            || arg == "-maxsize" || arg == "-perft" || arg == "-perplimit" || arg == "-cache" || arg == "-subram"
            || arg == "-perpfen" || arg == "-perplap" || arg == "-perptime" || arg == "-perpcheck" || arg == "-perpattr" || arg == "-perpchecklen" || arg == "-perpmemos" || arg == "-perpcachemb" || arg == "-perpcachetotalmb" || arg == "-trace" || arg == "-cbovf" || arg == "-cbcodes") {
            if (i + 1 < argc) {
                i++;
                str = argv[i];

                /// -fen should be the last one
				if (arg == "-fen") {
					while (i + 1 < argc) {
						i++;
						str += " ";
						str += argv[i];
					}
				}
            } else {
                ok = false;
            }
        }

        if (!ok || str.empty()) {
            std::cerr << arg << " requires one argument." << std::endl;
            return 1;
        }
        argmap[arg] = str;
    }

    if (argmap.find("-perft") != argmap.end()) {
        auto depth = -1;
        auto s = argmap["-perft"];
        if (GenLib::isInteger(s)) {
            depth = std::stoi(s);
        }

        if (depth > 0) {
            std::string fenString;
            if (argmap.find("-fen") != argmap.end()) {
                fenString = argmap["-fen"];
            }
            
            EgtbBoard board;
            board.setFen(fenString);
            board.perft(depth);
        } else {
            std::cerr << " -perft requires a positive number." << std::endl;
        }
        return 0;
    }
    
    const auto separator = CHAR_PATH_SLASH;
    std::string egtbFolder, egtbFolder2;

    if (argmap.find("-d") != argmap.end()) {
        egtbFolder = argmap["-d"];
    } else {
        std::string base, s = argv[0];

        if (s.find(separator) == std::string::npos) {
            base = ".";
        }
        else {
            base = s.substr(0, s.find_last_of(separator));
        }
        egtbFolder = base + separator + "db";
    }

    if (argmap.find("-d2") != argmap.end()) {
        egtbFolder2 = argmap["-d2"];
    }
    
    if (argmap.find("-test") != argmap.end()) {
        if (argmap.find("-epd") != argmap.end()) {
            auto epdPath = argmap["-epd"];
            
            EgtbGenDb egtbGenDb;
            egtbGenDb.preload(egtbFolder, EgtbMemMode::tiny);
            
            auto test = argmap["-test"];
            if (test == "create") {
                auto countPerEndgame = 10000;
                egtbGenDb.createTestEPD(epdPath, countPerEndgame);
            } else
            if (test == "test") {
                egtbGenDb.testEPD(epdPath);
            } else {
                std::cerr << "Unknown test command " << test << std::endl;
            }
        }
        return 0;
    }
    
    egtbVerbose = argmap.find("-verbose") != argmap.end();
    
    if (argmap.find("-genforward") != argmap.end()) {
        EgtbGenDb::useBackward = false;
    }

    if (argmap.find("-cache") != argmap.end()) {
        /// -cache GB: memory for decoded blocks of the sub-endgames held in tiny mode (120 M indexes and more),
        /// all of them together, and a quarter of it (at most 1 GB) per endgame and side. Default 64 MB in all and
        /// 1 MB per side. Bounded, so it cannot run the computer out of memory; it changes no result
        auto gb = std::atof(argmap["-cache"].c_str());
        if (gb > 0) {
            auto total = static_cast<i64>(gb * 1024 * 1024 * 1024);
            EgtbFile::setBlockCacheBudget(total);
            EgtbFile::setBlockCacheBytes(static_cast<int>(std::min<i64>(total / 4, 1LL << 30)));
        }
    }
    if (argmap.find("-maxsize") != argmap.end()) {
        EgtbGenDb::maxEndgameSize = std::atoi(argmap["-maxsize"].c_str()) * 1024LL * 1024LL * 1024LL;
    }
    if (argmap.find("-noverify") != argmap.end()) {
        EgtbGenDb::verifyMode = false;
    }
    if (argmap.find("-perplimit") != argmap.end()) {
        EgtbGenDb::perpNodeLimit = std::atoll(argmap["-perplimit"].c_str());
    }
    if (argmap.find("-perpfen") != argmap.end()) {
        EgtbGenDb::perpProbeFen = argmap["-perpfen"];
    }
    if (argmap.find("-perplap") != argmap.end()) {
        EgtbGenDb::perpProbeLap = std::atoi(argmap["-perplap"].c_str());
    }
#ifdef _FELICITY_XQ_
    /// the perpetual check/chase search exists only in the xiangqi generator (perpcheck_xq.cpp)
    if (argmap.find("-perpcheck") != argmap.end()) {
        auto s = argmap["-perpcheck"];
        if (s == "old") EgtbGenDb::perpCheckMode = EgtbGenDb::PERPCHECK_OLD;
        else if (s == "cmp") EgtbGenDb::perpCheckMode = EgtbGenDb::PERPCHECK_CMP;
        else if (s == "fast") EgtbGenDb::perpCheckMode = EgtbGenDb::PERPCHECK_FAST;
        else {
            std::cerr << "-perpcheck: old, fast or cmp" << std::endl;
            return 1;
        }
    }
    if (argmap.find("-perpattr") != argmap.end()) {
        PerpCheckCache::AttractorAfter = std::atoll(argmap["-perpattr"].c_str());
    }
    if (argmap.find("-perpattrfwd") != argmap.end()) {
        PerpCheckCache::AttractorForward = true;   /// the forward attractor (tests; the default is backward)
    }
    if (argmap.find("-perpnodepthcut") != argmap.end()) {
        PerpCheckCache::DepthCut = false;          /// no depth-aware attractor cut (tests; the default is on)
    }
    if (argmap.find("-perpcachemb") != argmap.end()) {
        /// the most a check-search start's cache may use, MB (default 2048): past it, as past -perplimit
        PerpCheckCache::StartBytes = size_t(std::max(64LL, std::atoll(argmap["-perpcachemb"].c_str()))) << 20;
    }
    if (argmap.find("-perpcachetotalmb") != argmap.end()) {
        /// the most the check-search caches of all threads may use together, MB (default: the free memory
        /// when each lap starts - 3 GB): past it, a start above its share (this / threads) as past -perplimit
        PerpCheckCache::TotalLimit = i64(std::max(256LL, std::atoll(argmap["-perpcachetotalmb"].c_str()))) << 20;
        PerpCheckCache::TotalLimitByHand = true;
    }
    if (argmap.find("-nochaseprune") != argmap.end()) {
        EgtbGenDb::perpChasePrune = false;
    }
    if (argmap.find("-perpskip") != argmap.end()) {
        EgtbGenDb::perpSkip = true;   /// a check-search start past -perplimit is left out, not the end of the run
    }
    if (argmap.find("-perpmemos") != argmap.end()) {
        PerpCheckCache::MemoSlots = std::max(1, std::atoi(argmap["-perpmemos"].c_str())); /// failure memos per node (default 8)
    }
#endif
    if (argmap.find("-trace") != argmap.end()) {
        auto t = argmap["-trace"];
        EgtbGenFile::traceIdx = std::atoll(t.c_str());
        auto comma = t.find(',');
        if (comma != std::string::npos) {
            EgtbGenFile::traceIdx2 = std::atoll(t.c_str() + comma + 1);
        }
    }
#ifdef _FELICITY_XQ_
    if (argmap.find("-perpchecklen") != argmap.end()) {
        EgtbGenDb::perpCheckLen = std::atoll(argmap["-perpchecklen"].c_str());
    }
#endif
    if (argmap.find("-perptime") != argmap.end()) {
        EgtbGenDb::perpProbeSeconds = std::atoll(argmap["-perptime"].c_str());
    }

    if (argmap.find("-cb") != argmap.end()) {
        EgtbGenDb::codebookMode = 1;
    }
    if (argmap.find("-cbovf") != argmap.end()) {
        /// codebook cells: the size of the overflow table (docs/CodebookCells.md, the overflow table)
        EgtbGenFile::codebookOverflowMB = std::max<i64>(1, std::atoll(argmap["-cbovf"].c_str()));
    }
    if (argmap.find("-cbcodes") != argmap.end()) {
        /// tests: give out at most N codes, so the overflow table takes the other scores
        EgtbGenFile::codebookMaxCodes = std::max(1, std::min(251, std::atoi(argmap["-cbcodes"].c_str())));
    }
    if (argmap.find("-nocb") != argmap.end()) {
        EgtbGenDb::codebookMode = -1;
    }
    if (argmap.find("-1") != argmap.end()) {
        EgtbGenDb::twoBytes = false;
        EgtbGenDb::dataItemMode = DataItemMode::one;
    }

    if (argmap.find("-2") != argmap.end()) {
        EgtbGenDb::twoBytes = true;
        EgtbGenDb::dataItemMode = DataItemMode::two;
    }

	EgtbBoard board;

    auto showInfo = false;
    if (argmap.find("-i") != argmap.end() || argmap.find("-fen") != argmap.end() || argmap.find("-fenfile") != argmap.end()) {
        showInfo = true;

        EgtbDb egtbDb;
        egtbDb.preload(egtbFolder, EgtbMemMode::tiny);

		if (argmap.find("-i") != argmap.end()) {
            auto cnt = 0;
            i64 sz = 0;
            for(auto && egtb : egtbDb.egtbFileVec) {
                cnt++;
                sz += egtb->getSize();
                std::cout << cnt << ") " << egtb->getName() << ", " << GenLib::formatString(egtb->getSize()) << std::endl;
            }

            std::cout  << "Total: #" << cnt << ", sz: " << GenLib::formatString(sz) << std::endl;
            return 0;
		}
		
        if (argmap.find("-fen") != argmap.end()) {
			auto fenString = argmap["-fen"];
            
            if (argmap.find("-bestline") != argmap.end()) {
#ifdef _FELICITY_XQ_
                if (argmap.find("-bestlineold") != argmap.end()) {
                    egtbDb.getBestLine(fenString);
                } else {
                    egtbDb.getBestLineXq(fenString);   /// perpetual values, 60-move rule
                }
#else
                egtbDb.getBestLine(fenString);
#endif
            } else {
                auto allMoveScores = argmap.find("-allmovescores") != argmap.end();
                return probeFen(egtbDb, fenString, allMoveScores) ? 0 : 1;
            }
			return 0;
        }
        
        {
            auto fileName = argmap["-fenfile"];
            auto array = GenLib::readFileToLineArray(fileName);
            for(auto && str : array) {
                auto fenString = trim(str);
                if (!fenString.empty()) {
                    probeFen(egtbDb, fenString, argmap.find("-allmovescores") != argmap.end());
                }
            }
            return 0;
		}
    }

    std::string orgName = "";
    if (argmap.find("-n") != argmap.end()) {
        orgName = argmap["-n"];
    }
    
    auto isExactName = true;
    std::string endgameName = orgName;
    
    if (GenLib::isInteger(endgameName)) {
        isExactName = false;
        auto n = std::stoi(endgameName);
        if (n <= 0 || n > maxAttackers) {
            std::cerr << "Error: the number of attackers in para -n should be > 0 and <= " << maxAttackers << std::endl;
            return 1;
        }
    } else {
        prePocessName(endgameName, isExactName);
    }
        
    auto subinfo = argmap.find("-subinfo") != argmap.end();
    auto includeSubs = !isExactName || subinfo;
    auto nameVec = EgtbGenDb::parseName(endgameName, includeSubs);

    if (nameVec.empty()) {
        if (!showInfo) {
            std::cerr << "Error: -n must be an endgame name or a number (of attackers)" << std::endl;
        }
        
        if (isExactName) {
            NameRecord record(endgameName);
            if (!record.isValid()) {
                std::cerr 
                << "Error: name " << endgameName << " is INVALID. Order for left-right sides:\n\t1) attacker numbers (more on left)\n\t2) stronger attacker (stronger on left when attackers are the same)\n"
#ifdef _FELICITY_CHESS_
                << "\t3) Attackers must be in order q, r, b, n, p\nE.g: kqrkr, krbbkp, r-b, r-p, kqpkr, rn-r\n"
#else
                << "\t3) defender number (more on left)\n\t4) advisor > elephant.\nAttackers must be in order r, c, n, p\nE.g: krakr, krbbkra, r-c, r-p, kppkr, pp-r\n"
#endif
                << std::endl;
            }
        }
        return 1;
    }
        
    if (argmap.find("-core") != argmap.end()) {
        auto core = std::atoi(argmap["-core"].c_str());
        if (core > 0) {
            MaxGenExtraThreads = core - 1;
        }
    }
    /// whole sub-endgames are decoded by all the threads
    egtbLoadThreads = MaxGenExtraThreads + 1;

    if (argmap.find("-vbyside") != argmap.end()) {
        EgtbGenDb::verifyBySide = true;
    }
    if (argmap.find("-subram") != argmap.end()) {
        auto gb = std::atof(argmap["-subram"].c_str());
        EgtbGenDb::subRamBytes = gb < 0 ? -1 : static_cast<i64>(gb * 1024 * 1024 * 1024);
    }

    /////////////////////////////////////////////////
    /// Display info
    /////////////////////////////////////////////////
    if (subinfo) {
        EgtbGenDb::showSubTables(nameVec, EgtbType::dtm);
        return 0;
    }
    
    /////////////////////////////////////////////////
    /// Stats
    /////////////////////////////////////////////////
    if (argmap.find("-stats") != argmap.end()) {
        EgtbGenDb egtbGenFileMng;
        egtbGenFileMng.preload(egtbFolder, EgtbMemMode::smart);
        egtbGenFileMng.showStats(nameVec);
        return 0;
    }

    /////////////////////////////////////////////////
    /// Generate & modify data
    /////////////////////////////////////////////////
    if (argmap.find("-g") != argmap.end()) {
        EgtbGenDb egtbGenFileMng;

        /// smart, not all: -g preloads every already-generated endgame in the folder as a
        /// potential sub for probing. At 5 men, an endgame's sub tree can sum to billions of
        /// positions (knkpp's 40 subs total 2.3 billion), too many to load fully. "smart" keeps
        /// small subs fully resident (fast) and loads large ones through EgtbFile's budgeted block
        /// cache instead.
        egtbGenFileMng.preload(egtbFolder, EgtbMemMode::smart);

        return egtbGenFileMng.gen_all(egtbFolder, endgameName, EgtbType::dtm, CompressMode::compress) ? 0 : 1;
    }

    /////////////////////////////////////////////////
    // Verify functions
    /////////////////////////////////////////////////

    if (argmap.find("-v") != argmap.end()) {
        EgtbGenDb egtbGenFileMng;
        egtbGenFileMng.preload(egtbFolder, EgtbMemMode::smart);
        return egtbGenFileMng.verifyData(nameVec) ? 0 : 1;
    }
    
    if (argmap.find("-vidx") != argmap.end()) {
        EgtbGenDb egtbGenFileMng;
        return egtbGenFileMng.verifyIndexes(nameVec) ? 0 : 1;
    }
    
    return 0;
}

bool probeFen(EgtbDb& egtbDb, const std::string& fenString, bool allMoveScores)
{
    EgtbBoard board;
    board.setFen(fenString);
    if (board.isValid()) {
        board.printOut("Board to probe");
        
        auto score = egtbDb.getScore(board);
        auto idx = egtbDb.getKey(board);
        std::cout << "score: " << score << ", explaination: " << EgtbFile::explainScore(score) << ", idx: " << idx << std::endl;
        
        if (allMoveScores) {
            auto side = board.side, xside = getXSide(side);
            auto moveList = board.gen(side);
            for(auto && move : moveList) {
                board.make(move);
                if (!board.isIncheck(side)) {
                    auto score = egtbDb.getScore(board, xside);
                    auto idx = egtbDb.getKey(board);
                    board.printOut("after move " +
                                   board.moveString_coordinate(move) +
                                   ", score: " + std::to_string(score) + ", idx: " + std::to_string(idx));
                }
                board.takeBack();
            }
            
        }
        return true;
    }
    
    std::cerr << "Error: fen is invalid\n";
    return false;
}

