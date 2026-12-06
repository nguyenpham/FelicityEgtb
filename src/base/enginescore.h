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
 A simplified copy of Banksia's src/base/enginescore.h: the game values (Result,
 Piece, Move, MoveFull, Hist) without engine scores. Hist keeps only what making
 and taking back a move needs -- no strings, comments, engine scores or hash key --
 since the generator creates one for every move it tries. See base/types.h.
 */

#ifndef FELICITY_BASE_ENGINESCORE_H
#define FELICITY_BASE_ENGINESCORE_H

#include <cstdint>
#include <string>

#include "comm.h"

namespace banksia {

    const int Chess_MaxMoveNumber = 250;

    class Result
    {
    public:
        Result() { reset(); }
        Result(ResultType _result, ReasonType _reason = ReasonType::noreason, std::string _comment = "")
        {
            result = _result;
            reason = _reason;
            comment = _comment;
        }

        void reset()
        {
            result = ResultType::noresult;
            reason = ReasonType::noreason;
            comment = "";
        }

        ResultType result;
        ReasonType reason;
        std::string comment;

        bool isNone() const { return result == ResultType::noresult; }

        std::string reasonString() const
        {
            if (reason == ReasonType::extracomment) {
                return comment;
            }
            return reasonStrings[static_cast<int>(reason)];
        }

        std::string toShortString() const { return resultType2String(result); }

        std::string toString() const
        {
            auto str = toShortString();
            if (reason != ReasonType::noreason) {
                str += " (" + reasonString() + ")";
            }
            return str;
        }
    };

    class Piece
    {
    public:
        int type = EMPTY;
        int idx = -1;
        Side side = Side::none;

        Piece() { }
        Piece(int _type, Side _side) { set(_type, _side); }

        static Piece emptyPiece;

        void set(int _type, Side _side)
        {
            type = _type;
            side = _side;
            assert(isValid());
        }

        void setEmpty() { set(EMPTY, Side::none); }

        bool isEmpty() const { return type == EMPTY; }

        bool isPiece(int _type, Side _side) const { return type == _type && side == _side; }

        bool isValid() const
        {
            return (side == Side::none && type == EMPTY)
                   || ((side == Side::white || side == Side::black) && type > EMPTY && type <= PAWN);
        }

        bool operator==(const Piece& o) const { return type == o.type && side == o.side; }
        bool operator!=(const Piece& o) const { return type != o.type || side != o.side; }
    };

    class Move
    {
    public:
        Move() { }
        Move(int from, int dest, int promotion = EMPTY) : from(from), dest(dest), promotion(promotion) { }

        static Move illegalMove;

        static bool isValidPromotion(int promotion)
        {
            return promotion == EMPTY || (promotion > KING && promotion <= PAWNXQ);
        }

        bool isValid() const { return isValid(from, dest); }

        static bool isValid(int from, int dest) { return from != dest && from >= 0 && dest >= 0; }

        bool operator==(const Move& other) const
        {
            return from == other.from && dest == other.dest && promotion == other.promotion;
        }

        bool operator!=(const Move& other) const
        {
            return from != other.from || dest != other.dest || promotion != other.promotion;
        }

        int from, dest;
        int promotion;
    };

    class MoveFull : public Move
    {
    public:
        Piece piece;
        int score = 0;

        static MoveFull illegalMove;

        MoveFull() { }
        MoveFull(Piece piece, int from, int dest, int promotion = EMPTY)
            : Move(from, dest, promotion), piece(piece)
        {
        }
        MoveFull(int from, int dest, int promotion = EMPTY) : Move(from, dest, promotion) { }

        void set(Piece _piece, int _from, int _dest, int _promote = EMPTY)
        {
            piece = _piece;
            from = _from;
            dest = _dest;
            promotion = _promote;
        }

        void set(int _from, int _dest, int _promote)
        {
            from = _from;
            dest = _dest;
            promotion = _promote;
        }

        bool hasPromotion() const { return promotion > KING; }

        bool operator==(const MoveFull& other) const
        {
            return from == other.from && dest == other.dest && promotion == other.promotion;
        }
        bool operator!=(const MoveFull& other) const
        {
            return from != other.from || dest != other.dest || promotion != other.promotion;
        }
        bool operator==(const Move& other) const
        {
            return from == other.from && dest == other.dest && promotion == other.promotion;
        }
    };

    class HistBasic
    {
    public:
        MoveFull move;
    };

    class Hist : public HistBasic
    {
    public:
        const static int MoveFlag_Promotion = 1 << 0;
        const static int MoveFlag_CapEnpassant = 1 << 1;
        const static int MoveFlag_Castled = 1 << 2;

        Piece cap;
        int enpassant, castled;
        int8_t castleRights[2];
        int quietCnt, flag;

        void set(const MoveFull& _move) { move = _move; }

        bool isValid() const { return move.isValid() && cap.isValid(); }
    };

} // namespace banksia

#endif // FELICITY_BASE_ENGINESCORE_H
