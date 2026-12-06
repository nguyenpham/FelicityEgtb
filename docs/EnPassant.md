# En passant in the chess tablebases

The 2024 generator ignored en passant. Now the **generator, the verifier and the prober** handle it:

* a position that has an en passant right (a FEN with an en passant square, or the position right after a double
  push inside a search) is probed **exactly** (§2);
* the stored values of positions without the right are correct too: `kpkp` generated with the new code agrees with
  Syzygy on all 7,436,088 positions (the 2024 code had 8,746 wrong), and so do the five 5-men endgames with pawns
  on both sides (§4).

## 1. Why the old data was wrong, and where

The generator indexes positions without an en passant square, and computes a position's value from its
children's stored values. After a double push that lands beside an enemy pawn, the child really has an
extra move for the opponent (the en passant capture), and the 2024 generator did not know it. So:

* the value of the double push itself was wrong (too good for the side that pushes), and so might be the
  stored value of the parent whose best move it is;
* that wrong value is a child of other positions, so the error **spread backwards** through the
  retrograde analysis, to positions any number of moves before the double push.

Only endgames with pawns on both sides can have it. The 3-5 men set has six: `kpkp`, `knpkp`, `kbpkp`,
`kppkp`, `kqpkp`, `krpkp`. Measured against Syzygy WDL (win/draw/loss; cursed wins and blessed losses count as wins
and losses, because Felicity has no 50-move rule), files of the 2024 generator:

| endgame | compared | wrong | rate |
|---|---:|---:|---:|
| kpkp (every position) | 7,436,088 | 8,746 | 0.118% |
| knpkp (every 301st index) | 1,421,837 | 858 | 0.060% |
| kbpkp (every 301st) | 1,385,787 | 754 | 0.054% |
| kppkp (every 301st) |   542,296 | 425 | 0.078% |
| kqpkp (every 997th) | 373,354 | 33 | 0.009% |
| krpkp (every 997th) | 402,400 | 33 | 0.008% |

A search at probe time cannot repair such stored errors in general: on the old `kpkp`, a one-ply search repaired
11.5% of them, depth 3 38% at 120 µs a probe. Most errors start further away than a probe can afford to look. So the
generator had to be fixed.

## 2. The prober (`fegtbdb.cpp`)

```cpp
int EgtbDb::getScore(EgtbBoard& board, Side side)
{
    if (board.getEnpassant() > 0 && side == <the side that may capture>)
        return getScoreEnpassant(board, side);
    return getScoreAndIdx(board, side).first;
}
```

`getScoreEnpassant(board, side)`:

1. `stored` = the file's value of the same position without the right (the en passant square is cleared
   for the lookup and restored). It covers every move except the en passant captures.
2. Every legal en passant capture is made, and the child (another, smaller endgame, or `kk` = draw) is
   probed. Then `best = max(-child)`, moved one ply toward zero like `getScoreOnePly`.
3. The result is `max(stored, best)`. But **when the en passant captures are the only legal moves**, it
   is `best` alone: the stored value of that position is then mate or stalemate, which is not true when the
   capture is available.

This is Syzygy's method. The side check matters: the en passant square on rank 6 (index < 32 here, a8 = 0) means
White may capture, on rank 3 Black. `getScore` for the other side is unchanged.

Because `ChessBoard::make` sets the en passant square after every double push, this also applies to
`EgtbDb::probe(board, moveList)` (the one-ply probe that gives every move's score) and `EgtbDb::getScoreOnePly`:
the child of a double push is scored with the capture taken into account.

`getScoreAndIdx` still reads the file only (it returns the index too, which has no meaning for a position with the
right).

Measured on 28,882 positions with an en passant right, made from the 4 most affected endgames by playing every
double push after which an en passant capture is legal, against Syzygy (which honours the right):

| endgame | positions | stored value alone wrong | `getScore` wrong |
|---|---:|---:|---:|
| kpkp    | 8,480 | 1,244 (14.7%) | **0** |
| knpkp   | 7,482 | 2,316 (31.0%) | **0** |
| kbpkp   | 7,142 | 2,663 (37.3%) | **0** |
| kppkp   | 5,778 |   814 (14.1%) | **0** |
| **all** | **28,882** | **7,037 (24.4%)** | **0** |

Cost: 1.4 µs a position in `kpkp` (all tables in memory).

## 3. The generator and the verifier

### 3.1 The rule

A double push after which the opponent may capture en passant leads to a child that is really "the position
without the right, **plus** the en passant captures". Its value, for the opponent, is

* `max(V(C), E)` where `V(C)` is the stored value of the child without the right and `E` the best of the en
  passant captures (searched one ply, exactly as `EgtbDb::getScoreEnpassant` does), or
* `E` alone when the en passant captures are the opponent's only legal moves (then `V(C)` is a mate or a stalemate
  that does not exist).

`E` leads into smaller endgames that already exist (one pawn less), so it is a constant, known before the
endgame is generated, like a capture. The file keeps storing positions without the right; only the value of the
parent's double push changes. This is what Syzygy's generator does too.

### 3.2 The code

A helper in the prober, shared by the generator, the verifier and the probe:
`EgtbDb::getScoreEnpassantCaptures(board, side, epCnt, otherCnt)` (the en passant part of `getScoreEnpassant`)
and `EgtbDb::combineEnpassant(stored, best, epCnt, otherCnt)`.

**Verifier** (`EgtbDb::probeByChildren`, used by `-v` and after every generation): a quiet move whose child has
an en passant square is scored by `combineEnpassant(stored child, captures)`.

**Generator**, retrograde (`egtbgendb_backward.cpp`, `egtbgendb.h`). Each such double push is an `EpEdge`
`{pIdx, sideP, cIdx, E, other}`, found in the init loop and kept in a sorted vector (`epEdges`, read-only
afterwards; `kpkp`: 42,366 of them). Then:

| where | what it does with an edge |
|---|---|
| init loop | a double push is never skipped as "quiet" (the shortcut that stops after the first legal quiet move). When the captures are the only replies (`other == 0`), the edge is scored `E` like a capture (`capCnt++`), so the existing capture machinery handles it |
| phase 0 (`gen_backward_thread`, retro moves from a child `C` of value `curMate`) | an `other == 0` edge is skipped (the init loop has it). A child that **loses** but whose captures do better (`E > curMate`) is skipped: the edge is not worth `curMate` (see triggers). Otherwise as before |
| triggers (`gen_backward_epTriggers`, once per ply, before phase 0) | the edges whose value is decided by `E`, not by `C`: if `E` is a **loss in `ply`** plies and `C` is a known loss that is not longer, the parent wins one ply later: filled now, as phase 0 fills. If `E` is a **win in `ply`** plies, the parent is marked for phase 1 |
| phase 1 (`gen_backward_probe`) | the edge's child is scored `max(V(C), E)` when `C` is known; when `C` is still unknown it is `E` if `E` wins within the current ply (a quicker win of `C` would be known by then: wins are set in increasing order), otherwise unknown |
| `mPly` (when the main loop may stop) | also covers every `E` |

Only chess, only endgames with pawns on both sides have edges; for everything else the code is not reached
(`epEdges` empty) and generation is exactly as before. The forward generator (`-genforward`) does **not** handle en
passant; the default is the backward one.

Why the verifier is enough to trust the result: a set of DTM values in which every position's value is the
one-ply minimax of its children's values (and mates/stalemates are right) is unique, by induction on the
distance; so a file that passes the en passant-aware verifier is the exact DTM. Syzygy (§4) is a second,
independent check of win/draw/loss.

## 4. Results

The six endgames generated with the new code, each by its own process, `kpkp` first (the others capture into it)
and `kppkp` last (it promotes into the others):

```sh
for e in kpkp knpkp kbpkp krpkp kqpkp kppkp; do build/bin/fegtb -n $e -g -d DATAFOLDER -core 8; done
```

Apple M1 Pro, 8 threads, 16 GB:

| endgame | positions | en passant edges | generate | verify | wall | peak memory | Syzygy: compared (index step) | wrong now | wrong with the 2024 code |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|
| kpkp  |   4,161,024 |    42,366 | 3 s    | 1 s    | 5 s    |  84 MB | 7,436,088 (all)  | **0** | 8,746 |
| knpkp | 257,983,488 | 2,261,616 | 8:33   | 7:19   | 16:17  | 1.49 GB | 1,421,837 (301) | **0** | 858 |
| kbpkp | 257,983,488 | 2,143,117 | 8:39   | 6:27   | 15:30  | 1.46 GB | 1,385,787 (301) | **0** | 754 |
| krpkp | 257,983,488 | 1,935,392 | 9:38   | 6:40   | 16:42  | 1.43 GB | 1,332,566 (301) | **0** | 33 of 402,400 (997) |
| kqpkp | 257,983,488 | 1,621,281 | 6:55   | 3:13   | 10:35  | 1.40 GB | 1,236,201 (301) | **0** | 33 of 373,354 (997) |
| kppkp |  97,784,064 | 1,744,682 | 5:35   | 4:07   | 10:00  | 0.64 GB | 1,616,385 (101) | **0** | 425 of 542,296 (301) |

69 minutes in all. Every one passed the en passant-aware verifier. The new files are 0.1-0.2% larger or smaller
than the old ones. The positions **with** an en passant right of `kpkp` (8,480, §2): all right, as before.

**Nothing else changed.** The other 139 endgames cannot have an en passant capture (one side has no pawn), and
generating the 19 sub-endgames of `kpkp` with the new generator gave files byte-identical to the old ones.
