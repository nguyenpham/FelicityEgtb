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
 A simplified copy of Banksia's src/base/comm.h (and Obj from jsonable.h). See base/types.h.
 */

#ifndef FELICITY_BASE_COMM_H
#define FELICITY_BASE_COMM_H

#include <cassert>
#include <cstring>
#include <string>
#include <vector>

#include "types.h"

#include "strutil.h"
#include "fileutil.h"

namespace banksia {

#ifdef _WIN32
    inline const std::string folderSlash = "\\";
#else
    inline const std::string folderSlash = "/";
#endif

    /// The root of the printable-object hierarchy: something that can say
    /// whether it is valid and describe itself (from Banksia's jsonable.h)
    class Obj
    {
    public:
        virtual ~Obj() { }
        virtual const char* className() const { return "Obj"; }

        virtual bool isValid() const { return false; }
        virtual std::string toString() const { return ""; }
        virtual void printOut(const char* msg = nullptr) const;
        virtual void printOut(const std::string& msg) const { printOut(msg.c_str()); }
    };

    /// The family this binary was built for; see types.h.
    extern ChessVariant chessVariant;

    // ------------------------------------------------------------------------
    //  Board vocabulary
    // ------------------------------------------------------------------------

    int chessCoordinateStringToPos(const std::string& str);
    std::string chessPosToCoordinateString(int pos);
    char chessPieceType2Char(int pieceType);
    int chessCharactorToPieceType(char ch);

    std::string xqPosToCoordinateString(int pos);
    char xqPieceType2Char(int pieceType);

    /// Accepts either xiangqi character set: the wiki set's 'e' (elephant) and
    /// 'h' (horse) are folded onto the standard 'b' and 'n'. Returns EMPTY for
    /// anything that is not a piece letter.
    int xqCharactorToPieceType(char ch);

    bool isChessFamily(ChessVariant variant);
    bool isXqFamily(ChessVariant variant);

    /// The starting position of a variant
    std::string getOriginFen(ChessVariant variant);

    // ------------------------------------------------------------------------
    //  Names of things
    // ------------------------------------------------------------------------

    extern const char* reasonStrings[];

    std::string resultType2String(ResultType type, bool shortFrom = false);
    std::string reasonType2String(ReasonType type);

    std::string side2String(Side side, bool shortFrom = true);
    Side string2Side(std::string s);

    std::string chessVariant2String(ChessVariant variant);

    /// One line to stdout, serialised against other threads doing the same.
    void printText(const std::string& str);

} // namespace banksia

#endif // FELICITY_BASE_COMM_H
