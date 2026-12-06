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
 A simplified copy of Banksia's src/base/base.h. See base/types.h.

 Differences from Banksia, all for speed or because nothing here uses them:
 - pieces is a fixed array, not a std::vector
 - no mutex: the functions with and without the leading underscore do the same
 - no hash key, no status, no Result/rule adjudication, no PGN/EPD/SAN/notation
 - findKing() reads the piece list instead of scanning the board
 Added for endgame generators: isLegal(), perft().
 */

#ifndef FELICITY_BASE_BASE_H
#define FELICITY_BASE_BASE_H

#include <set>
#include <vector>

#include "comm.h"
#include "enginescore.h"


namespace banksia {

    class BoardData
    {
    public:
        Side side = Side::none;

        bool xqRepetitionFofeiteForLastMoveOnly = false;
        int quietCnt = 0, fen_quietCnt = 0, fen_fullMoveCnt = 1;

        std::string startFen;

        int pieceList[2][16];

        ChessVariant variant = ChessVariant::none;

    protected:
        Piece pieces[BOARD_SZ];
        std::vector<Hist> histList;

    public:
        BoardData() { pieceList_reset((int*)pieceList); }
        virtual ~BoardData() { }

        void reset()
        {
            for (auto&& p : pieces) {
                p.setEmpty();
            }

            histList.clear();
            quietCnt = 0;
            pieceList_reset((int*)pieceList);
        }


        virtual void _clone(const BoardData* oboard)
        {
            memcpy((void*)pieces, (void*)oboard->pieces, sizeof(pieces));
            side = oboard->side;
            histList = oboard->histList;
            variant = oboard->variant;

            quietCnt = oboard->quietCnt;
            fen_quietCnt = oboard->fen_quietCnt;
            fen_fullMoveCnt = oboard->fen_fullMoveCnt;
            startFen = oboard->startFen;

            memcpy(pieceList, oboard->pieceList, sizeof(pieceList));
        }

        int getHistListSize() const { return static_cast<int>(histList.size()); }

        void histListClear() { histList.clear(); }

        std::vector<Hist> getHistList() const { return histList; }

        Hist getLastHist() const { return _getHistAt(static_cast<int>(histList.size()) - 1); }
        Hist _getLastHist() const { return _getHistAt(static_cast<int>(histList.size()) - 1); }

        Hist getHistAt(int idx) const { return _getHistAt(idx); }

        Hist _getHistAt(int idx) const
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? histList.at(idx) : Hist();
        }

        Hist* _getLastHistPointer() { return _getHistPointerAt(static_cast<int>(histList.size()) - 1); }

        const Hist* _getLastHistPointer() const
        {
            return _getHistPointerAt(static_cast<int>(histList.size()) - 1);
        }

        Hist* _getHistPointerAt(int idx)
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? &histList[idx] : nullptr;
        }

        const Hist* _getHistPointerAt(int idx) const
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? &histList[idx] : nullptr;
        }

        MoveFull getMoveAt(int idx) const { return _getMoveAt(idx); }
        MoveFull _getMoveAt(int idx) const
        {
            return idx >= 0 && idx < static_cast<int>(histList.size()) ? histList.at(idx).move : MoveFull();
        }

        static int size() { return BOARD_SZ; }

        virtual bool isPositionValid(int pos) const { return pos >= 0 && pos < BOARD_SZ; }

        virtual void _setPiece(int pos, Piece piece) = 0;

        Piece getPiece(int pos) const { return _getPiece(pos); }

        Piece _getPiece(int pos) const
        {
            assert(isPositionValid(pos));
            return pieces[pos];
        }

        bool isEmpty(int pos) const { return _isEmpty(pos); }
        bool _isEmpty(int pos) const
        {
            assert(isPositionValid(pos));
            return pieces[pos].type == EMPTY;
        }
        bool _isEmpty() const
        {
            for (auto&& piece : pieces) {
                if (!piece.isEmpty()) return false;
            }
            return true;
        }

        bool isPiece(int pos, int type, Side side) const { return _isPiece(pos, type, side); }

        bool _isPiece(int pos, int type, Side side) const
        {
            assert(isPositionValid(pos));
            auto p = pieces[pos];
            return p.type == type && p.side == side;
        }

        virtual void clone(const BoardData* oboard) { _clone(oboard); }

        int getTotalPieceCount() const
        {
            auto cnt = 0;
            for (auto&& p : pieces) {
                if (!p.isEmpty()) cnt++;
            }
            return cnt;
        }


        static void pieceList_reset(int* pieceList);
        bool pieceList_isDraw() const;

        void pieceList_setupAll();

    protected:
        static bool pieceList_setEmpty(int* pieceList, int pos);
        static bool pieceList_setEmpty(int* pieceList, int pos, int sd);
        static bool pieceList_hasPos(const int* pieceList, int pos);
        static bool pieceList_hasPos(const int* pieceList, int pos, Side side);

        virtual bool pieceList_make(const Hist& hist) = 0;
        virtual bool pieceList_takeback(const Hist& hist) = 0;

        virtual bool pieceList_setEmpty(int* pieceList, int pos, int type, Side side) = 0;
        virtual bool pieceList_setPiece(int* pieceList, int pos, int type, Side side) = 0;
        virtual bool pieceList_isValid() const = 0;
        virtual bool pieceList_isDraw(const int* pieceList) const = 0;
    };

    /////////////////////////
    class BoardCore : public BoardData, public Obj
    {
    public:
        BoardCore() { }
        virtual ~BoardCore() { }

        using Obj::isValid;

        bool isValid(const Move& move) const
        {
            return move.isValid() && isPositionValid(move.from) && isPositionValid(move.dest);
        }
        bool isValid(const MoveFull& move) const
        {
            Move m = move;
            return isValid(m);
        }

        static int columnCount() { return COLUMN_COUNT; }
        static int rankCount() { return ROW_COUNT; }

        static int getColumn(int pos)
        {
            assert(pos >= 0 && pos < BOARD_SZ);
            return pos % COLUMN_COUNT;
        }

        static int getRow(int pos)
        {
            assert(pos >= 0 && pos < BOARD_SZ);
            return pos / COLUMN_COUNT;
        }

        void setPiece(int pos, Piece piece) { _setPiece(pos, piece); }

        virtual void _setPiece(int pos, Piece piece) override
        {
            assert(isPositionValid(pos));
            pieces[pos] = piece;

            pieceList_setPiece((int*)pieceList, pos, piece.type, piece.side);
        }

        void setEmpty(int pos) { _setEmpty(pos); }

        void _setEmpty(int pos)
        {
            assert(isPositionValid(pos));
            pieces[pos].setEmpty();
        }

        static Side xSide(Side side) { return side == Side::white ? Side::black : Side::white; }

        static Side getXSide(Side side) { return xSide(side); }

        using Obj::toString;
        virtual std::string toString(const Piece&) const = 0;
        virtual std::string toString(const Move&) const = 0;
        virtual std::string toString(const MoveFull&) const = 0;
        virtual std::string toString_coordinate(const MoveFull& move) const { return toString(move); }

        Move flip(const Move& move, FlipMode flipMode) const;
        MoveFull flip(const MoveFull& move, FlipMode flipMode) const;
        /// The mode of applying oMode then flipMode. FlipMode is the family's own enum
        /// (types.h), so this is defined with each board: chess.cpp (8 modes), xq.cpp (4).
        static FlipMode flip(FlipMode oMode, FlipMode flipMode);

        virtual int flip(int pos, FlipMode flipMode) const = 0;
        virtual void flip(FlipMode flipMode);

        virtual void createFullMoves(std::vector<MoveFull>& moveList, MoveFull m) const = 0;

        virtual bool canLocatePiece(int type, Side side, int pos) const = 0;
        virtual int attackerCnt() const = 0;
        virtual bool hasAttackers() const = 0;

        /// Variant rules the shared code asks about.
        /// Flipping vertically/rotating also swaps the sides of the men (xiangqi family).
        virtual bool flipSwapsSides() const { return false; }
        /// Moves carry a promotion that tells them apart (chess), so a legality query
        /// naming one must match it.
        virtual bool movesCarryPromotion() const { return false; }

        virtual bool isValidPromotion(int promotion, Side side) const = 0;

        int getQuietCnt() const { return quietCnt; }
        void setQuietCnt(int k) { quietCnt = k; }

        int getFullMoveCnt() const { return fen_fullMoveCnt; }
        void setFullMoveCnt(int k) { fen_fullMoveCnt = k; }

        /// For endgame generators: Kings must not face (xiangqi) or touch (chess) each other
        virtual bool isLegal() const = 0;

        void setFen(const std::string& fen) { _setFen(fen); }
        virtual bool _setFen(const std::string& fen) = 0;
        virtual void _setFenComplete() = 0;

        virtual std::string getFen(bool enpassantLegal = false) const;
        virtual std::string getFen(bool enpassantLegal, int halfCount, int fullMoveCount) const = 0;

        bool fromOriginPosition() const;
        virtual std::string getStartingFen() const;

        bool newGame(std::string fen = "");

        MoveFull createFullMove(int from, int dest, int promote) const;
        virtual int charactorToPieceType(char ch) const = 0;
        virtual bool isLegalMove(int from, int dest, int promotion = EMPTY);

        virtual Result ruleRepetition(int repeatLen) = 0;

        void genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide)
        {
            _genLegalOnly(moveList, attackerSide);
        }
        std::vector<MoveFull> genLegalOnly(Side attackerSide)
        {
            std::vector<MoveFull> moveList;
            _genLegalOnly(moveList, attackerSide);
            return moveList;
        }
        void genLegal(std::vector<MoveFull>& moves, Side side, int from = -1, int dest = -1,
                      int promotion = EMPTY)
        {
            _genLegal(moves, side, from, dest, promotion);
        }

        bool isIncheck(Side beingAttackedSide) const { return _isIncheck(beingAttackedSide); }

        void gen(std::vector<MoveFull>& moveList, Side attackerSide) const { _gen(moveList, attackerSide); }
        std::vector<MoveFull> gen(Side attackerSide) const { return _gen(attackerSide); }

        void _gen(std::vector<MoveFull>& moveList, Side attackerSide) const
        {
            _gen(moveList, attackerSide, -1);
        }
        std::vector<MoveFull> _gen(Side attackerSide) const
        {
            std::vector<MoveFull> moves;
            _gen(moves, attackerSide, -1);
            return moves;
        }
        virtual void _gen(std::vector<MoveFull>& moveList, Side attackerSide, int pieceType) const = 0;
        virtual void _genLegalOnly(std::vector<MoveFull>& moveList, Side attackerSide);
        virtual void _genLegal(std::vector<MoveFull>& moves, Side side, int from = -1, int dest = -1,
                               int promotion = EMPTY);

        virtual bool _isIncheck(Side beingAttackedSide) const = 0;

        virtual char pieceType2Char(int pieceType) const = 0;
        virtual int coordinateStringToPos(const std::string& str) const = 0;
        virtual std::string posToCoordinateString(int pos) const = 0;

        void make(const MoveFull& move) { _make(move); }
        void takeBack() { _takeBack(); }

        void _make(const MoveFull& move);
        void _takeBack();

        void make(const MoveFull& move, Hist& hist) { _make(move, hist); }
        void takeBack(const Hist& hist) { _takeBack(hist); }

        virtual void _make(const MoveFull& move, Hist& hist) = 0;
        virtual void _takeBack(const Hist& hist) = 0;
        void flipSide() { side = xSide(side); }

        int findKing(Side side) const;

        u64 perft(int depth, int ply = 0);

    protected:
        void _setFen_basic_2ndpart(const std::vector<std::string>& vec);

        void setupPieceIndexes();
    };


} // namespace banksia

#endif // FELICITY_BASE_BASE_H
