# Which both-armed xiangqi endgames the perpetual detector cannot finish

Some of the next endgames to generate have attackers on both sides, with Rooks and Cannons, and their perpetual
searches explode. This page finds those endgames.

[PerpetualStudy.md](PerpetualStudy.md) found the explosion on one endgame, `krkcn`. Its lap 1 never finished:
single perpetual-check searches passed 537 M nodes. This page runs the same generator over every both-armed endgame
that comes next, and sorts each one into four outcomes. It changes nothing in the results: the probe of §1 only
counts and stops.

Machine: Windows PC, Ryzen 9 9950X3D (16 cores / 32 threads), 31 GB, Windows 11; `fegtbxq` MSVC Release, with the
old perpetual search.

**Since then**: the fast perpetual check search ([PerpetualCheckSearch.md](PerpetualCheckSearch.md)) gets most E
endgames through, and the propagation fix of its §7 makes the V endgames pass `-v`. This page keeps the cases as
test positions.

**In short.**

| outcome | what happens | endgames (no Advisors/Elephants, ≤ 3 attackers) |
|---|---|---|
| **E: explodes** | lap 1 of the perpetuation: one start's search passes 16.8 M nodes. The study's `krkcn` went on to 537 M+ and never finished | **`krkcn`, `krknn`, `krrkr`, `krpkr`, `kcckn`, `kcpkn`, `kcnkn`, `knnkn`, `knpkn`** |
| **V: finishes, fails its own verification** | a position stored as a draw whose children say "toward a perpetual" (±8193..8196), or the reverse | `krrkn`, `krpkn`, `krknp`, `krkcp`, `krnkn`, `krckn`, `krckr` |
| **C: crashes** | exit 127 in the propagation after lap 0, every run, with and without the probe | `krnkr` |
| OK | generated and verified | the other 33, among them all ten one-against-one endgames (`krkr`, `krkc`, `kckc`, …), `krckc`, `krkcc`, `kcckc`, `krrkc`, `krnkc`, `krpkc`, `kcpkc`, `kcnkc` |

And with Advisors and Elephants, the Rook/Cannon one-against-one endgames (§3):

| outcome | endgames |
|---|---|
| **E** | **Rook against Cannon, from 57 M indexes up:** `kraakcbb`, `krbbkcaa`, `krakcaab`, `kraakcab`, `krbkcaab`, `krakcabb`, `krbbkcbb`, `kraabkcaa`, `krbkcabb`, `krabkcbb`; and `kraakcaab`, which needs `krakcaab` |
| **too slow** (1 h limit) | 14, all Cannon vs Cannon or Rook vs Rook: `kraabbkc`, `kcabkcb`, `kcaabkca`, `kcaakcab`, `kcaabkcb`, `kraabkrb`, `kcabbkca`, `krabbkra`, `kcbbkcbb`, `kcaabkcaa`, `kraabkraa`, `kcabbkcb`, `krabbkrb`, `kcabkcbb` |
| **V** | 49, among the smallest already (`krkca`, `krakr`, `kcaakc`, `kcabkc`, `krabkr`, `krkcab`, `kraakr`, `krakca`, `krakra`, …) (§3.3) |

What it says:

1. **Two families explode.** (a) Without defenders: a side with **two attackers** that can keep checking (Rook,
   Horse, Cannon with a screen, a crossed Pawn) against a defender who has a **Horse or a Rook** (§2.1). (b) With
   defenders: **Rook against Cannon**, once the endgame is big enough (57 M indexes and up), the Cannon side with
   Advisors/Elephants as screens (§3.1). Bare `krkc` and the small `krkc` + defenders endgames do not explode; their
   failure is V. Rook vs Rook and Cannon vs Cannon have not exploded at any size so far, but are so slow that the
   bigger ones pass an hour (§3.2).
2. **No explosion starts in lap 0.** The largest start of lap 0 was 66-49,216 nodes in every exploding endgame, and
   all but one went past the limit in lap 1 (`krakcaab`, regenerated as a sub-endgame, in lap 2). That is the study's
   R3: from lap 1 the search walks through positions that lap 0 gave perpetual values.
3. **V is the bigger problem for the Rook/Cannon endgames, and it blocks more.** A failed endgame is not saved, so
   every endgame that has it as a sub-endgame cannot be made either. `krkca` (K+R against K+C+A, 1.6 M indexes) fails,
   and with it everything with `krkca` inside: `krkcaa`, `krakca`, `krkcab`, `kraakca`, … Without `-noverify` the
   scan of §3 was mostly such cascades.
4. **All three kinds have to be fixed before the both-armed sets can be generated.** S1 of
   [PerpetualStudy.md](PerpetualStudy.md) (Fang's fixed point, no path search) answers E, and it would be checked
   against V, since the walk-through of R3 is also where results depend on the order of the search (R7). The positions below are
   the test cases.


## 1. The probe: `-perplimit N`

```sh
fegtbxq -n NAME -d FOLDER -g -core 24 -perplimit 16777216 [-noverify]
```

With `N > 0`, each of the four search functions (`perpetual_check_evasion/attack`, `perpetual_chase_evasion/attack`)
counts a node on entry. `perpetuation_start/end` reset the count for each start of
`perpetuation_thread_detect_checkchase` and keep the start's FEN. Then:

* after each lap: `perpetuation search, lap L: starts S, nodes T, largest start M nodes (FEN)`;
* when one start passes N: `PERPETUATION EXPLOSION: NAME, lap L, a start passed N nodes: FEN, after T s`, then
  `std::_Exit(3)`. Other threads are mid-search, so there is no clean shutdown, and the endgame is not written.

`N = 0` (the default) counts nothing, and the generator runs exactly as before. The code is
`src/fegtbgen/perpetuation_xq.cpp` (`perpetuation_count/start/end`, the stats in `perpetuation_detect`),
`EgtbGenDb::perpNodeLimit`, and the counters in `EgtbGenThreadRecord`.

**Why 16.8 M (2^24).** The largest lap-0 start of any endgame here was 7,778 nodes, and the largest lap-1 start that
finished was 6,838 (`krnkr`). The study's exploding starts ran at about 300 k nodes/s and went to 537 M and beyond.
2^24 is 2,000 times the largest normal start and is reached in under a minute. **Calibration:** `krkcn`, the study's
case, stops in lap 1 after 51-53 s at `9/9/c3k4/3R5/9/9/6n2/9/5K3/9 b`. That position is in the study's own table
(§2.2: 16.8 M nodes, then finished; its neighbours went to 537 M). Its lap 0 matches the study too: 1,545,565
starts, largest 2,167 nodes at `9/4k4/4c4/9/9/4R4/9/5n3/9/5K3 b`, the same position the study names.

A script ran one `fegtbxq` per endgame of a list, in a scratch folder that also holds the one-attacker sub-endgames,
and wrote one line per endgame: exit code, name, size, seconds, and the largest start of each lap.


## 2. Every both-armed endgame without Advisors/Elephants, up to three attackers

The 50 endgames of `-n 2-1` and `-n 1-2` with attackers on both sides and no `a`/`b`, smallest first. Limit
2^24, 16 cores, 30 min timeout. The rows marked V were run again with `-noverify` so that their files exist for the
re-check (24 cores), and the V positions come from `fegtbxq -v` of those files.

### 2.1 E: explodes (9)

| endgame | indexes | lap 0 largest start (nodes) | exploding start (lap 1), side to move in check | stopped after |
|---|---:|---:|---|---:|
| `knnkn` | 14.9 M | 66 | `4k4/NN7/9/9/9/9/9/5K3/7n1/9 b` | 28 s |
| `kcckn` | 14.9 M | 5,131 | `3k5/9/9/9/CC7/9/9/4n4/9/5K3 b` | 166 s |
| `krrkr` | 14.9 M | 28 | `5k3/3R5/9/9/3R5/9/9/4K4/9/4r4 b` | 77 s |
| `krknn` | 16.2 M | 7,778 | `4k4/9/9/9/9/3R5/9/4n4/7n1/5K3 b` | 110 s |
| `knpkn` | 20.0 M | 251 | `4k4/6P2/9/9/9/9/9/3N1K3/7n1/9 b` | 99 s |
| `kcpkn` | 20.0 M | 4,634 | `3k5/9/9/C8/3P5/9/9/4K4/6n2/9 b` | 378 s |
| `krpkr` | 20.0 M | 205 | `4k4/9/4P4/9/2R6/9/9/3K2r2/9/9 b` | 223 s |
| `kcnkn` | 32.8 M | 3,634 | `4k2N1/9/9/9/9/9/C1n6/9/3K5/9 b` | 46 s |
| `krkcn` | 32.8 M | 2,167 | `9/9/c3k4/3R5/9/9/6n2/9/5K3/9 b` | 53 s |

"Stopped after" counts from the start of the perpetuation process. The positions have Black to move: the side the
search starts from is the one being checked.

### 2.2 V: generated, fails `-v` (7)

`-v` of the `-noverify` files. The first failing index of a run can change from run to run (R7: the fill is not
deterministic), but every run of these fails.

| endgame | indexes | lap 0 largest | first failure: position, side, stored, from the children |
|---|---:|---:|---|
| `krrkn` | 14.9 M | 7 | `4k4/9/R8/9/5n3/9/9/9/5K1R1/9`, Black: 0 / −8195 |
| `krpkn` | 20.0 M | 31 | `R8/4k4/9/9/9/9/6P1n/9/9/5K3`, Black: 0 / −8195 |
| `krknp` | 20.0 M | 51 | `R3k4/9/9/9/9/9/6n2/9/9/3p1K3`, Black: 0 / −8193 |
| `krkcp` | 20.0 M | 7 | `9/4k4/9/9/9/4c4/4p4/2R2K3/9/9`, Black: 0 / 8196 |
| `krnkn` | 32.8 M | 28 | `3k5/9/9/9/9/9/6n2/4K4/4N4/R8`, White: 0 / 8194 |
| `krckn` | 32.8 M | 45 | `4k4/9/9/3R5/7n1/9/9/9/5K1C1/9`, Black: 0 / −8195 |
| `krckr` | 32.8 M | 4,089 | `r2k5/1R7/9/9/3C5/9/9/9/9/4K4`, White: 0 / 8196 (735 s, lap 1 as big as lap 0) |

The same failure with the unchanged generator (`build-win`, no `-perplimit`): `krrkn` at the same index, 5,615,051.
So the probe does not cause it.

### 2.3 C: crashes (1)

`krnkr` (32.8 M): lap 0 finishes (16.99 M starts, 52.7 M nodes, largest 6,838 at `9/3k5/9/4R4/9/9/9/9/5K3/r2N5 b`),
then the process ends with exit code 127 during `perpetuation_propaganda`, after the debug print of
`debugIdx` 768389 (`Debugging completed, bestScore=9993, legalCount=2`). It does this every time: three runs, with
and without the probe and with the old build. Not looked into further.

### 2.4 OK (33)

`kpkp knkp kckp krkp knkn kckn kckc krkn krkc krkr kppkp knkpp kckpp krkpp knnkp kcckp krrkp knpkp kcpkp krpkp
kcckc krrkc kcknn krkcc kcpkc kcnkp krpkc krnkp krckp kcknp kcnkc krnkc krckc`. Largest lap-0 start among them:
2,561 (`kcknp`). Slowest: `kcpkc` 348 s and `kcckc` 190 s, all of it in perpetuation.

The endgames with a lone Pawn against a lone Pawn (and some others where the side with the Pawn cannot check)
print no perpetuation line: nothing was UNSET there.


## 3. Rook/Cannon one-against-one with Advisors and Elephants

`krk?`/`kck?` with a Rook or Cannon on each side (`rkc`, `ckc`, `rkr`) and every Advisor/Elephant combination up to
255 M indexes: 112 endgames, 8.6 G indexes, smallest first, plus the 8 endgames of §2.2/§2.3 again: 120 in the list. First run with verification (stopped once it was mostly cascades),
then again with `-noverify`: limit 2^24, 24 to 32 cores, **1 h per endgame**, then every finished endgame verified
with `-v`.

| of the 120 | E | V | OK | cut off (1 h) | crash |
|---|---:|---:|---:|---:|---:|
| the 8 of §2.2/§2.3 again | | 7 | | | 1 (`krnkr`) |
| the 112 Rook/Cannon 1-1 endgames | **15** (11 own + 4 through a sub-endgame) | **49** | **30** | **17** | 1 (`kraakrabb`) |

So of the 112, only **30 are usable** today, all of them the small or the "easy" side (the Cannon or Rook against a
bare or Elephant-only side; `krbbkrbb`, 150.7 M, and `krabbkcb`, 226.0 M, are the largest).

### 3.1 E: Rook against Cannon

Lap 1 unless noted; side to move Black, in check from the Rook; "after" counts from the start of the perpetuation.

| endgame | indexes | lap 0 largest start | exploding start | after |
|---|---:|---:|---|---:|
| `kraakcbb` | 57.6 M | 1,189 | `9/4kc3/4b4/1R7/6b2/9/9/5A3/5K3/5A3 b` | 646 s |
| `krbbkcaa` | 57.6 M | 8,432 | `5a3/3k5/5a3/9/9/9/9/9/4R4/2B2KB1c b` | 901 s |
| `krakcaab` | 86.4 M | 1,211 | `9/4ck3/3aba3/1R7/9/9/9/9/4K4/5A3 b` | 2,388 s |
| `kraakcab` | 86.6 M | 327 | `3k5/4c4/3ab4/9/9/9/9/4KA3/4A4/3R5 b` | 71 s |
| `krbkcaab` | 133.9 M | 1,016 | `9/4ck3/3aba3/9/9/9/9/4K3B/1R7/9 b` | 3,232 s |
| `krakcabb` | 145.8 M | 1,768 | `R8/9/b2a1k3/9/2b6/9/9/4KAc2/9/9 b` | 1,609 s |
| `krbbkcbb` | 150.7 M | 9,393 | `R1bk2b2/9/9/9/9/9/9/9/9/2B2KB1c b` | 1,368 s |
| `kraabkcaa` | 151.2 M | 49,216 | `3a1a3/5k3/R8/9/9/9/9/B4A3/9/c2AK4 b` | 2,134 s |
| `krbkcabb` | 226.0 M | 2,135 | `6b2/4kc3/4ba3/9/R8/2B6/9/5K3/9/9 b` | 2,440 s |
| `krabkcbb` | 226.5 M | 4,637 | `9/3k5/b8/9/2b6/9/9/c2A1K2B/3R5/9 b` | 2,640 s |
| `kraakcaab` | 151.2 M | — | blocked: its sub-endgame `krakcaab` was not saved, so the generator made it again, and it exploded again, this time in **lap 2** at `9/4ck3/3a1a3/9/2b6/9/4R4/4K4/9/5A3 b` | 2,255 s |
| `krbbkcab` | 226.5 M | 31,664 | `2bc1k3/9/3a5/9/9/2B3B2/9/9/9/2RK5 b` | 152 s |
| `krakcaabb` | 253.8 M | — | through its sub-endgame `krakcabb` (above), same start | 35 s |
| `kraakcabb` | 255.2 M | — | through `krakcabb`, same start | 35 s |
| `krabbkcaa` | 255.2 M | — | through `krbbkcaa` (above), same start | 22 s |

`krbbkcab` is the twelfth own explosion, the same shape: a lone Rook (with two
Elephants) against Cannon + Advisor + Elephant. The other three only remade an exploding sub-endgame.

What they share: a lone Rook checking a King whose side has the Cannon **and** two or more Advisors/Elephants, the
pieces a Cannon screens with. The Rook side has at most two defenders. `krabkcaa` (86.6 M) and `kraabkca`
(86.4 M) passed, with lap-0 largest starts of 23,987 and 55. So it is not size alone. The smaller Rook-vs-Cannon
endgames all passed or failed V.

### 3.2 Too slow: cut off at 1 h

`kraabbkc` (57.1 M), `kcabkcb` (76.7 M), `kcaabkca` (86.4 M), `kcaakcab` (86.6 M), `kcaabkcb` (133.9 M),
`kraabkrb` (133.9 M), `kcabbkca` (145.8 M), `krabbkra` (145.8 M), `kcbbkcbb` (150.7 M), `kcaabkcaa` (151.2 M),
`kraabkraa` (151.2 M), `kcabbkcb` (226.0 M), `krabbkrb` (226.0 M), `kcabkcbb` (226.5 M),
`krabkrbb` (226.5 M), `kcaabbkca` (253.8 M), `kraabbkca` (253.8 M): **17**.

Thirteen are Cannon vs Cannon or Rook vs Rook, plus `kraabbkc` and `kraabbkca`, where the Rook side has all four
defenders.

Five of them (`kcabkcb`, `kcaabkca`, `kcaakcab`, `kcabbkca`, `krabbkra`) were made later anyway, as sub-endgames
of a bigger endgame in the same folder (with 32 cores and the faster build, a few minutes each: `kraabbkra`, which
needs `krabbkra`, took 405 s in all). All five then **failed** `-v` (rc 1). None of
them passed the node limit before the hour was up. Their lap-0 searches are small (largest start ≤ 1,663 where it
was printed), and the time goes into the cost per node of the chase search ([XqOneVsOneSizes.md](XqOneVsOneSizes.md)
§5). Measured below the cut: Cannon vs Cannon at 0.02-0.05 M indexes/s (`kcaabbkc`, 57.1 M: 3,100 s), Rook vs
Rook 0.03-0.07 M/s (`kraakrab`, 86.6 M: 2,989 s), against 1-2 M/s for backward generation. Each would finish
in a few hours. They were cut off, not stuck.

### 3.3 Generated, then verified

Every endgame the scan finished was verified with `-v` (8 cores):

* **V, 49 of the 112** (plus the seven 2-1 ones of §2.2):
  `krakr krkca kcaakc kraakr krakca krakra kcabkc krabkr krkcab krakrb krbkca kcaakca kraakca kraakra krakcaa
  kcaabkc kraabkr krkcaab kcaakcb kraakrb krbkcaa kcaakcaa kraakcaa kraakraa kcabbkc krabbkr krkcabb krakcbb
  krakrbb krbbkca kcabkca krabkca krabkra krakcab krbkcbb kcaabbkc kraabbkr krkcaabb kraakrbb krabkrb krbkcab
  kraabkca kraabkra kraakrab krabkcaa kraabkcb krabbkca kraabbkra kcaakcabb`.
  * 47 fail the same way as before: the data says **draw (0)**, the children say **"toward a perpetual"**
    (±8186..8196).
  * Two fail **the other way round**: `kraabbkr` (`3k5/9/9/9/9/R5B2/6r2/3A5/3K5/3A2B2 b`) and `kraabbkra` (the same
    position with a Black Advisor) hold −8196 where the children say 0. So the disagreement goes both ways, which
    points at the propagation (Algorithm 7) more than at a missing case.
* **OK, 30**: `kcakc krakc kcbkc krbkc krbkr krkcb kraakc krkcaa kcakca kcbbkc krbbkc krbbkr krkcbb krabkc kcakcb
  krakcb kcbkcb krbkcb krbkrb kraabkc kraakcb krabbkc kcakcbb kcbbkcb krbbkcb krbbkrb kcaakcbb krabkcb krbbkrbb
  krabbkcb`.
* **Crash**: `kraakrabb` (255.2 M), rc 139 (segmentation fault) at 544 s, in the perpetuation (the log ends at
  "perpetuation process"). The second crash after `krnkr` (§2.3); both are Rook-vs-Rook family. Not studied yet.
* **Where they appear in bigger endgames.** Nearly the whole Rook/Cannon family of the 1-1 set is built on four
  V endgames that are among the smallest (`krkca`, `krakr`, 1.6 M; `kcaakc`, `kraakr`, 2.8 M), so the E and slow
  endgames are mostly behind a failure anyway. With the code of that time, 218 endgames of the 1-1 set could not be made (58 failed
  themselves, 160 had a failed sub-endgame): all but one of the Rook-Horse pair (only `krkn` was left), 64 of
  81 Rook-Cannon, 39 of 45 Rook-Rook, 35 of 45 Cannon-Cannon.

## 4. What to do with it

* Generating the 1-1 set found more outside the Rook/Cannon family: **E**
  `kcakn` (1.6 M, lap 1 after 4 s, at `9/5k3/2C6/9/9/9/9/3K1A3/5n3/9 b`) and `kcknaabb` (57.1 M, lap 0 after 45 s,
  at `2bana3/9/3kb4/9/9/9/9/5K3/4C4/9 b`), so Cannon against Horse explodes too; **V** `krkna`, `krknb`,
  `krakn`, `krbkn` (Rook against Horse, all draw against "toward a perpetual", like §2.2's `krkn?`); and `kpabbkpabb`
  (1.12 G) did not finish in **6 h**, the first Pawn-vs-Pawn endgame to hit a limit.
* **`kcakn` with a higher limit.** The smallest E endgame was made again, 24 cores, `-perplimit` 2^24, 2^25 and 2^26. Lap 0 was the same every time: 1,932,278 starts, 4.75 M nodes, largest start 208. In lap 1, **one
  start** explodes at every limit: `C2k5/9/9/9/9/5n3/9/3AK4/9/9 b`. It
  passed 16.8 M nodes after 3 s, 33.6 M after 7 s and 67.1 M after 14 s, a steady
  ~4.8 M nodes/s. The search shows no sign of ending: the nodes grow at the same rate up to 4x the old limit,
  while every other start of lap 0 needed at most 208 nodes. So a higher limit is not the way. This start needs S1 (or S2a + S2e). The
  starting position differs from an earlier run (`9/5k3/2C6/…`) because the lap is filled by several
  threads (R7). Either one is a test position.
* The E endgames (nine in §2.1, twelve in §3.1, two above) are the ones that **hang** the generator. They and everything built
  on them (`krkcn` → `krkcna`, `krakcn`, …; `krrkr` → `krrakr`, …; `krakcaab` → `kraakcaab`, …) need S1 of
  [PerpetualStudy.md](PerpetualStudy.md), or at least S2a + S2e. Each row of §2.1 and §3.1 is a test position.
* The slow endgames of §3.2 need the chase search made cheaper per node (S2d, or S1 that drops the path search).
  Otherwise the Cannon-vs-Cannon and Rook-vs-Rook endgames of the 1-1 set take hours each, and the whole set
  weeks.
* The V endgames get stuck the other way: they are not saved. The failures are all **draw against "toward a
  perpetual"** (±8193..8196), never a mate distance, so it is the propagation of perpetual values (Algorithm 7,
  `perpetuation_propaganda`) or the fill race (R7) that disagrees with the verifier. Before S1, check on `krkca`
  (1.6 M indexes, 1 s): a single-thread run (`-core 1`) tells whether it is R7.
* `krnkr`'s crash is separate. It can be reproduced in about 3 minutes.
* The probe stays in the generator: `-perplimit 16777216` on any both-armed run says within a minute or two whether
  it will hang.

## 5. One start alone, and the fast check search

* **`-perpfen FEN [-perplap L] [-perptime S]`** (with `-g`): the generation runs as usual up to lap L (default 1)
  of the perpetuation; there only the start FEN is searched, single-threaded, without a node limit, for at most S
  seconds (default 1800), with a progress line every 2^26 nodes (nodes, nodes/s, deepest line, nodes per depth,
  and the fast search's counters). It writes nothing; exit 0 when the search ended, 4 when the time ran out.
* **The side letter of the explosion reports was wrong.** `setupBoard` places the pieces but does not set the side
  to move, so every `PERPETUATION EXPLOSION` line and every "largest start" before the fix printed the board's
  old side letter, mostly `b`. The `kcakn` start `C2k5/9/9/9/9/5n3/9/3AK4/9/9` is illegal with Black to move (the
  Horse checks the White King): the start searched is **White to move, in check**, a check search. Fixed in
  `perpetuation_start`; the reports now also say `(check search)` or `(chase search)`. The positions of §2.1 and
  §3.1 may therefore have the other side to move; `-perpfen` picks the legal side by itself.
* **That `kcakn` start, the old search**, 30 min, one thread: **6.31 G nodes, not ended** (3.5 M nodes/s), deepest
  line 62 positions, most nodes at depth 52-56. Its whole graph has **1,681 states**: the search enumerated lines,
  not positions.
* **The fast check search** ([PerpetualCheckSearch.md](PerpetualCheckSearch.md)): a cache of each position's
  children, failure and success memos with their path dependencies, and the start's attractor (the states from
  which a line can come back to the start at all) ends that start in **under 0.1 s: no perpetual check** (the
  attractor is empty). Same results as the old search on 10-13 M starts per test (0 differences) and 50 of 50
  files byte-identical; now the default. `kcakn knnkn kcpkn krpkr kcnkn kcckn` now get through the perpetuation
  (and then fail `-v`, as in §3); `krknn` needed the capture fix of [PerpetualCheckSearch.md](PerpetualCheckSearch.md) §5; `krkcn`, `knpkn` (and
  `krrkr`, slow) remain, PerpetualCheckSearch.md §4.


## 6. Reproducing

```sh
fegtbxq -n 2-1 -subinfo   # and -n 1-2: names; keep those without a/b with attackers on both sides
fegtbxq -n krkcn -d FOLDER -g -core 16 -perplimit 16777216   # one endgame: exit 3 in ~2 min with the old search (-perpcheck old)
```
