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
 A simplified copy of Banksia's src/base/fileutil.cpp: only the functions Felicity Egtb uses,
 with the same code. See base/types.h.
 */

#include <cstring>
#include <set>
#include <utility>
#include <filesystem>
#include <system_error>

#if (defined(_WIN32) || defined(_WIN64))

#include <windows.h>
#include <sys/stat.h> // _stat64

#else

#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>

#endif

#include "fileutil.h"
#include "strutil.h"

namespace banksia {

    std::string getFileNameAndExt(const std::string& path)
    {
        auto pos = path.find_last_of("/\\");
        return pos != std::string::npos ? path.substr(pos + 1) : path;
    }

    std::string getFileName(const std::string& path)
    {
        auto str = getFileNameAndExt(path);
        auto pos = str.find_last_of(".");
        if (pos != std::string::npos) {
            str = str.substr(0, pos);
        }
        return str;
    }

    std::string getFolder(const std::string& path)
    {
        auto pos = path.find_last_of("/\\");
        return pos != std::string::npos ? path.substr(0, pos) : "";
    }

#if (defined(_WIN32) || defined(_WIN64))

    static void findFiles(std::vector<std::string>& names, const std::string& dirname)
    {
        std::string search_path = dirname + "/*.*";

        WIN32_FIND_DATAA file;
        HANDLE search_handle = FindFirstFileA(search_path.c_str(), &file);

        /// FindFirstFile reports failure with INVALID_HANDLE_VALUE (-1), not
        /// NULL, so `if (search_handle)` was true on failure and the loop below
        /// then called FindNextFile on an invalid handle.
        if (search_handle == INVALID_HANDLE_VALUE) {
            return;
        }

        do {
            std::string fullpath = dirname + "\\" + file.cFileName;
            /// This was `(attributes | DIRECTORY) == DIRECTORY`, which is true
            /// only when the attribute word is 0 or exactly DIRECTORY. A
            /// hidden or system folder (0x12, 0x14) therefore tested false and
            /// was listed as if it were a file, and never descended into.
            if ((file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                if (file.cFileName[0] != '.') findFiles(names, fullpath);
            } else {
                names.push_back(fullpath);
            }
        } while (FindNextFileA(search_handle, &file));

        ::FindClose(search_handle);
    }

    std::vector<std::string> listdir(std::string dirname)
    {
        std::vector<std::string> pathVec;
        findFiles(pathVec, dirname);
        return pathVec;
    }

    int64_t getFileSize(const std::string& path)
    {
        struct __stat64 fileStat;
        if (_stat64(path.c_str(), &fileStat) != 0) return 0;
        return fileStat.st_size;
    }

#else

    /// Each folder is entered once, by its device and inode: a symbolic link
    /// that points back up the tree would otherwise recurse without end.
    static void listdir_walk(std::string dirname, std::vector<std::string>& vec,
                             std::set<std::pair<dev_t, ino_t>>& visited)
    {
        struct stat dst;
        if (stat(dirname.c_str(), &dst) != 0 || !visited.insert({ dst.st_dev, dst.st_ino }).second) {
            return;
        }

        DIR* d_fh = opendir(dirname.c_str());
        if (d_fh == NULL) {
            return;
        }

        dirname += "/";

        struct dirent* entry;
        while ((entry = readdir(d_fh)) != NULL) {
            // Don't descend up the tree or include the current directory
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
                continue;
            }

            auto isDir = entry->d_type == DT_DIR;
            if (entry->d_type == DT_UNKNOWN || entry->d_type == DT_LNK) {
                /// some file systems (e.g. XFS without ftype, NFS, FUSE mounts) don't fill d_type,
                /// ask stat, otherwise a subfolder would be listed as a file and never descended.
                /// A symbolic link to a folder is followed the same way.
                struct stat st;
                isDir = stat((dirname + entry->d_name).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
            }

            if (isDir) {
                listdir_walk(dirname + entry->d_name, vec, visited);
            } else {
                vec.push_back(dirname + entry->d_name);
            }
        }

        closedir(d_fh);
    }

    std::vector<std::string> listdir(std::string dirname)
    {
        std::vector<std::string> vec;
        std::set<std::pair<dev_t, ino_t>> visited;
        listdir_walk(dirname, vec, visited);
        return vec;
    }

    int64_t getFileSize(const std::string& fileName)
    {
        struct stat st;
        if (stat(fileName.c_str(), &st) != 0) {
            return 0;
        }
        return st.st_size;
    }

#endif

    bool fileExists(const std::string& path)
    {
        if (path.empty()) {
            return false;
        }
        std::error_code ec;
        return std::filesystem::is_regular_file(fsPath(path), ec);
    }

} // namespace banksia
