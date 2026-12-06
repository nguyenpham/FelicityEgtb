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
 A simplified copy of Banksia's src/chess/chess.cpp. See chess/chess.h.
 */

#include <cstdlib>
#include <iostream>
#include <sstream>

#include "chess.h"

using namespace banksia;

extern const int pieceListStartIdxByType[7];
const int pieceListStartIdxByType[7] = { -1, 0, 1, 2, 4, 6, 8 };

extern const PieceType pieceListIdxToType[16];

const PieceType pieceListIdxToType[16]
        = { PieceType::king,   PieceType::queen,  PieceType::rook,   PieceType::rook,
            PieceType::bishop, PieceType::bishop, PieceType::knight, PieceType::knight,
            PieceType::pawn,   PieceType::pawn,   PieceType::pawn,   PieceType::pawn,
            PieceType::pawn,   PieceType::pawn,   PieceType::pawn,   PieceType::pawn };

ChessBoard::ChessBoard(ChessVariant _variant)
{
    variant = _variant;
    assert(isChessFamily(variant));
}

ChessBoard::ChessBoard(const ChessBoard& other) : BoardCore()
{
    _clone(&other);
}

ChessBoard::~ChessBoard() { }

bool ChessBoard::isValidCastleRights() const
{
    if (castleRights[B]) {
        if (!_isPiece(castleRights_column_king, KING, Side::black)) {
            return false;
        }
        if (((castleRights[B] & CastleRight_long)
             && !_isPiece(castleRights_column_rook_left, static_cast<int>(PieceTypeStd::rook), Side::black))
            || ((castleRights[B] & CastleRight_short)
                && !_isPiece(castleRights_column_rook_right, static_cast<int>(PieceTypeStd::rook),
                             Side::black))) {
            return false;
        }
    }

    if (castleRights[W]) {
        if (!_isPiece(56 + castleRights_column_king, KING, Side::white)) {
            return false;
        }
        if (((castleRights[W] & CastleRight_long)
             && !_isPiece(56 + castleRights_column_rook_left, static_cast<int>(PieceTypeStd::rook),
                          Side::white))
            || ((castleRights[W] & CastleRight_short)
                && !_isPiece(56 + castleRights_column_rook_right, static_cast<int>(PieceTypeStd::rook),
                             Side::white))) {
            return false;
        }
    }
    return true;
}

bool ChessBoard::isValid() const
{
    auto cnt = 0;

    int pieceCnt[2][7] = { { 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0 } };

    for (auto i = 0; i < 64; i++) {
        auto piece = _getPiece(i);
        if (piece.isEmpty()) {
            continue;
        }

        cnt++;
        pieceCnt[static_cast<int>(piece.side)][static_cast<int>(piece.type)] += 1;
        if (piece.type == PAWNSTD && (i < 8 || i >= 56)) {
            return false;
        }
    }

    if (cnt < 2 || (castleRights[0] + castleRights[1] && !isValidCastleRights())) {
        return false;
    }

    if (enpassant > 0) {
        auto row = getRow(enpassant);
        if (row != 2 && row != 5) {
            return false;
        }

        auto pawnPos = row == 2 ? (enpassant + 8) : (enpassant - 8);
        if (!_isPiece(pawnPos, PAWNSTD, row == 2 ? Side::black : Side::white)) {
            return false;
        }
    }

    bool b = pieceCnt[0][1] == 1 && pieceCnt[1][1] == 1 && // king
             pieceCnt[0][2] <= 9 && pieceCnt[1][2] <= 9 && // queen
             pieceCnt[0][3] <= 10 && pieceCnt[1][3] <= 10 && // rook
             pieceCnt[0][4] <= 10 && pieceCnt[1][4] <= 10 && // bishop
             pieceCnt[0][5] <= 10 && pieceCnt[1][5] <= 10 && // knight
             pieceCnt[0][6] <= 8 && pieceCnt[1][6] <= 8 && // pawn
             pieceCnt[0][2] + pieceCnt[0][3] + pieceCnt[0][4] + pieceCnt[0][5] + pieceCnt[0][6] <= 15
             && pieceCnt[1][2] + pieceCnt[1][3] + pieceCnt[1][4] + pieceCnt[1][5] + pieceCnt[1][6] <= 15;

    if (!b) {
        return false;
    }

    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            auto pos = pieceList[sd][i];
            if (pos < 0 || pos >= 64) {
                continue;
            }
            cnt--;
            if (sd != static_cast<int>(pieces[pos].side)) {
                return false;
            }
        }
    }
    return cnt == 0;
}

/// For endgame generators: two Kings should not be next to each other
bool ChessBoard::isLegal() const
{
    auto bK = pieceList[0][0], wK = pieceList[1][0];
    assert(isPositionValid(bK) && isPositionValid(wK) && bK != wK);
    return std::abs(getRow(bK) - getRow(wK)) > 1 || std::abs(getColumn(bK) - getColumn(wK)) > 1;
}

std::string ChessBoard::toString() const
{
    std::ostringstream stringStream;

    stringStream << getFen(false) << std::endl;

    for (auto i = 0; i < 64; i++) {
        auto piece = _getPiece(i);

        stringStream << toString(Piece(piece.type, piece.side)) << " ";

        if (i > 0 && getColumn(i) == 7) {
            int row = 8 - getRow(i);
            stringStream << " " << row << "\n";
        }
    }

    stringStream << "a b c d e f g h  " << side2String(side, false) << std::endl;

    return stringStream.str();
}

void ChessBoard::checkEnpassant()
{
    if ((enpassant >= 16 && enpassant < 24) || (enpassant >= 40 && enpassant < 48)) {
        return;
    }
    enpassant = -1;
}

void ChessBoard::setFenCastleRights_clear()
{
    castleRights[0] = castleRights[1] = 0;
}

void ChessBoard::setFenCastleRights(const std::string& str)
{
    for (auto&& ch : str) {
        switch (ch) {
            case 'K':
                if (pieces[60].type == KING && pieces[60].side == Side::white && pieces[63].type == ROOKSTD
                    && pieces[63].side == Side::white) {
                    castleRights[W] |= CastleRight_short;
                }
                break;
            case 'k':
                if (pieces[4].type == KING && pieces[4].side == Side::black && pieces[7].type == ROOKSTD
                    && pieces[7].side == Side::black) {
                    castleRights[B] |= CastleRight_short;
                }
                break;
            case 'Q':
                if (pieces[60].type == KING && pieces[60].side == Side::white && pieces[56].type == ROOKSTD
                    && pieces[56].side == Side::white) {
                    castleRights[W] |= CastleRight_long;
                }
                break;
            case 'q':
                if (pieces[4].type == KING && pieces[4].side == Side::black && pieces[0].type == ROOKSTD
                    && pieces[0].side == Side::black) {
                    castleRights[B] |= CastleRight_long;
                }
                break;

            default:
                break;
        }
    }
}

bool ChessBoard::_setFen(const std::string& fen)
{
    reset();

    std::string str = fen;
    startFen = fen;

    auto originalFen = getOriginFen(variant);
    if (fen.empty()) {
        str = originalFen;
    } else if (fen.compare(0, originalFen.size(), originalFen) == 0) {
        startFen = "";
    }

    side = Side::none;
    enpassant = -1;
    setFenCastleRights_clear();

    auto vec = splitString(str, ' ');
    auto thefen = vec.front();

    auto ok = true;

    for (size_t i = 0, pos = 0; i < thefen.length(); i++) {
        char ch = thefen.at(i);

        if (ch == '/') {
            continue;
        }

        if (ch >= '0' && ch <= '8') {
            int num = ch - '0';
            pos += num;
            continue;
        }

        auto side = Side::black;
        if (ch >= 'A' && ch < 'Z') {
            side = Side::white;
            ch += 'a' - 'A';
        }

        auto pieceType = charactorToPieceType(ch);

        if (pieceType == EMPTY || pos >= 64) {
            ok = false;
        } else {
            _setPiece(int(pos), Piece(pieceType, side));
        }
        pos++;
    }

    /// side
    _setFen_basic_2ndpart(vec);

    /// castle rights
    if (vec.size() >= 3 && vec.at(2) != "-") {
        auto str = vec.at(2);
        setFenCastleRights(str);
    }

    /// enpassant
    if (vec.size() >= 4 && vec.at(3).size() >= 2) {
        // enpassant
        auto str = vec.at(3);
        auto pos = coordinateStringToPos(str);
        if (isPositionValid(pos)) {
            enpassant = pos;
        }
    }

    // half + full move
    _setFenComplete();

    return ok;
}

void ChessBoard::_setFenComplete()
{
    checkEnpassant();
    setupPieceIndexes();
}

std::string ChessBoard::getFenCastleRights() const
{
    std::string s;
    if (castleRights[W] + castleRights[B]) {
        if (castleRights[W] & CastleRight_short) {
            s += "K";
        }
        if (castleRights[W] & CastleRight_long) {
            s += "Q";
        }
        if (castleRights[B] & CastleRight_short) {
            s += "k";
        }
        if (castleRights[B] & CastleRight_long) {
            s += "q";
        }
    } else {
        s = "-";
    }

    return s;
}

bool ChessBoard::canRivalCaptureEnpassant() const
{
    if (enpassant > 0 && enpassant < 64) {
        auto col = getColumn(enpassant), row = getRow(enpassant);
        assert(row == 2 || row == 5);
        if (row == 2) {
            return ((col && _isPiece(enpassant + 7, PAWNSTD, Side::white))
                    || (col < 7 && _isPiece(enpassant + 9, PAWNSTD, Side::white)));
        } else {
            return ((col && _isPiece(enpassant - 9, PAWNSTD, Side::black))
                    || (col < 7 && _isPiece(enpassant - 7, PAWNSTD, Side::black)));
        }
    }

    return false;
}

std::string ChessBoard::getFen(bool enpassantLegal, int halfCount, int fullMoveCount) const
{
    std::string str;

    int e = 0;
    for (auto i = 0; i < 64; i++) {
        auto piece = _getPiece(i);
        if (piece.isEmpty()) {
            e += 1;
        } else {
            if (e) {
                str += std::to_string(e);
                e = 0;
            }
            str += toString(piece);
        }

        if (i % 8 == 7) {
            if (e) {
                str += std::to_string(e);
            }
            if (i < 63) {
                str += "/";
            }
            e = 0;
        }
    }

    std::string epStr = "-";
    if (enpassant > 0 && (!enpassantLegal || canRivalCaptureEnpassant())) {
        epStr = posToCoordinateString(enpassant);
    }

    str += (side == Side::white ? " w " : " b ") + getFenCastleRights() + " " + epStr;

    if (halfCount >= 0 && fullMoveCount >= 0) {
        str += " " + std::to_string(halfCount) + " " + std::to_string(fullMoveCount);
    }

    return str;
}

void ChessBoard::gen_addPawnMove(std::vector<MoveFull>& moveList, int from, int dest) const
{
    auto toSide = _getPiece(dest).side;
    auto movingPiece = _getPiece(from);
    auto fromSide = movingPiece.side;

    assert(movingPiece.type == PAWN);
    if (fromSide != toSide) {
        if (dest >= 8 && dest < 56) {
            moveList.push_back(MoveFull(movingPiece, from, dest));
        } else {
            moveList.push_back(MoveFull(movingPiece, from, dest, static_cast<int>(PieceTypeStd::queen)));
            moveList.push_back(MoveFull(movingPiece, from, dest, static_cast<int>(PieceTypeStd::rook)));
            moveList.push_back(MoveFull(movingPiece, from, dest, static_cast<int>(PieceTypeStd::bishop)));
            moveList.push_back(MoveFull(movingPiece, from, dest, static_cast<int>(PieceTypeStd::knight)));
        }
    }
}

void ChessBoard::clearCastleRights(int rookPos, Side rookSide)
{
    auto col = rookPos % 8;
    if ((col != castleRights_column_rook_left && col != castleRights_column_rook_right)
        || (rookPos > 7 && rookPos < 56)) {
        return;
    }
    auto pos = col + (rookSide == Side::white ? 56 : 0);
    if (pos != rookPos) {
        return;
    }
    auto sd = static_cast<int>(rookSide);
    if (col == castleRights_column_rook_left) {
        castleRights[sd] &= ~CastleRight_long;
    } else if (col == castleRights_column_rook_right) {
        castleRights[sd] &= ~CastleRight_short;
    }
}

bool ChessBoard::_isIncheck(Side beingAttackedSide) const
{
    int kingPos = findKing(beingAttackedSide);
    Side attackerSide = xSide(beingAttackedSide);
    return kingPos >= 0 ? beAttacked(kingPos, attackerSide) : false;
}

void ChessBoard::_gen(std::vector<MoveFull>& moves, Side side, int forPieceType) const
{
    moves.reserve(Chess_MaxMoveNumber);

    const auto pl = pieceList[static_cast<int>(side)];

    for (auto l = 0; l < 16; l++) {
        auto pos = pl[l];
        if (pos < 0) {
            continue;
        }

        auto piece = pieces[pos];
        assert(piece.side == side);

        if (forPieceType > EMPTY && forPieceType != piece.type) {
            continue;
        }

        auto theType = static_cast<PieceTypeStd>(piece.type);

        switch (theType) {
            case PieceTypeStd::king: {
                genBishop(moves, side, pos, true);
                genRook(moves, side, pos, true);

                gen_castling(moves, pos);
                break;
            }

            case PieceTypeStd::queen: {
                genBishop(moves, side, pos, false);
                genRook(moves, side, pos, false);
                break;
            }

            case PieceTypeStd::bishop: {
                genBishop(moves, side, pos, false);
                break;
            }

            case PieceTypeStd::rook: // both queen and rook here
            {
                genRook(moves, side, pos, false);
                break;
            }

            case PieceTypeStd::knight: {
                genKnight(moves, side, pos);
                break;
            }

            case PieceTypeStd::pawn: {
                genPawn(moves, side, pos);
                break;
            }

            default:
                break;
        }
    }
}

void ChessBoard::genKnight(std::vector<MoveFull>& moves, Side, int pos) const
{
    auto col = getColumn(pos);
    auto y = pos - 6;

    if (y >= 0 && col < 6) gen_addMove(moves, pos, y);
    y = pos - 10;
    if (y >= 0 && col > 1) gen_addMove(moves, pos, y);
    y = pos - 15;
    if (y >= 0 && col < 7) gen_addMove(moves, pos, y);
    y = pos - 17;
    if (y >= 0 && col > 0) gen_addMove(moves, pos, y);
    y = pos + 6;
    if (y < 64 && col > 1) gen_addMove(moves, pos, y);
    y = pos + 10;
    if (y < 64 && col < 6) gen_addMove(moves, pos, y);
    y = pos + 15;
    if (y < 64 && col > 0) gen_addMove(moves, pos, y);
    y = pos + 17;
    if (y < 64 && col < 7) gen_addMove(moves, pos, y);
}

void ChessBoard::genRook(std::vector<MoveFull>& moves, Side, int pos, bool oneStep) const
{
    auto col = getColumn(pos);
    for (int y = pos - 1; y >= pos - col; y--) { /* go left */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }

    for (int y = pos + 1; y < pos - col + 8; y++) { /* go right */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }

    for (int y = pos - 8; y >= 0; y -= 8) { /* go up */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }

    for (int y = pos + 8; y < 64; y += 8) { /* go down */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }
}

void ChessBoard::genBishop(std::vector<MoveFull>& moves, Side, int pos, bool oneStep) const
{
    for (int y = pos - 9; y >= 0 && getColumn(y) != 7; y -= 9) { /* go left up */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }
    for (int y = pos - 7; y >= 0 && getColumn(y) != 0; y -= 7) { /* go right up */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }
    for (int y = pos + 9; y < 64 && getColumn(y) != 0; y += 9) { /* go right down */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }
    for (int y = pos + 7; y < 64 && getColumn(y) != 7; y += 7) { /* go right down */
        gen_addMove(moves, pos, y);
        if (oneStep || !_isEmpty(y)) {
            break;
        }
    }
}

void ChessBoard::genPawn(std::vector<MoveFull>& moves, Side side, int pos) const
{
    auto col = getColumn(pos);

    if (side == Side::black) {
        if (_isEmpty(pos + 8)) {
            gen_addPawnMove(moves, pos, pos + 8);
        }
        if (pos < 16 && _isEmpty(pos + 8) && _isEmpty(pos + 16)) {
            gen_addMove(moves, pos, pos + 16);
        }

        if (col
            && (_getPiece(pos + 7).side == Side::white
                || (pos + 7 == enpassant && _getPiece(pos + 7).side == Side::none))) {
            gen_addPawnMove(moves, pos, pos + 7);
        }
        if (col < 7
            && (_getPiece(pos + 9).side == Side::white
                || (pos + 9 == enpassant && _getPiece(pos + 9).side == Side::none))) {
            gen_addPawnMove(moves, pos, pos + 9);
        }
    } else {
        if (_isEmpty(pos - 8)) {
            gen_addPawnMove(moves, pos, pos - 8);
        }
        if (pos >= 48 && _isEmpty(pos - 8) && _isEmpty(pos - 16)) {
            gen_addMove(moves, pos, pos - 16);
        }

        if (col < 7
            && (_getPiece(pos - 7).side == Side::black
                || (pos - 7 == enpassant && _getPiece(pos - 7).side == Side::none)))
            gen_addPawnMove(moves, pos, pos - 7);
        if (col
            && (_getPiece(pos - 9).side == Side::black
                || (pos - 9 == enpassant && _getPiece(pos - 9).side == Side::none)))
            gen_addPawnMove(moves, pos, pos - 9);
    }
}

void ChessBoard::gen_castling(std::vector<MoveFull>& moves, int kingPos) const
{
    if ((kingPos != 4 || !castleRights[B]) && (kingPos != 60 || !castleRights[W])) {
        return;
    }


    if (kingPos == 4) {
        if ((castleRights[B] & CastleRight_long) && pieces[1].isEmpty() && pieces[2].isEmpty()
            && pieces[3].isEmpty() && !beAttacked(2, Side::white) && !beAttacked(3, Side::white)
            && !beAttacked(4, Side::white)) {
            assert(_isPiece(0, static_cast<int>(PieceTypeStd::rook), Side::black));
            gen_addMove(moves, 4, 2);
        }
        if ((castleRights[B] & CastleRight_short) && pieces[5].isEmpty() && pieces[6].isEmpty()
            && !beAttacked(4, Side::white) && !beAttacked(5, Side::white) && !beAttacked(6, Side::white)) {
            assert(_isPiece(7, static_cast<int>(PieceTypeStd::rook), Side::black));
            gen_addMove(moves, 4, 6);
        }
    } else {
        if ((castleRights[W] & CastleRight_long) && pieces[57].isEmpty() && pieces[58].isEmpty()
            && pieces[59].isEmpty() && !beAttacked(58, Side::black) && !beAttacked(59, Side::black)
            && !beAttacked(60, Side::black)) {
            assert(_isPiece(56, static_cast<int>(PieceTypeStd::rook), Side::white));
            gen_addMove(moves, 60, 58);
        }
        if ((castleRights[W] & CastleRight_short) && pieces[61].isEmpty() && pieces[62].isEmpty()
            && !beAttacked(60, Side::black) && !beAttacked(61, Side::black) && !beAttacked(62, Side::black)) {
            assert(_isPiece(63, static_cast<int>(PieceTypeStd::rook), Side::white));
            gen_addMove(moves, 60, 62);
        }
    }
}

bool ChessBoard::beAttacked(int pos, Side attackerSide) const
{
    int row = getRow(pos), col = getColumn(pos);
    /* Check attacking of Knight */
    if (col > 0 && row > 1 && _isPiece(pos - 17, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col < 7 && row > 1 && _isPiece(pos - 15, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col > 1 && row > 0 && _isPiece(pos - 10, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col < 6 && row > 0 && _isPiece(pos - 6, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col > 1 && row < 7 && _isPiece(pos + 6, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col < 6 && row < 7 && _isPiece(pos + 10, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col > 0 && row < 6 && _isPiece(pos + 15, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;
    if (col < 7 && row < 6 && _isPiece(pos + 17, static_cast<int>(PieceTypeStd::knight), attackerSide))
        return true;

    /* Check horizontal and vertical lines for attacking of Queen, Rook, King */
    /* go down */
    for (int y = pos + 8; y < 64; y += 8) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::rook)
                    || (piece.type == KING && y == pos + 8)) {
                    return true;
                }
            }
            break;
        }
    }

    /* go up */
    for (int y = pos - 8; y >= 0; y -= 8) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::rook)
                    || (piece.type == KING && y == pos - 8)) {
                    return true;
                }
            }
            break;
        }
    }

    /* go left */
    for (int y = pos - 1; y >= pos - col; y--) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::rook)
                    || (piece.type == KING && y == pos - 1)) {
                    return true;
                }
            }
            break;
        }
    }

    /* go right */
    for (int y = pos + 1; y < pos - col + 8; y++) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::rook)
                    || (piece.type == KING && y == pos + 1)) {
                    return true;
                }
            }
            break;
        }
    }

    /* Check diagonal lines for attacking of Queen, Bishop, King, Pawn */
    /* go right down */
    for (int y = pos + 9; y < 64 && getColumn(y) != 0; y += 9) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::bishop)
                    || (y == pos + 9
                        && (piece.type == KING
                            || (piece.type == static_cast<int>(PieceTypeStd::pawn)
                                && piece.side == Side::white)))) {
                    return true;
                }
            }
            break;
        }
    }

    /* go left down */
    for (int y = pos + 7; y < 64 && getColumn(y) != 7; y += 7) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::bishop)
                    || (y == pos + 7
                        && (piece.type == KING
                            || (piece.type == static_cast<int>(PieceTypeStd::pawn)
                                && piece.side == Side::white)))) {
                    return true;
                }
            }
            break;
        }
    }

    /* go left up */
    for (int y = pos - 9; y >= 0 && getColumn(y) != 7; y -= 9) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::bishop)
                    || (y == pos - 9
                        && (piece.type == KING
                            || (piece.type == static_cast<int>(PieceTypeStd::pawn)
                                && piece.side == Side::black)))) {
                    return true;
                }
            }
            break;
        }
    }

    /* go right up */
    for (int y = pos - 7; y >= 0 && getColumn(y) != 0; y -= 7) {
        auto piece = _getPiece(y);
        if (!piece.isEmpty()) {
            if (piece.side == attackerSide) {
                if (piece.type == static_cast<int>(PieceTypeStd::queen)
                    || piece.type == static_cast<int>(PieceTypeStd::bishop)
                    || (y == pos - 7
                        && (piece.type == KING
                            || (piece.type == static_cast<int>(PieceTypeStd::pawn)
                                && piece.side == Side::black)))) {
                    return true;
                }
            }
            break;
        }
    }

    return false;
}

void ChessBoard::_make(const MoveFull& move, Hist& hist)
{
    assert(pieceList_isValid());

    hist.enpassant = enpassant;
    hist.castleRights[0] = castleRights[0];
    hist.castleRights[1] = castleRights[1];
    hist.castled = 0;
    hist.move = move;
    hist.cap = pieces[move.dest];
    hist.quietCnt = quietCnt;
    hist.flag = 0;


    if (!hist.cap.isEmpty()) {
    }

    auto p = move.piece;
    assert(p == pieces[move.from]);
    hist.move.piece = p;
    pieces[move.dest] = p;
    pieces[move.from].setEmpty();


    quietCnt++;
    enpassant = -1;

    if ((castleRights[0] + castleRights[1]) && hist.cap.type == static_cast<int>(PieceTypeStd::rook)) {
        clearCastleRights(move.dest, hist.cap.side);
    }

    auto pieceType = static_cast<PieceTypeStd>(p.type);

    switch (pieceType) {
        case PieceTypeStd::king: {
            castleRights[static_cast<int>(p.side)] &= ~(CastleRight_long | CastleRight_short);
            if (abs(move.from - move.dest) == 2) { /// castle
                auto rookPos = move.from + (move.from < move.dest ? 3 : -4);
                assert(pieces[rookPos].type == static_cast<int>(PieceTypeStd::rook));
                auto newRookPos = (move.from + move.dest) / 2;
                assert(pieces[newRookPos].isEmpty());

                pieces[newRookPos] = pieces[rookPos];
                pieces[rookPos].setEmpty();
                quietCnt = 0;
                hist.castled = move.dest == 2 || move.dest == 56 + 2 ? CastleRight_long : CastleRight_short;
                hist.flag |= Hist::MoveFlag_Castled;
            }
            break;
        }

        case PieceTypeStd::rook: {
            if (castleRights[0] + castleRights[1]) {
                clearCastleRights(move.from, p.side);
            }
            break;
        }

        case PieceTypeStd::pawn: {
            auto d = abs(move.from - move.dest);
            quietCnt = 0;

            if (d == 16) {
                enpassant = (move.from + move.dest) / 2;
            } else if (move.dest == hist.enpassant) {
                int ep = move.dest + (p.side == Side::white ? +8 : -8);
                hist.cap = pieces[ep];

                pieces[ep].setEmpty();
                hist.flag |= Hist::MoveFlag_CapEnpassant;
            } else {
                if (move.promotion != EMPTY) {
                    pieces[move.dest].type = move.promotion;
                    hist.flag |= Hist::MoveFlag_Promotion;
                }
            }
            break;
        }
        default:
            break;
    }

    if (!hist.cap.isEmpty()) {
        quietCnt = 0;
    }

    if (hist.castleRights[W] != castleRights[W]) {
        if ((hist.castleRights[W] & CastleRight_short) != (castleRights[W] & CastleRight_short)) {
            quietCnt = 0;
        }
        if ((hist.castleRights[W] & CastleRight_long) != (castleRights[W] & CastleRight_long)) {
            quietCnt = 0;
        }
    }
    if (hist.castleRights[B] != castleRights[B]) {
        if ((hist.castleRights[B] & CastleRight_short) != (castleRights[B] & CastleRight_short)) {
            quietCnt = 0;
        }
        if ((hist.castleRights[B] & CastleRight_long) != (castleRights[B] & CastleRight_long)) {
            quietCnt = 0;
        }
    }


    pieceList_make(hist);
    assert(pieceList_isValid());
}

void ChessBoard::_takeBack(const Hist& hist)
{
    assert(pieceList_isValid());

    auto movep = pieces[hist.move.dest];
    assert(movep.isValid());
    pieces[hist.move.from] = movep;

    auto capPos = hist.move.dest;

    if (hist.move.piece.type == PAWNSTD && hist.enpassant == hist.move.dest) {
        capPos = hist.move.dest + (hist.move.piece.side == Side::white ? +8 : -8);
        pieces[hist.move.dest].setEmpty();
    }
    pieces[capPos] = hist.cap;

    if (hist.move.piece.type == KING) {
        if (abs(hist.move.from - hist.move.dest) == 2) {
            assert(hist.castled == CastleRight_long || hist.castled == CastleRight_short);
            auto rookPos = hist.move.from + (hist.move.from < hist.move.dest ? 3 : -4);
            assert(_isEmpty(rookPos));
            auto newRookPos = (hist.move.from + hist.move.dest) / 2;
            assert(pieces[newRookPos].type == ROOKSTD && pieces[newRookPos].side == hist.move.piece.side);
            pieces[rookPos] = pieces[newRookPos];
            pieces[newRookPos].setEmpty();
        }
    }

    if (hist.move.promotion != EMPTY) {
        /// The pawn keeps its index (a new Piece has none, -1): Felicity never reads piece
        /// indexes, but code that does (OCGDB's 1-byte move coding) needs it after a take-back
        /// of a promotion.
        Piece pawn(PAWNSTD, movep.side);
        pawn.idx = movep.idx;
        pieces[hist.move.from] = pawn;
        assert(pieces[hist.move.from].isValid() && pieces[hist.move.from].type == PAWNSTD);
    }

    castleRights[0] = hist.castleRights[0];
    castleRights[1] = hist.castleRights[1];
    enpassant = hist.enpassant;
    quietCnt = hist.quietCnt;

    pieceList_takeback(hist);
    assert(pieceList_isValid());
}

Result ChessBoard::ruleRepetition(int /*repeatLen*/)
{
    return Result(ResultType::draw, ReasonType::repetition);
}

std::string ChessBoard::chessPiece2String(const Piece& piece, bool alwayLowerCase)
{
    char ch = chessPieceType2Char(piece.type);
    if (!alwayLowerCase && piece.side == Side::white) {
        ch += 'A' - 'a';
    }
    return std::string(1, ch);
}

char ChessBoard::pieceType2Char(int pieceType) const
{
    return chessPieceType2Char(pieceType);
}

std::string ChessBoard::toString(const Piece& piece) const
{
    return chessPiece2String(piece, false);
}

std::string ChessBoard::moveString_coordinate(const Move& move)
{
    std::ostringstream stringStream;
    stringStream << chessPosToCoordinateString(move.from) << chessPosToCoordinateString(move.dest);
    if (move.promotion > KING && move.promotion < PAWNSTD) {
        stringStream << chessPiece2String(Piece(move.promotion, Side::white), true);
    }
    return stringStream.str();
}

std::string ChessBoard::toString(const Move& move) const
{
    return moveString_coordinate(move);
}

std::string ChessBoard::toString(const MoveFull& move) const
{
    return moveString_coordinate(move);
}

int ChessBoard::charactorToPieceType(char ch) const
{
    return chessCharactorToPieceType(ch);
}

int ChessBoard::coordinateStringToPos(const std::string& str) const
{
    return chessCoordinateStringToPos(str);
}

std::string ChessBoard::posToCoordinateString(int pos) const
{
    return chessPosToCoordinateString(pos);
}

bool ChessBoard::canLocatePiece(int type, Side, int pos) const
{
    if (type == static_cast<int>(PieceTypeStd::pawn)) {
        auto r = pos / 8;
        return r > 0 && r < 7;
    }
    return true;
}

void ChessBoard::_clone(const BoardData* oboard)
{
    BoardData::_clone(oboard);
    auto ob = static_cast<const ChessBoard*>(oboard);
    enpassant = ob->enpassant;
    castleRights[0] = ob->castleRights[0];
    castleRights[1] = ob->castleRights[1];

    castleRights_column_king = ob->castleRights_column_king;
    castleRights_column_rook_left = ob->castleRights_column_rook_left;
    castleRights_column_rook_right = ob->castleRights_column_rook_right;
}

void ChessBoard::createFullMoves(std::vector<MoveFull>& moveList, MoveFull m) const
{
    moveList.push_back(m);
}

bool ChessBoard::pieceList_setPiece(int* pieceList, int pos, int type, Side side)
{
    if (type != EMPTY) {
        auto d = side == Side::white ? 16 : 0;

        auto k = type <= QUEEN ? 1 : type == PAWNSTD ? 8 : 2;
        for (auto t = pieceListStartIdxByType[static_cast<int>(type)]; k > 0; t++, k--) {
            assert(t >= 0 && t < 16);
            if (pieceList[d + t] < 0 || pieceList[d + t] == pos) {
                pieceList[d + t] = pos;
                return true;
            }
        }

        if (type != PAWNSTD) {
            for (auto t = pieceListStartIdxByType[PAWNSTD]; t < 16; t++) {
                assert(t >= 0 && t < 16);
                if (pieceList[d + t] < 0 || pieceList[d + t] == pos) {
                    pieceList[d + t] = pos;
                    return true;
                }
            }
        }
    }
    return false;
}

bool ChessBoard::pieceList_isValid() const
{
    auto cnt = 0;
    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            auto k = pieceList[sd][i];
            if (k < 0) {
                continue;
            }
            if (k >= 64) {
                return false;
            }
            auto piece = pieces[k];
            if (!piece.isValid() || static_cast<int>(piece.side) != sd) {
                return false;
            }

            auto tp = pieceListIdxToType[i];

            if (tp < PieceType::pawn && piece.type != static_cast<int>(tp)) {
                return false;
            }
            cnt++;
        }
    }

    for (auto&& p : pieces) {
        if (!p.isEmpty()) cnt--;
    }


    return cnt == 0;
}

bool ChessBoard::pieceList_setEmpty(int* pieceList, int pos, int type, Side side)
{
    auto k = type <= QUEEN ? 1 : type == PAWNSTD ? 8 : 2;
    auto d = side == Side::white ? 16 : 0;
    for (auto t = pieceListStartIdxByType[type]; k > 0; t++, k--) {
        assert(t >= 0 && t < 16);
        if (pieceList[d + t] == pos) {
            pieceList[d + t] = -1;
            return true;
        }
    }

    if (type != PAWNSTD) {
        for (auto t = pieceListStartIdxByType[PAWNSTD]; t < 16; t++) {
            assert(t >= 0 && t < 16);
            if (pieceList[d + t] == pos) {
                pieceList[d + t] = -1;
                return true;
            }
        }
    }
    return false;
}

/// The loops below walk the piece-list slots of one piece type. They stop at the end of the list
/// and report the failure when the piece is not in it, which happens when the board came from a
/// FEN that does not fit it, say a xiangqi position with three Advisors.
bool ChessBoard::pieceList_make(const Hist& hist)
{
    if (!hist.cap.isEmpty()) {
        auto dest = hist.move.dest;
        if (hist.cap.type == PAWNSTD && dest == hist.enpassant) {
            dest = dest + (hist.cap.side == Side::black ? +8 : -8);
        }
        [[maybe_unused]] auto ok = false;
        for (auto t = pieceListStartIdxByType[hist.cap.type], sd = static_cast<int>(hist.cap.side); t < 16; t++) {
            assert(t >= 0 && t < 16);
            if (pieceList[sd][t] == dest) {
                pieceList[sd][t] = -1;
                ok = true;
                break;
            }
        }

        assert(ok);
    }

    auto type = hist.move.promotion != EMPTY ? hist.move.promotion : hist.move.piece.type;
    for (auto t = pieceListStartIdxByType[type], sd = static_cast<int>(hist.move.piece.side); t < 16; t++) {
        assert(t >= 0 && t < 16);

        if (pieceList[sd][t] == hist.move.from) {
            pieceList[sd][t] = hist.move.dest;

            /// castle rook
            if (type == KING && abs(hist.move.from - hist.move.dest) == 2) {
                auto rookPos = hist.move.from + (hist.move.from < hist.move.dest ? 3 : -4);
                auto newRookPos = (hist.move.from + hist.move.dest) / 2;

                for (auto v = pieceListStartIdxByType[ROOKSTD];; v++) {
                    assert(v >= 0 && v < 16);
                    if (pieceList[sd][v] == rookPos) {
                        pieceList[sd][v] = newRookPos;
                        return true;
                    }
                }
                assert(false);
                return false;
            }
            return true;
        }
    }

    assert(false);
    return false;
}

bool ChessBoard::pieceList_takeback(const Hist& hist)
{
    auto type = hist.move.promotion != EMPTY ? hist.move.promotion : hist.move.piece.type;
    for (auto t = pieceListStartIdxByType[type], sd = static_cast<int>(hist.move.piece.side); t < 16; t++) {
        assert(t >= 0 && t < 16);

        if (pieceList[sd][t] == hist.move.dest) {
            if (hist.move.promotion == EMPTY) {
                pieceList[sd][t] = hist.move.from;
                /// Castle
                if (hist.move.piece.type == KING && abs(hist.move.from - hist.move.dest) == 2) {
                    assert(hist.move.from == 4 || hist.move.from == 60);
                    int rfrom, rdest;
                    if (hist.move.from > hist.move.dest) { /// O-O-O
                        rfrom = hist.move.from - 4;
                        rdest = hist.move.from - 1;
                    } else { /// O-O
                        rfrom = hist.move.from + 3;
                        rdest = hist.move.from + 1;
                    }

                    /// board takeback already, Rook in the original position
                    assert(pieces[rdest].isEmpty() && pieces[rfrom].type == ROOKSTD
                           && static_cast<int>(pieces[rfrom].side) == sd);
                    for (auto h = pieceListStartIdxByType[ROOKSTD];; h++) {
                        assert(h >= 0 && h < 16);

                        if (pieceList[sd][h] == rdest) {
                            pieceList[sd][h] = rfrom;
                            break;
                        }
                    }
                }
            } else {
                pieceList[sd][t] = -1;
                for (auto t2 = pieceListStartIdxByType[PAWNSTD];; t2++) {
                    assert(t2 < 16);
                    if (pieceList[sd][t2] < 0) {
                        pieceList[sd][t2] = hist.move.from;
                        break;
                    }
                }
            }
            break;
        }
    }

    if (hist.cap.isEmpty()) {
        return true;
    }

    auto dest = hist.move.dest;

    /// en passant
    if (_isEmpty(dest)) {
        assert(hist.move.piece.type == PAWNSTD && hist.cap.type == PAWNSTD);

        dest += (hist.cap.side == Side::black ? +8 : -8);
    }

    assert(!pieceList_hasPos((const int*)&pieceList, dest, hist.cap.side));

    auto sd = static_cast<int>(hist.cap.side);
    auto k = hist.cap.type == QUEEN ? 1 : hist.cap.type == PAWNSTD ? 8 : 2;
    for (auto t = pieceListStartIdxByType[hist.cap.type]; k > 0; t++, k--) {
        assert(t >= 0 && t < 16);

        if (pieceList[sd][t] < 0) {
            pieceList[sd][t] = dest;
            return true;
        }
    }

    for (auto t = pieceListStartIdxByType[PAWNSTD]; t < 16; t++) {
        assert(t >= 0 && t < 16);

        if (pieceList[sd][t] < 0) {
            pieceList[sd][t] = dest;
            return true;
        }
    }

    assert(false);
    return false;
}

bool ChessBoard::pieceList_isDraw(const int* pieceList) const
{
    for (auto i = 1; i < 16; i++) {
        if (pieceList[i] >= 0 || pieceList[i + 16] >= 0) {
            return false;
        }
    }
    return true;
}


/// for chess only
static const int flip_r90[64]
        = { 7,  15, 23, 31, 39, 47, 55, 63, 6,  14, 22, 30, 38, 46, 54, 62, 5,  13, 21, 29, 37, 45,
            53, 61, 4,  12, 20, 28, 36, 44, 52, 60, 3,  11, 19, 27, 35, 43, 51, 59, 2,  10, 18, 26,
            34, 42, 50, 58, 1,  9,  17, 25, 33, 41, 49, 57, 0,  8,  16, 24, 32, 40, 48, 56 };

static const int flip_r270[64]
        = { 56, 48, 40, 32, 24, 16, 8,  0,  57, 49, 41, 33, 25, 17, 9,  1,  58, 50, 42, 34, 26, 18,
            10, 2,  59, 51, 43, 35, 27, 19, 11, 3,  60, 52, 44, 36, 28, 20, 12, 4,  61, 53, 45, 37,
            29, 21, 13, 5,  62, 54, 46, 38, 30, 22, 14, 6,  63, 55, 47, 39, 31, 23, 15, 7 };

static const int flip_vh[64]
        = { // a8-h1
            0,  8,  16, 24, 32, 40, 48, 56, 1,  9,  17, 25, 33, 41, 49, 57, 2,  10, 18, 26, 34, 42,
            50, 58, 3,  11, 19, 27, 35, 43, 51, 59, 4,  12, 20, 28, 36, 44, 52, 60, 5,  13, 21, 29,
            37, 45, 53, 61, 6,  14, 22, 30, 38, 46, 54, 62, 7,  15, 23, 31, 39, 47, 55, 63
          };

static const int flip_hv[64]
        = { // a1-h8
            63, 55, 47, 39, 31, 23, 15, 7,  62, 54, 46, 38, 30, 22, 14, 6,  61, 53, 45, 37, 29, 21,
            13, 5,  60, 52, 44, 36, 28, 20, 12, 4,  59, 51, 43, 35, 27, 19, 11, 3,  58, 50, 42, 34,
            26, 18, 10, 2,  57, 49, 41, 33, 25, 17, 9,  1,  56, 48, 40, 32, 24, 16, 8,  0
          };



/// Banksia handles rotate90 and rotate270 here and leaves flipVH and flipHV to
/// BoardCore::flip(), which does not know them. Endgame generators use flipVH
void ChessBoard::flip(FlipMode flipMode)
{
    if (flipMode == FlipMode::none) {
        return;
    }

    /// BoardCore::flip moves the pieces with flip(pos, flipMode) = csFlip, which also knows the
    /// diagonal modes (flipVH, flipHV, rotate90, rotate270) of the square board
    castleRights[0] = castleRights[1] = 0;
    enpassant = -1;
    BoardCore::flip(flipMode);
}

/// flipflip_x[oMode] is the mode of applying oMode then x, thus
/// flip(flip(pos, oMode), x) == flip(pos, flipflip_x[oMode])
static const FlipMode flipflip_h[] = { FlipMode::horizontal, FlipMode::none,     FlipMode::rotate,
                                       FlipMode::rotate90,   FlipMode::rotate270, FlipMode::flipVH,
                                       FlipMode::vertical,   FlipMode::flipHV };
static const FlipMode flipflip_v[] = { FlipMode::vertical, FlipMode::rotate,     FlipMode::none,
                                       FlipMode::rotate270, FlipMode::rotate90, FlipMode::flipHV,
                                       FlipMode::horizontal, FlipMode::flipVH };
static const FlipMode flipflip_vh[] = { FlipMode::flipVH, FlipMode::rotate270, FlipMode::rotate90,
                                        FlipMode::none,   FlipMode::rotate,    FlipMode::vertical,
                                        FlipMode::flipHV, FlipMode::horizontal };
static const FlipMode flipflip_r180[] = { FlipMode::rotate,    FlipMode::vertical, FlipMode::horizontal,
                                          FlipMode::flipHV,    FlipMode::flipVH,   FlipMode::rotate270,
                                          FlipMode::none,      FlipMode::rotate90 };
static const FlipMode flipflip_hv[] = { FlipMode::flipHV,     FlipMode::rotate90, FlipMode::rotate270,
                                        FlipMode::rotate,     FlipMode::none,     FlipMode::horizontal,
                                        FlipMode::flipVH,     FlipMode::vertical };
static const FlipMode flipflip_r90[] = { FlipMode::rotate90, FlipMode::flipHV,   FlipMode::flipVH,
                                         FlipMode::horizontal, FlipMode::vertical, FlipMode::rotate,
                                         FlipMode::rotate270, FlipMode::none };
static const FlipMode flipflip_r270[] = { FlipMode::rotate270, FlipMode::flipVH,     FlipMode::flipHV,
                                          FlipMode::vertical,  FlipMode::horizontal, FlipMode::none,
                                          FlipMode::rotate90,  FlipMode::rotate };

FlipMode BoardCore::flip(FlipMode oMode, FlipMode flipMode)
{
    auto k = static_cast<int>(oMode);
    switch (flipMode) {
        case FlipMode::none:
            break;
        case FlipMode::horizontal:
            return flipflip_h[k];
        case FlipMode::vertical:
            return flipflip_v[k];
        case FlipMode::rotate:
            return flipflip_r180[k];
        case FlipMode::flipVH:
            return flipflip_vh[k];
        case FlipMode::flipHV:
            return flipflip_hv[k];
        case FlipMode::rotate90:
            return flipflip_r90[k];
        case FlipMode::rotate270:
            return flipflip_r270[k];
    }
    return oMode;
}

int ChessBoard::attackerCnt() const
{
    auto cnt = 0;
    for (auto&& piece : pieces) {
        if (piece.type >= QUEEN) cnt++;
    }
    return cnt;
}

bool ChessBoard::hasAttackers() const
{
    for (auto i = 1; i < 16; ++i) { /// from the queen: the king is ignored
        if (pieceList[0][i] >= 0 || pieceList[1][i] >= 0) {
            return true;
        }
    }
    return false;
}

int ChessBoard::csFlip(int pos, FlipMode flipMode)
{
    if (pos >= 0) {
        switch (flipMode) {
            case FlipMode::none:
                return pos;
            case FlipMode::horizontal: {
                auto f = pos % 8;
                return pos - 2 * f + 8 - 1;
            }

            case FlipMode::vertical: {
                auto r = pos / 8, c = pos % 8;
                return (7 - r) * 8 + c;
            }
            case FlipMode::rotate: {
                return 63 - pos;
            }

            /// For chess only since it has a square board
            case FlipMode::flipVH:
                return flip_vh[pos];
            case FlipMode::flipHV:
                return flip_hv[pos];
            case FlipMode::rotate90:
                return flip_r90[pos];
            case FlipMode::rotate270:
                return flip_r270[pos];

            default:
                assert(false);
                return pos;
        }
    }

    return pos;
}
