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
 A simplified copy of Banksia's src/chess/chess.h: no Chess960, hash key, SAN,
 SEE, ECO or Syzygy. Moves are generated from the piece list instead of scanning
 the board. See base/base.h.
 */

#ifndef FELICITY_CHESS_CHESS_H
#define FELICITY_CHESS_CHESS_H

#include "base/base.h"

namespace banksia {

    const int CastleRight_long = (1 << 0);
    const int CastleRight_short = (1 << 1);
    const int CastleRight_mask = (CastleRight_long | CastleRight_short);


    class ChessBoard : public BoardCore
    {
    protected:
        int enpassant = -1;
        int8_t castleRights[2] = { 0, 0 };
        int castleRights_column_king = 4, castleRights_column_rook_left = 0,
            castleRights_column_rook_right = 7;

    public:
        ChessBoard(ChessVariant _variant = ChessVariant::standard);
        ChessBoard(const ChessBoard&);
        virtual ~ChessBoard() override;

        virtual std::string toString() const override;
        virtual bool isValid() const override;
        virtual bool isLegal() const override;

        virtual bool _setFen(const std::string& fen) override;

        using BoardCore::getFen;
        virtual std::string getFen(bool enpassantLegal, int halfCount, int fullMoveCount) const override;

        using BoardCore::_gen;
        virtual void _gen(std::vector<MoveFull>& moveList, Side attackerSide, int pieceType) const override;
        virtual bool _isIncheck(Side beingAttackedSide) const override;

        using BoardCore::_make;
        using BoardCore::_takeBack;

        virtual void _make(const MoveFull& move, Hist& hist) override;
        virtual void _takeBack(const Hist& hist) override;

        virtual int charactorToPieceType(char ch) const override;

        using BoardCore::toString;

        virtual char pieceType2Char(int pieceType) const override;

        static std::string chessPiece2String(const Piece& piece, bool alwayLowerCase);
        virtual std::string toString(const Piece&) const override;
        virtual std::string toString(const Move&) const override;
        virtual std::string toString(const MoveFull&) const override;

        static std::string moveString_coordinate(const Move& move);

        virtual int coordinateStringToPos(const std::string& str) const override;
        virtual std::string posToCoordinateString(int pos) const override;

        using BoardCore::flip;
        virtual void flip(FlipMode flipMode) override;
        virtual int flip(int pos, FlipMode flipMode) const override { return csFlip(pos, flipMode); }

        static int csFlip(int pos, FlipMode flipMode);

        virtual void createFullMoves(std::vector<MoveFull>& moveList, MoveFull m) const override;
        virtual bool canLocatePiece(int type, Side side, int pos) const override;
        virtual int attackerCnt() const override;
        virtual bool hasAttackers() const override;
        virtual bool movesCarryPromotion() const override { return true; }

        virtual void _clone(const BoardData* oboard) override;

        int8_t getCastleRights(int sd) const { return castleRights[sd]; }

        void setCastleRights(int sd, int8_t rights) { castleRights[sd] = rights; }

        int getEnpassant() const { return enpassant; }

        void setEnpassant(int _enpassant) { enpassant = _enpassant; }

        virtual Result ruleRepetition(int repeatLen) override;

    protected:
        bool canRivalCaptureEnpassant() const;

        virtual bool isValidPromotion(int promotion, Side) const override
        {
            return promotion > KING && promotion < static_cast<int>(PieceTypeStd::pawn);
        }

        virtual void _setFenComplete() override;

        virtual bool beAttacked(int pos, Side attackerSide) const;

        void genPawn(std::vector<MoveFull>& moves, Side side, int pos) const;
        void genKnight(std::vector<MoveFull>& moves, Side side, int pos) const;
        void genRook(std::vector<MoveFull>& moves, Side side, int pos, bool oneStep) const;
        void genBishop(std::vector<MoveFull>& moves, Side side, int pos, bool oneStep) const;

        void gen_castling(std::vector<MoveFull>& moveList, int kingPos) const;

        bool isValidCastleRights() const;
        void setFenCastleRights_clear();
        void setFenCastleRights(const std::string& string);
        std::string getFenCastleRights() const;
        void clearCastleRights(int rookPos, Side rookSide);

        void gen_addMove(std::vector<MoveFull>& moveList, int from, int dest) const
        {
            auto toSide = pieces[dest].side;
            auto movingPiece = pieces[from];

            if (movingPiece.side != toSide) {
                moveList.push_back(MoveFull(movingPiece, from, dest));
            }
        }
        void gen_addPawnMove(std::vector<MoveFull>& moveList, int from, int dest) const;

        void checkEnpassant();

    public:
        using BoardData::pieceList_isDraw;
        virtual bool pieceList_isDraw(const int* pieceList) const override;

    protected:
        virtual bool pieceList_make(const Hist& hist) override;
        virtual bool pieceList_takeback(const Hist& hist) override;

        virtual bool pieceList_setEmpty(int* pieceList, int pos, int type, Side side) override;
        virtual bool pieceList_setPiece(int* pieceList, int pos, int type, Side side) override;
        virtual bool pieceList_isValid() const override;
    };

} // namespace banksia

#endif // FELICITY_CHESS_CHESS_H
