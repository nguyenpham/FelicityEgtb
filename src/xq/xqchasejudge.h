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


#ifndef bs_xq_chasejudge_h
#define bs_xq_chasejudge_h

#include <vector>
#include <string>

#include "xqchaselist.h"
#include "xq.h"

#ifdef _FELICITY_XQ_

namespace banksia {


#define DRAW_LEN            (60*2)

class XqChaseJudge
{
public:
    static Result evaluate(XqBoard& board, int repeatLen);
    static void testRules();
    static void testRules2();

    bool addBoard(XqBoard& board, Side);
    void removeLastBoard();
    
    /// For lists stored per VICTIM side (ruleRepetition). Not for boards added by addBoard
    Result evaluate();
    /// For boards added by addBoard, whose lists are stored per ATTACKER side: loss = White chases, win = Black chases
    Result evaluate2();

    /// The search only: is the cycle on the line closed by BOARD (SIDE to move: the start position or its mirror
    /// image) a perpetual chase by CHASER, and by that side alone? Judged without and with BOARD as one more
    /// position of the line (see the .cpp). The line itself is left as it was
    bool isChaseCycle(XqBoard& board, Side side);

private:
    static bool perpetual_check(const XqBoard& board, XqBoard& tmpBoard, int repeatLen, Result&);

    static bool testRules(const std::string& path);
    static bool testRules(const std::vector<std::string>& contentVec);

    /*
     * Full chase lists for two sides
     */
    std::vector<XqChaseListPair> chaseVec;
    std::vector<XqChaseListPair> atkVec;
    /// Per board of the line: the side to move is the chaser and in check
    std::vector<char> chaserInCheck;
    
    /*
     * Working chase list
     */
    XqChaseListPair workingPair;

    std::string toString() const;

    Result ruleRepetition(const XqBoard& board, XqBoard& tmpBoard, int repeatLen);
    Result ruleRepetition2(const XqBoard& board, int repeatLen);

    bool areAllChasesLegal(int attackerSd) const;

public:
    int addingCnt = 0;

    /// The side the perpetual search tries to prove guilty (none: a plain judge, both sides matter). addBoard then
    /// gives the line up as soon as that side is not chasing: lists only shrink along a line, so no longer line
    /// with this beginning can convict it
    Side chaser = Side::none;
};


} // namespace banksia

#endif // _FELICITY_XQ_

#endif // bs_xq_chasejudge_h
