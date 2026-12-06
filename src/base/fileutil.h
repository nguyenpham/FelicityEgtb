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
 A simplified copy of Banksia's src/base/fileutil.h: only the functions Felicity Egtb uses,
 with the same code. See base/types.h.
 */

#ifndef FELICITY_BASE_FILEUTIL_H
#define FELICITY_BASE_FILEUTIL_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace banksia {

    /// A filesystem path from a UTF-8 std::string.
    inline std::filesystem::path fsPath(const std::string& path)
    {
        return std::filesystem::path(std::u8string(path.begin(), path.end()));
    }

    /// Path splitting. All three accept either slash, on every platform.
    std::string getFileName(const std::string& path); /// no folder, no extension
    std::string getFileNameAndExt(const std::string& path); /// no folder
    std::string getFolder(const std::string& path); /// no trailing slash

    /// Every file under `dirname`, recursively, as full paths. Folders are
    /// descended into but not themselves listed.
    std::vector<std::string> listdir(std::string dirname);

    /// 0 when the file cannot be stated
    int64_t getFileSize(const std::string& path);

    /// True if the path exists and is a regular file.
    bool fileExists(const std::string& path);

} // namespace banksia

#endif // FELICITY_BASE_FILEUTIL_H
