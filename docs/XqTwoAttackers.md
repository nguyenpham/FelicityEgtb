# The xiangqi two-attacker set

All xiangqi endgames with **two attackers** (Rook, Cannon, Horse, Pawn) on one side, the other side having only
defenders (Advisors, Elephants), and their sub-endgames.

Machine: Windows PC, Ryzen 7 1700, 8 cores / 16 threads, **16 GB RAM**, Windows 10; `fegtbxq` built with MSVC 17.14 +
Ninja, Release (see [Build.md](Build.md)).

In short:

* The set is **1,134 endgames and 321.4 G indexes**; 1,104 of them fit a 16 GB computer (§1.2); **30 do not**
  (14-40 GB each) and need a bigger machine.
* The one-attacker set (324 endgames, part of it) was generated on this computer too: identical counts and sizes to those
  of [XqOneAttacker.md](XqOneAttacker.md).
* Probing many endgames in one program found a defect in the prober: it ran out of file handles past ~512 files
  (§3, fixed).
* The tables were tested in the MoonRiver GUI and the Banksia tournament manager, position by position and in
  played games (§4).


## 1. The set

`-n 2-0`: two attackers on the first side, none on the other, every Advisor and Elephant combination on both sides,
and every sub-endgame (everything a capture leads to, which brings in the whole one-attacker set). `-n 2` would also
add `krkr`-style endgames (one attacker each).

```sh
build/bin/fegtbxq -n 2-0 -subinfo > subinfo-2-0.txt
```

| | |
|---|---|
| endgames | **1,134**: 324 with one attacker, 810 with two |
| total index size | **321,434,541,351** |
| largest | `krnaabbkaabb`, `krcaabbkaabb`, `kcnaabbkaabb`: 8,946,450,000 indexes each |

Two different attackers (`krn`) make a bigger endgame than two alike (`krr`, 4.07 G): two alike are one
unordered pair.

### 1.1 Memory

The generator keeps the endgame being built in memory: two bytes per index per side plus half a byte of flags
(`EgtbGenFile::createBuffersForGenerating`, `createFlagBuffer`), **4.5 bytes per index** — the one-attacker run
of [XqOneAttacker.md](XqOneAttacker.md) saw the same (99.4 M indexes, ~450 MB). Sub-endgames are probed from
disk (`smart` mode, see [Generation.md](Generation.md)). With codebook cells (`-cb`,
[CodebookCells.md](CodebookCells.md)) it is 2.5 bytes per index.

### 1.2 The 30 endgames that do not fit 16 GB

With 12 GB allowed for the buffers (16 GB, less the system, the sub-endgame caches and anything else running),
the limit is 2.67 G indexes at 4.5 bytes per index. These 30 are over it:

| endgame | indexes | RAM for the buffers |
|---|---:|---:|
| `krnaabbkaabb`, `krcaabbkaabb`, `kcnaabbkaabb` | 8.95 G | 40 GB |
| `krpaabbkaabb`, `knpaabbkaabb`, `kcpaabbkaabb` | 5.47 G | 25 GB |
| `krnabbkaabb`, `krnaabbkabb`, `krcabbkaabb`, `krcaabbkabb`, `kcnabbkaabb`, `kcnaabbkabb` | 5.14 G | 23 GB |
| `krraabbkaabb`, `knnaabbkaabb`, `kccaabbkaabb` | 4.07 G | 18 GB |
| `krpabbkaabb`, `krpaabbkabb`, `knpabbkaabb`, `knpaabbkabb`, `kcpabbkaabb`, `kcpaabbkabb` | 3.14 G | 14 GB |
| `krnaabkaabb`, `krnaabbkaab`, `krcaabkaabb`, `krcaabbkaab`, `kcnaabkaabb`, `kcnaabbkaab` | 3.05 G | 14 GB |
| `krnabbkabb`, `krcabbkabb`, `kcnabbkabb` | 2.95 G | 13 GB |

132.3 G indexes together (41% of the set). None is a sub-endgame of another endgame of the set (a sub-endgame
always has fewer pieces), so the other 1,104 are complete without them. Generating them needs a machine with
48 GB or more (64 GB to be comfortable for the three 40 GB ones), or codebook cells. Paging would not do: the
generator writes to random places all over the buffers.


## 2. Generating it

A small script runs `fegtbxq -n NAME -d FOLDER -g -core 16` once per endgame of the list, in order, skips what does
not fit the memory, and stops at the first failure. A run of `fegtbxq` with an exact name generates that endgame and
any missing sub-endgame and skips what exists, so the script can be stopped between endgames and started again.
Verification is part of every `-g`; a failure is a non-zero exit.

**The generator's own order puts the big one-attacker endgames last.** `-n 2-0` sorts by `NameRecord::isSmaller`,
which interleaves the two sets: `kraabbkaabb` was 1,084th of 1,134, behind almost all the two-attacker work. To get
the one-attacker set first, give the list in that order.

| | |
|---|---|
| one-attacker set | 1 h 26 min (2,017,954,701 indexes, with some two-attacker endgames mixed in) |
| rate | 0.58 M indexes/s over the first 401 endgames (1.55 G indexes, 16 threads) |
| the rest | ~187.6 G indexes in 609 endgames: about 3.7-4.8 days at that rate |

An Apple M1 Pro did the one-attacker set at 1.25 M indexes/s on 8 cores ([XqOneAttacker.md](XqOneAttacker.md)); the
Ryzen 1700 is about half that. While the big endgames run (up to 12 GB), run nothing else heavy on a 16 GB computer.

With the faster code of [SpeedUp.md](SpeedUp.md) and [MultiThread.md](MultiThread.md), 845 endgames of the set
(all 324 with one attacker, 521 with two) were generated, verified with `-v` and checksum-stamped.


## 3. The prober ran out of file handles (fixed)

Testing in MoonRiver failed in a telling way: every position was right up to about the 760th, and from there on
every endgame failed — no bubble and no verdict, as if the files were missing. `fegtbxq` on the same positions was
fine.

Cause: since the block cache ([XqOneAttacker.md](XqOneAttacker.md) §3) an `EgtbFile` kept the data file of each side
it reads **open for good** (`blockFile[2]`), closed only by `removeBuffers()`, which a program that only probes never
calls. MSVC's C runtime allows 512 open streams; after ~255 endgames had been probed on both sides every further open
failed and `readBuf` returned "missing". macOS gives an app 256 descriptors by default and Linux 1,024, so the same
happens there. The one-attacker set alone is 648 files; this set is about 2,200.

Fix (`src/fegtb/fegtbfile.h/.cpp`): at most `EGTB_MAX_OPEN_FILES` = **128** data files are open at once, over all
endgames. `readBuf` puts the file it used first in a global list (`openFiles`, most recently used first); past
the limit it closes the least recently used handles of other files, which are opened again when they next need a
block. A handle is closed only when its side lock (`sdmtx`) can be taken with `try_lock`: the caller already
holds its own side lock, so waiting could deadlock; if every candidate is busy the limit is passed for a while.
`removeBuffers()` removes its own entries. `EgtbFile::setMaxOpenFiles(n)` (at least 2), `getMaxOpenFiles()`,
`getOpenFileCount()`. The only unlocked reader of a block in tiny mode is the generator's verifier
(`EgtbDb::probeByChildren` with `useLock=false`), which runs in `all` mode, where no block file is used.

Checked:

* 915 random positions of 305 endgames, each with the score of every legal move: byte-identical output with the
  limit at 128 and at **2**, and identical to the output before the change.
* 16 threads, 3.2 M random probes over 305 endgames, each compared with the endgame loaded whole: **0 mismatches**,
  and 4 (or 128) files open at the end.

Also found: `EgtbDb::probe` scores the moves in generation order and stops at the first it cannot score, returning
`EGTB_SCORE_MISSING`, but keeps in the list the moves scored before it. A program that shows every move's score must
clear the list when the result is "missing", or a position outside the tables (one that a capture leads into them)
shows some of its moves.


## 4. Tested in MoonRiver and the Banksia tournament manager

* **Position by position**: MoonRiver loaded 527 endgames (all 324 one-attacker endgames and 203 with two
  attackers) and, for 2,108 random positions, showed every move's score and gave an adjudication: **all equal to
  `fegtbxq`**. 165 positions outside the tables showed nothing. Loading 527 endgames took 20 ms.
* **Games**: Pikafish against Fairy-Stockfish, depth 10, with tablebase adjudication, from table positions and from
  "transition" positions (one extra piece for the defending side, so a game reaches a table only by a capture):
  96 games, then 148 games in MoonRiver and the same 148 in the Banksia tournament manager. Every game from a table
  position ended with the table's result (84 of 84, then 100 of 100); every game that captured into a table was
  adjudicated on that move, or ended by mate, stalemate or a material rule there, with the table's result.
* The tablebase index holds positions no game can reach (two uncrossed Pawns of one side on one file: a Pawn only
  changes file after crossing the river); a GUI may refuse them.
