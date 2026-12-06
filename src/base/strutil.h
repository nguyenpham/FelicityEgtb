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
 A simplified copy of Banksia's src/base/strutil.h: only the functions Felicity Egtb uses,
 with the same code. See base/types.h.
 */

#ifndef FELICITY_BASE_STRUTIL_H
#define FELICITY_BASE_STRUTIL_H

#include <string>
#include <vector>

namespace banksia {

    /// Case conversion, in place. ASCII only.
    void toLower(std::string& str);
    void toLower(char* str);
    void toUpper(std::string& str);

    /// Whitespace trimming, in place, returning the same string for chaining.
    /// The trimmed set is " \t\n\r\f\v".
    std::string& trim(std::string& s);
    std::string& rtrim(std::string& s);

    /// In-place trim of a C string. Returns a pointer into the original buffer.
    char* trim(char* s);

    bool startsWith(const std::string& str, const std::string& prefix);
    bool endsWith(const std::string& str, const std::string& suffix);

    /// Every occurrence, non-overlapping, left to right.
    std::string replaceString(std::string subject, const std::string& search, const std::string& replace);

    /// Split on a single character. Empty fields are dropped and each field is trimmed.
    std::vector<std::string> splitString(const std::string& s, char delim);

    /// Split on a multi-character delimiter. Keeps empty fields and does not trim.
    std::vector<std::string> splitString(const std::string& s, const std::string& del);

} // namespace banksia

#endif // FELICITY_BASE_STRUTIL_H
