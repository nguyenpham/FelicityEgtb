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
#include "genboard.h"


#ifdef _FELICITY_CHESS_

using namespace fegtb;
using namespace banksia;

/// Generate retro moves without captures and promotions
std::vector<MoveFull> GenBoard::gen_backward_quiet(Side side) const
{
    std::vector<MoveFull> moves;
    gen_backward_quiet(moves, side);
    return moves;
}

void GenBoard::gen_backward_quiet(std::vector<MoveFull>& moves, Side side) const
{
    moves.clear();

    const int* pl = pieceList[static_cast<int>(side)];

    for (int l = 0; l < 16; l++) {
        auto pos = pl[l];
        if (pos < 0) {
            continue;
        }

        auto piece = pieces[pos]; assert(piece.side == side);

        switch (static_cast<PieceType>(piece.type)) {
            case PieceType::king:
            {
                genBishop(moves, side, pos, true);
                genRook(moves, side, pos, true);
                break;
            }

            case PieceType::queen:
            {
                genBishop(moves, side, pos, false);
                genRook(moves, side, pos, false);
                break;
            }

            case PieceType::bishop:
            {
                genBishop(moves, side, pos, false);
                break;
            }

            case PieceType::rook:
            {
                genRook(moves, side, pos, false);
                break;
            }

            case PieceType::knight:
            {
                genKnight(moves, side, pos);
                break;
            }

            case PieceType::pawn:
            {
                genPawn_backward_quiet(moves, side, pos);
                break;
            }

            default:
                break;
        }
    }
    
    /// remove all captures, in place (same order as before)
    std::erase_if(moves, [this](const MoveFull& move) { return !isEmpty(move.dest); });
}

void GenBoard::genPawn_backward_quiet(std::vector<MoveFull>& moves, Side side, int pos) const
{
    if (side == Side::white) {
        if (pos < 48 && isEmpty(pos + 8)) {
            gen_addPawnMove(moves, pos, pos + 8);

            if (pos >= 32 && pos < 40 && isEmpty(pos + 16)) {
                gen_addMove(moves, pos, pos + 16);
            }
        }

    } else {
        if (pos >= 16 && isEmpty(pos - 8)) {
            gen_addPawnMove(moves, pos, pos - 8);
            if (pos >= 24 && pos < 32 && isEmpty(pos - 16)) {
                gen_addMove(moves, pos, pos - 16);
            }
        }
    }
}

/// flip if white King is on one of two main diagonal lines
/// A position whose white King is on a diagonal has a second index (the King table of pawnless
/// endgames, EGTB_IDX_KK_8, keeps both halves of the diagonal), so the generator writes the score
/// to both. With Pawns the board has no diagonal symmetry and the King table is EGTB_IDX_KK_2
/// (files a-d, no duplicates): flipping would put Pawns on files and write scores into other,
/// even illegal, positions (kpk could not be generated).
FlipMode GenBoard::needSymmetryFlip() const
{
    auto pos0 = pieceList[W][0], r0 = ROW(pos0), c0 = COL(pos0);
    if (r0 != c0 && r0 != 7 - c0) {
        return FlipMode::none;
    }

    /// Pawns are only in the Pawn slots (8-15), which are filled from slot 8 on; extra Queens,
    /// Rooks... (kqqk) use them too, so check the piece types
    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 8; i < 16 && pieceList[sd][i] >= 0; i++) {
            if (pieces[pieceList[sd][i]].type == PAWN) {
                return FlipMode::none;
            }
        }
    }
    return FlipMode::flipVH;
}

#endif /// _FELICITY_CHESS_

