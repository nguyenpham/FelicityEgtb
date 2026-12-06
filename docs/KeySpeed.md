# The speed of the index/key computation

Computing a chess position's index ("key") cost **~0.7 µs**, about as much as a whole Syzygy WDL probe.
This page measures that cost properly and removes most of it. Probing a position whose data is already
in memory now costs **108-135 ns instead of 0.8-1.3 µs (7-10x faster)**. The index itself is unchanged:
every key is the same number as before, so no file has to be regenerated.

Machine: Windows PC, Ryzen 7 1700, Windows 10, MSVC 17.14 `/O2`, Ninja, Release. Data: all 145 endgames of the
chess 3-5 men set.

## 1. Where the time went

A probe, `EgtbDb::getScore(board, side)`, does three things:

1. **Find the file** of the board (`EgtbDb::getEgtbFile(board)`). It built the endgame's name as a
   `std::string` (`getEgtbFileName`: 16 small strings, one per piece type and side, concatenated) and
   looked it up in a `std::map<std::string, EgtbFile*>`. **~0.4 µs, on every probe**. This was more than
   the key itself.
2. **Compute the key** (`EgtbKey::getKey`, `src/fegtb/fegtbkey_cs.cpp`):
   * the two kings were looked up in a `std::unordered_map<int, int>` (`tb_kk_2_map`/`tb_kk_8_map`, by
     `operator[]`, which would also have *inserted* a 0 for an unknown pair of kings, from any thread);
   * a group of 2-4 identical pieces (`QQ`, `RRR`, `PPPP`...) was found by a **binary search** over
     `tb_xx`/`tb_xxx`/`tb_xxxx`/`tb_pp`/`tb_ppp`/`tb_pppp` (up to 635,376 entries, ~20 cache-missing steps);
   * the scratch lists (`piecePosVec`, one `idxVec` per group) were **`std::vector`s, so every probe
     allocated on the heap 2-4 times**;
   * every square went through the virtual `BoardCore::flip(pos, mode)`, and every group re-scanned the
     piece list.
   **0.31-0.82 µs**, more with more pieces in groups.
3. Read the cell: lock, block cache, decode. On a cache hit this is the small part.

## 2. What was changed

### 2.1 The key (`fegtbkey_cs.cpp`)

`EgtbKey::getKey` keeps exactly the same steps and gives exactly the same numbers. Only the data
structures changed. Three tables are built once in `EgtbKey::initOnce()` (`createFastTables()`):

| table | replaces | what it is |
|---|---|---|
| `sqFlip[8][64]` (u8) | `board.flip(pos, mode)` (virtual) | `ChessBoard::csFlip` for the 8 flip modes |
| `kkKey2[64*64]`, `kkKey8[64*64]` (i16) | `tb_kk_2_map[kk]`, `tb_kk_8_map[kk]` (unordered_map) | the index of a pair of kings, -1 for an impossible pair |
| `combCum[2][5][65]` (int) | `bSearch` over `tb_xx`..`tb_pppp` | cumulative binomials, so the rank of a sorted group is a sum of 2-4 differences |

The group rank uses the fact that `tb_xx`..`tb_pppp` are the k-combinations of the squares in
lexicographic order (that is how `createXXKeys()` fills them). For sorted squares
`p0 < p1 < ... < p(k-1)` (0..n-1, n = 64 for pieces and 48 for pawns, `square - 8`):

```
rank = sum over j of ( S[k-j][p_j] - S[k-j][p_(j-1) + 1] ),   p_(-1) + 1 = 0
S[r][v] = sum of C(n-1-u, r-1) for u < v
```

For two pieces this is the familiar `sum_(u<a) (n-1-u) + (b-a-1)`. A Debug build checks every one of
the 892,060 entries of the six arrays against this formula when the tables are built (an `assert`
block in `createFastTables()`).

The rest of `getKey`:

* One pass over the two piece lists collects the squares by side and type (`sq[2][8][4]`, `cnt[2][8]`).
  The stronger-side test and every index group then read from it instead of re-scanning the lists.
* `std::vector` scratch became fixed arrays (`placed[16]`, `p[4]`), and the 2-4 squares of a group are
  insertion-sorted as they are flipped.
* A pair of kings with no index (next to each other) now returns key **-1** instead of whatever the
  map's `operator[]` inserted (0). `EgtbFile::getScore`/`getCell` already return `EGTB_SCORE_MISSING`
  for a negative index. Such a board is illegal anyway.

`tb_kk_2_map`, `tb_kk_8_map` and the `tb_xx`.. arrays are still built and used: `setupBoard` (index →
board, the generator's direction) is untouched.

### 2.2 The file lookup (`fegtbdb.cpp`, `fegtbdb.h`)

`EgtbDb` gained `signMap`, an `unordered_map<u64, EgtbFile*>` keyed by a **material signature**:
4 bits per side and piece type holding the number of such pieces (kings included). `addEgtbFile`
registers each file under the signature of both its names (`kqkr` and `krkq`, the two it already put in
`nameMap`). `getEgtbFile(board)` computes the board's signature in one pass over the piece lists and
finds it there. This needs no strings and no allocation. The same code serves xiangqi (`xqCharactorToPieceType`). There, a
name is "stronger side first", and registering both orders covers both colours, exactly as `nameMap` did.
`getEgtbFileName` still exists for everything else that wants the name.

## 3. Results

A benchmark program times N random positions of the endgame in random orientation and colour (§4), the best of
several passes, ns per call. The endgame is loaded whole
(`EgtbMemMode::all`), so `db_getScore` is the CPU cost of a probe whose data is in memory.

**Cache-hot: 1,000 positions, 300 passes** (the real situation: the board being probed is in cache):

| endgame | key before | key after | | file lookup before | after | | `EgtbDb::getScore` before | after | |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| kqk   | 313 | 56.5 | 5.5x  | 407 | 30.8 | 13.2x | 793  | 113 | 7.0x |
| kbbk  | 594 | 65.0 | 9.1x  | 390 | 35.4 | 11.0x | 1072 | 128 | 8.4x |
| kpkp  | 379 | 48.6 | 7.8x  | 374 | 29.3 | 12.8x | 826  | 108 | 7.7x |
| kbnkn | 513 | 69.9 | 7.3x  | 428 | 32.4 | 13.2x | 1022 | 135 | 7.6x |
| krrpk | 662 | 56.5 | 11.7x | 432 | 31.1 | 13.9x | 1192 | 124 | 9.6x |
| kqrpk | 510 | 58.8 | 8.7x  | 428 | 31.5 | 13.6x | 1033 | 127 | 8.1x |
| kpppk | 776 | 58.2 | 13.3x | 404 | 32.6 | 12.4x | 1289 | 123 | 10.4x |
| kqqqk | 822 | 71.1 | 11.6x | 402 | 33.5 | 12.0x | 1339 | 133 | 10.0x |

(ns per call). With the en passant check of `EgtbDb::getScore` ([EnPassant.md](EnPassant.md)): `kqk` 118.5, `krrpk`
129.2, `kpkp` 115.6 ns, within noise of the table.

The key now costs about the same whatever the endgame: 49-71 ns. It used to grow with the size of the
binary-searched arrays (`kpppk`, `kqqqk`: 0.8 µs).

**Cache-cold: 200,000 positions, 7 passes**. The board objects alone do not fit in the caches, so every
probe also pays DRAM misses on the board itself. The ratios are smaller but still 4-6x:

| endgame | key before → after | file lookup before → after | `getScore` before → after |
|---|---|---|---|
| kqk   | 447 → 180 | 579 → 138 | 970 → 238 (4.1x) |
| kbbk  | 739 → 180 | 573 → 136 | 1298 → 241 (5.4x) |
| kpkp  | 549 → 163 | 525 → 146 | 1050 → 254 (4.1x) |
| kbnkn | 649 → 176 | 584 → 129 | 1306 → 285 (4.6x) |
| krrpk | 823 → 183 | 631 → 131 | 1499 → 289 (5.2x) |
| kqpkp | 651 → 163 | 566 → 134 | 1289 → 299 (4.3x) |
| kqrpk | 682 → 165 | 588 → 132 | 1358 → 314 (4.3x) |
| kpppk | 927 → 151 | 561 → 134 | 1534 → 268 (5.7x) |
| kbbpk | 843 → 161 | 583 → 132 | 1487 → 290 (5.1x) |
| kqqqk | 993 → 165 | 570 → 127 | 1623 → 277 (5.9x) |

A frozen copy of the old `getKey` (§4) timed close to "key before", which shows the copy is a fair reference.

What this means: a probe that hits the decoded-block cache was
0.8-1.0 µs, almost all of it key and lookup. It is now ~0.1-0.3 µs, the same class as a Syzygy WDL probe
(0.4-1 µs). A miss is still dominated by the block decode (12-45 µs).

## 4. How it was checked

* **20,000 positions of each of the 145 endgames (2,900,000)**.
  Each is set up from a random index with `EgtbFile::setupBoard` and then moved by a random board
  symmetry (any of the 8 without pawns, a mirror with pawns) and a random colour swap, so that every
  branch of `getKey` runs (`flipSide`, every flip of the king tables, the diagonal rule). For each
  position the key and `flipSide` are compared with a **frozen copy of the old `getKey`** (unordered maps, binary searches, vectors, all as before). The file
  `getEgtbFile(board)` finds is compared with the one found by name. **0 key mismatches, 0 file
  mismatches.** Before the change, the same test gave 0/290,000, which shows the reference copy is
  faithful.
* **Debug build** (asserts on): the exhaustive rank-table check of §2.1 passes, and so
  does the comparison above (43,500 positions).
* Round trip (index → board → `EgtbDb::getScore(board)` = score by index, every position):
  `kpkp` 1,062,906, `krrpk` 34,665,784, `kbnkn` 25,710,992 positions (every 7th index): **0 mismatches**.
* `kqrpk`: 2,400,000 probes from 8 threads, each compared with the endgame loaded whole: **0 mismatches**.
* The unit tests: chess 25/25, xiangqi 18/18.
* Xiangqi (the shared file lookup): `krkaa`, `kckaabb`, `knpkaa`, `kpkab` (and their sub-endgames) were generated
  into a scratch folder. Round trip on all positions of the four: 42,150 + 906,564 + 2,301,579 + 103,785, **0
  mismatches**. `fegtbxq -v -n 1`: 20 of 20 endgames verify (this probes the sub-endgames after
  captures through `getEgtbFile(board)`).
A Debug build of the unit tests stops on `assert(k >= 0 && k < 255)` in `src/fegtbgen/egtbgenfile.cpp`. That
happens with the old code as well, so it is a separate, older issue; Release builds have no asserts.

