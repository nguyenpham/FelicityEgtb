/*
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

/*
 A simplified copy of Banksia's src/base/comm.cpp. See base/types.h.
 */

#include <iostream>
#include <mutex>

#include "comm.h"

namespace banksia {

#ifdef _CHESS_
    ChessVariant chessVariant = ChessVariant::standard;
#else
    ChessVariant chessVariant = ChessVariant::xq;
#endif

    // ------------------------------------------------------------------------
    //  Name tables
    // ------------------------------------------------------------------------

    static const char* pieceTypeName = ".kqrbnpx";

    /// The standard set only (Bishop, kNight). Banksia also writes the wiki set
    /// (Elephant, Horse), which an endgame generator does not need.
    static const char* xqPieceTypeName = ".kabrcnpx";

    const char* reasonStrings[] = { "*",
                                    "mate",
                                    "stalemate",
                                    "repetition",
                                    "resign",
                                    "fifty moves",
                                    "insufficient material",
                                    "illegal move",
                                    "timeout",
                                    "adjudication by lengths",
                                    "adjudication by egtb",
                                    "adjudication by online egtb",
                                    "adjudication by engines' scores",
                                    "adjudication by human",
                                    "perpetual chase",
                                    "both perpetual chases",
                                    "extra comment",
                                    "crash",
                                    "abort",
                                    nullptr };

    // noresult, win, draw, loss
    static const char* resultStrings[] = { "*", "1-0", "1/2-1/2", "0-1", nullptr };
    static const char* resultStrings_short[] = { "*", "1-0", "0.5", "0-1", nullptr };

    static const char* sideStrings[] = { "black", "white", "none", nullptr };
    static const char* shortSideStrings[] = { "b", "w", "n", nullptr };

    static const char* variantStrings[] = { "xiangqi", "jieqi", "standard", "chess960", "unknown", nullptr };

    /// Indexed by ChessVariant, so the order must match types.h exactly:
    /// xq, jieqi, standard, chess960, none.
    static const char* originFens[]
            = { "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1",
                "xxxxkxxxx/9/1x5x1/x1x1x1x1x/9/9/X1X1X1X1X/1X5X1/9/XXXXKXXXX w - - 0 1",
                "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq",
                "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq",
                "" };

    static const int variantCount = static_cast<int>(ChessVariant::none) + 1;

    static_assert(sizeof(originFens) / sizeof(originFens[0]) == variantCount,
                  "originFens must have one entry per ChessVariant");

    std::string getOriginFen(ChessVariant variant)
    {
        auto idx = static_cast<int>(variant);
        if (idx < 0 || idx >= variantCount) {
            return "";
        }
        return originFens[idx];
    }

    bool isChessFamily(ChessVariant variant)
    {
        return variant == ChessVariant::standard || variant == ChessVariant::chess960;
    }

    bool isXqFamily(ChessVariant variant)
    {
        return variant == ChessVariant::xq || variant == ChessVariant::jieqi;
    }

    char chessPieceType2Char(int pieceType)
    {
        return pieceTypeName[pieceType];
    }

    int chessCharactorToPieceType(char ch)
    {
        if (ch >= 'A' && ch <= 'Z') {
            ch += 'a' - 'A';
        }
        const char* p = strchr(pieceTypeName, ch);
        if (p != nullptr) {
            return static_cast<int>(p - pieceTypeName);
        }
        return EMPTY;
    }

    int chessCoordinateStringToPos(const std::string& str)
    {
        if (str.size() < 2) {
            return -1;
        }
        auto colChr = str[0], rowChr = str[1];
        if (colChr >= 'a' && colChr <= 'h' && rowChr >= '1' && rowChr <= '8') {
            int col = colChr - 'a';
            int row = rowChr - '1';
            return (7 - row) * 8 + col;
        }
        return -1;
    }

    std::string chessPosToCoordinateString(int pos)
    {
        auto row = pos / 8, col = pos % 8;

        char buf[5];
        buf[0] = char('a' + col);
        buf[1] = char('0' + 8 - row);
        buf[2] = 0;
        return buf;
    }

    int xqCharactorToPieceType(char ch)
    {
        if (ch >= 'A' && ch <= 'Z') {
            ch += 'a' - 'A';
        }

        /// Fold the wiki set onto the standard one, so a FEN written either way
        /// reads the same.
        if (ch == 'e')
            ch = 'b';
        else if (ch == 'h')
            ch = 'n';

        const char* p = strchr(xqPieceTypeName, ch);
        /// strchr returns null for a character that is not a piece letter --
        /// a digit or a '/' in a FEN, say. Subtracting the base pointer from
        /// that null was undefined behaviour and in practice produced a large
        /// bogus piece type rather than EMPTY.
        if (!p || ch == 0) {
            return EMPTY;
        }
        return static_cast<int>(p - xqPieceTypeName);
    }

    std::string resultType2String(ResultType type, bool shortFrom)
    {
        auto t = static_cast<int>(type);
        if (t < 0 || t > 3) t = 0;
        return shortFrom ? resultStrings_short[t] : resultStrings[t];
    }

    std::string reasonType2String(ReasonType type)
    {
        auto t = static_cast<int>(type);
        if (t < 0) t = 0;
        return reasonStrings[t];
    }

    std::string side2String(Side side, bool shortFrom)
    {
        auto sd = static_cast<int>(side);
        if (sd < 0 || sd > 1) sd = 2;
        return shortFrom ? shortSideStrings[sd] : sideStrings[sd];
    }

    Side string2Side(std::string s)
    {
        toLower(s);
        for (auto i = 0; sideStrings[i]; i++) {
            if (sideStrings[i] == s || shortSideStrings[i] == s) {
                return static_cast<Side>(i);
            }
        }
        return Side::none;
    }

    std::string chessVariant2String(ChessVariant variant)
    {
        auto t = static_cast<int>(variant);
        if (t < 0 || t > static_cast<int>(ChessVariant::none)) t = 0;
        return variantStrings[t];
    }

    char xqPieceType2Char(int pieceType)
    {
        return xqPieceTypeName[pieceType];
    }

    std::string xqPosToCoordinateString(int pos)
    {
        int row = 9 - pos / 9, col = pos % 9;
        return char('a' + col) + std::to_string(row);
    }

    static auto& consoleMutex() // built on first use, not at load time (clazy non-pod-global-static)
    {
        static std::mutex v;
        return v;
    }

    void printText(const std::string& str)
    {
        std::lock_guard<std::mutex> dolock(consoleMutex());
        std::cout << str << std::endl;
    }

    void Obj::printOut(const char* msg) const
    {
        if (msg) {
            std::cout << msg << std::endl;
        }
        std::cout << toString() << std::endl;
    }

} // namespace banksia
