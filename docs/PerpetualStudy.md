# Perpetual check and chase: why the detector gets stuck, and what to try (study)

My paper on Chinese chess EGTBs with perpetual check and chase (CG 2024, §8) proposed a method to solve
the Chinese chess perpetual check/chase (PCC) rules for EGTBs. It works well for many simple endgame positions, but
it may get stuck at some positions when attack pieces such as Rooks and Cannons can chase each other around the whole
board, making the loops huge and the search explode. This study looks at why, from the paper and the other sources
of §8 (among them the TalkChess thread "Felicity EGTB generators and probers",
<https://talkchess.com/viewtopic.php?p=971509#p971509>), and what to try.

The experiments of §2 ran on modified copies of the code (§9). What came out of the study is the fast perpetual
check search of [PerpetualCheckSearch.md](PerpetualCheckSearch.md).

**In short.**

1. The paper's detector (Algorithms 4-6, `src/fegtbgen/perpetuation_xq.cpp`) is a depth-first search over the
   **paths** through undecided positions, started again from every undecided position. Nothing is shared between
   start positions or between paths, so the cost is the number of paths. That number grows exponentially with the
   length of the loop (§3).
2. **Measured on `krkcn`** (32.8 M indexes; Apple Silicon, 8 threads). Lap 0 took about a minute; its worst
   start needed 2,167 nodes. **Lap 1 never finished.** Eight start positions passed 2^28-2^29 nodes (270-540 M) in
   14-23 minutes and were still growing. All of them are **perpetual-check** searches with the white Rook checking
   the King. They are UNSET positions that lap 0 had searched in a few nodes. What changed is that after lap 0,
   the search **walks through** positions that now carry perpetual values (§2.2).
3. **One small change gets `krkcn` through.** A copy in which a child with a perpetual value is a known leaf,
   not a position to search through (S2a), finished perpetuation in **21-28 s** (8-10 laps, 2.2-3.3 M nodes per
   lap). It is **not correct yet**, though: `-v` fails at one position (a distance, not a result), and it gives
   652,304 draws against the 649,207 that Felicity itself (2024-10-11) and noobpwnftw's generator both give
   (§2.3).
4. **The real fix is known and polynomial.** Haw-ren Fang (ICGA Journal 2005) proves that the positions of a
   perpetual check or chase form a **unique maximum "move pattern"**, one per chased piece, Asian rules included.
   It is computed by **pruning a candidate set until nothing changes** (a greatest fixed point), at a cost of about
   one visit per move: no paths, no repetition test, no loop-length cap. H. G. Muller's design in the same thread
   (2024-06 and 2024-11) and noobpwnftw's open generator `xiangqitb` (`label_may_check_chase` →
   `remove_fake_check_chase` → `build_check_chase`, per "order") are the same idea (§4). The existing chase-list
   code fits into it as the per-move test (§5.1).

Recommended order: S2a + S2b to unblock the next endgames (and find out what S2a changes, §2.3), then S1.

---

## 1. What the current code does

`EgtbGenDb::perpetuation_process()` runs after the normal backward generation, when both sides are armed:

```
for lap = 0, 1, ...:
    changes = perpetuation_detect()        # every thread: perpetuation_thread_detect_checkchase
    if changes == 0: break
    perpetuation_propaganda(lap)           # PERPETUAL_TOWARD n for ancestors (paper Algorithm 7)
```

`perpetuation_thread_detect_checkchase` (`perpetuation_xq.cpp:473`) visits every index and every side whose score
is UNSET, or a "toward" score (`isPerpetualForwardScore`), or flagged `cap` (line 496). From each one it runs:

* **check**, when the side to move is in check: `perpetual_check_evasion` ↔ `perpetual_check_attack`
  (lines 248-393), with `idxplyMap` holding the positions of the current path;
* **chase**: `perpetual_chase_evasion` ↔ `perpetual_chase_attack` (lines 654-823), with `idxSet` holding the path
  and `XqChaseJudge` the chase lists along it.

Both are AND/OR searches. The suspected side's node (`*_attack`) is an AND: every move must lose, or keep checking
or chasing. The other side's node (`*_evasion`) is an OR. A loop is accepted only when a move returns to **the
start index** (lines 348-359, 768-781); a return to any other position on the path counts as an escape. The chase
path is capped at `DRAW_LEN / 3` = 40 positions (line 727). The check search has no cap: the same test is commented
out at line 316. A child that already has a perpetual score is searched through like an UNSET one:
lines 273-274 (check evasion: `UNSET || (perpetual && < 0)`), 335-337 (check attack: `UNSET || perpetual`),
677-678 and 754-755 (chase).

## 2. Measurements: `krkcn`

`krkcn` (White K+R, Black K+C+N) is the endgame compared with noobpwnftw's generator in the thread (§6): 32,805,000
indexes per side, 36,856,968 legal positions over both sides. Its sub-endgames (`krk`, `kck`, `knk`, `kcnk`,
`krkc`, `krkn`) take under a second each. `krkc` has no perpetual positions at all.

Machine: Apple Silicon, 8 cores, 16 GB. Release build, Apple clang. Command, from a scratch data folder:

```sh
fegtbxq -n krkcn -g -d <scratch>/egtb -core 8 -verbose
```

### 2.1 The unmodified generator

| step | result |
|---|---|
| normal generation (backward) | about 1 min |
| lap 0, detect | 10,794 changes |
| lap 0, propagation | +120,075, +42,509, +49,220, +38,414, … positions per ply |
| **lap 1, detect** | **did not finish**: stopped by hand after 13 min (54 CPU-minutes, ~400% CPU) |

### 2.2 The same, counting nodes per start position

The instrumented copy (§9) counts the nodes of every start's search. In **lap 0** it started 1,548,009 searches
with 3,286,036 nodes in all:

| nodes per start | starts |
|---|---:|
| 1 | 1,122,664 |
| 2-3 | 278,964 |
| 4-7 | 92,992 |
| 8-15 | 36,584 |
| 16-31 | 11,669 |
| 32-63 | 3,741 |
| 64-255 | 1,187 |
| 256-1,023 | 197 |
| 1,024-4,095 | 11 |

The largest needed 2,167 nodes (14 ms), a chase search from `9/4k4/4c4/9/9/4R4/9/5n3/9/5K3 b`.

**Lap 1** printed a line whenever a single start passed 2^20, 2^21, … nodes. In 25 minutes (the run's time limit) 19
starts passed 2^20 and none of the big ones finished:

| start position (Black to move, in check) | nodes reached | after |
|---|---:|---:|
| `9/4k4/2R6/9/9/2c6/9/2n6/9/3K5 b` | 536,870,912 | 1,368 s |
| `5k3/1R7/4c4/9/9/9/9/3n5/9/4K4 b` | 536,870,912 | 1,384 s |
| `3k5/9/4c4/9/9/R3n4/9/9/4K4/9 b` | 536,870,912 | 1,365 s |
| `R8/3k5/4c4/9/9/9/9/9/3n5/5K3 b` | 536,870,912 | 1,399 s |
| `4k2c1/9/9/9/9/9/9/R8/3K5/5n3 b` | 536,870,912 | 1,374 s |
| `3k5/9/9/4c4/9/5n3/9/4K4/9/R8 b` | 268,435,456 | 1,018 s |
| `3k5/9/9/4c4/9/6n2/9/5K3/R8/9 b` | 268,435,456 | 879 s |
| `3k5/9/4c4/9/R8/9/9/3n5/5K3/9 b` | 268,435,456 | 811 s |
| `9/9/1c2k4/3R5/9/9/6n2/9/5K3/9 b` | 33,554,432 | 89 s |
| `9/9/c3k4/3R5/9/9/6n2/9/5K3/9 b` | 16,777,216 (then finished) | 44 s |

All 19 are **check** searches; no chase search reached 2^20 nodes. Every 2^20 nodes took 2.6-3.7 s on one thread
(about 300 k nodes/s). The tree has White's checking Rook moves as AND nodes, up to 17 Rook moves on any square,
so it grows roughly as (checking moves)^(plies/2).

A second instrumented run logged the start's own score: **46 of the 51 lines were UNSET** (10007), 5 were a toward
score (8194). In lap 0 every UNSET position was searched too, and none needed more than 2,167 nodes. So what makes
lap 1 explode is not the restarts from "toward" positions (line 496). It is the walk-through of the 250,000+
positions that lap 0's propagation gave perpetual scores (lines 273-274, 335-337). Those positions are where the
Rook can check from, so the region the DFS enumerates paths through becomes most of the board.

### 2.3 Experiment S2a: perpetual-valued children as leaves

A copy where the four walk-through tests treat a perpetual child as a known value. For the evasion side, a child
that is a perpetual loss for the suspected side is an escape (`check = false` / `beingChased = false`, the same as
a winning score). For the suspected side, a child that is a perpetual win for the opponent is a losing move that
is not searched (§9 has the exact edit).

| | unmodified | S2a, run 1 | S2a, run 2 (`-noverify`) |
|---|---|---|---|
| normal generation | ~1 min | — | 1:02 |
| perpetuation | **not finished** (> 13 min in lap 1) | **0:28**, 10 laps | **0:21**, 8 laps |
| nodes per lap | lap 1: > 4,000 M | 3.15 M, 2.75 M, 2.55 M, … 2.22 M | — |
| verification (`-v`) | — | **FAILED** at idx 20503127, Black to move: stored −8188, children give −8196 | skipped |

`-stats` of S2a run 2, against the two published results:

| | Felicity 2024-10-11 (`p969694`) | xiangqitb (`p969328`) | S2a |
|---|---:|---:|---:|
| draws | **649,207** | **649,207** (98,756 wtm + 550,451 btm) | 652,304 (+3,097) |
| draws + perpetual | 1,476,790 | — | 1,476,790 |
| perpetual checks / chases | 42,530 / 43,363 | — | 40,818 / 41,453 |
| toward-perpetual positions | 741,690 | — | 742,215 |
| max toward distance | 29 | — | 23 |

What this says:

* Turning the walk-through off removes the explosion. Perpetuation goes from more than 13 minutes (unfinished) to
  under half a minute.
* The set "draw or perpetual" is unchanged (1,476,790 in both), but 3,097 positions that the 2024 code scored as
  perpetual wins/losses are draws in S2a. So the walk-through *does* find some loops: those that pass through
  positions labelled in an earlier lap. S2a as it stands under-detects.
* The failed position is a distance mismatch inside the perpetual range (toward 10 stored, toward 2 by the
  children). The result itself (a loss) is consistent.
* S2a needed 10 laps in one run and 8 in the other, on the same input. The threaded fill is **not deterministic**:
  threads write perpetual values while others are searching. The unmodified lap 0 also gave 10,794 changes in one
  run and 10,845 in another.

## 3. Root causes in the code

| # | where | what | effect |
|---|---|---|---|
| R1 | the four `perpetual_*_attack/evasion` | the search runs over **paths**; the only memory is the current path (`idxplyMap` / `idxSet`). A position reached by two paths, or from two starts, is searched again | cost = number of paths: exponential in loop length, and repeated from every UNSET start |
| R2 | `perpetual_check_evasion` 258-304, `perpetual_chase_evasion` 670-708 | the OR node does not stop at its first proof: it searches every evasion and collects every proven loop (`rVec.push_back`) | the OR node costs as much as an AND node, so the tree is always searched in full |
| R3 | 273-274, 335-337, 677-678, 754-755 (and 496) | from lap 1 on, the search walks through positions with perpetual scores, as if they were undecided | the §2.2 explosion. In Fang's framework (§4.1) a new pattern contains only *unknown* positions; known values, perpetual ones included, are leaves. §2.3 shows that some current results depend on the walk-through, so the loops it finds have to be found another way: the next lap, or S1 |
| R4 | `XqChaseJudge::addBoard` (`xqchasejudge.cpp`) | every push rebuilds `workingPair` from the first position of the path (`for i = 1 .. addingCnt`), plus two `XqChaseList` builds (attack generation) per node | O(L) per node, O(L²) per path; at L = 40 a large constant on top of R1 |
| R5 | `perpetual_chase_attack` 727 | chase path capped at 40 (`DRAW_LEN / 3`) | a speed limit and a **correctness limit**: a forced chase loop longer than 40 plies is never found and stays DRAW. The check search has no cap at all, which is why it is the one that explodes |
| R6 | 348-359, 768-781 | only a return to the start index counts as a repetition; a return to another position on the path counts as the attacker escaping | right in the end (that position is a start of its own, gets found, and the next lap propagates it), but it costs laps, and each lap is a full pass |
| R7 | `perpetuation_fill`, the line-496 filter | threads write perpetual scores while other threads search and read them | results depend on thread timing (§2.3) |

Minor, seen while reading: `xqchaselist.h` has `#define _DEBUG_PRINT_` at file scope, so every file that includes it
prints debug output in Release (the `showData` lines for `debugIdx` 768389, thousands per `krkcn` log);
`chase_atk_cnt`, `chase_evasion_cnt` and `chase_len_max` are written by all threads without synchronisation (they
are statistics only).

## 4. What others did

### 4.1 Haw-ren Fang: the maximum move pattern (2002-2005)

H.-r. Fang, "The Nature of Retrograde Analysis for Chinese Chess", ICGA Journal 28(2)-(3), 2005, Parts 1-2; open copy
at the University of Maryland (§8). It builds on Fang, Hsu, Hsu, "Indefinite Sequence of Moves in Chinese Chess
Endgames" (CG 2002) and "Checking Indefinitely in Chinese-Chess Endgames" (ICGA Journal 27(1), 2004; 50 databases
under the check rule). It is reference [5] of the paper. In the thread (2024-11-03, `p971137`) it was said that
"Fang worked on perpetual check only and ignored completely perpetual chase rules". The 2005 paper does cover
chases under the **Asian** rule set: Definition 2, Algorithms 1-5 for chased pieces other than the King, and
Algorithm 6. What it lacks is an implementation and results for chases.

* **Abstraction.** A check is "chasing the King". `chase((u,v), p)` is a predicate *on one move* u → v: "this move
  is a forbidden chase of piece p". The only path-dependent Asian rule (rule 32: chasing one piece on even moves and
  another on odd moves is allowed) goes away once the pattern is computed **for one chased piece p at a time**: a
  p1/p2 alternation is in neither pattern.
* **Definition 4, move pattern** (winner W, loser L, a W-piece p). A set of unknown positions such that (a) every
  L-to-move position in it has *all* its moves either to positions known to be won for W, or chasing p and staying
  in the set; (b) every W-to-move position in it has at least one move back into the set. L cannot leave without
  losing, and W can always make L chase again.
* **Lemma 1-2, Theorem 1.** Patterns are closed under union, so for each p there is a unique **maximum** pattern,
  and it is an induced subgraph. It is computed by pruning (Algorithm 1):

  ```
  L ← { L-to-move unknown u : every move goes to a W-win, or to an unknown child by a move that chases p }
  W ← { unknown parents of positions in L }
  repeat
      remove from L every u with an unknown child not in W
      remove from W every v with no child left in L
  until nothing is removed
  ```

  With "children counting" (a counter per W position, decremented when one of its children leaves L) each move is
  looked at a fixed number of times. **No paths, no loop length, no repetition test, no cap.**
* **Mutual cases (Algorithms 2-5).** If inside the pattern L can also force W to chase one of L's pieces q
  (checks included), that part is not a win. Algorithm 3 runs Algorithm 1 for q inside the pattern and prunes it;
  Algorithms 4-5 repeat this for every q, the King included. In Fang's 50 databases the mutual patterns were empty
  (only `KRCGKRC` and `KRCKCPG` had mutual checking).
* **Algorithms 6 and 8 (levels).** Normal propagation, then the non-mutual check patterns, then (only if there are
  none) the non-mutual chase patterns. Mark their losses, propagate again, repeat until no new pattern appears.
  A position's value is a pair (level r, distance d), where a lower level is a better win. This is the same outer
  loop as `perpetuation_process`'s laps. Felicity's `PERPETUAL_TOWARD n` is Fang's d at a level ≥ 1, but Felicity
  does not store r.
* **Theorem 4.** The two sides' patterns never overlap, so marking them cannot conflict.
* §5.4 gives a **verification**: the perpetual seeds of each level must be exactly the losses of the maximum patterns
  recomputed at that level.

### 4.2 H. G. Muller (hgm), TalkChess 2024

* 2024-06-03 (`p965126`): "mark btm positions that have no 'safe' moves to a non-won wtm position left, but still have
  some such unsafe moves, as candidate losses […] and then mark all wtm predecessors […] as candidate wins.
  […] reexamine all those, to see if any of their unsafe 'escapes' goes to a wtm position not marked as candidate
  win. If so […] 'cleared' […] If there is nothing left to clear, the remaining candidates are changed into wins and
  losses."
* 2024-11-03 (`p971147`): the candidate/cleared flag must be **per chased piece**. A must-chase position whose
  non-losing moves chase *different* pieces is not a forbidden perpetual, since the rules allow one-check-one-chase.
* 2024-11-11 (`p971648`): a full one-byte-per-position design for `KRCKR`. wtm states UNSET / WON / PERPETUATE-K /
  -C / -KC and btm states UNSET / LOST(2N) / MUSTCHASE-K / -C, each perpetual state in a *candidate* or *cleared*
  flavour. Passes 2a/2b clear candidates alternately until stable, and 2c turns the survivors into LOST / WON,
  **inside every DTM iteration**. The speed ideas: a board-sized `chase[sq]` mask per constellation of the chased
  side, AND-ed over the non-losing moves; to-do bitmaps or hash sets for the few MUSTCHASE positions; tables of
  attack squares by relative position; retrograde generation from what changed.
* 2024-11-17 (`p972128`): a move that checks **and** chases needs its own state. For `KRCKR` he treats it as a check.

### 4.3 noobpwnftw (Bojun Guo): `xiangqitb` and chessdb.cn

<https://github.com/noobpwnftw/xiangqitb> is an open generator in C++, created 2023-05-02.
It was read at commit `54a3a3d1cdb5e14e95d735be5d9ee6940c0fe1d9`. **The repository has no licence
file**, so it was read only and nothing was copied. `DTC_Generator::loop_build_check_chase`
(`src/egtb/egtb_gen_wdl_dtc.cpp`):

```
for order = 1, 2, ...:                                   # Fang's level
    label_may_check_chase()                              # candidate flags
    remove_fake_check_chase()                            # pruning passes: Remove_Fake_Step 1-3, fake_step4
    build_check_chase(WHITE); build_check_chase(BLACK)   # propagate (DTC)
    until neither side changes
```

The flags `DTC_FLAG_CHECK`, `_CHASE`, `_IN_CHECK`, `_IN_CHASE`, `_CHECK_WIN`, `_CHECK_LOSE`, `_CHASE_WIN` and
`_CHASE_LOSE` (`src/egtb/egtb.h`) sit in a 16-bit intermediate entry. So the one public generator that handles both
rules is candidate-and-prune too, with no path search. His results are served at <https://www.chessdb.cn>. In the
thread he wrote:

* 2024-10-01 (`p969328`): his `krkcn` counts (§6), and that the difference from Felicity's figures then was "1) how
  double perpetuals are adjudicated and 2) how perpetuals are counted towards dtm. Apparently the winning side can
  force perpetuals in order to reach shorter dtm". Felicity's 2024-10-11 figures then matched his draw count exactly.
* 2024-11-03 (`p971145`): "Checks and chases don't even cross each other in practice, or it'll be draw. Use two
  separate sets of flags for each and chases are just having extra ways to filter out (i.e. must have overlapping
  attacked bitboards or fake)." He also names the distance to a rule loss **DTR**, and says not to count loops in
  DTM ("get a distance lowerbound from tablebases").
* 2024-10-28 (`p970848`): a pointer to <http://lpforth.forthfreak.net/>, an older site with xiangqi tablebase results
  under the full rules.

### 4.4 Others

* Ren Wu and Don Beal (ICGA 2001; *More Games of No Chance*, 2002) and Fang, Hsu, Hsu (CG 2000): one-sided-armed
  endgames only, which avoids the rules (as the paper says).
* Wen-Jie Tseng, Jr-Chang Chen, I-Chen Wu, "Merging Metrics of Special Rules in Chinese Chess Endgame Databases",
  TAAI 2019, pp. 1-6. It merges distance-to-check and distance-to-chase into one stored metric, so it is about the
  value, not about detection. Only the abstract was found.

## 5. Solutions to try

### 5.1 S1: replace the DFS by Fang's fixed point (the real fix)

It goes in the same place in the pipeline (`perpetuation_detect` inside the lap loop) and produces the same output
(`±EGTB_SCORE_PERPETUAL_CHECK/CHASE`, then the existing propagation). Per lap:

```
for each side X (the side that would lose by violating), Y = the other side:
    for each target T in { Y's King } ∪ { each chaseable piece of Y }:        # one pattern per target
        L = bitmap over X-to-move indexes, W = bitmap over Y-to-move indexes
        init:  u ∈ L  iff score(u, X) is UNSET and every legal X-move from u
                       either reaches a known value that loses for X (sub-endgame probe for a
                       capture; perpetual values are known values),
                       or reaches an UNSET child by a move m with attacks(m, T),
                       and at least one move is of the second kind
               v ∈ W  iff score(v, Y) is UNSET and v has a move into L
        prune: repeat
                   remove u from L if some UNSET child of u is not in W
                   remove v from W if no child of v is in L
               until nothing changes
        mutual (Fang Alg. 3-5, can be added second): inside W ∪ L, the same with the roles
               swapped for each of X's pieces q; remove what Y would be forced to chase
        result: L → -PERPETUAL_(CHECK|CHASE) for X;  W → +PERPETUAL_(CHECK|CHASE) for Y
    checks first; chase patterns only where there is no check pattern (Fang Alg. 6)
```

How it maps onto what exists:

* `attacks(m, K)` means "after m, Y is in check". This is position-local, and the current check search already uses it.
* `attacks(m, p)` means "m is a forbidden chase of p". This is what `XqChaseJudge::addBoard` computes for one step:
  X's `XqChaseList` after m minus before m (a *new* attack on p), then the filters of `areAllChasesLegal`
  (`kingPawnChases`, `beingProtected`, `couldBeXchange` plus the attack-back test). All of them look only at u and
  child(u, m), so the existing chase code becomes a per-move test without path state. **To check first:** that
  nothing in `XqChaseList` needs more than one step of history. The paper's evasion step ("Y moves p away") is
  implied by "new attack": p can only be attacked anew if it was not attacked before X's move.
* **Which piece is p.** The index does not track identity. When Y has one piece of each chaseable type, the type
  identifies it. With two of a type (`kcckr`, `knnkr`, …), the target is "the piece on square s", and a Y-move
  s → s' moves the target to s'. Store `L`/`W` per (type, first or second in index order) and resolve the instance at
  the transition.
* **Memory.** Two bitmaps per target, one bit per index: `krkcn` 2 × 4.1 MB; the paper's largest both-armed
  example, KCPAKHAA (850 M indexes), 2 × 106 MB. Targets can run one after another and reuse the bitmaps. The
  child counter can be skipped by re-scanning W in each pass: simpler, a few more passes.
* **Cost (estimate, not measured).** One pass costs one move generation per candidate, and the number of passes is
  the longest chain of removals (tens). For `krkcn` that is in the range of one normal-generation iteration per
  pass.
* **What goes away.** `idxSet`, `idxplyMap`, the repetition test, the start-index rule (R6), the 40-ply cap (R5),
  the walk-through (R3) and the race (R7): each pass reads one state and writes the next.
* **What stays.** The lap loop, `perpetuation_propaganda`, the `cap` flags for captures into sub-endgames with
  perpetual values (`perpetuation_thread_propaganda_init`), and the value encoding (§7).

Threads: init and each pruning pass are parallel scans over the index range that write only their own positions'
bits. That is the same pattern as the existing generator.

### 5.2 S2: changes to the existing DFS (hours each)

| | change | where | effect | risk |
|---|---|---|---|---|
| **S2a** | a child with a perpetual value is a known leaf: an escape for the evasion side if it loses for the suspected side, a losing move (not searched) for the suspected side if it wins for the opponent | 273-274, 335-337, 677-678, 754-755 | **measured, §2.3:** `krkcn` perpetuation in 21-28 s instead of not finishing | **measured:** 3,097 positions fewer perpetual results than 2024 and one `-v` distance failure. Needs a look at those 3,097 positions (they were perpetual in 2024 and are draws now) before it can be used |
| **S2b** | stop `*_evasion` at the first child that returns a proof (`break` after the first non-empty `v`) and fill only that loop | 288-293, 690-695 | the OR node no longer searches every alternative; the propagation and the next lap fill the rest | more laps, each cheaper |
| S2c | memoise refutations within one start: a set of (index, side) already proven to escape | the four functions | a DAG instead of a tree inside one start | safe for the check search; a chase result depends on the judge's lists along the path, so the key needs the chased piece too |
| S2d | `XqChaseJudge`: keep a `workingPair` per depth instead of rebuilding from the first position on every `addBoard` | `xqchasejudge.cpp`, `addBoard` | O(1) instead of O(L) per node | none, pure speed; check with `XqChaseJudge::testRules` |
| S2e | node budget per start (say 10^6); log the FEN, leave the start for the next lap | the four functions | the generator can no longer hang; the log lists exactly the positions S1 must handle | those positions may stay DRAW |
| S2f | deterministic fill: collect each lap's results in per-thread lists and write them after the lap's join | `perpetuation_fill`, `perpetuation_detect` | same result on every run (R7) | slower convergence (no reuse within a lap) |

S2a's 3,097 positions probably have a perpetual loop that runs through positions labelled in an earlier lap. The
walk-through finds those, and the leaf rule doesn't. Two ways to recover them without the explosion: leave the
walk-through on but with S2c's memo and S2e's budget, or let S1 find them (the fixed point has no such case).

### 5.3 S3: fixed point as a filter, DFS as a checker

Run S1, then run the DFS (with S2a/S2b/S2e) only from the positions S1 marked, on small endgames, as an independent
check: the DFS produces a concrete loop for every position it confirms. This is a slow reference implementation checked against the fast one, and it can stay in the code behind a flag.

### 5.4 S4: hgm's speed tricks (after S1 works)

* A `chase[sq]` mask per constellation of Y's pieces: the bits of the Y-pieces that an X-piece on that square would
  attack. `attacks(m, p)` for a non-capture becomes one load, and the mask changes only when Y's pieces move.
* Retrograde generation from the positions removed in the last pass, instead of re-scanning all candidates.
* To-do bitmaps, or a hash set when sparse, for the candidates touched in the last pass.

## 6. How to check a result

* **`krkcn`.** noobpwnftw's counts (2024-10-01, `p969328`), which Felicity's 2024-10-11 run matched on draws
  (649,207):

  | | win | loss | draw | longest | max DTM (moves) |
  |---|---:|---:|---:|---|---:|
  | wtm | 16,623,945 | 116,185 | 98,756 | `2c6/3nk4/9/5R3/9/9/9/9/3K5/9 w` | 48 |
  | btm | 2,740,562 | 16,727,069 | 550,451 | `3c5/4k4/9/9/8R/9/9/3K5/4n4/9 b` | 28 |

  The total is 36,856,968, Felicity's legal count. Compare the **per-side** draw counts, not only the total; chessdb.cn
  answers single positions.
* **Old against new.** On endgames the current code finishes (to be listed: the paper's Table 1 has `KCAKH` 2.2 M,
  `KCAAKPA` 10.5 M, `KRAAKCAA` 28.3 M), compare the WDL of every position and list the differences with a FEN each.
  `krkcn` is the first example that does not finish here.
* **Verifier.** `-v` already checks each position against its children (paper Algorithm 8). Add Fang's §5.4 test for
  the seeds: every −PERPETUAL position of a level must be in the maximum pattern recomputed from the finished file.
* **Rule tests.** `XqChaseJudge::testRules` (the AXF diagrams) keeps guarding the per-move chase test that S1 reuses.

## 7. Rule questions to settle before S1

1. **Check and chase in one move**, and one-check-one-chase (一将一捉) sequences. With per-target patterns,
   alternating targets is allowed. Does the AXF text that the code implements agree when one target is the King?
   hgm raised the same-move case (§4.2). noobpwnftw says checks and chases "don't even cross each other in practice".
2. **Mutual perpetuals.** S1 without Fang's Algorithms 3-5 leaves "both sides chase" positions to fall out as draws.
   That matches `evaluate2` (`bothperpetualchase` → draw) only when the two patterns don't overlap. This is
   noobpwnftw's "double perpetuals" point.
3. **Distance.** A winner may reach mate faster by forcing a perpetual first (noobpwnftw's second point). Felicity
   ranks every perpetual below every mate; Fang ranks by (level, distance). This changes the best move, not WDL.
4. **Rule 32 at play time.** A position can be in the p1 pattern and in the p2 pattern. Fang (§5.2) suggests storing
   which pattern a (r, 1) position belongs to, so that the winner does not drift into an allowed alternation.
5. **Encoding.** S1 can keep ±8199 / ±8198 and `PERPETUAL_TOWARD n`; a level field matters only for point 3.

## 8. Sources

| what | where | notes |
|---|---|---|
| the paper | the author's paper on Chinese chess EGTBs with perpetual check/chase (PCC) | Springer LNCS chapter `10.1007/978-3-031-86585-5_3` (CG 2024) |
| Fang 2005 | <https://drum.lib.umd.edu/bitstreams/73542cc3-974b-4b53-9f8f-85663f65841f/download> | "The Nature of Retrograde Analysis for Chinese Chess", 24 pages, 195,010 bytes, SHA-256 `3cddc904a8b5555328700f421846f71d979a7bd741838004c5e9b0631462c598`; ICGA Journal 28(2), 2005, `10.3233/ICG-2005-28204` |
| the thread | <https://talkchess.com/viewtopic.php?t=83676> | all 13 pages (10 posts each) read. Posts cited: `p965126`, `p969321`, `p969328`, `p969694`, `p970848`, `p971137`, `p971145`, `p971147`, `p971648`, `p972128` |
| `xiangqitb` | <https://github.com/noobpwnftw/xiangqitb> | commit `54a3a3d1cdb5e14e95d735be5d9ee6940c0fe1d9`; no licence, read only |
| Tseng, Chen, Wu 2019 | TAAI 2019, pp. 1-6 (dblp) | abstract only |
| AXF rules | <http://www.asianxiangqi.org/English/AXF_rules_Eng.pdf> | the rule set the code implements (paper ref. [1]) |

## 9. How the measurements were made

* **Baseline**: `fegtbxq -n krkcn -g -d <scratch>/egtb -core 8 -verbose` (Release, Apple clang), with the code of
  that time, which generated the sub-endgames first. Stopped by hand in lap 1 after 13 minutes.
* **Instrumented copy**: `src/` copied to a scratch folder. In `perpetuation_xq.cpp`, a thread-local node counter is
  incremented on entry to the four search functions. Each start's record (nodes, ms, FEN, start score) goes into a
  top-12 list and a log2 histogram, printed at the end of each `perpetuation_detect`. A `LIVE` line is printed
  whenever a start passes 2^20, 2^21, … nodes. Built with `cmake -S <copy> -B <build> -DFEGTB_BUILD_CHESS=OFF`;
  run 1 limited to 1,500 s with `perl -e 'alarm 1500; exec …'`, run 2 (start scores) stopped after its first 51
  lines.
* **S2a copy**: the instrumented copy with these four replacements in `perpetuation_xq.cpp`:
  * check evasion: `if (score == UNSET || (isPerpetualScore(score) && score < 0))` became
    `if (isPerpetualScore(score) && score < 0) check = false; else if (score == UNSET)`;
  * check attack: `else if (score == UNSET || isPerpetualScore(score))` became
    `else if (isPerpetualScore(score)) {} else if (score == UNSET)`;
  * chase evasion: the same as check evasion, with `beingChased = false; rVec.clear();`;
  * chase attack: `if (score == UNSET || (score > 0 && isPerpetualScore(score)))` became
    `if (score > 0 && isPerpetualScore(score)) {} else if (score == UNSET)`.

  Run 1 with verification (failed, see §2.3), run 2 with `-noverify`, then `fegtbxq -n krkcn -stats`.
