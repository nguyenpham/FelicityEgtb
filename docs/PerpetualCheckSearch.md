# The fast perpetual-check search

Code: `src/fegtbgen/perpcheck.h`, `src/fegtbgen/perpcheck_xq.cpp`; switch `-perpcheck fast|old|cmp` (fast is the
default). It replaces the call of `perpetual_check_evasion` in each start of the perpetuation laps
(`perpetuation_thread_detect_checkchase`). The chase search is not changed.

Why: the smallest exploding endgame, `kcakn` (1.6 M indexes, [PerpetualExplosion.md](PerpetualExplosion.md) §4/§6),
has one start of lap 1 that the old check search could not finish: **6.31 G nodes in 30 min (3.5 M nodes/s), not
ended**, deepest line 62 positions. The whole graph under that start is **1,681 states**. The old search enumerated
lines (paths), not positions: every position is reached again along millions of different lines and searched again
from scratch each time.

## 1. What the old search computes

From a start `s` where the side to move (the "evader") is in check, depth-first, with the positions of the current
line in `idxplyMap` (keyed by index):

* **evasion** (evader to move): every move is made and probed. A move to a win for the evader ("escape", score
  below draw) makes the whole node fail. A move to an `UNSET` or negative-perpetual position, not a Pawn's forward
  move, not on the line, is followed (attack node). The node succeeds when **at least one** followed child succeeds
  (the result is the union of their lines). `evasion_checking` (ec) stays true only while every evasion also gives
  check.
* **attack** (checking side to move): every move is made and probed with "draw if not in check". Any move to a draw
  or better for the attacker (including every quiet move) makes the node fail; a Pawn's forward move to `UNSET` /
  perpetual fails; a check that **repeats a line position other than the start** fails; a check back to the start
  succeeds there only if `!ec`; every other check is followed, and **all** must succeed. No check at all: empty
  result, a failure.

The result is the set of (index, side) of the positions on all the successful lines; `perpetuation_fill` writes
the perpetual scores there.

## 2. The fast search, step by step

All of it is per start and per thread (`EgtbGenThreadRecord::perpCheck`), cleared in O(1) by a stamp when the next
start begins. Nothing is shared between threads, nothing survives a start (the table changes when a start fills).

1. **Children cache (hash table).** The first visit of (index, side) sets the board up from the index, generates
   the moves, makes them, runs the in-check tests and the probes (including the sub-endgame probes of captures),
   and keeps only what the search needs: "fails here whatever the line" (`localFail`) and the child indexes (for an
   evasion: with a "gives check" bit). Every later visit walks indexes only: no move generation, no `isIncheck`, no
   probe, no board. An index and its board are one-to-one (mirror twins have their own index, see `getFlipIdx`);
   a debug build (`-DPERPCHECK_DEBUG`) checks the round trip index → board → index on every cached position.
   A capture into a sub-endgame with a perpetual score has no index (the old search follows it with index −1);
   such a start is handed back to the old search (`fallback`, counted; none was seen in the tests).
2. **The line as a set**: a 64 K-entry counting filter + the line vector, O(1) for "not on the line".
3. **Yes/no first.** Pass 1 answers only "is there a perpetual": an evasion stops at its first successful child,
   an attack at its first failing child. The attack looks for a cheap failure among its children first (a child that
   fails whatever the line, a remembered failure, a child outside the attractor): the order of an "all" does not
   change its answer. Only when the start succeeds, pass 2 walks again (with everything learnt in pass 1) and logs the
   positions of all the successful lines: one entry per successful node instead of one map per line.
4. **Failure memo with path dependencies (exact).** Adding positions to the line can only turn a success into a
   failure, never the reverse (a line position makes an attack fail and is skipped by an evasion; nothing else
   reads the line). So a failure that was found while positions D of the line were on it (the repetitions it hit,
   the evasion children it skipped) holds again on every later line that contains all of D. Each failure is stored
   with its D (only the positions above the node; its own sub-line is rebuilt identically when it is visited again),
   one memo per (position, ec), replaced in place by the newest. A failure with ec false also holds for ec true.
   Memory is bounded (`MaxDeps`, 16 M entries per thread): past it all memos are dropped (still exact, only slower).
5. **The attractor of the start (exact cut).** States are (position, ec). A success of the search is a finite tree
   whose every line ends back at the start, with all children of each attack state and one child of each evasion
   state in it. So every state of a success belongs to the least fixpoint: an attack state is in when it has no local
   failure, has a child, does not reach the start with ec true, and all its other children are in; an evasion state
   is in when one child (not the start) is in. It is computed once per start, after `-perpattr N` nodes (default
   100,000; small starts never need it): breadth-first over the reachable states with the children cache, then a
   backward pass (predecessor lists, a counter per attack state). Any state outside it fails on every line and is cut.
   A state the breadth-first pass did not reach is never cut (counted as `unseen`: always 0 in the tests).

6. **Pass 2 (collecting the lines) without repeats.** The log holds each position once (a position is pushed
   only if it is not in the log; the log is only ever cut back from its end, so a later entry is cut whenever an
   earlier one is). In pass 2 every node first asks the memoized yes/no question and is expanded only if it
   succeeds (a failure drops whatever was logged below it). And a node whose **reach** (the attractor positions
   reachable from it, a bitset per position) is all logged already cannot add anything: its yes/no answer is
   enough (`shortcuts`). Before pass 2, `pc_refine` asks every attractor position the yes/no question on the
   most permissive line (the start and itself, ec false); one that fails there can never be logged and leaves the
   reach bitsets.
7. **Success memo.** A success holds again on any line that contains none of the positions of its proof (the
   children it followed, all the way down): positions on the line only ever remove successes. Proofs up to 256
   positions are stored, one per (position, ec); a success with ec true also holds for ec false. Used by the
   yes/no pass, so by the pass 2 checks and shortcuts too.
8. **Order.** With the attractor made, pass 1 tries the evasions in the order the attractor took them in (closest
   to the start first): an "any" does not depend on the order.

**Move-count rule (the 60-move draw, "rule 50").** The check search has no ply or move-count limit (the line limit
`DRAW_LEN / 3` in `perpetual_check_attack` is commented out), and the board's quiet-move counter is not read by
it. So the memo and the attractor need no depth: a result does not depend on how deep the node is. If a limit
were put back (as the chase search has, 40 positions), every memo would need the remaining depth (a failure caused
by the limit holds only with less room left), and the attractor would become a depth-bounded one. That is why the
chase search is not given the memo as it is.

## 3. Tests

* **`-perpcheck cmp`** runs both searches on every check start and compares the position sets. 20 endgames of
  the comparison list and the 2-1 set (`krkc kckc krkr krkn kckn knkn kcakc krakc krakr kcaakc krbkcb krkcc kcpkc
  krnkc krrkn kcbbkc krkcp krckr krpkn` + lap 0 of `krpkr`): **10.8 M starts, 0 differences** with the default
  attractor threshold, and **13.2 M starts, 0 differences** with `-perpattr 0` (the attractor made for every start,
  so the cut is tested everywhere).
* **Byte test** (the 17 endgames of the comparison list, 8 cores, the same binary with
  `-perpcheck old` and fast): **50 .fexq identical, 0 different**. Time: the same within ±1% (e.g. `krnkc`
  10.16 / 10.25 s, `krbkcb` 8.46 / 8.50 s): in these endgames the check searches are tiny and the time is in the
  backward generation and the chase search.
* **The `kcakn` start** `C2k5/9/9/9/9/5n3/9/3AK4/9/9 w` (`-perpfen`, one thread):

  | search | nodes | time | result |
  |---|---:|---:|---|
  | old | 6.31 G | 1,805 s, **cut off** | — |
  | fast without the attractor (memo only) | 671 M | 124 s, cut off | — (memo hits 250 M, stores 116 M) |
  | fast (attractor after 100,000 nodes) | 100,151 | < 0.1 s | **no perpetual check** |
  | fast, `-perpattr 0` | 1 | < 0.1 s | no perpetual check (attractor 1,681 states, none in) |

* **`kcakn` generated** with the fast search (16 cores): lap 0 4.75 M nodes, lap 1 39.0 M nodes (largest start
  100,181), 144 perpetual checks, perpetuation done in seconds. It then **fails `-v`** like the 49 V endgames of
  [PerpetualExplosion.md](PerpetualExplosion.md) §3 (idx 923433, White: data 0, children 8196, "toward a
  perpetual"): the propagation problem, not the check search.

* **Later builds** (success memo, pass 2 changes, order, refine; the two options below): `-perpcheck cmp`
  on 10 endgames (`krkn krrkn krpkn krkcp krckr krakr kcaakc krbkcb kcpkc krnkc`) under four settings
  (`-perpattr 0`; `-perpattr 0 -perpchecklen 12`; `-perpattr 0 -perpcapfix -perpchecklen 40`; `-perpattr 1000`):
  about 10.5 M check starts each, **0 differences** in all 40 runs. Byte test of the final build, default
  options: **50 identical** against the old search; time on an idle computer equal within noise (`krnkc` 10.25 /
  10.24 s, `krbkcb` 8.50 / 8.49 s, `kcpkc` 3.99 / 4.01 s).

### 3.1 The exploding endgames ([PerpetualExplosion.md](PerpetualExplosion.md) §2.1, -perplimit 2^24, 16 cores)

| endgame | old search | fast, default (exact) | with `-perpcapfix` |
|---|---|---|---|
| `kcakn` | explodes after 4 s | perpetuation done in seconds, then fails `-v` | |
| `knnkn` | explodes after 28 s | done in 5 s, fails `-v` | |
| `kcpkn` | explodes after 378 s | done in 7 s, fails `-v` | |
| `krpkr` | explodes after 223 s | done in 5 s, fails `-v` | |
| `kcnkn` | explodes after 46 s | done in 6 s, fails `-v` | |
| `kcckn` | explodes after 166 s | done in 147 s (3 laps), fails `-v` | |
| `krrkr` | explodes after 77 s | no explosion; 6 laps of ~1.2 G nodes each, cut off at 30 min | |
| `krknn` | explodes after 110 s | explodes (a start handed back to the old search) | **done** in 128 s (9 laps), fails `-v` |
| `krkcn` | explodes after 53 s | explodes (handed back) | explodes in lap 2 (pass 2, §4) |
| `knpkn` | explodes after 99 s | explodes in lap 3 | explodes in lap 3 (pass 2, §4) |

Every "fails `-v`" is the known disagreement of [PerpetualExplosion.md](PerpetualExplosion.md) §3 (data 0, children
±8194..8196 "toward a perpetual", or the other way round): the propagation, not this search.

## 4. What is left: pass 2

At the `krkcn` start `9/4k4/4c4/9/4R4/9/3n5/5K3/9/9 w` (lap 2, `-perpcapfix
-perpchecklen 120`), pass 1 answers **"there is a perpetual"** in under a second. Pass 2 then has to find every
position of every successful line, which is how the old search defines its result: after 60 s (2.9 G nodes,
47 M nodes/s, almost all cut or answered by the memos at once) it had logged 219 positions and not ended. The
attractor has 4,382 positions; 46 of them can never succeed. Enumerating every successful line is
exponential in general (it is a game on simple paths, like Generalized Geography), so no exact speed-up can
promise an end here. What can end it is a decision on **what to fill**:
(a) the positions of one successful line, or of the yes/no proof; (b) the attractor-based set; (c) keep the old
definition with a node limit per start, and leave such starts UNSET.

## 5. Captures into a sub-endgame with a perpetual score

A capture leaves the endgame. If the sub-endgame position has a perpetual score (`UNSET` is impossible there), the
old search follows it as if it were a position of this endgame, with index −1 and the sub-endgame's board, and
looks the next positions up with **this** endgame's index function. That reads unrelated scores, and could write
the scores of such a line at index −1 (`perpetuation_fill`). **Now** such a capture ends the line with its
score, in all four search functions (check and chase, old and fast): for the defending side, a capture into a
position the attacking side loses (a negative perpetual for it) is an escape to a win, as any other escape; for
the attacking side, a capture into a position it loses (positive perpetual for the defender) is a losing move, not
followed, as any other. The sub-endgame is solved and its positions can never repeat in this endgame, so its value
is final: a leaf (study S2a, [PerpetualStudy.md](PerpetualStudy.md) §2.3, restricted to captures, where it is exact). It was first tried
as the option `-perpcapfix` (in the tests above); now it is the code, and the option is gone. The fast search's
"hand back to the old search" path can no longer trigger (kept as a counted safety net). `krknn` needed it.

## 6. `-perpchecklen N`: the length of a check line

The check search has no line limit (the chase search has 40 = `DRAW_LEN / 3`; the same line is commented out in
`perpetual_check_attack`). At the `knpkn` start of lap 3 the lines were **1,044 positions** deep. With
`-perpchecklen N` both searches stop a line at N positions (the old one at the entry of an attack node, as the
commented line did), so a line can never pass the 60-move rule (`DRAW_LEN` = 120 plies) when N ≤ 120. The memos
then keep the line length too: a failure found with a line of length d holds on lines of length ≥ d, a success
on lines of length ≤ d. **Default 120 (`DRAW_LEN`, the 60-move rule)** (§7.2): lines thousands of
positions deep overflowed the stack (`krknbb`) and made each node cost O(line). `-perpchecklen 0` = no limit. On
the comparison list the limit changes no file.

## 7. The propagation stopped after one ply, and the verifier

**The bug behind the V failures.** `perpetuation_propaganda` spreads the perpetual values in waves, one ply per
wave: the values filled at ply p are spread at ply p + 1. Its loop extended `maxPly` with
`if (changeCnt == 0 && ply + 1 >= maxPly) maxPly++`: inverted. In lap 0 `maxPly` is 1 (no "toward" values yet), so
only ply 0 ran, and every value of distance 2 or more was never spread to its parents; they stayed UNSET and
became draws. Endgames with many laps got one more ply per lap and came out right; those with few laps did not:
these are the 49 + 7 V endgames of [PerpetualExplosion.md](PerpetualExplosion.md) §3/§2.2 ("data 0, children ±8196"). Found with
`-trace 19985` on `krkca` (the position stays UNSET through both laps; its child 21515 gets 8197 at lap 0, ply 0,
whose wave never runs). Now the loop goes on while a ply changes something (cap: `DRAW_LEN` + 4 plies, past that
the values are draws by the 60-move rule anyway).

Results with both fixes (§5 and this), 16 cores, `-v` on:

| endgame | before | now |
|---|---|---|
| `krkca`, `krakr`, `kcaakc`, `kcakn` | fail `-v` | **pass** (5-12 plies of propagation) |
| `knnkn`, `kcckn`, `kcpkn`, `kcnkn` | exploded (old) / failed `-v` (fast search) | **pass** (12-323 s) |
| `krknn` | exploded | **pass** (70 s, 108 plies) |
| `krpkr` | failed `-v` | explodes in lap 1, check search (new: the full propagation changes lap 1) |
| `krkcn`, `knpkn`, `krrkr` | explode / slow | not run again yet (§4) |

**Which data changes.** The comparison list (17 endgames, 50 files) made again: the 45 files of the endgames that
passed `-v` before are **byte-identical**; only the endgames that failed `-v` changed (`krakr`, `kcaakc`, `krrkn`),
and they all pass now. So files that passed `-v` before stay as they are; what has to be made again is the endgames
that failed (the V endgames, those built on them, the E and slow ones).

### 7.1 Provisional capture values (the `cap` marks)

The propagation's init gives every UNSET position whose best **capture** leads into a sub-endgame position with a
perpetual value that capture's value, **provisionally**, and a `cap` mark; the propagation replaces it later from all
the children. Two holes, both fixed:

* `perpetuation_propaganda` cleared the whole flag buffer at its start, marks included, so from lap 1 on a
  provisional value that was still there lost its mark and counted as a real value. Now it clears only the per-ply
  side marks (`EgtbGenFile::clearSideFlags`).
* A position whose full value needs a quiet child that stays UNSET (it becomes a draw at the end) kept its
  provisional value: `krbkn` idx 2509524 stored −8197 (from the capture a3c4), a draw by its children (a3b1). Now
  `perpetuation_resolve_caps`, after the last lap, gives every still-marked position the value of all its children,
  an UNSET child counting as the draw it becomes, repeated until nothing changes. `krbkn` (6 values changed) and
  `kcaakn` (201) pass now.

### 7.2 Deep lines, speed (krknbb)

* `krknbb` crashed with a **stack overflow** (0xC00000FD): the searches recurse once per position of a line and a
  check line had no limit. The executable now reserves 256 MB of stack per thread (CMakeLists.txt: `-Wl,--stack` /
  `/STACK`), and the check line limit is 120 by default (§6).
* The fast search's "is it on the line" was a 64 K filter plus a scan of the line, and the memo dependencies were
  de-duplicated pairwise: with lines thousands deep both were O(line) per node. Now a hash set (idx → depth, linear
  probing, backward-shift delete) and an O(n) de-duplication by depth.
* The attractor was made **forward** (everything reachable from the start, then backward): about 900 a minute,
  about 1 thread-s each, almost all of `krknbb`'s lap 1. Now it is made **backward from the start** with the
  generator's retro moves (`gen_backward_quiet`, as the propagation), each edge checked against the forward children
  cache, so it touches only the attractor and the states next to it: 27,671 attractors in 10 thread-s. Same set
  (the least fixpoint does not need reachability); `-perpattrfwd` keeps the forward one for tests. `-perpcheck cmp`
  with `-perpattr 0`, with and without `-perpchecklen 12`: 0 differences (8 endgames).
* `-perplimit` counted every node the fast search entered, cuts and memo answers included; a start that needs 1 s
  (65 M entries/s) passed 2^24. Now only expanded nodes are counted, as all of the old search's nodes are.
* Each lap's line now gives the check and chase searches' nodes and thread-seconds and the attractors, and a
  monitor thread prints a progress line every minute while a lap runs (`-perplimit` runs).

`krknbb` now: 3 laps, about 1 G expanded nodes in laps 1 and 2 each, **passes `-v`** in 318 s. The comparison list
is byte-identical to the build before these changes (50/50) and passes `-v`.

## 8. The verifier and perpetual values

`verifyData_thread` checks every position against its children (`probeByChildren`, `matchChilrenScore`). For a
perpetual value it now checks the **result** (a perpetual win against a perpetual win, a loss against a loss); a
different **distance** inside the perpetual range is counted and the first five are printed (`verify warning:
perpetual distance differs …`), and the "passed" line gives the count. Why: the laps improve perpetual values after
other positions were filled from them (a loser keeps the value its children had then), so a stored distance can be
stale, e.g. `knnkn` idx 145672 `2N3N2/9/4k4/9/9/7n1/9/9/9/5K3 b`: data −8191, children −8194. A result mismatch (a
draw against a perpetual, a win against a loss) still fails, as before.

## 8.1 The pass-2 budget did not count the yes/no questions

**Symptom.** When generating the 1-1 set (`-perplimit 2^26`), four small endgames still exploded in lap 1, check search: `kraknabb`, `krakcabb` (145.8 M indexes) and `krbknabb`,
`krbkcabb` (226 M). About 20 larger ones (`krak…abb`, `krab…abb`, `krbb…abb`, up to 2.95 G) are built on them and
were blocked.

**Cause.** The `krakcabb` start `9/4c4/3kba2b/R8/9/9/9/5A3/4K4/9 w`, alone with `-perpfen` (lap 1): pass 1 says
"perpetual" at once; pass 2 then ran 738 M expanded nodes in 240 s and had logged **one** position, with almost all
nodes at depth 100-119, against the 120-position line limit (§6). Pass 2 visits every evasion of a successful node
and first asks the yes/no question of each (§2, 6). Evasions that pass 1 never had to try (it stops at the first
success) are asked there for the first time, and with the line limit near, their failures hold only for the line
length they were found at, so the memos hardly help: the search enumerates lines again. The fallback to the
first-proof mode (`Pass2Budget` = 2^22) was meant to end exactly this, but it counted only the nodes
pass 2 **collected**, after their yes/no answer; the yes/no questions themselves were never counted, so the
budget was never reached and `-perplimit` ended the generation instead.

**Fix.** Every node expanded during the exact pass 2 counts, those of its yes/no questions included
(`pc_pass2_over`, `PerpCheckCache::pass2Count`, on only during the exact pass 2: not in `pc_refine` before it, not in
the first-proof run after it). An aborted question returns at once through every caller (`pass2Abort` is tested
right after each recursive call, before `pc_fail` / `pc_success`), so it never stores a memo. Past the budget the
start is collected again in the first-proof mode (one proof's positions; the propagation and the next lap fill the
rest), as designed.

**Result.** The same start: **4.19 M nodes, 2 s, ended** (4 lines found), against > 738 M nodes and not ended.
Full generations with `-v`:

| endgame | before the fix | with the fix, 12 cores, `-perplimit 2^26` |
|---|---|---|
| `kraknabb` | explodes, lap 1 check search | **passes `-v`**, 285 s (largest start 4.19 M nodes) |
| `krakcabb` | explodes, lap 1 check search | **passes `-v`**, 271 s |
| `krbkcabb` | explodes, lap 1 check search | **passes `-v`**, 413 s |
| `krbknabb` | explodes, lap 1 check search | **still explodes**, same start (below) |

The comparison list (17 endgames, 50 files): **50 identical**.

**What is left: `krbknabb`, pass 1.** Its start `9/5k3/5a2b/3R5/6b2/9/5n3/9/4K4/6B2 w` explodes in **pass 1**, the
yes/no question itself, so this fix does not touch it: 268 M expanded nodes in 194 s, not ended, nodes at depth
104-119 (the line limit), attractor 18.0 M states (it does not know the line limit, so it cuts little). Without the
line limit (`-perpchecklen 0`) it is worse: lines 8,991 positions deep, not ended either. This is the case of §4
(a game on simple paths: no exact speed-up promises an end), now in pass 1. Two ways out: a node limit per
start that leaves such a start out (its positions are decided by the propagation and the next laps instead), or a
depth-aware attractor (the least fixpoint with the remaining line length in the state: exact, but up to 120 times
the states). About 18 endgames of the 1-1 set are built on `krbknabb`. Both were done: §8.2 and §8.3.

## 8.2 The depth-aware attractor cut

Option "depth-aware attractor" of §8.1, done without a state per remaining length: the breadth-first fixpoint of
the attractor (§2, 5) is FIFO, so the layer at which a state joins is its min-max number of moves back to the
start (attack: 1 + the largest of its children's, evasion: 1 + the smallest, an attack state whose only child is
the start: 0). Repetitions are ignored, so it is a lower bound of what any success from there needs. A state
entered with d positions on the line (itself included) fails when `d + layer >= -perpchecklen`
(`pc_depth_cut`, `PerpCheckCache::attrDist`, one byte per state saturated at 255; both attractors). Its failure has
no dependency: it holds on every line at least that long, which the failure memo's depth already expresses.
`-perpnodepthcut` turns it off.

Tests: the comparison list is byte-identical (50/50); `-perpcheck cmp -perpattr 0` on 16 endgames (`krkc` …
`krrkn`, about 1.6 M check starts): **0 differences**.

The `krbknabb` start (§8.1) with it: the nodes move from depth 104-119 to about 100, 5.9 G depth cuts and 5.7 G
attractor cuts in 52 min (5.57 G expanded nodes, 1.8 M/s, one thread), **not ended**; the run was stopped then for low memory. So the cut is exact and cheap but
not enough for that start: inside the attractor (1.27 M states) the number of simple lines is the problem, not
their length.

## 8.3 More failure memos per position; `-perpskip`

**Failure memos (exact).** One memo per (position, ec) meant the failures of different lines through a position
kept replacing each other (`krbknabb` start: 5.6 G stores, 17 K memos alive). Now each keeps a list, newest first,
up to `-perpmemos N` (default 8; the oldest is replaced and moved to the front when full). On the `krbknabb` start
the hits went from 65 % to 91 % of the stores, but the start still did not end in 15 min: each memo depends on about
95 line positions (almost the whole line), so it rarely holds on another line. Exact: the comparison list is
byte-identical (50/50). Time on the comparison list: equal within the noise of a loaded computer (three interleaved runs
against the build before).

**`-perpskip` (not exact, opt-in).** With `-perplimit`, a check-search start that passes the limit no longer ends the
generation (exit 3): the fast search unwinds (`perpSkipNow` → `pass2Abort`, which every node returns on before
writing a memo), the start gets an empty result, exactly as "no perpetual check from here", and the chase search
and the propagation go on as for any other start. Each one is printed:
`PERPETUATION SKIPPED: <endgame>, lap L, a start passed N nodes: <FEN> (check search) (pass P)`, and the lap line
counts them (`skipped starts`). A skipped start is searched again in every later lap. The old search (the fast
search's hand-back path) cannot be unwound: past the limit it still ends the run. The chase search: §8.8.

What it costs: the positions such a start would have filled with a perpetual-check value may get another value
(a draw, or what the chase search / propagation give). The verifier cannot see this (it checks each position
against its children's values, and both sides of a missing perpetual are consistent). So an endgame made with
skipped starts is **not proven exact at those starts**: the list of skipped starts goes with it.

**`krbknabb`** with `-perplimit 2^26 -perpskip` (12 cores): **passes `-v`** in 2,599 s. Skipped: 3 starts, the
same position with the White Bishop on three squares, in laps 1 and 2 (pass 1 each time):

* `9/5k3/5a2b/3R5/6b2/9/5n3/9/4K4/6B2 w`
* `9/5k3/5a2b/3R5/6b2/9/5n3/9/4K4/2B6 w`
* `9/5k3/5a2b/3R5/6b2/9/5n3/8B/4K4/9 w`

(Lap 1: 3.31 G check nodes, 12,278 thread-s, most of it the three skipped starts at 2^26 nodes each.)

## 8.4 Memory of the check search

**Symptom.** `kraabkcabb` (1.75 G indexes, 32 cores) ended in perpetuation lap 1 with
`std::bad_alloc`; Windows logged the generator at **42 GB** of virtual memory (31 GB RAM + 16 GB page file). The
exit code was 3, the same as an explosion's.

**Cause.** The fast search's cache (`PerpCheckCache`: positions, children, hash table, memos, attractor arrays) is
per thread and only `clear()`ed between starts: the vectors keep their capacity, so each thread held the peak of
its largest start. A start like `krbknabb`'s caches about 6 M positions, about 1.3 GB; 32 threads add up.

**Fix** (`PerpCheckCache::bytes()`, the capacities of the big vectors):

* after each check start a cache above 256 MB (and above a quarter of the limit below) is freed;
* a start whose cache passes `-perpcachemb N` (default 2048 MB) is treated as past `-perplimit`: left out with
  `-perpskip` (printed `PERPETUATION MEMORY: …, left out (-perpskip)`, then counted as skipped), else the run ends
  with **exit 5** and that line, not a crash. The backward attractor stops growing as soon as it happens.

The lap line's fast-search counters (first-proof starts) live in the cache, so they are a lower bound when caches
are freed.

Tests: the comparison list is byte-identical (50/50). `krakcabb` with `-perpskip -perpcachemb 64` (to force it):
93 starts left out on memory, **passes `-v`** in 247 s.

## 8.5 Memory of all threads together

**Symptom.** With 8.4, `kraabkcabb` still ended with `std::bad_alloc`, three times, always in lap 1 at about 34% of
the indexes (about 960 s in), where many hard check starts sit side by side.

**Cause.** 8.4 bounds one cache (2048 MB), but 32 threads × 2048 MB = 64 GB, twice the 31 GB of memory of the computer.

**Fix** (`perpcheck.h` 13). Each cache reports its `bytes()` into a shared total (at the same checks as 8.4,
every 65,536 new positions, and after each start). At the start of each lap the limit for all caches together is
set: the caches alive now + the free physical memory − 3 GB (`-perpcachetotalmb N` sets it by hand; printed as
`perpetuation: check-search caches of all threads up to N MB`). When the total passes it, a start whose cache is
above its fair share (limit / threads) is treated like one past `-perpcachemb`: printed
`PERPETUATION MEMORY: …, all caches X MB passed Y MB, this one Z MB above its share S MB …, left out (-perpskip)`
(exit 5 without `-perpskip`). Caches at or below their share cannot pass the limit together, so only the big
starts give way. A cache kept after a start is also held below half the share.

Test: `krakcabb` with `-perpskip -perpcachetotalmb 256` (8 cores, share 32 MB) to force it: the starts above their
share are left out as expected: 188 starts left out on memory, **passes `-v`** (44:42 on 8 cores beside
another generation). Comparison list (default limits): 50/50 byte-identical with the build before.

## 8.6 Values left behind by capture marks: the repair pass

**Symptom.** `kraakcaabb` failed verification, the same way twice: idx 31770824, White to move
(`R2a5/5c3/b2a1k3/9/2b6/9/9/4K4/9/3A1A3 w`), data 8185 (a perpetual win in 13), every child a draw or worse.

**Cause** (`-trace 31770824`): White got 8185 in lap 0, propagation ply 1, phase 1, from a Black child that then
held a capture mark's provisional value (Black's best capture, −8186). That value is only a lower bound for Black
(a quiet move may do better). `perpetuation_resolve_caps` later gave the child its real value (a draw), but the
propagation only ever raises a winner's value, and resolve_caps re-evaluates only the marked positions themselves,
so nothing went back to White's position.

**Fix** (`perpetuation_repair`, after `perpetuation_resolve_caps`). The verifier's own rule, applied before the
table is written: a position whose value is a "toward" perpetual value (not an exact cycle value 8198/8199, not
a mate value) or a draw/UNSET, and that does not match its children's value (`matchChilrenScore`, a perpetual
distance with the same result accepted as the verifier does), gets its children's value. Then its parents are
looked at again, until nothing changes. The seeds (found by all threads): every "toward" value, and the parents of
every perpetual loss. A table that passes the verifier has no such position, so its bytes do not change. Printed:
`perpetuation repair: N positions did not match their children, M values changed, …`.

Test: `kraakcaabb` (`-perpskip`, 16 cores beside another generation): resolve_caps changed 4,276 values, the repair
10 (all perpetual wins 8185/8194 → draw, idx 31770824 among them), 140 steps; **passes `-v`** (239 perpetual
distance warnings), 25:33 in all. Comparison list: 50/50 byte-identical with the build before (the repair changes nothing
in tables that already passed).

## 8.7 A sub-endgame probe that fails under memory pressure: retry

**Symptom.** `krabbkcabb` died after 23.6 h (84,927 s), in lap 3: the log ends with
`Error: missing endagme for probing the board: 4kR3/9/4b4/9/6b2/6B2/3c5/3K5/9/2BA5 b` and then `terminate called
after throwing an instance of 'std::system_error'` (only `exit(-1)` with threads still running). The sub-endgame `krabbkcbb` exists and is complete. Windows logged
"low virtual memory" (System event 2004, the generator at 6.6 GB the largest user) at the same second: the commit limit
was 47 GB (31 GB RAM + 16 GB page file) while the generator alone commits ~19.5 GB (256 MB stack per thread x 32,
caches) and the other programs of the computer the rest.

**Cause.** `EgtbFile::readBuf` returns false when `malloc` of a block fails (tiny memory mode), `getScoreNoLock` turns that
into `EGTB_SCORE_MISSING`, and the three probe sites in `perpetuation_xq.cpp` treat MISSING as "the file is not there" and
exit. Not a wrong value: a transient out-of-memory taken for a missing file.

**Fix**. `scoreRetryMissing`: the probe is repeated every 30 s, up to 20 times (10 min), before the old error and
exit. Output is unchanged (only the path that used to exit is touched): `krkcab` made with the new and the old binary is
byte-identical.

**A bigger page file helps too.** The retry only bridges short peaks. The commit limit should be well above RAM for
a 32-thread generator beside other programs (e.g. a 48 GB page file on Windows).

## 8.8 `-perpskip` for the chase search

**Symptom.** `kraabkcaabb` (3.05 G indexes) ended in lap 0 with `PERPETUATION EXPLOSION: ..., a start
passed 67108864 nodes: 4R4/3ka4/b2a5/9/2b6/6B2/9/9/5K3/3AcA3 w - - 0 1 (chase search), after 3851 s`, exit 3. §8.3 says it: the chase search "cannot be unwound: past the limit it still ends
the run" (8.3 only covered the check search).

**Change**. The chase search unwinds the way the fast check search does:

* `EgtbGenThreadRecord::perpChaseSearching` is set around `perpetual_chase_evasion` of a start in
  `perpetuation_thread_detect_checkchase` (only with `-perpskip` and `-perplimit`);
* `perpetuation_count` (the node counter) sets `perpSkipNow` past the limit when either flag is set, instead of exit 3;
* `perpetual_chase_evasion` and `perpetual_chase_attack` return an empty result at entry while `perpSkipNow` is set
  (before `addBoard`, so the chase judge is left balanced), so the whole recursion unwinds in a few steps per level;
* the start gets an empty result ("no perpetual chase from here"; the result is dropped even if some parent had found
  lines before the limit), `perpSkips` is counted, and printed as
  `PERPETUATION SKIPPED: <endgame>, lap L, a start passed N nodes: <FEN> (chase search)` (no pass number).
  As for the check search, a skipped start is searched again in every later lap.

The old, hand-back paths (`perpetuation_thread_detect_chase`, probes) are untouched; without `-perpskip` nothing changes.

**Costs**: as §8.3. An endgame made with skipped chase starts is **not proven exact at those starts** (the verifier cannot
see it); keep the printed lines with the files.

**Tests** (GCC 16.2, `-O3 -static -flto`):
`kcakn` with `-perplimit 2^26 -perpskip` is byte-identical to the output of the build before (no skips); with `-perplimit 30`
`kcakn` (46,701 chase + 594 check starts skipped) and `kcabkn` (686,291 + 2,631) end with rc=0, no explosion, and
`kraakn` (nothing past 30 nodes) skips none.

## 8.9 A mirror write into the wrong position

**Symptom.** Two endgames with two Horses against a Rook failed verification:

| endgame | idx, side | position | data | children |
|---|---|---|---:|---:|
| `kraknn` | 3932339, White | `3k5/4R4/9/9/9/9/1n7/9/5K2n/5A3 w` | 0 (draw) | 9973 (Re3, mate in 27) |
| `krknna` | 27946157, White | `4k4/4a4/9/9/4R4/6n2/6n2/9/5K3/9 w` | −9994 (mated in 6) | 0 (draw) |

**Trace** (`-trace 3932339,4833464`; `-trace` takes one or two indexes):
- The backward generation wrote White's 9973, the right value.
- Black's side of the same index got −8186 in lap 0, then 0 from the repair pass (§8.6). That is right too.
- Then the repair pass wrote **0 over White's 9973**, without evaluating White's position at all.

**Cause.** `EgtbGenDb::setBufScore(rcd, idx, score, side)` writes `idx` and its left-right mirror. The mirror comes
from `getFlipIdx(rcd, idx)`, which reads it **from `rcd.board`** and assumes the board holds `idx`.
- `perpetuation_repair` called it before setting the board up for `idx`. The board still held the previous work
  item's position, so the value went into **that position's mirror**.
- The same mistake was in two other places that write with `setBufScore(rcd, …)`: `perpetuation_thread_propaganda`
  (phase 0, a capture-marked position whose value is the exact cycle value of this ply) and `gen_backward_thread`
  (phase 0, a capture-marked position whose value is this ply's mate). Every other caller sets up the board first.

**Fix.** `rcd.board` is set up for `idx` before those three writes (`perpetuation_xq.cpp`, `egtbgendb_backward.cpp`).
The "N left (mate values)" of §8.6 were these stray writes.

| endgame | before | after |
|---|---|---|
| `kraknn` | repair: 26 left; **verify failed** at 3932339 | repair: 0 left; **passes `-v`** |
| `krknna` | repair: 12 left; **verify failed** at 27946157 | repair: 0 left; **passes `-v`** |

Endgames without perpetual distance warnings (`krnkn`, `krckn`, `kccakn`) are byte-identical to the build before.
The generator is **not deterministic** for endgames whose perpetual distances differ from their children's: two runs,
or two thread counts, can give different bytes, all of which pass `-v`; for those, `-v` is the test, not a byte
comparison.

## 9. Options

| option | meaning |
|---|---|
| `-perpcheck fast` | the fast check search (default) |
| `-perpcheck old` | the old one |
| `-perpcheck cmp` | both on every check start, the old result is used; `PERPCHECK DIFF` lines and `PERPCHECK CMP lap L` counts |
| `-perpattr N` | make a start's attractor after N nodes (default 100,000; 0 = at once) |
| `-perpfen FEN [-perplap L] [-perptime S]` | search one start only ([PerpetualExplosion.md](PerpetualExplosion.md) §6) |
| `-trace IDX[,IDX2]` | print every write to one index (or two), with the stage (lap, propagation ply, phase) |
| `-perpchecklen N` | §6 (default 120; 0 = no limit) |
| `-perpnodepthcut` | no depth-aware attractor cut (§8.2; tests) |
| `-perpmemos N` | failure memos per position (§8.3, default 8) |
| `-perpskip` | with `-perplimit`: a check-search (§8.3) or chase-search (§8.8) start past the limit is left out and printed, not the end of the run (not exact) |
| `-perpcachemb N` | the most one check start's cache may use, MB (default 2048); past it as past `-perplimit` (§8.4) |
| `-perpcachetotalmb N` | the most the caches of all threads may use together, MB (default: free memory at each lap − 3 GB); past it a start above its share gives way (§8.5) |
