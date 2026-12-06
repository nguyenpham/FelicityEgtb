# The best line of a perpetual position, under the 60-move rule

The question: for an endgame position with the value PERPETUAL_CHECK/CHASE, can we find the best path, keeping the
xiangqi 60-move rule?

`fegtbxq -d FOLDER -bestline -fen FEN` prints the line as a PGN game with a summary. Code: `EgtbDb::getBestLineXq`
(`src/fegtb/fegtbdb.cpp`); the old `EgtbDb::getBestLine` is still there (`-bestline -bestlineold`).

## 1. The old best line could not do it

Tried on 36 positions (the `-stats` samples of 6 endgames: exact perpetual checks and the longest "toward"
positions):

* 5 of 6 `kcckn` samples did not finish in 60 s;
* the lines that ended in "perpetual check/chase" were 120, 128 and 238 plies long. `kcpkn`
  `3k5/9/9/2P6/9/9/9/4K4/6n2/3C5 w`: 58 moves of King shuffling (e2f2 / f2f1 against d8e8), then the Cannon given
  away (d0e0 g1e0, which reset the move count), then the perpetual check. It stayed inside the 60-move rule only by
  that capture.

Why: it did not follow the stored "toward" distances (it tried the best non-perpetual moves and every perpetual move
in move order and took the first line with the root's result), and it searched on through repetitions judged a draw,
spending the 60-move budget on them.

## 2. The new best line

* **Mate and "toward" values**: the child with the best stored value, as a mate line follows DTM. A toward value is
  a distance to the perpetual cycle: the winner gets one ply closer, the loser takes the longest way.
* **An exact perpetual value (in the cycle)**: the shortest continuation, by iterative deepening, over moves after
  which the root's winner still wins by a perpetual value (exact or toward: which positions of a loop got the exact
  value depends on the line the generator's search filled), until a position of the line repeats and the
  repetition judge (`board.ruleRepetition`, `XqChaseJudge::evaluate`) gives the root's result.
  * The judge rules only after a move of the side that breaks the rule ("wait for him for one more move",
    `xqRepetitionFofeiteForLastMoveOnly`), so the search goes on one move through an undecided repetition.
  * It also goes on through a repetition ruled a **draw**: the verdict depends on where the window starts.
    `kcckn` `9/3k5/9/9/9/4n4/9/2C6/3C5/3K5 b` (−8198): the window from this Black position (back to it after White's
    move) is ruled a draw; the same four moves from White's position one ply later (d1d2 f2e4 d2d1 e4f2) are ruled
    1-0 "perpetual chase". The generator's chase search judges incrementally along its path and gave Black the loss.
* **The 60-move rule**: plies since the last capture or Pawn's forward move are counted (a capture also clears the
  repetition table and leaves the cycle search). At 120 (`quietLimit`) the line is a draw by the rule; the cycle
  search may use only what is left of the 120.

The summary line gives: plies (to mate, toward the perpetual, in the cycle), plies without a capture at the end, the
last capture, how the line ended, the expected and the found result, "OK" when they match, and the number of
positions probed.

Two parameters for programs that call it:

* `probeBudget` (default 0, none): stop with no result after so many probed positions. Real lines take 30-2,573
  (median 122) on the 60 samples below.
* `quietLimit` (default 120): the plies without a capture or a Pawn's forward move that end the game. A program
  whose games draw at 100 plies passes 100.

## 3. Results

60 positions: the `-stats` samples of perpetual checks, perpetual chases and the longest toward distances, 4 of each
kind, of `krrkr kcckn krknn kcpkn kcnkn knnkn`:

| | |
|---|---|
| lines with the stored result | **60 of 60** |
| time | under 2 s each (none over the 120 s limit) |
| line length | the toward distance + a 4-8 ply cycle: exact perpetual positions 4-5 plies, `krknn` toward 52: 56 plies, `knnkn` toward 19: 23 plies |
| the 60-move rule | every line well inside it (longest 56 plies, no capture needed) |

Example, `krrkr` `9/9/5k3/9/9/4R4/9/3K5/2R6/6r2 b` (stored −8187, "11 plies toward the perpetual"):
`1...g0d0 2.c1d1 d0f0 3.d2e2 f0f2 4.e2e1 f2f1 5.e1e2 f1f2`, 1-0 perpetual check. The Black Rook checks without end.
The stored distance is stale: the children give −8197 (1 ply), one of the distance differences the verifier counts
([PerpetualCheckSearch.md](PerpetualCheckSearch.md) §8); the line follows the children, so it is shorter than the
stored distance says.

## 4. Open points

* **Stale distances**: the line follows the children, not the stored distance, so it is right where the distance is
  stale; the stored distance can then be longer than the line.
* **Rule 60 and the stored values**: the generator counts the toward distance against 120 plies, not the toward
  distance plus the cycle. A position 118 plies toward a 4-ply cycle is stored as a perpetual win, but its line needs
  122 plies without a capture. None of the 60 samples was near that; a scan for such positions is not done yet.
* **The judge's window**: §2. The draw verdicts met while searching are counted in the summary (all branches of the
  search, not only the line).
