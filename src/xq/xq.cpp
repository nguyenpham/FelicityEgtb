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
 A simplified copy of Banksia's src/xq/xq.cpp. See xq/xq.h.
 */

#include <iostream>
#include <sstream>

#include <iostream>
#include <random>
#include "xq.h"
#include "xqchasejudge.h"

using namespace banksia;

static const int8_t legalPosBits[] = { 0, 1, 2, 4, 0, 0, 0, 8 };

static const int8_t legalPositions[90] = {
    16, 16, 29, 19, 17, 19, 20, 16, 16, 0, 0,  0, 1,  3, 1, 0,  0, 0, 4, 16, 0, 3, 5,
    3,  0,  16, 4,  24, 0,  24, 0,  24, 0, 24, 0, 24, 8, 0, 12, 0, 8, 0, 12, 0, 8,

    8,  8,  8,  8,  8,  8,  8,  8,  8,  8, 8,  8, 8,  8, 8, 8,  8, 8, 8, 8,  8, 8, 8,
    8,  8,  8,  8,  8,  8,  8,  8,  8,  8, 8,  8, 8,  8, 8, 8,  8, 8, 8, 8,  8, 8,
};


extern const int pieceListStartIdxByType[8];
const int pieceListStartIdxByType[8] = { -1, 0, 1, 3, 5, 7, 9, 11 };

extern const PieceType pieceListIdxToType[16];

const PieceType pieceListIdxToType[16]
        = { PieceType::king,     PieceType::advisor, PieceType::advisor, PieceType::elephant,
            PieceType::elephant, PieceType::rook,    PieceType::rook,    PieceType::cannon,
            PieceType::cannon,   PieceType::horse,   PieceType::horse,   PieceType::pawn,
            PieceType::pawn,     PieceType::pawn,    PieceType::pawn,    PieceType::pawn };

XqBoard::XqBoard()
{
    variant = ChessVariant::xq;
}

XqBoard::XqBoard(const XqBoard& other) : BoardCore()
{
    _clone(&other);
}

XqBoard::~XqBoard() { }

bool XqBoard::isValidPromotion(int promotion, Side) const
{
    return promotion == EMPTY;
}

int XqBoard::xqCharactorToPieceType(char ch)
{
    return banksia::xqCharactorToPieceType(ch);
}

bool XqBoard::canLocatePiece(int type, Side side, int pos) const
{
    if (pos >= 0 && pos < 90) {
        auto flag = legalPosBits[static_cast<int>(type)];
        if (flag) {
            auto k = side == Side::white ? (89 - pos) : pos;
            return (flag & legalPositions[k]) != 0;
        }
        return true;
    }
    return false;
}

char XqBoard::pieceType2Char(int pieceType) const
{
    return xqPieceType2Char(pieceType);
}

int XqBoard::coordinateStringToPos(const std::string& str) const
{
    return xqCoordinateStringToPos(str);
}

std::string XqBoard::posToCoordinateString(int pos) const
{
    return xqPosToCoordinateString(pos);
}

int XqBoard::xqCoordinateStringToPos(const std::string& str)
{
    if (str.size() < 2) {
        return -1;
    }
    auto colChr = str[0], rowChr = str[1];
    if (colChr >= 'a' && colChr <= 'i' && rowChr >= '0' && rowChr <= '9') {
        int col = colChr - 'a';
        int row = rowChr - '0';
        return (9 - row) * 9 + col;
    }
    return -1;
}

/// Unlike Banksia, pieces do not need to be a full set (16 pieces with the captured ones)
bool XqBoard::isValid() const
{
    int cnt[2][8] = { { 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0 } };

    for (auto i = 0; i < 90; i++) {
        auto p = pieces[i];
        if (p.isEmpty()) {
            continue;
        }
        if (!canLocatePiece(p.type, p.side, i)) {
            return false;
        }
        cnt[static_cast<int>(p.side)][p.type]++;
    }

    for (auto sd = 0; sd < 2; ++sd) {
        for (auto i = KING; i <= PAWNXQ; i++) {
            int n = i == KING ? 1 : i < PAWNXQ ? 2 : 5;
            if ((i == KING && cnt[sd][i] != 1) || cnt[sd][i] > n) {
                return false;
            }
        }
    }
    return true;
}

/// Two Kings should not face to each other
bool XqBoard::isLegal() const
{
    auto bK = pieceList[0][0];
    assert(isPositionValid(bK));
    auto wK = pieceList[1][0];
    assert(isPositionValid(wK));

    if (bK % 9 != wK % 9) {
        return true;
    }

    for (auto x = bK + 9; x < wK; x += 9) {
        if (!_isEmpty(x)) {
            return true;
        }
    }

    return false;
}

std::string XqBoard::toString() const
{
    std::ostringstream stringStream;

    stringStream << getFen(false) << std::endl;

    for (auto i = 0; i < 90; i++) {
        auto piece = _getPiece(i);
        stringStream << piece2String(piece) << " ";

        if (i > 0 && getColumn(i) == 8) {
            int row = 9 - getRow(i);
            stringStream << " " << row << "\n";
        }
    }

    stringStream << "a b c d e f g h i  " << side2String(side, false) << std::endl;

    return stringStream.str();
}

bool XqBoard::_setFen(const std::string& fen)
{
    reset();

    std::string str = fen;
    startFen = fen;
    if (fen.empty()) {
        str = getOriginFen(variant);
    } else {
        auto originFen = getOriginFen(variant);
        if (fen.size() >= originFen.size() && fen.compare(0, originFen.size(), originFen) == 0) {
            startFen = "";
        }
    }

    side = Side::none;

    auto vec = splitString(str, ' ');
    if (vec.empty() || vec.at(0).empty()) {
        return false;
    }

    std::string thefen = vec.at(0);

    auto ok = true;
    for (auto i = 0, pos = 0; i < int(thefen.length()); i++) {
        char ch = char(thefen.at(i));

        if (ch == '/') {
            continue;
        }

        if (ch >= '0' && ch <= '9') {
            int num = ch - '0';
            pos += num;
            continue;
        }

        auto side = Side::black;
        if (ch >= 'A' && ch < 'Z') {
            side = Side::white;
            ch += 'a' - 'A';
        }

        auto pieceType = xqCharactorToPieceType(ch);

        if (pieceType == EMPTY || pieceType > PAWNXQ || pos >= 90) {
            ok = false;
        } else {
            _setPiece(pos, Piece(pieceType, side));
        }
        pos++;
    }

    _setFen_basic_2ndpart(vec);

    _setFenComplete();

    assert(!ok || pieceList_isValid());
    return ok;
}

void XqBoard::_setFenComplete()
{
    setupPieceIndexes();
}

std::string XqBoard::getFen(bool /*enpassantLegal*/, int halfCount, int fullMoveCount) const
{
    std::ostringstream stringStream;

    int e = 0;
    for (auto i = 0; i < 90; i++) {
        auto piece = _getPiece(i);
        if (piece.isEmpty()) {
            e += 1;
        } else {
            if (e) {
                stringStream << e;
                e = 0;
            }
            stringStream << toString(piece);
        }

        if (i % 9 == 8) {
            if (e) {
                stringStream << e;
            }
            if (i < 89) {
                stringStream << "/";
            }
            e = 0;
        }
    }

    stringStream << (side == Side::white ? " w " : " b ");

    stringStream << "- -";

    if (halfCount >= 0 && fullMoveCount >= 0) {
        stringStream << " " << halfCount << " " << fullMoveCount;
    }

    return stringStream.str();
}

/// In check: each attacking piece is tested against the King, instead of walking four
/// rays across the board from the King. The endgames have one to three attackers, so this is a few cheap tests.
/// The answers are those of _isIncheckByRays(): a Rook or the other
/// King on the King's file or rank (the King on the file only) with nothing between, a Cannon with exactly one
/// piece between, a Horse on one of the eight squares with its leg empty, a Pawn beside the King or in front of it.
/// It reads the piece list, as findKing() does. A King off the palace files (never in a game) takes the ray way.
bool XqBoard::_isIncheck(Side beingAttackedSide) const
{
    auto kingPos = findKing(beingAttackedSide);
    auto kc = kingPos % 9;
    if (kingPos < 0 || kc < 3 || kc > 5) {
        return _isIncheckByRays(beingAttackedSide);
    }
    auto attackerSide = beingAttackedSide == Side::white ? Side::black : Side::white;
    const auto* pl = pieceList[static_cast<int>(attackerSide)];
    auto kr = kingPos / 9;

    /// the King (0), Rooks (5, 6) and Cannons (7, 8): on the King's file or rank, count what stands between
    static const int lineIdx[] = { 0, 5, 6, 7, 8 };
    for (auto i : lineIdx) {
        auto q = pl[i];
        if (q < 0) {
            continue;
        }
        int step;
        if (q % 9 == kc) {
            step = q < kingPos ? 9 : -9;
        } else if (i != 0 && q / 9 == kr) {
            step = q < kingPos ? 1 : -1;
        } else {
            continue;
        }
        auto between = 0;
        for (auto sq = q + step; sq != kingPos; sq += step) {
            if (!pieces[sq].isEmpty() && ++between > 1) {
                break;
            }
        }
        if (i <= 6 ? between == 0 : between == 1) {
            return true;
        }
    }

    /// Horses (9, 10): the eight squares of _isIncheckByRays, each with its leg
    for (auto i = 9; i <= 10; i++) {
        auto q = pl[i];
        if (q < 0) {
            continue;
        }
        int leg;
        switch (q - kingPos) {
            case -11: case -19: leg = kingPos - 10; break;
            case -17: case -7: leg = kingPos - 8; break;
            case 7: case 17: leg = kingPos + 8; break;
            case 19: case 11: leg = kingPos + 10; break;
            default: continue;
        }
        if (pieces[leg].isEmpty()) {
            return true;
        }
    }

    /// Pawns (11..15): beside the King, or in front of it (a White Pawn below the King, a Black one above)
    auto front = attackerSide == Side::white ? kingPos + 9 : kingPos - 9;
    for (auto i = 11; i < 16; i++) {
        auto q = pl[i];
        if (q >= 0 && (q == kingPos - 1 || q == kingPos + 1 || q == front)) {
            return true;
        }
    }

    /// Banksia also checks Advisors and Elephants here, they could attack the King in Jieqi only
    return false;
}

long long XqBoard::selfTestIncheck(long long n, unsigned seed)
{
    /// random positions through setFen(), so that the piece list is built the normal way: the Kings in their
    /// palaces, Advisors and Elephants on their squares or not there, up to 2 Rooks, Cannons, Horses and 5 Pawns
    /// a side anywhere free
    std::mt19937 rng(seed);
    auto rnd = [&](int k) { return static_cast<int>(rng() % static_cast<unsigned>(k)); };
    static const int palace[] = { 3, 4, 5, 12, 13, 14, 21, 22, 23 };
    static const int advisor[] = { 3, 5, 13, 21, 23 };
    static const int elephant[] = { 2, 6, 18, 22, 26, 38, 42 };
    long long bad = 0, checks = 0;
    for (long long t = 0; t < n; t++) {
        char cell[90];
        for (auto& c : cell) c = 0;
        auto put = [&](int sq, char ch) { if (!cell[sq]) { cell[sq] = ch; return true; } return false; };
        for (auto sd = 0; sd < 2; sd++) {
            auto up = [&](char ch) { return sd ? static_cast<char>(ch - 'a' + 'A') : ch; }; /// sd 1 = White
            auto mirror = [&](int sq) { return sd ? 89 - sq : sq; };
            while (!put(mirror(palace[rnd(9)]), up('k'))) {}
            for (auto k = rnd(3); k > 0; k--) put(mirror(advisor[rnd(5)]), up('a'));
            for (auto k = rnd(3); k > 0; k--) put(mirror(elephant[rnd(7)]), up('b'));
            const char att[] = { 'r', 'c', 'n' };
            for (auto ch : att) for (auto k = rnd(3); k > 0; k--) put(rnd(90), up(ch));
            for (auto k = rnd(6); k > 0; k--) put(rnd(90), up('p'));
        }
        std::string fen;
        for (auto r = 0; r < 10; r++) {
            auto e = 0;
            for (auto c = 0; c < 9; c++) {
                auto ch = cell[r * 9 + c];
                if (!ch) { e++; continue; }
                if (e) { fen += static_cast<char>('0' + e); e = 0; }
                fen += ch;
            }
            if (e) fen += static_cast<char>('0' + e);
            if (r < 9) fen += '/';
        }
        fen += " w - - 0 1";
        XqBoard b;
        b.setFen(fen);
        for (auto sd = 0; sd < 2; sd++) {
            auto side = static_cast<Side>(sd);
            auto x = b._isIncheckByRays(side), y = b._isIncheck(side);
            checks += x;
            if (x != y && bad++ < 10) {
                std::cout << "in check differs (" << (sd ? "White" : "Black") << " king): rays " << x << ", pieces " << y
                          << ": " << fen << std::endl;
            }
        }
    }
    std::cout << "selfTestIncheck: " << n << " positions, both sides (" << checks << " in check), " << bad << " differences" << std::endl;
    return bad;
}

bool XqBoard::_isIncheckByRays(Side beingAttackedSide) const
{
    int kingPos = findKing(beingAttackedSide);

    Side attackerSide = beingAttackedSide == Side::white ? Side::black : Side::white;

    /*
     * Check horizontal and vertical lines for attacking of Rook, Cannon and
     * King face
     */

    /* go down */
    auto y = kingPos + 9;
    if (y < 90) {
        auto f = 0;
        auto p = pieces[y];
        if (!p.isEmpty()) {
            f = 1;
            if (p.side == attackerSide
                && (p.type == static_cast<int>(PieceTypeXq::rook)
                    || (p.type == static_cast<int>(PieceTypeXq::pawn) && attackerSide == Side::white))) {
                return true;
            }
        }

        for (auto yy = y + 9; yy < 90; yy += 9) {
            auto p = pieces[yy];
            if (p.isEmpty()) {
                continue;
            }
            f++;
            if (p.side == attackerSide) {
                if ((f == 1 && (p.type == static_cast<int>(PieceTypeXq::rook) || p.type == KING))
                    || (f == 2 && p.type == static_cast<int>(PieceTypeXq::cannon))) {
                    return true;
                }
            }
            if (f == 2) {
                break;
            }
        }
    }

    /* go left */
    y = kingPos - 1;
    auto f = 0;

    auto p = pieces[y];
    if (!p.isEmpty()) {
        f = 1;
        if (p.side == attackerSide
            && (p.type == static_cast<int>(PieceTypeXq::rook)
                || p.type == static_cast<int>(PieceTypeXq::pawn))) {
            return true;
        }
    }

    auto col = kingPos % 9;

    for (auto yy = y - 1; yy >= kingPos - col; yy--) {
        auto p = pieces[yy];
        if (p.isEmpty()) {
            continue;
        }
        f++;
        if (p.side == attackerSide) {
            if ((f == 1 && p.type == static_cast<int>(PieceTypeXq::rook))
                || (f == 2 && p.type == static_cast<int>(PieceTypeXq::cannon))) {
                return true;
            }
        }
        if (f == 2) {
            break;
        }
    }

    /* go right */
    y = kingPos + 1;
    f = 0;
    p = pieces[y];
    if (!p.isEmpty()) {
        f = 1;
        if (p.side == attackerSide
            && (p.type == static_cast<int>(PieceTypeXq::rook)
                || p.type == static_cast<int>(PieceTypeXq::pawn))) {
            return true;
        }
    }

    for (auto yy = y + 1; yy < kingPos - col + 9; yy++) {
        auto p = pieces[yy];
        if (p.isEmpty()) {
            continue;
        }
        f++;
        if (p.side == attackerSide) {
            if ((f == 1 && p.type == static_cast<int>(PieceTypeXq::rook))
                || (f == 2 && p.type == static_cast<int>(PieceTypeXq::cannon))) {
                return true;
            }
        }
        if (f == 2) {
            break;
        }
    }

    /* go up */
    y = kingPos - 9;
    if (y >= 0) {
        f = 0;
        p = pieces[y];
        if (!p.isEmpty()) {
            f = 1;
            if (p.side == attackerSide
                && (p.type == static_cast<int>(PieceTypeXq::rook)
                    || (p.type == static_cast<int>(PieceTypeXq::pawn) && attackerSide == Side::black))) {
                return true;
            }
        }

        for (auto yy = y - 9; yy >= 0; yy -= 9) {
            auto p = pieces[yy];
            if (p.isEmpty()) {
                continue;
            }
            f++;
            if (p.side == attackerSide) {
                if ((f == 1 && (p.type == static_cast<int>(PieceTypeXq::rook) || p.type == KING))
                    || (f == 2 && p.type == static_cast<int>(PieceTypeXq::cannon))) {
                    return true;
                }
            }
            if (f == 2) {
                break;
            }
        }
    }

    /* Check attacking of Knight */
    if (kingPos > 9 && _isPiece(kingPos - 11, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos - 10)) {
        return true;
    }
    if (kingPos > 18 && _isPiece(kingPos - 19, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos - 10)) {
        return true;
    }
    if (kingPos > 18 && _isPiece(kingPos - 17, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos - 8)) {
        return true;
    }
    if (kingPos > 9 && _isPiece(kingPos - 7, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos - 8)) {
        return true;
    }
    if (kingPos < 81 && _isPiece(kingPos + 7, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos + 8)) {
        return true;
    }
    if (kingPos < 72 && _isPiece(kingPos + 17, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos + 8)) {
        return true;
    }
    if (kingPos < 72 && _isPiece(kingPos + 19, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos + 10)) {
        return true;
    }
    if (kingPos < 81 && _isPiece(kingPos + 11, static_cast<int>(PieceTypeXq::horse), attackerSide)
        && _isEmpty(kingPos + 10)) {
        return true;
    }

    /// Banksia also checks Advisors and Elephants here, they could attack the King in Jieqi only
    return false;
}

void XqBoard::_gen(std::vector<MoveFull>& moves, Side side, int forPieceType) const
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

        switch (static_cast<PieceTypeXq>(piece.type)) {
            case PieceTypeXq::king: {
                auto col = pos % 9;
                if (col != 3) { // go left
                    gen_addMove(moves, pos, pos - 1);
                }
                if (col != 5) { // right
                    gen_addMove(moves, pos, pos + 1);
                }
                if (pos > 72 || (pos > 8 && pos < 27)) { // up
                    gen_addMove(moves, pos, pos - 9);
                }
                if (pos < 18 || (pos > 63 && pos < 81)) { // down
                    gen_addMove(moves, pos, pos + 9);
                }
                break;
            }

            case PieceTypeXq::advisor: {
                auto f = pos % 9;

                if (pos > 8) {
                    auto y = pos - 10; /* go left up */
                    if (f > 0 && (y == 3 || y == 13 || y == 66 || y == 76)) {
                        gen_addMove(moves, pos, y);
                    }
                    y = pos - 8; /* go right up */
                    if (f < 8 && (y == 5 || y == 13 || y == 68 || y == 76)) {
                        gen_addMove(moves, pos, y);
                    }
                }

                if (pos < 81) {
                    auto y = pos + 8; /* go left down */
                    if (f > 0 && (y == 13 || y == 21 || y == 84 || y == 76)) {
                        gen_addMove(moves, pos, y);
                    }
                    y = pos + 10; /* go right down */
                    if (f < 8 && (y == 13 || y == 23 || y == 76 || y == 86)) {
                        gen_addMove(moves, pos, y);
                    }
                }
                break;
            }

            case PieceTypeXq::elephant: {
                auto f = pos % 9;

                if (pos >= 18) {
                    auto y = pos - 20; /* go left up */

                    if (f > 1 && _isEmpty(pos - 10)
                        && (y == 2 || y == 6 || y == 18 || y == 22 || y == 47 || y == 51 || y == 63
                            || y == 67)) {
                        gen_addMove(moves, pos, y);
                    }
                    y = pos - 16; /* go right up */
                    if (f < 7 && _isEmpty(pos - 8)
                        && (y == 2 || y == 6 || y == 22 || y == 26 || y == 47 || y == 51 || y == 67
                            || y == 71)) {
                        gen_addMove(moves, pos, y);
                    }
                }

                if (pos < 72) {
                    auto y = pos + 16; /* go left down */
                    if (f > 1 && _isEmpty(pos + 8)
                        && (y == 18 || y == 22 || y == 38 || y == 42 || y == 63 || y == 67 || y == 83
                            || y == 87)) {
                        gen_addMove(moves, pos, y);
                    }
                    y = pos + 20; /* go right down */
                    if (f < 7 && _isEmpty(pos + 10)
                        && (y == 22 || y == 26 || y == 38 || y == 42 || y == 67 || y == 71 || y == 83
                            || y == 87)) {
                        gen_addMove(moves, pos, y);
                    }
                }
                break;
            }

            case PieceTypeXq::cannon: {
                auto col = pos % 9;
                /*
                 * go left
                 */
                auto f = 0;

                for (auto y = pos - 1; y >= pos - col; y--) {
                    if (_isEmpty(y)) {
                        if (f == 0) {
                            gen_addMove(moves, pos, y);
                        }
                        continue;
                    }
                    f++;
                    if (f == 2) {
                        gen_addMove(moves, pos, y);
                        break;
                    }
                }
                /*
                 * go right
                 */
                f = 0;
                for (auto y = pos + 1; y < pos - col + 9; y++) {
                    if (_isEmpty(y)) {
                        if (f == 0) {
                            gen_addMove(moves, pos, y);
                        }
                        continue;
                    }
                    f++;
                    if (f == 2) {
                        gen_addMove(moves, pos, y);
                        break;
                    }
                }

                f = 0;
                for (auto y = pos - 9; y >= 0; y -= 9) { /* go up */
                    if (_isEmpty(y)) {
                        if (f == 0) {
                            gen_addMove(moves, pos, y);
                        }
                        continue;
                    }
                    f += 1;
                    if (f == 2) {
                        gen_addMove(moves, pos, y);
                        break;
                    }
                }

                f = 0;
                for (auto y = pos + 9; y < 90; y += 9) { /* go down */
                    if (_isEmpty(y)) {
                        if (f == 0) {
                            gen_addMove(moves, pos, y);
                        }
                        continue;
                    }
                    f += 1;
                    if (f == 2) {
                        gen_addMove(moves, pos, y);
                        break;
                    }
                }

                break;
            }

            case PieceTypeXq::rook: {
                auto col = pos % 9;
                for (auto y = pos - 1; y >= pos - col; y--) { /* go left */
                    gen_addMove(moves, pos, y);
                    if (!_isEmpty(y)) {
                        break;
                    }
                }

                for (auto y = pos + 1; y < pos - col + 9; y++) { /* go right */
                    gen_addMove(moves, pos, y);
                    if (!_isEmpty(y)) {
                        break;
                    }
                }

                for (auto y = pos - 9; y >= 0; y -= 9) { /* go up */
                    gen_addMove(moves, pos, y);
                    if (!_isEmpty(y)) {
                        break;
                    }
                }

                for (auto y = pos + 9; y < 90; y += 9) { /* go down */
                    gen_addMove(moves, pos, y);
                    if (!_isEmpty(y)) {
                        break;
                    }
                }
                break;
            }

            case PieceTypeXq::horse: {
                auto col = pos % 9;
                auto y = pos - 11;
                auto z = pos - 1;
                if (y >= 0 && col > 1 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                y = pos - 19;
                z = pos - 9;
                if (y >= 0 && col > 0 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                y = pos - 17;
                z = pos - 9;
                if (y >= 0 && col < 8 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                y = pos - 7;
                z = pos + 1;
                if (y >= 0 && col < 7 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }

                y = pos + 7;
                z = pos - 1;
                if (y < 90 && col > 1 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                y = pos + 17;
                z = pos + 9;
                if (y < 90 && col > 0 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                y = pos + 19;
                z = pos + 9;
                if (y < 90 && col < 8 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                y = pos + 11;
                z = pos + 1;
                if (y < 90 && col < 7 && _isEmpty(z)) {
                    gen_addMove(moves, pos, y);
                }
                break;
            }

            case PieceTypeXq::pawn: {
                if ((side == Side::black && pos > 44) || (side == Side::white && pos < 45)) {
                    auto col = pos % 9;
                    /* go left */
                    if (col > 0) {
                        gen_addMove(moves, pos, pos - 1);
                    }
                    /* go right */
                    if (col < 8) {
                        gen_addMove(moves, pos, pos + 1);
                    }
                }

                if (side == Side::black) {
                    /* go down */
                    if (pos < 81) {
                        gen_addMove(moves, pos, pos + 9);
                    }
                } else {
                    /* go up */
                    if (pos > 8) {
                        gen_addMove(moves, pos, pos - 9);
                    }
                }
                break;
            }

            default:
                break;
        }
    }
}

void XqBoard::_make(const MoveFull& move, Hist& hist)
{
    assert(!pieces[move.from].isEmpty());
    assert(move.piece == pieces[move.from]);

    hist.move = move;
    hist.cap = pieces[move.dest];
    hist.quietCnt = quietCnt;

    if (!hist.cap.isEmpty() || (abs(move.from - move.dest) == 9 && move.piece.type == PAWNXQ)) {
        quietCnt = 0;
    } else {
        quietCnt++;
    }

    pieces[move.dest] = pieces[move.from];
    pieces[move.from].setEmpty();

    pieceList_make(hist);
}

void XqBoard::_takeBack(const Hist& hist)
{
    pieces[hist.move.from] = pieces[hist.move.dest];
    pieces[hist.move.dest] = hist.cap;
    quietCnt = hist.quietCnt;

    pieceList_takeback(hist);
}

std::string XqBoard::toString(const Piece& piece) const
{
    return piece2String(piece);
}

std::string XqBoard::piece2String(const Piece& piece)
{
    char ch = xqPieceType2Char(piece.type);
    if (piece.side == Side::white) {
        ch += 'A' - 'a';
    }
    return std::string(1, ch);
}

std::string XqBoard::toString(const MoveFull& move) const
{
    return moveString_coordinate(move);
}

std::string XqBoard::toString(const Move& move) const
{
    return moveString_coordinate(move);
}

std::string XqBoard::moveString_coordinate(const Move& move)
{
    return xqPosToCoordinateString(move.from) + xqPosToCoordinateString(move.dest);
}

int XqBoard::attackerCnt() const
{
    auto cnt = 0;
    for (auto&& piece : pieces) {
        if (!piece.isEmpty() && piece.type >= static_cast<int>(PieceTypeXq::rook)) cnt++;
    }
    return cnt;
}

bool XqBoard::hasAttackers() const
{
    for (auto i = 5; i < 16; ++i) { /// from the rooks: king, 2 advisors and 2 elephants ignored
        if (pieceList[0][i] >= 0 || pieceList[1][i] >= 0) {
            return true;
        }
    }
    return false;
}

static const FlipMode flipflip_h[]
        = { FlipMode::horizontal, FlipMode::none, FlipMode::rotate, FlipMode::vertical };
static const FlipMode flipflip_v[]
        = { FlipMode::vertical, FlipMode::rotate, FlipMode::none, FlipMode::horizontal };
static const FlipMode flipflip_r[]
        = { FlipMode::rotate, FlipMode::vertical, FlipMode::horizontal, FlipMode::none };

FlipMode BoardCore::flip(FlipMode oMode, FlipMode flipMode)
{
    switch (flipMode) {
        case FlipMode::none:
            break;
        case FlipMode::horizontal:
            return flipflip_h[static_cast<int>(oMode)];

        case FlipMode::vertical:
            return flipflip_v[static_cast<int>(oMode)];
        case FlipMode::rotate:
            return flipflip_r[static_cast<int>(oMode)];
        default:
            break;
    }
    return oMode;
}

void XqBoard::createFullMoves(std::vector<MoveFull>& moveList, MoveFull m) const
{
    moveList.push_back(m);
}

static const int flip_h[90]
        = { 8,  7,  6,  5,  4,  3,  2,  1,  0,  17, 16, 15, 14, 13, 12, 11, 10, 9,  26, 25, 24, 23, 22,
            21, 20, 19, 18, 35, 34, 33, 32, 31, 30, 29, 28, 27, 44, 43, 42, 41, 40, 39, 38, 37, 36, 53,
            52, 51, 50, 49, 48, 47, 46, 45, 62, 61, 60, 59, 58, 57, 56, 55, 54, 71, 70, 69, 68, 67, 66,
            65, 64, 63, 80, 79, 78, 77, 76, 75, 74, 73, 72, 89, 88, 87, 86, 85, 84, 83, 82, 81 };

static const int flip_v[90]
        = { 81, 82, 83, 84, 85, 86, 87, 88, 89, 72, 73, 74, 75, 76, 77, 78, 79, 80, 63, 64, 65, 66, 67,
            68, 69, 70, 71, 54, 55, 56, 57, 58, 59, 60, 61, 62, 45, 46, 47, 48, 49, 50, 51, 52, 53,

            36, 37, 38, 39, 40, 41, 42, 43, 44, 27, 28, 29, 30, 31, 32, 33, 34, 35, 18, 19, 20, 21, 22,
            23, 24, 25, 26, 9,  10, 11, 12, 13, 14, 15, 16, 17, 0,  1,  2,  3,  4,  5,  6,  7,  8 };


int XqBoard::xqflip(int pos, FlipMode flipMode)
{
    if (pos >= 0) {
        switch (flipMode) {
            case FlipMode::none:
                return pos;
            case FlipMode::horizontal:
                return flip_h[pos];
            case FlipMode::vertical:
                return flip_v[pos];
            case FlipMode::rotate:
                return 89 - pos; // around
        }
    }
    return -1;
}

int XqBoard::flip(int pos, FlipMode flipMode) const
{
    return xqflip(pos, flipMode);
}

Result XqBoard::ruleRepetition(int repeatLen)
{
    return XqChaseJudge::evaluate(*this, repeatLen);
}

bool XqBoard::pieceList_setPiece(int* pieceList, int pos, int type, Side side)
{
    if (type != EMPTY) {
        auto d = side == Side::white ? 16 : 0;

        auto k = type == KING ? 1 : type == PAWNXQ ? 5 : 2;
        for (auto t = pieceListStartIdxByType[type]; k > 0; t++, k--) {
            assert(t >= 0 && t < 16);
            if (pieceList[d + t] < 0 || pieceList[d + t] == pos) {
                pieceList[d + t] = pos;
                return true;
            }
        }
    }

    return false;
}

bool XqBoard::pieceList_isValid() const
{
    auto cnt = 0;
    for (auto sd = 0; sd < 2; sd++) {
        for (auto i = 0; i < 16; i++) {
            auto k = pieceList[sd][i];
            if (k < 0) {
                continue;
            }
            if (k >= 90) {
                return false;
            }
            auto piece = pieces[k];
            if (static_cast<int>(piece.side) != sd) {
                return false;
            }

            auto tp = pieceListIdxToType[i];

            if (piece.type != static_cast<int>(tp)) {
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

bool XqBoard::pieceList_setEmpty(int* pieceList, int pos, int type, Side side)
{
    auto k = type == KING ? 1 : type == PAWNXQ ? 5 : 2;
    auto d = side == Side::white ? 16 : 0;
    for (auto t = pieceListStartIdxByType[type]; k > 0; t++, k--) {
        assert(t >= 0 && t < 16);
        if (pieceList[d + t] == pos) {
            pieceList[d + t] = -1;
            return true;
        }
    }

    return false;
}


bool XqBoard::pieceList_make(const Hist& hist)
{
    if (!hist.cap.isEmpty()) {
        for (auto t = pieceListStartIdxByType[hist.cap.type], sd = static_cast<int>(hist.cap.side); t < 16;
             t++) {
            if (pieceList[sd][t] == hist.move.dest) {
                pieceList[sd][t] = -1;
                break;
            }
        }
    }

    for (auto t = pieceListStartIdxByType[static_cast<int>(hist.move.piece.type)],
              sd = static_cast<int>(hist.move.piece.side);
         t < 16; t++) {
        if (pieceList[sd][t] == hist.move.from) {
            pieceList[sd][t] = hist.move.dest;
            return true;
        }
    }
    assert(false);
    return false;
}

bool XqBoard::pieceList_takeback(const Hist& hist)
{
    for (auto t = pieceListStartIdxByType[hist.move.piece.type], sd = static_cast<int>(hist.move.piece.side);
         t < 16; t++) {
        if (pieceList[sd][t] == hist.move.dest) {
            pieceList[sd][t] = hist.move.from;
            break;
        }
    }
    if (hist.cap.isEmpty()) {
        return true;
    }
    for (auto t = pieceListStartIdxByType[hist.cap.type], sd = static_cast<int>(hist.cap.side); t < 16; t++) {
        if (pieceList[sd][t] < 0) {
            pieceList[sd][t] = hist.move.dest;
            return true;
        }
    }
    assert(false);
    return false;
}

/// Draw if both sides have no attacker. Slots 0-4 are King, Advisors and Elephants,
/// attackers are from slot 5 (see pieceListStartIdxByType)
bool XqBoard::pieceList_isDraw(const int* pieceList) const
{
    for (auto t = pieceListStartIdxByType[ROOKXQ]; t < 16; t++) {
        if (pieceList[t] >= 0 || pieceList[t + 16] >= 0) {
            return false;
        }
    }

    return true;
}
