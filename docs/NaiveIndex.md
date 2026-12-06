# The plain 64^5 index: how well does it compress?

The idea: index each piece simply 0-63, so a 5-men endgame has 64x64x64x64x64 = 1,073,741,824 indexes, much
more than now, and see how well compression works on that; if there is any potential, try other piece orders.
Tried on 10 random 5-men endgames.

**The production 5-men files were only read, never written or regenerated.** The plain layout is built in memory
from them and compressed.

**Short answer.** The plain index is **3.9x-4.9x bigger in total** than the current one at every block size
tried (1.8x-250x per endgame), and the ratio follows almost exactly how many times the plain index stores
each position: about 2x for an endgame with a pawn, about 8x without pawns, about 16x with a repeated piece.
The compressors cannot find those extra copies, because a mirrored copy is not a repeated byte string. A
better piece order helps a lot (-30% to -50% on the two endgames tried; the best orders put **the defending
side first**), but the best plain file measured is still **1.6x** the size of the current file. One result
is worth carrying back to the real index: per *stored copy*, the plain layout in a good order compresses
**better** than the production layout (0.74-0.94 of a production cell) — a hint that a different piece
order might pay in the production index too, see §5.

---

## 1. Method

### 1.1 The plain index

For an endgame name, every piece of the name gets its own square 0..63 (Banksia's square numbering, a8 = 0),
in name order unless an order is given:

```
kqrnk:  idx = sq(K)*64^4 + sq(Q)*64^3 + sq(R)*64^2 + sq(N)*64 + sq(k)        (1,073,741,824 cells per side)
```

No symmetry reduction, no king-pair table, no combinations for repeated pieces. So:

* every legal position of a pawnless endgame appears up to **8** times (the 8 symmetries of the board; fewer
  for a position on a diagonal, hence 7.82x rather than 8x measured), with pawns **2** times (left-right
  mirror), and twice more for each pair of identical pieces (`QQ`, `RR`, `NN`): 15.63x for `kqqkn`;
* cells that cannot be a position at all — two pieces on one square, a pawn on rank 1 or 8, adjacent kings
  — are cells too, stored as `TB_ILLEGAL` (0), the same symbol the production files use for illegal cells.

Each other cell gets the **production cell of the same position**, looked up with `EgtbFile::getIdx(board)`
(a read-only re-permutation). The cell values (1 or 2
bytes, `TB_DRAW`, mate/loss distances) are exactly the production ones, so only the layout differs.

### 1.2 The test program

An experimental test program (not part of this repository) loads one side of the production file, builds the
1 GiB plain array on all threads, checks it (§1.3), then for every coder and block size compresses **both**
layouts — the production array and the plain one — the same way, and prints their sizes (data + block table,
constant blocks elided). A piece order can be given: a permutation of the piece positions in the name, most
significant first.

### 1.3 Verification — and a trap found on the way

Two checks run on every side of every endgame, and both must give 0 mismatches:

1. **plain -> production**: for every non-illegal plain cell, the production position at the key it was
   copied from (`setupBoard(key)`) must be one of the symmetric images of the plain cell's position. The 8
   symmetries are written out on (row, column) in the test program itself, so this does not rely on the prober's own
   flip code.
2. **production -> plain**: every non-illegal production cell must reappear at the plain index of its
   position.

All 20 sides of the 10 endgames, and all 16 sides of the order runs, passed with 0 mismatches. The multiplicity
(plain non-illegal cells / production non-illegal cells) comes out at exactly 2.00 with pawns, 7.82 pawnless
and 15.63/15.64 with a repeated piece, as §1.1 predicts.

**The trap.** The first version only skipped positions that `ChessBoard::isValid()` rejects, which does not
include adjacent kings. For those, `EgtbKey::getKey` looks the king pair up with `tb_kk_8_map[kk]` /
`tb_kk_2_map[kk]` — a `std::map::operator[]`, which **inserts** a zero entry for a missing key. Run on 16
threads that is a data race on a shared `std::map` (pawnless `kqk`/`kbbk` crashed at once) and, where it did
not crash, a silent wrong key (`kpkp` came out at 2.24x instead of 2.00x, with the old one-directional check
still passing). The program now treats adjacent kings as illegal before calling `getIdx`, and check 1 was added.
The positions the production code builds itself (`setupBoard`) never have adjacent kings, so this bites programs
that call `getIdx` on arbitrary boards. The prober's key no longer uses a map there: a pair of kings with no index
gives key -1 ([KeySpeed.md](KeySpeed.md)).

### 1.4 The sample: 10 random 5-man endgames

The 110 5-men endgames with attackers 1-2, 2-1 and 3, 10 picked with Python `random.sample(names, 10)`:

`knnkn knnpk kqqkn kqqnk kqrbk kqrnk krkbn krnkp krpkn krrkb` — 3 with a pawn (`knnpk`, `krnkp`, `krpkn`),
5 with a repeated piece (`knnkn`, `knnpk`, `kqqkn`, `kqqnk`, `krrkb` — `knnpk` is both), all three folders
represented. All are 1-byte-per-cell endgames.

### 1.5 The specs

| spec | why |
|---|---|
| `codec=lzma,bs=4096` | the production format (LZMA level 9, 4 KB blocks); the production layout re-encoded with it is within 128 bytes (the header) of the real file, so this column *is* today's size |
| `codec=zstd,level=19,bs=16384` | F2 of [CompressionSummary.md](CompressionSummary.md) |
| `codec=lzma,bs=1048576` | F5, the 1M-cell archive tier |
| `codec=lzma,bs=16777216` | 16M-cell blocks, the largest tried here: big enough to see whether a large window finds the duplicate copies (16M cells = 64^4, i.e. exactly one square of the most significant piece) |

Hardware: Ryzen 7 1700, 16 threads, 16 GB. About 12-13 min per endgame, 9 min per run of the order probe. Building one side's plain array takes 90-135 s, the
LZMA 4K encode of it 40-60 s.

---

## 2. Result: sizes, both sides, MB (10^6 bytes)

"prod" is the production layout re-encoded with the spec, "naive" the plain layout with the same spec;
"production file" is the size of today's `.w.fegtb` + `.b.fegtb`.

| endgame | production file | LZMA 4K: prod / naive / ratio | zstd-19 16K | LZMA 1M | LZMA 16M |
|---|---:|---:|---:|---:|---:|
| knnkn | 1.60 | 1.57 / 92.04 / **58.6x** | 0.55 / 45.17 / **81.6x** | 0.33 / 47.59 / **144.4x** | 0.29 / 39.59 / **137.7x** |
| knnpk | 90.20 | 90.20 / 400.12 / **4.4x** | 83.71 / 345.79 / **4.1x** | 49.96 / 222.12 / **4.4x** | 42.31 / 105.84 / **2.5x** |
| kqqkn | 19.25 | 19.24 / 323.79 / **16.8x** | 16.69 / 273.59 / **16.4x** | 11.57 / 189.33 / **16.4x** | 9.92 / 92.80 / **9.4x** |
| kqqnk | 11.04 | 11.03 / 237.96 / **21.6x** | 8.79 / 198.59 / **22.6x** | 5.39 / 146.89 / **27.3x** | 3.59 / 72.34 / **20.1x** |
| kqrbk | 24.82 | 24.78 / 305.89 / **12.3x** | 20.36 / 250.41 / **12.3x** | 14.07 / 160.41 / **11.4x** | 11.38 / 152.25 / **13.4x** |
| kqrnk | 23.14 | 23.10 / 300.24 / **13.0x** | 18.78 / 244.95 / **13.0x** | 12.53 / 155.94 / **12.4x** | 10.03 / 147.72 / **14.7x** |
| krkbn | 17.83 | 17.82 / 170.05 / **9.5x** | 13.80 / 123.64 / **9.0x** | 9.44 / 87.17 / **9.2x** | 8.27 / 82.94 / **10.0x** |
| krnkp | 193.90 | 193.88 / 406.71 / **2.1x** | 168.01 / 361.61 / **2.2x** | 109.38 / 260.64 / **2.4x** | 98.21 / 228.37 / **2.3x** |
| krpkn | 246.07 | 246.06 / 445.96 / **1.8x** | 231.02 / 429.78 / **1.9x** | 171.15 / 335.63 / **2.0x** | 156.66 / 313.12 / **2.0x** |
| krrkb | 30.46 | 30.45 / 515.29 / **16.9x** | 26.79 / 460.46 / **17.2x** | 20.47 / 330.86 / **16.2x** | 19.24 / 162.43 / **8.4x** |
| **total** | **658.32** | 658.14 / 3,198.05 / **4.9x** | 588.51 / 2,733.99 / **4.6x** | 404.29 / 1,936.57 / **4.8x** | 359.90 / 1,397.40 / **3.9x** |

The total is dominated by the two big pawn endgames, where the plain index is "only" 2x; by endgame the
typical pawnless ratio is 10-20x. The worst case, `knnkn` (almost all draws), is 58-144x: its production file
is tiny because its content is nearly constant, and the plain layout's illegal-cell pattern (overlaps,
adjacent kings) cuts those runs into pieces that cost more than the content itself.

## 3. Why: the size is the redundancy, not the index arithmetic

Dividing each ratio by the multiplicity (how many plain cells hold each production cell, from the checks)
gives the cost of one stored copy relative to one production cell:

| endgame | multiplicity | LZMA 4K | zstd-19 16K | LZMA 1M | LZMA 16M |
|---|---:|---:|---:|---:|---:|
| knnkn | 15.64 | 3.75 | 5.22 | 9.24 | 8.80 |
| knnpk | 4.00 | 1.11 | 1.03 | 1.11 | **0.63** |
| kqqkn | 15.63 | 1.08 | 1.05 | 1.05 | **0.60** |
| kqqnk | 15.63 | 1.38 | 1.45 | 1.74 | 1.29 |
| kqrbk | 7.82 | 1.58 | 1.57 | 1.46 | 1.71 |
| kqrnk | 7.82 | 1.66 | 1.67 | 1.59 | 1.88 |
| krkbn | 7.82 | 1.22 | 1.15 | 1.18 | 1.28 |
| krnkp | 2.00 | 1.05 | 1.08 | 1.19 | 1.16 |
| krpkn | 2.00 | 0.91 | 0.93 | 0.98 | 1.00 |
| krrkb | 15.63 | 1.08 | 1.10 | 1.03 | **0.54** |

Read across: apart from `knnkn`, a stored copy costs **0.9-1.9x** a production cell, so the plain file is
roughly *multiplicity x production size*. The compressors do not find the symmetric copies: a mirrored or
rotated copy of a region is the same values in a **permuted** order, which LZ-style matching (and zstd's)
cannot see. No block size helps with that.

The one exception is in bold: with 16M-cell LZMA blocks, the endgames with a **repeated piece** drop to
0.54-0.63 per copy. In `KRRkb` the two rooks are digits 2 and 3; the copy with the rooks swapped is the same
4,096-cell inner block (`k`, `b` varying) at another place inside the same 16M block (one square of `K`), so
it **is** an exact repeat and LZMA's window finds it. That is exactly the kind of redundancy an LZ coder
can remove, and it only appears when the block is large enough to hold both copies.

## 4. Piece order: real, large, but not enough

Two endgames, four extra orders each, the two cheapest specs that still show the effect (zstd-19 16K,
LZMA 16M). Order letters: white upper case, black lower case, most significant first.

| endgame | order | zstd-19 16K: naive MB / vs prod | LZMA 16M: naive MB / vs prod | per copy (LZMA 16M) |
|---|---|---:|---:|---:|
| krnkp | `KRNkp` (name order, §2) | 361.61 / 2.2x | 228.37 / 2.3x | 1.16 |
| krnkp | `KkRNp` kings first | 348.43 / 2.1x | 209.51 / 2.1x | 1.07 |
| krnkp | `RNpKk` kings last | 359.37 / 2.1x | 254.96 / 2.6x | 1.30 |
| krnkp | `pkNRK` reversed | **249.16 / 1.5x** | **159.25 / 1.6x** | **0.81** |
| krnkp | `kpKRN` black first | 253.58 / 1.5x | 169.24 / 1.7x | 0.86 |
| kqrnk | `KQRNk` (name order, §2) | 244.95 / 13.0x | 147.72 / 14.7x | 1.88 |
| kqrnk | `KkQRN` kings first | 173.34 / 9.2x | 94.21 / 9.4x | 1.20 |
| kqrnk | `QRNKk` kings last | 180.38 / 9.6x | 101.53 / 10.1x | 1.29 |
| kqrnk | `kNRQK` reversed | **171.38 / 9.1x** | 82.89 / 8.3x | 1.06 |
| kqrnk | `kKQRN` black first | 173.34 / 9.2x | **73.79 / 7.4x** | **0.94** |

(production layout, same specs: krnkp 168.01 / 98.21 MB, kqrnk 18.78 / 10.03 MB.)

* **The order is worth 30-50%**: `krnkp` 228 -> 159 MB, `kqrnk` 148 -> 74 MB at LZMA 16M. Much more than the
  ±5-12% one swap of groups within a side gives in the production index.
* **The best orders put the defending side's pieces first** (most significant, slowest varying) and the
  attacking pieces last. A plausible reading: the value depends most strongly on where the attacking pieces
  stand relative to each other and to the defending king, so letting them vary fastest gives long stretches of
  similar values for a fixed defending setup.
* The name order is the worst or near-worst in both endgames; kings last is bad for `krnkp`.
* **Still not enough.** The best plain file is 1.6x (`krnkp`) and 7.4x (`kqrnk`) the production one with the
  same coder; the symmetric copies of §3 are untouched by the order. A full sweep of the 120 orders per
  endgame would at best tune these factors, not remove them, so it was not run.

## 5. Conclusions

1. **As a storage layout the plain 64^5 index does not pay**: 3.9-4.9x the current size over the sample,
   1.6x at best on one endgame after reordering. It would also make a 5-man endgame a fixed 1 GiB (2 GiB with
   2-byte cells) per side to decode into, against 56-656 M cells today.
2. **What it costs is the redundancy, not the arithmetic.** Compression recovers almost none of the symmetric
   copies; only exact repeats inside one block (the swapped twins of a repeated piece, with 16M blocks) are
   found. A simple index would need at least the symmetry folding (king on a1-d1-d4 triangle without pawns,
   on files a-d with pawns) to be competitive — at which point it is most of the way back to the current
   index.
3. **Carry back to the production index: piece order.** Per stored copy, the plain layout in the defending-
   side-first order costs 0.81-0.94 of a production cell (LZMA 16M), i.e. the same values compress 6-19%
   better laid out that way. That is a hint, not a proof that a reordered production index gains the same: the
   plain layout also has different neighbours (no folding seams, the illegal-cell pattern), and two endgames are
   a small sample. The production index orders its parts as the king pair first (most significant, one combined
   `KK_8`/`KK_2` digit), then the white piece groups, then the black ones (`EgtbFile::parseAttr` in
   `src/fegtb/fegtbfile_cs.cpp` walks the name left to right). This study suggested an `order` for chess, so that the
   defending side's groups can come before the attacker's. The prober now reads such a per-endgame piece order from
   the file header (`order`, [WhatsNew.md](WhatsNew.md) §5.3); in most endgames the defending side first is best.
