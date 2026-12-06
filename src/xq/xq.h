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
 A simplified copy of Banksia's src/xq/xq.h: xiangqi only (no Jieqi, no covered
 pieces), no hash key, notations, SAN, SEE, ECO or captured-piece counts.
 Moves are generated from the piece list instead of scanning the board.
 See base/base.h.
 */

#ifndef FELICITY_XQ_XQ_H
#define FELICITY_XQ_XQ_H

#include "base/base.h"

namespace banksia {

    class XqBoard : public BoardCore
    {
    public:
        using BoardCore::_gen;
        using BoardCore::_make;
        using BoardCore::_takeBack;
        using BoardCore::flip;
        using BoardCore::getFen;
        using BoardCore::isValid;
        using BoardCore::make;
        using BoardCore::takeBack;
        using BoardCore::toString;

        XqBoard();
        XqBoard(const XqBoard&);
        virtual ~XqBoard() override;

        virtual std::string toString() const override;
        virtual bool isValid() const override;
        virtual bool isLegal() const override;

        virtual int charactorToPieceType(char ch) const override { return xqCharactorToPieceType(ch); }

        virtual bool _setFen(const std::string& fen) override;
        virtual std::string getFen(bool enpassantLegal, int halfCount, int fullMoveCount) const override;

        virtual void _gen(std::vector<MoveFull>& moveList, Side attackerSide,
                          int forPieceType) const override;
        virtual bool _isIncheck(Side beingAttackedSide) const override;
        /// the old in-check test, four rays from the King and the Horse squares: kept for a King off the palace
        /// files and as the reference of selfTestIncheck()
        bool _isIncheckByRays(Side beingAttackedSide) const;
        /// _isIncheck() against _isIncheckByRays() on `n` random positions, both sides; returns the differences
        static long long selfTestIncheck(long long n, unsigned seed = 20261109);

        virtual void _make(const MoveFull& move, Hist& hist) override;
        virtual void _takeBack(const Hist& hist) override;

        virtual Result ruleRepetition(int repeatLen) override;

        virtual bool isValidPromotion(int promotion, Side side) const override;
        virtual void _setFenComplete() override;

        virtual std::string toString(const Piece&) const override;
        virtual std::string toString(const Move&) const override;
        virtual std::string toString(const MoveFull&) const override;

        static std::string piece2String(const Piece&);
        static std::string moveString_coordinate(const Move& move);

        void createFullMoves(std::vector<MoveFull>& moveList, MoveFull m) const override;

        static int xqflip(int pos, FlipMode flipMode);

        virtual int flip(int pos, FlipMode flipMode) const override;

        static int xqCharactorToPieceType(char ch);

        virtual char pieceType2Char(int pieceType) const override;
        virtual int coordinateStringToPos(const std::string& str) const override;
        virtual std::string posToCoordinateString(int pos) const override;

        static int xqCoordinateStringToPos(const std::string& str);

        virtual bool canLocatePiece(int type, Side side, int pos) const override;
        virtual int attackerCnt() const override;
        virtual bool hasAttackers() const override;
        virtual bool flipSwapsSides() const override { return true; }

    protected:
        void gen_addMove(std::vector<MoveFull>& moveList, int from, int dest) const
        {
            auto toSide = pieces[dest].side;
            auto movingPiece = pieces[from];

            if (movingPiece.side != toSide) {
                moveList.push_back(MoveFull(movingPiece, from, dest));
            }
        }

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

#endif // FELICITY_XQ_XQ_H
