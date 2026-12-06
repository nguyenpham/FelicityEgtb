# Speeding up the xiangqi generator, verifier and prober

Machine: Windows PC, Ryzen 9 9950X3D (16 cores / 32 threads), 31 GB, NVMe SSD. **The computer was busy** with
another job that used most of the CPU throughout. So every speed figure here is **CPU time** of the process,
medians of three runs of the old and new build alternately, with 4 threads. Wall time on a busy computer says
little.

**The rule for every change: the files must not change.** Each build is checked against the old one on a fixed set
of 17 endgames (50 files: both sides armed with and without defenders, two alike pieces, pawns; with their
sub-endgames), and the files must be byte-identical. The old build
itself gave identical files in two runs first, so a difference would mean a real change. Lookup tables that
replace a search are also checked exhaustively against the search they replace (`fegtbxq -selftest`).

## 1. Where the time went

A sampling profile: a Release build with symbols, and CDB (Windows SDK) attached non-invasively every 1-4 s to the
running generator, recording every thread's stack.

**Backward generation** (`krkcc`, 16.2 M indexes; the old build):

| | share of the busy threads |
|---|---:|
| `EgtbKey::getKey` (the index of a position), inclusive | **49.5%** |
| of which `bSearch`: binary searches in sorted key tables | 25.7% |
| `XqBoard::_isIncheck` | 13% |
| `EgtbFile::setupBoard`, make/take back, flips, the rest | ~25% |

**Perpetuation** (`kcaakcaa`, 22 M indexes; the old build): 78% in the chase search (`perpetual_chase_evasion`
/ `_attack`). Inside it: `XqChaseJudge::addBoard` 33% (building attack lists, `XqChaseList::build`, 23%), the index
of each position 27% (`bSearch` 11%), `_isIncheck` 17%, move generation 12.5%, and the heap about 10%
(`std::vector`, `std::map`, `std::set` made and freed at every node).

## 2. What changed (all byte-identical)

| # | change | where | check |
|---|---|---|---|
| 1 | **Defender keys by direct table**: the index of the King + Advisors + Elephants of a side, from a 9 × 6 × 6 × 8 × 8 table (20,736 cells, 41 KB) instead of a binary search of up to 1,410 sorted keys, for every position and both sides | `src/fegtb/fegtbkey_xq.cpp` `getKey_defence`, `createDefenderLookup` | `-selftest`: 2,540,160 combinations (every King square of the half board, every Advisor and Elephant square or none, and squares no defender may hold; no flip and the horizontal flip) against the old search: **0 differences** |
| 2 | **Pair keys by direct table**: two alike pieces (two Rooks, Horses, Cannons, Pawns), from a 90 × 90 table per sorted key table instead of a binary search of up to 4,005 keys; outside 0..89 the old search | same file, `getKey_xx`, `_xx_full`, `_pp`, `_pp_full`, `createPairLookup` | `-selftest`: all 32,400 pairs of the four tables: **0 differences** |
| 3 | **Chase and check searches without allocations**: the move list of each depth is a buffer kept by the thread and reused (`gen(moves, side)` instead of a new `std::vector` with 250 reserved moves per node), so are the attack node's candidate lists; the path is a small vector (`PerpPathSet`, at most 40 entries) instead of a `std::set` | `src/fegtbgen/threadmng.h`, `egtbgendb.h`, `perpetuation_xq.cpp` | the same moves in the same order; files identical |
| 4 | **No shared counters in the hot loop**: `chase_evasion_cnt`, `chase_atk_cnt`, `chase_len_max` were written by every thread at every node, unsynchronised, so the cache line moved between cores all the time; only the debug printing read them | `perpetuation_xq.cpp` | statistics only |
| 5 | **`#define _DEBUG_PRINT_` off**: it stood at file scope in `xqchaselist.h` ([PerpetualStudy.md](PerpetualStudy.md) noted it) and switched debug printing on in Release; its blocks only print | `src/xq/xqchaselist.h` | files identical |
| 6 | **GCC 16 instead of MSVC**: `-O3 -march=native`, LTO, static | build flags | files identical |
| 8 | **In check by the attacking pieces**: each attacking piece (the other King, Rooks, Cannons, Horses, Pawns, from the piece list) tested against the King, instead of four rays across the board and the Horse squares; the old function kept as `_isIncheckByRays` (used for a King off the palace files, never in a game) | `src/xq/xq.cpp` `_isIncheck` | `-selftest`: 5,000,000 random positions through `setFen`, both sides (3,569,590 in check): **0 differences**; files identical; 148.2 → 139.6 s CPU on `krkcc` (GCC, 1.06×) |
| 9 | **Chase lists without allocations**: `XqChaseList::build` reuses two move buffers per thread (a new 250-move vector for the list and another for every capture's recaptures before); `addBoard` moves its lists instead of copying them, and reads `listB` by reference | `src/xq/xqchaselist.cpp`, `xqchasejudge.cpp` | files identical, the chase test set included (below) |
| 7 | **Profile-guided optimisation** (GCC): instrumented build, a training run over every kind of endgame, final build with `-fprofile-use -fprofile-correction` | build flags | files identical; `-selftest` passes |

Also new: `fegtbxq -cache GB` (memory for decoded blocks of sub-endgames over 120 M indexes, which are read
block by block; default 64 MB in all, as before). It matters only for endgames whose sub-endgames are that big.

**The first test set had no perpetual chase at all** (every log: `chases: 0`), so the chase rules' results were not
covered by it. A second set has them: `kraakca` (12.6 M, 156 positions decided by a perpetual chase), `krbkcaa`
(19.5 M, 272), `krakcbb` (32.9 M, 1,035), with their sub-endgames (one more with 36): 28 files, identical in two runs
of the old build and identical with the new one. The chase-rule unit tests (`XqChaseJudge::testRules`) are only
declared in this repository, not defined.

## 3. Measured (CPU time, medians of 3 alternating runs, 4 threads)

| endgame | what dominates | old (MSVC) | new | |
|---|---|---:|---:|---:|
| `krkcc` (16.2 M + subs) | backward generation, two alike pieces | 215.5 s | **104.2 s** (PGO) | **2.07×** |
| `kcaakcaa` (22.1 M + subs) | perpetuation (chase search) | 680.2 s | **382.3 s** (PGO) | **1.78×** |

**The PGO build with changes 1-9** (the training run with a chase endgame added), against the PGO build with
changes 1-7: `krkcc` 106 → **92 s** (1.15×), `kraakca` (perpetual chases) 139.1 → 121.5 s (1.14×); files
identical on both test sets (78 files). **`krkcc` overall: 215.5 → 92 s of CPU, 2.34×.**

Steps on `krkcc`: changes 1-5 with MSVC 215.5 → 179 s (1.20×); GCC instead of MSVC 181.8 → 149.6 s (1.22×); PGO
148.5 → 104.2 s (1.43×).

**Independent check:** `knpakaabb` (155 M indexes, a 2-0 endgame made by the old code) generated again by the PGO
build from its sub-endgames: after stamping the checksum (`fegtbsum stamp`; the old files were stamped, new files
have zeros there), **byte-identical** to the old two files. 2 min 31 s with 8 threads.

## 4. Still to do

* A new profile of the new code, then the next hot spots: `_isIncheck` (13-17%), `XqChaseList::build` and
  `XqChaseJudge::addBoard` (its path rebuild, O(path) per node: R4 of [PerpetualStudy.md](PerpetualStudy.md)),
  `setupBoard`.
* Not touched here: the 2 → 1 byte conversion and the LZMA compression at the end of each endgame, the verifier's
  own loop. **Done in [MultiThread.md](MultiThread.md)**, with the locks on big sub-endgames that kept 28 of 32
  threads waiting, and the >2 GB write that hung a generation.

## 5. Probes of big (tiny-mode) sub-endgames from many threads: one lock per block

**Found when generating `kraabbkcaab`** (10 pieces, 3.0 G indexes, `-core 32` on a 16-core/32-thread computer): the
generator used 3-5 cores, not 32. Per-thread CPU over 5 s was 0.3-0.5 core each, all threads in a wait state, no
paging (pages input 0), kernel time 0.4 core, 117 MB/s of file reads. The log said `big sub-endgames held whole: 2,
block by block (no memory for them): 17`. A sub-endgame of 120 M indexes or more is read block by block
(`EgtbMemMode::tiny`), and `EgtbFile::getScore(.., useLock = true)` took `sdmtx[side]` for the **whole** probe: seek,
read, LZMA decode (about 60 us) and the cache lookup. 32 threads probing the same few big children therefore queued
on one lock per file and side, with a 1 MB (per side) / 64 MB (all) block cache, and no `-cache` option was passed.

**Fix** (`fegtbfile.cpp/.h`: `getScoreTiny`, `fastLoadBlock`, `fastRemove`; used for compressed 2-byte tiny endgames,
which are all the xiangqi 1-1 ones; the old path stays for everything else):
- a separate direct-mapped cache of decoded blocks (`FastSlot`, same `-cache` size and budget rules as before),
  **one mutex per slot**, so threads wait only when they need the same block;
- `sdmtx[side]` is held only for the short seek + read of the *compressed* bytes (the file handle is shared; this also
  keeps `openFiles_use`, which closes least-recently-used handles with a try-lock on `sdmtx`, valid);
- the LZMA decode runs outside it, into the slot's buffer; the compressed bytes go through a `thread_local` buffer;
- lock order is slot -> `sdmtx`, never the reverse (the cache set-up takes `sdmtx` alone), so no deadlock;
- a slot is one block in bytes (`getCompressBlockSize`), half of what the old per-side slot reserved for 2-byte files.

**Test** (`kraabbkcaab`'s child `kraabbkcaa`, 32 threads x 300,000 random probes of both sides, compared with the
same endgame loaded whole): 0 mismatches before and after; 219 s -> 74 s in total, the
time including loading the endgame whole for the comparison, so the probing itself got far more than 3x faster.
The result of a generation is unchanged (same scores, only reached faster). Use `-cache 4` (GB) with it.
