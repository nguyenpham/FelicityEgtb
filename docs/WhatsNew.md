# What's new in version 1.0

Changes since the last published version (branch `perpetuation`, commit `cb18d62`, October 2024).

Short version:

* Builds with **CMake** on macOS, Linux and Windows (C++20).
* **Chess**: all 145 endgames of 3-5 men generate and verify, pawn endgames included; **en passant** is now handled
  by the generator, the verifier and the prober.
* **Xiangqi**: a much faster **perpetual check search**, a **best line under the 60-move rule**, 2.5 bytes per
  index instead of 4.5 while generating (**codebook cells**), and all threads busy while generating, verifying and
  compressing.
* **Xiangqi sets**: one attacker (324 endgames), two attackers on one side (1,134 with their sub-endgames) and
  **one attacker on each side** (666 endgames, 435 G legal positions), all verified.
* **Prober**: many bug fixes, 7-10 times faster index computation, a limit on open files, block reads from many
  threads without a lock, **one-side cut** sets (exact for xiangqi too, with a small table of **rebuild
  exceptions**), and a **128-bit checksum** in the file header.
* Files written by the 2024 version can still be read.

## 0. The code then and now

| | 2024 (`cb18d62`) | 1.0 |
|---|---:|---:|
| lines of C++ (without the LZMA library) | 19,023 | 24,577 |
| board code `src/base`, `src/chess`, `src/xq` | 6,056 | 5,947 |
| prober `src/fegtb` | 5,072 | 7,098 |
| generator `src/fegtbgen` | 7,376 | 10,780 |
| `src/mainegtb.cpp` + `src/fegtbsum.cpp` | 519 | 752 |
| source files (without LZMA) | 49 | 59 |
| documentation pages (`docs/*.md`) | 6 | 26 |

New source files: `fegtb/fegtbchecksum.{h,cpp}` (checksum), `fegtb/fegtbio.h` (large and positional reads),
`fegtbgen/perpcheck.h` + `perpcheck_xq.cpp` (the fast perpetual check search), `base/comm`, `base/fileutil`,
`base/strutil`, `base/enginescore.h` (the smaller board core), `fegtbsum.cpp`. Gone: `base/funcs.*`,
`base/types.cpp`, the build scripts and project files.

---

## 1. Building

| | 2024 | now |
|---|---|---|
| language | C++17 | C++20 |
| build | `build.sh`, `build.bat`, an Xcode project, a Visual Studio solution | **CMake** (`CMakeLists.txt`) |
| programs | `fegtb` (chess), `fegtbxq` (xiangqi) | the same, in `build/bin`, plus `fegtbsum` (checksums, 5.4) |
| version | 0.01 | **1.0** (`EGTB_VERSION_STRING`, shown by `-h`) |
| LZMA code | `src/lzma` | `src/3rdparty/lzma` |

```sh
cmake -S . -B build
cmake --build build -j
build/bin/fegtb -h       # chess
build/bin/fegtbxq -h     # xiangqi
```

CMake options:

| option | default | what |
|---|---|---|
| `FEGTB_BUILD_CHESS` | `ON` | build `fegtb` |
| `FEGTB_BUILD_XQ` | `ON` | build `fegtbxq` |
| `FEGTB_SANITIZE` | empty | `address` (with undefined behaviour) or `thread` |

The build type is Release when none is given. Details: [Build.md](Build.md).

The 2024 code of the `perpetuation` branch did not compile as committed (three compile errors) and stopped every
generation before saving (a debug `exit(-1)` after verification). Both are fixed.

## 2. Board code

The board code (`src/base`, `src/chess`, `src/xq`) is new: a smaller, simpler board with piece lists, move
generation, make/take-back, FEN and check detection, and nothing an endgame generator does not need (no hash
keys, no locks). See [Core.md](Core.md).

| measured | 2024 | now |
|---|---|---|
| generating chess `kqkr` (with `krk`, `kqk`), 8 threads | 5,397 ms | **4,851 ms (-10%)** |
| generating xiangqi `krkaabb` (9 endgames) | 1,624 ms | **1,522 ms (-6%)** |
| generating xiangqi `kcnkaa` (9 endgames) | 3,799 ms | **3,744 ms (-1%)** |

Fixed on the way: castling and the piece list, `isLegal`, the draw test of xiangqi piece lists, uninitialised
board members, FEN reading (move counters, side to move), coordinate parsing, variant names, flip tables.

## 3. Chess

### 3.1 All 3-5 men endgames

* **Pawn endgames generate.** The 2024 version could not generate them: a promotion leads into a sub-endgame
  (for example `kpk` into `kqk`, `krk`, ...) that it did not prepare, and it stopped with "cannot probe endgame
  for this board".
* **Symmetric indexes in pawn endgames**: the generator wrote a mirrored copy of a score also when there were
  pawns, into unrelated or illegal indexes (`kpk` failed verification and the program crashed). Fixed: no mirrored
  copy when a pawn is on the board.
* All **145 endgames** of 3-5 men generate and pass `-v`. The whole set (both sides) is 8.1 GB.
* The set was compared position by position with Syzygy and Gaviota.

### 3.2 En passant

The 2024 generator ignored en passant, so some values of pawn-against-pawn endgames were wrong (`kpkp` had 8,746
wrong positions out of 7,436,088).

* The **generator and the verifier** now take en passant into account. `kpkp` agrees with Syzygy on every
  position.
* The **prober** probes a position that has an en passant square exactly: it searches the en passant captures
  one ply and combines them with the stored value.

Details: [EnPassant.md](EnPassant.md).

### 3.3 Faster index

Computing the index of a position ("key") and finding its file cost about as much as a whole Syzygy WDL probe.
Both were rewritten with direct tables. A probe whose data is already in memory costs **108-135 ns instead of
0.8-1.3 µs** (7-10 times faster). Every index is the same number as before: no file has to be generated again.
Details: [KeySpeed.md](KeySpeed.md).

## 4. Xiangqi

### 4.1 Perpetual check and chase

* **A new perpetual check search** (`-perpcheck fast`, the default). The old search followed lines, so it
  searched the same positions again along millions of lines; on some endgames with attackers on both sides
  (`krkcn`, `kcakn`, ...) a single search ran past 6 G nodes and never ended. The new one works on positions: the
  same `kcakn` start has only 1,681 positions. The old search is still there (`-perpcheck old`), and
  `-perpcheck cmp` runs both and prints the differences.
* A capture into a sub-endgame with a perpetual value is scored correctly.
* Values left behind by provisional capture marks are repaired before saving.
* The verifier understands perpetual values.
* A check line is at most 120 positions long by default, the 60-move rule (`-perpchecklen N`).
* Limits for endgames that explode: `-perplimit N` (stop, or with `-perpskip` leave that start out),
  `-perpcachemb`, `-perpcachetotalmb` (memory of the search, per start and for all threads), `-perpfen` /
  `-perplap` / `-perptime` (search one start alone and print its nodes).
* A sub-endgame probe that fails when memory is short is tried again instead of giving a wrong value.
* **Bug**: in three places (the perpetual repair pass, the cycle propagation and the backward generation) a value
  was also written to the left-right mirror of the *previous* position of the thread, not of this one, because
  the board was not set up first. Some endgames with two Horses (`kraknn`, `krknna`) failed verification. Fixed;
  endgames that did not hit it come out byte-identical
  ([PerpetualCheckSearch.md](PerpetualCheckSearch.md) 8.9).

Details: [PerpetualCheckSearch.md](PerpetualCheckSearch.md), [PerpetualExplosion.md](PerpetualExplosion.md),
[PerpetualStudy.md](PerpetualStudy.md).

### 4.2 Best line under the 60-move rule

`fegtbxq -d FOLDER -bestline -fen FEN` prints the best line of a position as a PGN game. For a perpetual check or
chase it follows the stored distances and stays inside the 60-move rule; the old best line could run to 120-238
plies, or not finish. Details: [BestLine.md](BestLine.md).

### 4.3 Memory: codebook cells

While generating, a position and side took 2 bytes plus flags: **4.5 bytes per index**. With **codebook cells**
(`-cb`) a cell is one byte, a code for one of the few hundred different scores an endgame really holds: **2.5
bytes per index**, so endgames almost twice as big fit in the same memory. A score past the 251 codes goes to a
small overflow table (`-cbovf MB`). The files written are the same. `-cb` is used by itself when 2-byte items do
not fit the free memory (`-nocb`: never). Details: [CodebookCells.md](CodebookCells.md).

### 4.4 Speed and threads

| | before | now |
|---|---|---|
| `krkcc`, CPU time | 1 | **2.34 times less** |
| `knaakpaabb` (271 M indexes), wall time, 32 threads | 75 s | **24 s** |

* Direct-table keys, no memory allocation in the chase search.
* Big sub-endgames are held whole in memory, so threads probe them without locks (`-subram GB`); the others go
  through a shared block cache (`-cache GB`).
* Threads take work in dynamic ranges instead of fixed slices; the verifier, the compressor (one LZMA encoder per
  thread) and the passes that were serial now use every thread.
* **Bug**: a read or write of more than 2 GB at once hung or failed. Fixed.

The files are byte for byte the same as before. Details: [SpeedUp.md](SpeedUp.md), [MultiThread.md](MultiThread.md).

### 4.5 Sets generated with this code

| set | endgames |
|---|---|
| one attacker (one side has one Rook, Cannon, Horse or Pawn, the other side only Advisors and Elephants) | 324 |
| two attackers on one side (`-n 2-0`), with their sub-endgames | 1,134 (1,104 fit a 16 GB computer) |
| one attacker on each side (`-n 1-1`) | 666: 350 G indexes a side, 99.5 GB for both sides, all verified |

Their one-side cuts (White to move kept), checked against the full sets with 0 mismatches:

| set | full, both sides | cut | share |
|---|---:|---:|---:|
| one attacker (324) | 412 MB | 55.9 MB | 13.6 % |
| one attacker on each side (666) | 99.49 GB | 20.50 GB | 20.6 % |
| two attackers on one side (810 beyond the 324) | 134.19 GB | 25.25 GB | 18.8 % |

Details: [XqOneAttacker.md](XqOneAttacker.md), [XqTwoAttackers.md](XqTwoAttackers.md),
[XqOneVsOneSizes.md](XqOneVsOneSizes.md), [RebuildExceptions.md](RebuildExceptions.md).

## 5. Prober (chess and xiangqi)

### 5.1 Bugs fixed

| where | problem |
|---|---|
| `EgtbDb::probe` | the legal move count was never incremented, so it always returned "mated"; it printed the board after every move |
| `EgtbDb::getScoreAndIdx`, `probeByChildren` | the program exited when a file or a sub-endgame was missing; now the score is "missing" |
| `EgtbDb::setFolders`, `getEgtbFile` | wrong iterator; empty entries added to the name map |
| `EgtbFile::merge` | block table freed twice |
| `EgtbFile::readCompressedBlock`, `getScore` | one decompression buffer shared by both sides under different locks; tiny mode read a buffer another thread could replace |
| block tables | 5-byte tables read as 4-byte; 2-byte files overflowed a buffer; decompression errors ignored |
| `EgtbFile::preload` | `loadnow` loaded nothing; `smart` used an unset size |
| `EgtbFile::checkToLoadHeaderAndTables` | the white result overwritten by the black one; a race on the load status |
| `EgtbFileHeader`, `readHeader` | virtual functions in a struct copied with `memcpy`; names without an ending zero; a dangling pointer after a failed read |
| `EgtbFile::pickBestFromRivalScore` | the 120-ply rule passed as the ply increment |
| reading folders | files in folders reached through symbolic links, and on file systems that do not give the file type, were not found |
| open files | every endgame kept its data files open for good: past ~255 endgames (512 open files on Windows, 256 on macOS) every further open failed and probes returned "missing". Now at most 128 data files are open at once, the least recently used are closed (`EgtbFile::setMaxOpenFiles`) |

| `EgtbFile::loadHeaderAndTable`, `merge` | the two sides share one header; loading the second side lost the first side's "5-byte block table" bit (set when a side's compressed data passes 2 GB). Such a side's table was then read as 4-byte items: every probe of it was *missing*. Now each side keeps its own bit |
| `EgtbFile::getScoreTiny` | a block whose decompression failed for a moment (LZMA cannot allocate when memory is short) gave *missing*; it is now tried again up to three times |

### 5.1.1 Many threads

* Threads probing big endgames take one lock per decoded block instead of one per file side, for files of 1 and
  of 2 bytes per cell.
* Every side gets at least 256 cached blocks (1 MB) outside the `-cache` budget, so threads wait only when they
  need the same block. With one block once the budget was used up, 32 threads ran on about 2.5 cores.
* Compressed blocks are read at their offset without a lock (`EgtbPosFile` in `fegtbio.h`: `pread`, and on
  Windows `ReadFile` with an `OVERLAPPED` offset). A shared stream needed a lock around seek + read, and many
  threads spent their time waiting on it; this made probing a big endgame from many threads about twice as fast.
  At most 128 such files are open (the open-file limit above); past it, a side reads through the locked stream.

### 5.2 One-side cut sets

A **cut** set keeps the file of one side only (`NAME.w.*`, White to move). The prober rebuilds the missing side
by a one-ply search: probe every child, take the best. The same code reads a full set and a cut set; nothing
changes for a program that uses the prober. Details: [OneSideCut.md](OneSideCut.md).

For xiangqi the rebuild uses the generator's own rule for a parent's value (a perpetual check cycle child becomes a
"toward" value two plies off; a "toward" value past the 60-move rule becomes a draw). A few positions inside a
perpetual cycle still cannot be told by one ply from positions leading into it: the cut file lists them, with
their true values, in a small table at its end (header bit `EGTB_PROP_REBUILD_EXCEPTIONS`), and the prober takes
the listed value. An older prober does not see the table and gives the rebuilt values, with the right result.
Details: [RebuildExceptions.md](RebuildExceptions.md).

### 5.3 File format

The 128-byte header has new fields, in bytes that were unused before:

| field | what |
|---|---|
| `blockLog` | the block size of the file (0 = 4 KB, as before) |
| `lzmaProps` | the LZMA settings of the blocks (0 = as before) |
| `order` | chess: the order of the piece groups in the index, chosen per endgame (0 = the order of the name) |
| property `EGTB_PROP_ILLEGAL_DONTCARE` | the cells of illegal positions hold any value (chosen to compress well); the prober tells an illegal position from the board |
| property `EGTB_PROP_REBUILD_EXCEPTIONS` | a one-side cut file with a table of rebuild exceptions after its data (5.2) |

Files that use the first four have the signature `556683`; files of the 2024 format (`556682`) are read as before.
The checksum (5.4) can be written into either kind without changing the signature, and an old prober still reads
such a file.

### 5.4 Checksum

Bytes 112-127 of the header hold the first 16 bytes of the SHA-256 of the whole file (with those 16 bytes taken as
zero). A program can check a whole set without a separate list of digests. The file does not grow and the
signature does not change; all zero means no checksum yet. Code: `src/fegtb/fegtbchecksum.{h,cpp}` (own SHA-256,
no library), the tool `src/fegtbsum.cpp` (`fegtbsum stamp | verify | show`). Details: [Checksum.md](Checksum.md).

## 6. Command line

New options:

| option | what |
|---|---|
| `-cache GB`, `-subram GB` | memory for decoded blocks of big sub-endgames; memory for holding them whole (4.4) |
| `-vbyside` | verify one side at a time, the other side held whole: half the memory; used by itself when both sides do not fit ([Generation.md](Generation.md)) |
| `-cb`, `-nocb`, `-cbovf MB` | codebook cells (4.3) |
| `-perpcheck`, `-perplimit`, `-perpskip`, `-perpchecklen`, `-perpfen`, `-perplap`, `-perptime`, `-perpattr`, `-perpmemos`, `-perpcachemb`, `-perpcachetotalmb` | xiangqi perpetual search (4.1) |
| `-trace IDX[,IDX2]` | debugging: print every write of the generator to one or two indexes, with its stage |

Options that worked before but were missing from `-h` are now listed there:

| option | what |
|---|---|
| `-fenfile F` | probe every FEN of a text file, one per line |
| `-allmovescores` | print the score of every legal move when probing |
| `-bestline` | print the best line of the `-fen` position as a PGN game (new for xiangqi, 4.2) |
| `-perft N` | perft to depth N (with `-fen` for a given position) |
| `-stats` | statistics of endgames |
| `-genforward` | generate with the forward move generator (default: backward) |
| `-1`, `-2` | 1 or 2 bytes per item (2 is the default, turned into 1 when possible) |

* `-fen` takes the rest of the command line, so it must be the last option.
* The default data folder is `db` inside the program's folder.
* `-n N` (a number of attackers) is checked; `-n 2-0` and the like select attackers per side.
* Exit codes: 0 on success, 1 on failure, for `-g`, `-v`, `-vidx`, `-subinfo`, `-stats`, `-i`, `-fen` and
  `-fenfile` (the 2024 version returned 1 even on success). Xiangqi generation: 3 when a perpetual search passes
  `-perplimit`, 5 when it passes its memory limit, 7 when the codebook overflow table is full.
* `-notempfiles` is gone.

## 6b. After 1.0

* Xiangqi generator, 2026-12-30: the **perpetual chase** search accepted a verdict against either side, and missed chases
  in which the chased side gives a check now and then. Both are fixed; tables with perpetual chases change.
* Same day: a chase into a position the chaser already loses by a perpetual is now a losing move (12 more chases in `kraakca`),
  and the chase search is kept inside the cells where a chase can go on: the same tables with far fewer nodes.
  `-nochaseprune` turns that filter off, for comparisons.

## 7. Still open

* Jieqi: no generator yet.
* Big-endian computers are not supported.
* Xiangqi endgames with attackers on both sides: the perpetual search can still explode in some, past one
  attacker on each side ([PerpetualExplosion.md](PerpetualExplosion.md)). In the 1-1 set, 15 endgames were made
  with 2,224 perpetual-check starts left out (`-perpskip`): exact except possibly there
  ([XqOneVsOneSizes.md](XqOneVsOneSizes.md) 7.2).
