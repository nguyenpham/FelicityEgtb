# The one-side cut in the prober

A **cut** set keeps the file of one side only for every endgame (`NAME.w.fegtb`, white to move) and drops the other
(`NAME.b.fegtb`). The prober rebuilds a dropped position by a one-ply search: generate the moves, probe each child
(whose side to move is the side kept), take the best. It is 100% exact, and for chess the black-to-move file is the
one to drop: smaller, and cheaper to rebuild. The prober does it by itself, so **the same code reads a full set and
a cut set**, and every program that uses it (a GUI, an engine) works with either without a change.

For xiangqi endgames with an attacker on each side one ply is not always enough (perpetual cycles): those cut files
carry a small table of exceptions, see [RebuildExceptions.md](RebuildExceptions.md).

## 1. The code (`src/fegtb`)

* `EgtbDb::getScoreAndIdx` — when the endgame's file of the side asked for is not there but the other side's is,
  the score is `getScoreOnePly(board, side)`. Every probe goes through it (`getScore`, `probe`,
  `getScoreEnpassant`, `getBestLine`), so nothing else needed changing.
* `EgtbDb::getScoreOnePly` (it existed, used only by a test program) now:
  * returns `EGTB_SCORE_MISSING` when a child cannot be probed (before, such a child was silently left out and the
    result could be wrong);
  * returns `EGTB_SCORE_ILLEGAL` when the side not to move is in check (what the dropped file stored);
  * generates the moves with the board's en passant square cleared, because a stored score is the score without
    the right (`getScoreEnpassant` adds the captures on top, [EnPassant.md](EnPassant.md));
  * scores a capture that leaves no mating material as a draw before probing (as `probe` does).
* `EgtbFile::checkToLoadHeaderAndTables` printed `Error: missing a path for NAME` for every endgame with one file.
  It is normal now; the message is `Note: one side only for NAME`, and only with `egtbVerbose`.

A capture can lead into an endgame stored the other way round (the board flipped, `flipSide`), where the side
needed is the dropped one again: that child is rebuilt in turn. Each such step goes into a smaller endgame, so it
ends; within one endgame the children of a dropped position are always of the kept side.

Rule for a cut set: **drop the same side in every endgame** (keep `.w`). Keeping the smaller file per endgame would
work (the recursion handles it) but costs more probes and was not measured.

## 2. Checked

A test program opens a full folder and a cut folder as two `EgtbDb`, and for every endgame, every STEP-th index,
both sides, compares `getScore`; optionally also `EgtbDb::probe` (every legal move's score, the children of double
pushes with their en passant square). A cut folder is simply the `.w` files of a full set.

`kpkp` and its 19 sub-endgames, every 7th index, Apple M1 Pro, Release, files opened `tiny`/`onrequest`:

| | value |
|---|---:|
| positions compared (both sides) | 10,361,727 |
| `getScore` mismatches | **0** |
| move scores compared (`probe`) | 120,610,572 |
| `probe` mismatches | **0** |
| mean `getScore`, full set, white / black to move | 0.060 / 0.072 µs |
| mean `getScore`, cut set, kept (white) / rebuilt (black) | 0.066 / **1.92 µs** |
| slowest endgame to rebuild | `kpkp` 5.3 µs |

(All 20 endgames are small and end up in memory; the µs are the in-memory cost. For larger endgames read from disk
a rebuilt probe costs 4-18x a kept one.)

## 3. The 3-5 men cut set

The 145 white-to-move files of the full chess set (with the en passant endgames of [EnPassant.md](EnPassant.md)):

| | bytes | of the full set |
|---|---:|---:|
| full set, both sides | 8,115,561,073 | 1.000 |
| **cut (white to move)** | **3,554,314,022** | **0.438** |
| (the black-to-move files) | 4,561,247,051 | 0.562 |

Checked against the full set:

| run | positions (both sides) | `getScore` mismatches | move scores | `probe` mismatches |
|---|---:|---:|---:|---:|
| every 997th index | 26,233,354 | **0** | | |
| every 99,991st, with move scores | 262,159 | **0** | 3,647,821 | **0** |

Time of a `getScore` in that run (files opened `tiny`/`onrequest`, LZMA blocks of 4K cells read from the SSD as
the walk reaches them, so mostly block decoding): full set 13.0 µs (white) / 14.4 µs (black); cut set 10.6 µs
kept, **259 µs rebuilt** (20x). The slowest endgames to rebuild: `knkpp` 848 µs, `krkpp` 655, `knpkp` 625.
That is the price of the cut on this format: a rebuilt position needs every child, each possibly in another
block. In memory (§2) it is 2 µs.

**Smaller cut files**: the same 145 files with the piece order chosen per endgame, don't-care illegal cells and
other LZMA settings (signature 556683, [WhatsNew.md](WhatsNew.md) §5.3) are 2,778,025,452 bytes (0.782 of this
cut).

Xiangqi too: a cut of the one-attacker set (the 324 `.w.fexq` files), every 97th index: 29,654,657 positions,
**0 mismatches**; rebuilt 5.1 µs, kept 0.3 µs (all in memory). There the white-to-move files are the *larger* ones
(218,086,211 against 194,200,064 bytes), so a xiangqi cut that keeps `.w` saves only 47%. With the piece order chosen
per endgame the two sides are within 4%, and the cut of the one-attacker set is 55.9 MB.
