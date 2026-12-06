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

#ifndef Defs_h
#define Defs_h

#include <string>

#include "base/types.h"

#define EGTB_SCORE_MAX                      245


#ifdef _WIN32
    #define uint unsigned int
#endif

#ifdef _WIN32
#define STRING_PATH_SLASH "\\"
#define CHAR_PATH_SLASH '\\'
#else
#define STRING_PATH_SLASH "/"
#define CHAR_PATH_SLASH '/'
#endif

namespace fegtb {
    inline banksia::Side getXSide(banksia::Side side)
    {
        return side == banksia::Side::white ? banksia::Side::black : banksia::Side::white;
    }

    const int ROOK = static_cast<int>(banksia::PieceType::rook);

#ifdef _CHESS_
    const int FirstAttacker = banksia::QUEEN;

#define COL(pos) ((pos) & 7)
#define ROW(pos) ((pos) >> 3)
#else
    const int FirstAttacker = ROOK;
#endif
} // namespace fegtb


enum CompressMode {
    compress_none, compress, compress_optimizing
};

////////////////////////////////////

/*
 * The rank and file are actually not full file & rank but only internal bits 9-2=7 & 10-2=8
 */
#define MASKRANK			            0x7f // 0x1ff
#define MASKFILE			            0xff //0x3ff


#define MATE_BEGIN                      8000
#define MATE_EVAL0                      8200
#define MATE_EVAL1                      8400
#define MATE_EVAL2                      8600
#define MATE                            10000

#define VALUE_ROOK                      1000
#define VALUE_CANNON                    500
#define VALUE_KNIGHT                    450
#define VALUE_PAWN                      100
#define VALUE_ELEPHANT                  250
#define VALUE_ADVISOR                   200


enum ScoreType {
    none = 0, exact = 1, lower = 2, upper = 3
};

enum DataItemMode {
    one, two, autodetect
};

#define MoveMAX                         200
#define PlyMAX                          200

#endif /* Defs_h */
