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
 A simplified copy of Banksia's src/base/base.cpp. See base/base.h.
 */

#include <chrono>
#include <iostream>

#include "base.h"

using namespace banksia;

Piece Piece::emptyPiece(0, Side::none);
Move Move::illegalMove(-1, -1);
MoveFull MoveFull::illegalMove(-1, -1);

void BoardData::pieceList_setupAll()
{
    pieceList_reset((int*)pieceList);

    for (auto i = 0; i < BOARD_SZ; ++i) {
        auto p = _getPiece(i);
        _setPiece(i, p);
    }
}

void BoardData::pieceList_reset(int* pieceList)
{
    for (auto i = 0; i < 16; i++) {
        pieceList[i] = pieceList[16 + i] = -1;
    }
}

bool BoardData::pieceList_setEmpty(int* pieceList, int pos)
{
    for (auto sd = 0; sd < 2; sd++) {
        if (pieceList_setEmpty(pieceList, pos, sd)) {
            return true;
        }
    }
    return false;
}

bool BoardData::pieceList_setEmpty(int* pieceList, int pos, int sd)
{
    int d = sd == 0 ? 0 : 16;
    for (auto i = 0; i < 16; i++) {
        if (pieceList[i + d] == pos) {
            pieceList[i + d] = -1;
            return true;
        }
    }

    return false;
}

bool BoardData::pieceList_isDraw() const
{
    return pieceList_isDraw((const int*)pieceList);
}


bool BoardData::pieceList_hasPos(const int* pieceList, int pos)
{
    for (auto i = 0; i < 16; i++) {
        if (pieceList[i] == pos || pieceList[i + 16] == pos) return true;
    }
    return false;
}

bool BoardData::pieceList_hasPos(const int* pieceList, int pos, Side side)
{
    for (auto i = 0, d = side == Side::black ? 0 : 16; i < 16; i++) {
        if (pieceList[i + d] == pos) return true;
    }
    return false;
}

bool BoardCore::fromOriginPosition() const
{
    return startFen.empty();
}

std::string BoardCore::getStartingFen() const
{
    return startFen;
}

std::string BoardCore::getFen(bool enpassantLegal) const
{
    auto k = std::max<int>(fen_fullMoveCnt, (histList.size() + 1) / 2);
    return getFen(enpassantLegal, quietCnt / 2, k);
}

MoveFull BoardCore::createFullMove(int from, int dest, int promotion) const
{
    MoveFull move(from, dest, promotion);
    if (isPositionValid(from)) {
        move.piece = _getPiece(from);
    }
    return move;
}

bool BoardCore::newGame(std::string fen)
{
    histList.clear();
    auto goodFen = _setFen(fen);
    return goodFen && isValid();
}

void BoardCore::_setFen_basic_2ndpart(const std::vector<std::string>& vec)
{
    /// White to move is the convention when a position is given without a turn.
    side = Side::white;
    if (vec.size() >= 2) {
        auto str = vec.at(1);
        side = str.length() > 0 && str.at(0) == 'w' ? Side::white : Side::black;
    }

    /// Half move
    quietCnt = 0;
    if (vec.size() >= 5) {
        /// half move
        auto str = vec.at(4);
        try {
            auto k = std::stoi(str);
            if (k >= 0 && k <= 60) {
                quietCnt = k * 2;
                if (side == Side::black) quietCnt++;
            }
        } catch (const std::exception&) {
        }
    }
    fen_quietCnt = quietCnt;

    /// full move
    fen_fullMoveCnt = 1;
    if (vec.size() >= 6) {
        try {
            auto str = vec.at(5);
            auto k = std::stoi(str);
            if (k >= 1 && k <= 2000) {
                fen_fullMoveCnt = k;
            }
        } catch (const std::exception&) {
        }
    }
}

void BoardCore::setupPieceIndexes()
{
    int idxs[] = { 0, 0 };
    for (auto&& piece : pieces) {
        if (piece.isEmpty()) continue;
        piece.idx = idxs[static_cast<int>(piece.side)]++;
    }
}

bool BoardCore::isLegalMove(int from, int dest, int promotion)
{
    if (!MoveFull::isValid(from, dest)) {
        return false;
    }

    auto piece = _getPiece(from), cap = _getPiece(dest);

    if (piece.isEmpty() || piece.side != side || piece.side == cap.side
        || (promotion > KING && !Move::isValidPromotion(promotion))) {
        return false;
    }

    std::vector<MoveFull> moveList;
    _genLegal(moveList, piece.side, from, dest, promotion);
    return !moveList.empty();
}

void BoardCore::_genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide)
{
    _gen(moveList, attackerSide);

    std::vector<MoveFull> moves;
    Hist hist;
    for (auto&& move : moveList) {
        _make(move, hist);
        if (!_isIncheck(attackerSide)) {
            moves.push_back(move);
        }
        _takeBack(hist);
    }
    moveList = moves;
}

void BoardCore::_genLegal(std::vector<MoveFull>& moves, Side side, int from, int dest, int promotion)
{
    std::vector<MoveFull> moveList;
    _gen(moveList, side);

    Hist hist;

    auto matchPromotion = movesCarryPromotion();

    for (auto&& move : moveList) {
        if ((from >= 0 && move.from != from) || (dest >= 0 && move.dest != dest)
            || (matchPromotion && promotion > KING && promotion != move.promotion)) {
            continue;
        }

        _make(move, hist);
        if (!_isIncheck(side)) {
            moves.push_back(move);
        }
        _takeBack(hist);
    }
}

/// The King is always the first item of the piece list of a side
int BoardCore::findKing(Side side) const
{
    auto pos = pieceList[static_cast<int>(side)][0];
    assert(pos < 0 || _isPiece(pos, KING, side));
    return pos;
}

void BoardCore::_make(const MoveFull& move)
{
    Hist hist;
    _make(move, hist);
    histList.push_back(hist);

    flipSide();
}

void BoardCore::_takeBack()
{
    if (histList.empty()) {
        return;
    }

    auto hist = histList.back();
    histList.pop_back();

    _takeBack(hist);
    side = xSide(side);
}

Move BoardCore::flip(const Move& move, FlipMode flipMode) const
{
    auto m = move;
    m.from = int8_t(flip(m.from, flipMode));
    m.dest = int8_t(flip(m.dest, flipMode));
    return m;
}

MoveFull BoardCore::flip(const MoveFull& move, FlipMode flipMode) const
{
    auto m = move;
    m.from = int8_t(flip(m.from, flipMode));
    m.dest = int8_t(flip(m.dest, flipMode));
    return m;
}


/// Flip the board (without the move history, which Banksia replays).
/// A xiangqi vertical flip or rotation also swaps the colours and the side to move,
/// thus the flipped position is the same game.
void BoardCore::flip(FlipMode flipMode)
{
    if (flipMode == FlipMode::none) {
        return;
    }

    histList.clear();

    /// Banksia swaps every square of the board and then rebuilds the piece list square by square
    /// (pieceList_setupAll + setupPieceIndexes). The generator flips a board for almost every
    /// position, so this moves only the pieces of the piece list (an endgame has a few) and
    /// rebuilds the list in square order, which gives exactly the same piece list and indexes.
    /// flip(pos, flipMode) of the subclass maps the squares, so it serves all flip modes.
    struct Item {
        int pos;
        Piece piece;
    };
    Item items[32];
    auto n = 0;

    /// a vertical flip or a rotation of a xiangqi board also swaps the sides
    auto changeSide = flipSwapsSides() && (flipMode == FlipMode::vertical || flipMode == FlipMode::rotate);

    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            auto pos = pieceList[sd][i];
            if (pos < 0) {
                continue;
            }
            assert(!pieces[pos].isEmpty());
            auto piece = pieces[pos];
            pieces[pos].setEmpty();
            if (changeSide) {
                piece.side = xSide(piece.side);
            }

            /// insertion sort by the new square
            auto newPos = flip(pos, flipMode);
            auto k = n++;
            for (; k > 0 && items[k - 1].pos > newPos; k--) {
                items[k] = items[k - 1];
            }
            items[k] = { newPos, piece };
        }
    }

    pieceList_reset((int*)pieceList);
    int idxs[] = { 0, 0 };
    for (auto k = 0; k < n; k++) {
        auto& item = items[k];
        item.piece.idx = idxs[static_cast<int>(item.piece.side)]++;
        pieces[item.pos] = item.piece;
        pieceList_setPiece((int*)pieceList, item.pos, item.piece.type, item.piece.side);
    }

    if (changeSide) {
        side = xSide(side);
    }
}

u64 BoardCore::perft(int depth, int ply)
{
    if (depth == 0) return 1;

    u64 nodes = 0;

    std::chrono::milliseconds::rep start = 0;

    if (ply == 0) {
        start = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count();
    }

    auto theSide = side;
    Hist hist;
    for (auto&& move : _gen(side)) {
        _make(move, hist);
        if (!_isIncheck(theSide)) {
            side = xSide(side);
            auto n = perft(depth - 1, ply + 1);
            side = theSide;
            nodes += n;

            if (ply == 0) {
                std::cout << toString_coordinate(move) << ": " << n << std::endl;
            }
        }
        _takeBack(hist);
    }

    if (ply == 0) {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now().time_since_epoch())
                               .count()
                       - start;
        std::cout << "\nPerft depth   : " << depth << "\nNodes         : " << nodes
                  << "\nElapsed (ms)  : " << elapsed << "\nNodes/second  : " << nodes * 1000 / (elapsed + 1)
                  << std::endl;
    }
    return nodes;
}
