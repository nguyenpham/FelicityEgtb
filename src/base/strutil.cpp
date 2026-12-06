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
 A simplified copy of Banksia's src/base/strutil.cpp: only the functions Felicity Egtb uses,
 with the same code. See base/types.h.
 */

#include <algorithm>
#include <cstring>
#include <sstream>

#include "strutil.h"

namespace banksia {

    static const char* trimChars = " \t\n\r\f\v";

    void toLower(std::string& str)
    {
        for (auto& ch : str) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }

    void toLower(char* str)
    {
        if (!str) return;
        for (size_t i = 0; str[i]; ++i) {
            str[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(str[i])));
        }
    }

    void toUpper(std::string& str)
    {
        for (auto& ch : str) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
    }

    /// Internal: trim() is the only caller.
    static std::string& ltrim(std::string& s)
    {
        s.erase(0, s.find_first_not_of(trimChars));
        return s;
    }

    std::string& rtrim(std::string& s)
    {
        s.erase(s.find_last_not_of(trimChars) + 1);
        return s;
    }

    std::string& trim(std::string& s)
    {
        return ltrim(rtrim(s));
    }

    char* trim(char* s)
    {
        if (s) {
            while (*s <= ' ' && *s > 0)
                s++;

            for (auto len = strlen(s); len > 0; --len) {
                auto ch = s[len - 1];
                if (ch <= ' ' && ch > 0)
                    s[len - 1] = 0;
                else
                    break;
            }
        }
        return s;
    }

    bool startsWith(const std::string& str, const std::string& prefix)
    {
        return str.size() >= prefix.size() && 0 == str.compare(0, prefix.size(), prefix);
    }

    bool endsWith(const std::string& str, const std::string& suffix)
    {
        return str.size() >= suffix.size()
               && 0 == str.compare(str.size() - suffix.size(), suffix.size(), suffix);
    }

    std::string replaceString(std::string subject, const std::string& search, const std::string& replace)
    {
        if (search.empty()) {
            return subject;
        }
        size_t pos = 0;
        while ((pos = subject.find(search, pos)) != std::string::npos) {
            subject.replace(pos, search.length(), replace);
            pos += replace.length();
            if (pos >= subject.size()) break;
        }
        return subject;
    }

    std::vector<std::string> splitString(const std::string& s, char delim)
    {
        std::vector<std::string> elems;
        std::stringstream ss;
        ss.str(s);
        std::string item;
        while (std::getline(ss, item, delim)) {
            auto trimmed = trim(item);
            if (!trimmed.empty()) elems.push_back(trimmed);
        }
        return elems;
    }

    std::vector<std::string> splitString(const std::string& s, const std::string& del)
    {
        std::vector<std::string> vec;
        if (del.empty()) {
            vec.push_back(s);
            return vec;
        }

        /// start/end were int, holding the result of find(), which returns
        /// size_t. The loop compared against -1 rather than npos and truncated
        /// any offset past 2 GB.
        std::string::size_type start = 0, end;
        while ((end = s.find(del, start)) != std::string::npos) {
            vec.push_back(s.substr(start, end - start));
            start = end + del.size();
        }
        vec.push_back(s.substr(start));
        return vec;
    }

} // namespace banksia
