# Multi-threading the generator, verifier and compressor

The aim: use every thread for generating, verifying and compressing.

Machine: Windows PC, Ryzen 9 9950X3D (16 cores / 32 threads), 31 GB, NVMe SSD. The computer was otherwise idle,
so here wall times mean something, unlike in [SpeedUp.md](SpeedUp.md).

**The rule, as in SpeedUp.md: the files must not change.** Every build was checked against the old one: the base
set of 17 endgames (50 files, against the PGO build before) and the chase set (`kraakca krbkcaa krakcbb kcaakc krkcc`, 38 files, perpetual chases included,
against the old build with 4 threads), the `.fexq` files **and** the `.txt` statistics files byte for byte, plus
`knaakpaabb` (271 M, 1-1) against the file made with the old build.

## 0. What started it: a generation that hung

While generating the xiangqi 1-1 set, the CPU dropped to 6%. The generator (`-n knabbkpabb`, 1.8 G indexes,
2 bytes per item) had one thread left, at 100% of a core, for 15 minutes; gdb showed it in
`EgtbGenFile::writeTmpFile` -> `std::ostream::write` -> msvcrt `_write`, and the process I/O counters showed
3,608,550,363 bytes written and no write since: the 3.6 GB buffer of one side was on disk and the call never
returned. See §1.

## 1. Reads and writes over 2 GB (a bug, `src/fegtb/fegtbio.h`)

With the MinGW-w64 libstdc++ (GCC 16.2, MSYS2) on Windows:

| one call of | result (test program, `-O2 -static`) |
|---|---|
| `ofstream::write` of 2.0 GB | fine |
| `ofstream::write` of 2.2 GB | the data reaches the disk, then the call **never returns** (100% of a core) |
| `ifstream::read` of 2.2 GB | **fails at once**, reads nothing (`gcount` 0) |

The C runtime's `_write`/`_read` take an `unsigned int` count. Every 1-1 endgame before `knabbkpabb` had
2-byte buffers under 2 GB (the largest, `knabkpaabb`, 1.07 G x 2 = 2.13 GB, just under 2^31); `knabbkpabb` was
the first above it.

`egtbWrite` / `egtbRead` (`fegtbio.h`) do it in pieces of 256 MB. Used for: the temp files of an endgame
(`writeTmpFile`, `readFromTmpFile`, the flag files), `saveFile` (compressed and uncompressed data), and the
prober's whole-file load (`EgtbFile::loadAllData`). A short temp file is now an error (it used to leave the rest
of the buffer as it was).

Also fixed: the statistics loop at the end of `perpetuation_process` counted with `auto idx = 0`, an `int`,
which overflows past 2^31 indexes.

A program that probes through `smart` mode loads a file whole only under `EGTB_SMART_MODE_THRESHOLD` (120 M
indexes, at most 240 MB a side), so it cannot meet the bug there.

## 2. Where the threads were idle

`knaakpaabb` (271 M, 2 bytes per item, 1-1), the build before, 32 threads, the process CPU sampled every second
and gdb stacks of all threads:

| phase | seconds | cores busy | what the threads did |
|---|---:|---:|---|
| generation (init loop, plies, filling) | 32 | **3.4** | 28 of 32 in `pthread_mutex_lock` <- `EgtbFile::getScore` <- `EgtbDb::getScoreAndIdx`: probing big sub-endgames |
| temp files | 2 | 0.8 | one thread |
| verification | 29 | **5.7** | 28 of 32 waiting on the same locks |
| 2 -> 1 byte, compress + save, stats | 10 | ~10 | thread starts and barriers per 32 blocks; heap |
| **total** | **75** | | |

## 3. Sub-endgames held whole (the main cause)

A sub-endgame of 120 M indexes or more is preloaded "tiny" (`EgtbMemMode::smart`): every probe takes the
side's mutex, looks in a block cache of 64 MB for everything, and decodes a 4 KB LZMA block on a miss - with the
lock held. The generator probes sub-endgames from every thread (captures in the init loop, the perpetuation
search, the verification), so 32 threads took turns on a few locks. A whole endgame (`EgtbMemMode::all`) is
probed without any lock once loaded.

* `EgtbGenDb::holdSubsWhole(name, ownBytes)` (`egtbgendb_lib.cpp`): for the endgame about to be generated (and
  for `-v`), its tiny sub-endgames are switched to whole (`EgtbFile::holdWhole()`), largest first, while they fit
  in the budget: by default the free physical memory less the endgame's own buffers less 3 GB
  (`GenLib::freePhysicalMemory`). `-subram GB` sets the budget (`0` = never, the old behaviour). The log says
  `big sub-endgames held whole: N (bytes)` and how many stayed block by block.
* Loading a whole endgame decodes all its blocks; that was one thread too, under the endgame's lock, while the
  others waited. `decompressAllBlocks` (prober, `fegtb.cpp`) now decodes runs of blocks on `egtbLoadThreads`
  threads (default 1, so a GUI is unchanged; the generator sets it to `-core`). Each block has its own place in
  the output, so the bytes are the same; anything unusual goes to the old serial loop.
* `gen_single` first lets go of what the previous endgame of the run still holds
  (`removeAllProbedBuffers`), so the free memory is measured clean.

Memory: for `knabbkpabb`, 9 sub-endgames of 120 M+ (2.8 G indexes, 5.6 GB at 1 byte a side) next to its own
8.1 GB.

## 4. Dynamic ranges instead of fixed slices

Each thread used to get one fixed slice (1/32) of the indexes for every pass. The work per index is very uneven
(illegal regions cost nothing, chase searches cluster, positions with captures probe sub-endgames), so the last
slices ran alone. `ThreadMng::resetDynamicRanges` / `nextRange` (`threadmng.h`): the threads take pieces of
64 K indexes from a shared counter. Used by the verification, the backward init loop and plies, the chase/check
detection and the propagation init and plies.

Safe because the results do not depend on how the indexes are split between threads: the old build gave
byte-identical files with 4 and with 32 threads (chase set, 38 files), and the new one gives the same files.

## 5. Compression

* **A pool**: `CompressLib::compressAllBlocks` started `-core` threads for each group of that many 4 KB blocks and
  waited for the slowest, group after group. Now the threads take blocks from a shared counter; each block goes
  to its own slot of the output (`i * blockSize`: the encoded block if it is 128+ bytes smaller, else the block
  itself, as before), then one pass in order moves the slots together. A block only moves down and never over a
  slot not moved yet.
* **One encoder per thread**: `LzmaEncode()` creates and destroys an encoder per call; with the 16 MB dictionary
  that is a ~128 MB binary-tree buffer and a hash table allocated, cleared and freed for every 4 KB block, and
  32 threads queued on the heap (gdb: `RtlAllocateHeap`, `RtlFreeHeap`, `RtlEnterCriticalSection` in most
  stacks). `compressLzma` keeps a `thread_local` encoder and calls `LzmaEnc_MemEncode`, which re-initialises all
  the encoder's state (`LzmaEnc_MemPrepare` -> `LzmaEnc_AllocAndInit`, `needInit` for the match finder) and keeps
  the buffers while their size does not change.

`knaakpaabb`: saving 5.3 s -> 1.4 s.

## 6. Serial passes made parallel

All with the same result as the loop they replace (each index on its own, or min/max/sums):

| pass | where |
|---|---|
| the start ply (min and max scores) after the init loop | `gen_backward` |
| clearing the side marks, every ply | `gen_backward` |
| `gen_fillCapturesAfterGenerating`: xiangqi keeps its serial pass (a position may read a score set before it in the same pass), but the threads collect the candidates (cap flag and perpetual score) in order; no position joins during a pass (the pass only clears cap flags), and each is checked again at its turn. The final clearing and the chess version: parallel | `egtbgendb_backward.cpp` |
| `gen_finish_adjust_scores` (unset -> draw, max DTM) | `egtbgendb.cpp` |
| perpetual statistics | `perpetuation_process` |
| the checksum of the temp files (shift by word index mod 4, sum mod 2^32: parts starting at multiples of 4 words add up to the same value) | `egtbgenfile_tmp.cpp` |
| the 2 -> 1 byte check (the first position that needs 2 bytes decides the message, as before) and the conversion, in place, in rounds [L, 2L): a round writes bytes [L, 2L) and reads bytes [2L, 4L), so no thread reads what another writes | `checkAndConvert2bytesTo1` |
| the statistics file: counts by all threads; the samples (`addSamples` draws `rand()` once a map is full) are replayed in order on one thread from the positions each piece collected (a superset of those that reach a map), so the `.txt` files are byte-identical | `EgtbFileStats::createStats` |

Timings per step are printed now: `backward generation in .. s (init .. s)`, `writeTmpFiles in .. s`,
`2-byte check/convert in .. s`, `saved in .. s, stats file in .. s`.

## 7. Results

Wall time, 32 threads, the computer otherwise idle. "old" = the build before (GCC PGO), "new" = this code (GCC
`-O3 -march=native`, without and with PGO, training on 32 threads).

`knaakpaabb` (271 M indexes, 2 bytes per item, with verification):

| | old | new, no PGO | new, PGO |
|---|---:|---:|---:|
| backward generation (init) | 32 s at 3.4 cores | 6.6 s (4.7) | 5.3 s (3.8) |
| verification | 29 s at 5.7 cores | 14 s at 31.8 cores | 8 s |
| 2 -> 1 byte | ~1 s | 0.10 s | |
| compress + save | ~6 s | 1.36 s | 1.45 s |
| stats file | ~2.3 s | 0.17 s | 0.10 s |
| **total** | **75 s** | **24 s** | **17 s (4.4x)** |

The chase set (`-noverify`, 32 threads):

| endgame | old | new, PGO |
|---|---:|---:|
| `kraakca` | 9.2 s | 5.4 s |
| `krbkcaa` | 15.6 s | 9.3 s |
| `krakcbb` | 21.7 s | 11.4 s |
| `kcaakc` | 1.6 s | 1.2 s |
| `krkcc` | 7.2 s | 3.6 s |

Checks of every build (no PGO, and PGO): base set 50/50 `.fexq` and 25/25 `.txt` identical to the old build; chase
set 38/38 and 19/19 identical; `knaakpaabb` `.b`, `.w` and `.txt` identical to the old files; `-selftest` passes.

**`knabbkpabb`** (1.8 G indexes, the endgame the old build hung on), with the PGO build:
**126 s**, verified (`rc=0`): 9 sub-endgames held whole (5.6 GB), backward generation 55 s (init 28 s, 67
plies), temp files 3.9 s (3.6 GB a side, the write that never returned before), verification 55 s, 2 -> 1 byte
0.4 s, save 9.5 s, stats 0.6 s.

