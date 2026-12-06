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

#include "threadmng.h"

using namespace fegtb;

int MaxGenExtraThreads = 4;

void ThreadMng::setupThreadRecords(i64 size) {
    int extThreadCnt = size > 64 * 1024L ? MaxGenExtraThreads : 0;
    
    threadRecordVec.clear();
    if (extThreadCnt > 0) {
        /// even block size: the flag buffer uses one byte for two indexes, keep each byte in one thread range
        i64 blockSize = (size / (extThreadCnt + 1)) & ~1LL;
        threadRecordVec.emplace_back(0, 0, blockSize);
        
        for (int i = 1; i <= extThreadCnt; ++i) {
            i64 fromIdx = blockSize * i;
            i64 toIdx = i == extThreadCnt ? size : (fromIdx + blockSize);
            threadRecordVec.emplace_back(i, fromIdx, toIdx);
        }
        return;
    }
    
    threadRecordVec.emplace_back(0, 0, size);
}

