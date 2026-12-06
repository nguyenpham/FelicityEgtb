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
 The core of Felicity Egtb (base/, chess/, xq/) is a simplified copy of the core
 of Banksia (src/base, chess, xq). It keeps the same names, classes and
 functions so the endgame code in fegtb/ compiles unchanged in both projects, and
 drops everything an endgame generator does not need or that costs speed: hash
 keys, mutexes, notations, PGN/EPD, engine scores, ECO, Jieqi.
 */

#ifndef FELICITY_BASE_TYPES_H
#define FELICITY_BASE_TYPES_H

#include <cstdint>

/// Short names for the fixed-width integer types, used throughout the tree
using i16 = std::int16_t;
using u16 = std::uint16_t;
using i32 = std::int32_t;
using u32 = std::uint32_t;
using u8 = std::uint8_t;
using i64 = std::int64_t;
using u64 = std::uint64_t;

namespace banksia {

    /// The same order as Banksia
    enum class ChessVariant { xq, jieqi, standard, chess960, none };

    enum class PieceTypeStd { empty, king, queen, rook, bishop, knight, pawn };

    enum class PieceTypeXq { empty, king, advisor, elephant, rook, cannon, horse, pawn };

#ifdef _CHESS_
#define PieceType PieceTypeStd

#define BOARD_SZ 64
#define COLUMN_COUNT 8
#define ROW_COUNT 8

#else
#define PieceType PieceTypeXq

#define BOARD_SZ 90
#define COLUMN_COUNT 9
#define ROW_COUNT 10

#endif

    const int EMPTY = 0;
    const int KING = 1;

    const int PAWNSTD = static_cast<int>(PieceTypeStd::pawn);
    const int PAWNXQ = static_cast<int>(PieceTypeXq::pawn);

    const int ELEPHANT = static_cast<int>(PieceTypeXq::elephant);
    const int ADVISOR = static_cast<int>(PieceTypeXq::advisor);
    const int HORSE = static_cast<int>(PieceTypeXq::horse);
    const int CANNON = static_cast<int>(PieceTypeXq::cannon);
    const int ROOKXQ = static_cast<int>(PieceTypeXq::rook);

    const int ROOKSTD = static_cast<int>(PieceTypeStd::rook);
    const int QUEEN = static_cast<int>(PieceTypeStd::queen);
    const int KNIGHT = static_cast<int>(PieceTypeStd::knight);
    const int BISHOP = static_cast<int>(PieceTypeStd::bishop);

#ifdef _CHESS_
    const int PAWN = PAWNSTD;
#else
    const int PAWN = PAWNXQ;
#endif

    const int B = 0;
    const int W = 1;

    enum class Side { black = 0, white = 1, none = 2 };

    enum class ResultType { noresult, win, draw, loss };

#ifdef _CHESS_
    enum class FlipMode {
        none,
        horizontal,
        vertical,
        flipVH,
        flipHV, /// for chess only
        rotate90, /// for chess only
        rotate, /// 180
        rotate270 /// for chess only
    };
#else
    enum class FlipMode { none, horizontal, vertical, rotate };
#endif

    enum class ReasonType {
        noreason,
        mate,
        stalemate,
        repetition,
        resign,
        fiftymoves,
        insufficientmaterial,
        illegalmove,
        timeout,
        adjudication_length,
        adjudication_egtb,
        adjudication_egtb_online,
        adjudication_score,
        adjudication_manual,
        perpetualchase,
        bothperpetualchase,
        extracomment,
        crash,
        abort
    };

} // namespace banksia

#endif // FELICITY_BASE_TYPES_H
