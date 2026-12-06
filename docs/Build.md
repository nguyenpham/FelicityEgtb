# Building Felicity EGTB


## 1. What gets built

Two programs, from the same sources compiled twice, and a small checksum tool:

| program | family | defines | board | data files |
|---|---|---|---|---|
| `fegtb` | chess | `_CHESS_ _FELICITY_CHESS_` | 64 squares, `src/chess` | `.fegtb` |
| `fegtbxq` | xiangqi | `_XIANGQI_ _FELICITY_XQ_` | 90 squares, `src/xq` | `.fexq` |
| `fegtbsum` | both | none | none | stamps and verifies the checksum in the header ([Checksum.md](Checksum.md)) |

`fegtb` and `fegtbxq` also get `_7ZIP_ST` (single-threaded LZMA). The board geometry and the `PieceType` enum are
chosen by the preprocessor (`src/base/types.h`), so one binary can't do both ([Core.md](Core.md)).

| folder | what | used by |
|---|---|---|
| `src/base`, `src/chess`, `src/xq` | the board code | everything |
| `src/fegtb` | the prober (reads `.fegtb`/`.fexq`) | everything |
| `src/fegtbgen`, `src/mainegtb.cpp` | the generator, verifier and command line | the programs only |
| `src/fegtbsum.cpp` | the checksum tool | `fegtbsum` |
| `src/3rdparty/lzma` | LZMA SDK (C), public domain | everything |

**Using only the prober** in another program (an engine, a GUI): compile `src/base`, the board folder of the family,
`src/fegtb` and `src/3rdparty/lzma` with the defines above, and don't compile `src/fegtbgen` or `src/mainegtb.cpp`.
The prober includes `"base/..."`, `"xq/..."`/`"chess/..."` and `"3rdparty/lzma/..."`, so keep those folders next to
`fegtb/` and put their parent (`src/`) on the include path. In a Qt program, note that the prober never uses `slots`,
`signals` or `emit` as identifiers.


## 2. Requirements

- CMake 3.16 or newer.
- A C++20 compiler and a C compiler: clang or GCC on macOS/Linux, MSVC 2019 16.10+ on Windows.
- Threads (`find_package(Threads)`); nothing else. No network access, no submodules, no code generation.
- Memory for generation is about 4.5 bytes per index (both sides at 2 bytes, plus the flags), or 2.5 with codebook
  cells (`-cb`, [CodebookCells.md](CodebookCells.md)); `size` is the index size shown by `-subinfo`.


## 3. Building with CMake

```sh
cd FelicityEgtb
cmake -S . -B build                  # Release when no build type is given
cmake --build build -j
build/bin/fegtb -h
build/bin/fegtbxq -h
build/bin/fegtbsum
```

Options:

| option | default | effect |
|---|---|---|
| `-DCMAKE_BUILD_TYPE=Debug` | `Release` | asserts on, no optimisation |
| `-DFEGTB_BUILD_CHESS=OFF` | `ON` | skip `fegtb` |
| `-DFEGTB_BUILD_XQ=OFF` | `ON` | skip `fegtbxq` |
| `-DFEGTB_SANITIZE=address` | empty | AddressSanitizer + UndefinedBehaviorSanitizer |
| `-DFEGTB_SANITIZE=thread` | empty | ThreadSanitizer |

Every family compiles its sources once into an object library (`fegtb_objs`, `fegtbxq_objs`) that the program links.
Warnings are `-Wall -Wextra` (`/W3` on MSVC); LZMA is compiled with warnings off. Programs go to `build/bin/`.

On Windows the programs reserve 256 MB of stack per thread (`/STACK` or `-Wl,--stack`): the xiangqi perpetual
searches recurse once per position of a line.

Examples:

```sh
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFEGTB_SANITIZE=address
cmake --build build-asan -j
cmake -S . -B build-xq -DFEGTB_BUILD_CHESS=OFF && cmake --build build-xq -j
```

On Windows with MSVC and Ninja, from a developer command prompt:

```bat
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j 16
```

Or the Visual Studio generator: `cmake -S . -B build -G "Visual Studio 17 2022" -A x64` then
`cmake --build build --config Release`. For an IDE project, let CMake make it (`cmake -G Xcode`,
`cmake -G "Visual Studio 17 2022"`).

Faster xiangqi builds: GCC with `-O3 -march=native` and profile-guided optimisation (a training run over every kind
of endgame) was 2.07x faster than MSVC on `krkcc` ([SpeedUp.md](SpeedUp.md)).


## 4. Build results

| machine | compiler | result |
|---|---|---|
| MacBook Pro, Apple Silicon (arm64), 8 cores, 16 GB | Apple clang 21, CMake 4.2 | `fegtb`, `fegtbxq`, `fegtbsum`: 0 errors |
| Windows 10, Ryzen 7 1700 | MSVC 2022 17.14, CMake 3.31, Ninja 1.12 | `fegtb`, `fegtbxq`: 0 errors |
| Windows 11, Ryzen 9 9950X3D | GCC 16.2 (MSYS2), `-O3 -march=native -flto`, static | `fegtbxq`: 0 errors |

The warnings of a clean Release build with `-Wall -Wextra` are all in the generator (`src/fegtbgen`): variables used
only in `assert()` (unused with `NDEBUG`), debug counters, `int` loop counters compared with `size()`. None of them
is a bug.

Checks after building:

```sh
B=build/bin
$B/fegtb -perft 5                                     # Nodes: 4865609
$B/fegtb -perft 4 -fen "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"   # 4085603
$B/fegtbxq -perft 4                                   # Nodes: 3290240
$B/fegtb -n 2 -vidx -core 8                           # "Verify keys COMPLETED. total: 35, passed: 35"
mkdir -p egtb && $B/fegtb -n kpk -d egtb -g -core 8   # knk, kbk, krk, kqk, kpk
$B/fegtb -d egtb -fen 8/8/8/4k3/8/8/4P3/4K3 w - - 0 1 # score 0, draw: the black King holds the opposition
$B/fegtbsum stamp egtb && $B/fegtbsum verify egtb     # exit code 0
```

`-fen` takes the rest of the command line, so it must be the last option.

Exit codes: `0` on success and `1` on failure for `-g`, `-v`, `-vidx`, `-subinfo`, `-stats`, `-i`, `-fen` and
`-fenfile`. Xiangqi generation: `3` when a perpetual search passes `-perplimit`, `5` when it passes its memory limit
(without `-perpskip`), `7` when the codebook overflow table is full.
