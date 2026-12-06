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
 fegtbsum - stamps, shows and verifies the 128-bit checksum in the header of Felicity tablebase
 files. It is a separate program on purpose: files are stamped long after they
 were generated, with one thread and no board code, so it is light on a busy machine.
*/

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "fegtb/fegtbchecksum.h"

using namespace fegtb;
namespace fs = std::filesystem;

static void usage()
{
    std::cerr << "Usage: fegtbsum <command> [-f] PATH...\n"
                 "  stamp   write the checksum into every file that has none (-f: replace it as well)\n"
                 "  verify  recompute and compare with the stored checksum; exit code 1 if any file is bad\n"
                 "  show    print the stored checksum and the computed one\n"
                 "PATH is a .fegtb (chess) or .fexq (xiangqi) file, or a folder (searched recursively for both).\n";
}

int main(int argc, char* argv[])
{
    if (argc < 3) {
        usage();
        return 2;
    }
    const std::string cmd = argv[1];
    if (cmd != "stamp" && cmd != "verify" && cmd != "show") {
        usage();
        return 2;
    }

    auto force = false;
    std::vector<std::string> files;
    for (auto i = 2; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "-f") {
            force = true;
            continue;
        }
        std::error_code ec;
        if (fs::is_directory(a, ec)) {
            for (fs::recursive_directory_iterator it(a, ec), end; !ec && it != end; it.increment(ec)) {
                if (it->is_regular_file() && (it->path().extension() == ".fegtb" || it->path().extension() == ".fexq")) {
                    files.push_back(it->path().string());
                }
            }
        } else {
            files.push_back(a);
        }
    }
    std::sort(files.begin(), files.end());

    int good = 0, bad = 0, absent = 0, stamped = 0, errors = 0;
    for (auto&& path : files) {
        FileChecksum stored, now;
        if (!readStoredChecksum(path, stored) || !computeFileChecksum(path, now)) {
            std::cout << "ERROR   " << path << std::endl;
            errors++;
            continue;
        }
        if (cmd == "stamp") {
            if (!stored.isZero() && !force) {
                std::cout << (stored == now ? "kept    " : "BAD     ") << path << std::endl;
                (stored == now ? good : bad)++;
                continue;
            }
            if (!writeStoredChecksum(path, now)) {
                std::cout << "ERROR   " << path << " (cannot write)" << std::endl;
                errors++;
                continue;
            }
            std::cout << "stamped " << now.toHex() << " " << path << std::endl;
            stamped++;
        } else if (cmd == "show") {
            std::cout << (stored.isZero() ? std::string(32, '-') : stored.toHex()) << " " << now.toHex() << " " << path
                      << std::endl;
        } else if (stored.isZero()) {
            std::cout << "absent  " << path << std::endl;
            absent++;
        } else if (stored == now) {
            std::cout << "good    " << path << std::endl;
            good++;
        } else {
            std::cout << "BAD     " << path << " stored " << stored.toHex() << " computed " << now.toHex() << std::endl;
            bad++;
        }
    }
    std::cout << files.size() << " files: " << stamped << " stamped, " << good << " good, " << bad << " bad, " << absent
              << " without checksum, " << errors << " errors" << std::endl;
    return bad || errors ? 1 : 0;
}
