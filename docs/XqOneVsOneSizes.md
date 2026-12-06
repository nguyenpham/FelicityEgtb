# One attacker against one attacker: disk, memory, time (study)

The question: can all xiangqi endgames of one attacker against one attacker (the 1-1 set) be generated on one
computer, what do they need in disk, memory and time, and would keeping only the working side of an endgame in
memory, virtual memory or another memory layout let the largest ones be made?

Machine: Windows PC, Ryzen 9 9950X3D (16 cores / 32 threads), **31 GB RAM**, page file 16 GB. An NVMe SSD (PCIe 5),
**264 GB free**, and a 4 TB SATA HDD (5,400 rpm, SMR). Times are the generator's own "Total time" lines.

**In short.**

1. **Disk is not the problem.** The 666 new endgames of the 1-1 set are 350 G indexes. At the measured 0.08-0.57
   bytes per index (0.28 on average) they will take **about 100 GB, at most 200 GB**. The largest endgame's working
   files add 40 GB. All of it fits the 264 GB free on the SSD. **Generate on the SSD and keep the sub-endgames there.** Never
   probe them from an HDD: an SMR HDD gives about 100 random reads/s, and a big sub-endgame is probed block by
   block. Move finished sets to an HDD afterwards, as the archive.
2. **Memory is not the problem either, for this set.** Today's generator needs 4.5 bytes per index. With 26 GB for it,
   **660 of the 666 fit** on this computer. Only the six 8.95 G endgames (`kraabbkraabb`, `kraabbkcaabb`,
   `kraabbknaabb`, `kcaabbkcaabb`, `kcaabbknaabb`, `knaabbknaabb`) need 40 GB. The "one side in memory" design
   (§3) brings that to 2.25 bytes per index, and all 666 then fit, the largest in 20 GB. Virtual memory is not
   needed, and it would not work (§4).
3. **Time is the problem.** The perpetual check/chase detection is **95% of the generation time** of the both-armed
   endgames: 12,257 of 12,928 s over the 55 measured endgames (1.08 G indexes). Backward generation alone runs at
   1.6 M indexes/s, which would be **2.5 days** for the whole set. With the perpetuation it is 0.083 M/s, **about 7
   weeks**, and longer if the cost grows with size. That is before the endgames that explode, fail verification
   or crash ([PerpetualExplosion.md](PerpetualExplosion.md)), which stop the run anyway.

**The run (§7):** 385 of the 666 were generated and verified (18.3 GB). That is every Pawn pair (Rook, Cannon or
Horse against Pawn, all 81 each), 44 of 45 Horse-Horse, 42 of 45 Pawn-Pawn. The 281 left were almost all
Rook/Cannon/Horse pairs that failed verification, exploded or were too slow with the perpetual search of that time,
as predicted in point 3. It took 15 h, not weeks, and 18 GB, not 100 GB, because the Pawn and Horse pairs are cheap
(§7). Since then the fast perpetual check search and the propagation fix
([PerpetualCheckSearch.md](PerpetualCheckSearch.md)) and codebook cells ([CodebookCells.md](CodebookCells.md),
2.5 bytes per index, which fits the six 8.95 G endgames in 31 GB) answer most of the rest.
**All 666 are now generated and verified (§7.2).**

## 1. The set

`fegtbxq -n 1-1 -subinfo`: 990 endgames. 324 are the one-attacker set ([XqOneAttacker.md](XqOneAttacker.md)). **666 are new, all both-armed: 350.0 G indexes.**

| pair | endgames | | pair | endgames |
|---|---:|---|---|---:|
| `krkr`, `kckc`, `knkn`, `kpkp` (alike) | 45 each | | `krkc`, `krkn`, `krkp`, `kckn`, `kckp`, `knkp` | 81 each |

| size (indexes) | endgames |
|---|---:|
| < 100 M | 357 |
| 100 M - 1 G | 203 |
| 1 - 3 G | 72 |
| 3 - 6 G | 28 (largest 5.47 G: `kraabbkpaabb`, `kcaabbkpaabb`, `knaabbkpaabb`) |
| ≥ 6 G | 6 (8.95 G, listed above) |

A 1-1 endgame's sub-endgames are smaller 1-1 endgames (a defender captured) and one-attacker endgames (an attacker
captured). So **nothing from the 2-0 set is needed**. The 0.4 GB one-attacker set and the 1-1 set itself are the
whole working set.


## 2. Disk

### 2.1 The finished files

Measured on the 60 both-armed 1-1 endgames made by the scan of [PerpetualExplosion.md](PerpetualExplosion.md) (`.w` + `.b` together):

| pair | bytes per index | e.g. |
|---|---:|---|
| Rook vs Cannon | 0.27-0.57 | `krbkcaa` 0.573, `krkcaab` 0.499, `krbbkcb` 0.488 |
| Rook vs Rook | 0.16-0.27 | `kraakraa` 0.274, `krbkrb` 0.162 |
| Cannon vs Cannon | 0.08-0.20 | `kcbkcb` 0.077, `kcaakcaa` 0.196 |
| all 60 (0.71 G indexes) | **0.283** | |

For comparison: the one-attacker set is 0.19 bytes per index, and the two-attacker (2-0) set 0.33. The 1-1 set at
0.28 is **~100 GB**. If everything compressed like Rook vs Cannon (0.57), it would be 200 GB. Horse and Pawn pairs
are nearer the low end, since they are drawish (§7).

### 2.2 While generating

The generator writes the working buffers (`writeTmpFiles`, `*.fexq_tmp` + `*.fexf.tmt`: both sides at 2 bytes plus
the flags, **4.5 bytes per index**) once backward generation ends. It deletes them after saving
(`egtbgendb.cpp`). Peak extra disk = 4.5 × the endgame being made: **40 GB** for an 8.95 G endgame.

### 2.3 Where

| | NVMe SSD | HDD |
|---|---|---|
| free | 264 GB | 2,900 GB |
| 1-1 set (100-200 GB) + working files (40 GB) | fits (140-240 GB) | fits |
| random 4 KB reads | ~1-2 M/s | ~100/s |

**The SSD for generating.** Sub-endgames are probed at random positions, for every capture of every position in the
init pass and again in phase 1 of every ply. An endgame under 120 M indexes is loaded whole (`smart` mode,
`EGTB_SMART_MODE_THRESHOLD`). A bigger one is read block by block (`tiny` mode), and on a miss in the block cache the
block has to be read from disk and decoded. From an HDD that is a seek (~10 ms) per miss. **So: generate into a
folder on the SSD, keep every finished endgame of the set there (they are the next ones' sub-endgames), and stamp the
checksum (`fegtbsum stamp`) when they are done.** The one-attacker set (0.4 GB) is small, and all of it is under the
120 M threshold, so it is loaded whole.


## 3. Memory

### 3.1 What the generator holds now

`EgtbGenFile::createBuffersForGenerating()` allocates **both sides, 2 bytes per index**. `createFlagBuffer()` adds
**half a byte per index**: 4 bits, a "side" flag and a "cap" flag for each side, both sides in the same byte. Total
**4.5 bytes per index**, for the whole run. The 2 bytes become 1 at the end if the values fit ("2 bytes redundant").
That happened for all 845 one-sided endgames made (one and two attackers), but only for 48 of the 81 both-armed
ones made by the scan. The
other 33 stay at 2 bytes "because of perpetual scores": the 1-byte cell has no codes for them (`_cellToScore`, the
`TB_PERPETUAL_*` lines are commented out). So a both-armed endgame cannot be generated in 1-byte mode (`-1`). (Codebook cells, [CodebookCells.md](CodebookCells.md),
solve this differently.)

Sub-endgames come on top: each one under 120 M indexes is held whole at 1 byte per index per side (up to 240 MB
each), plus the shared 64 MB block cache.

### 3.2 The "working side only" code

The old design is still visible in the buffer code. It is not used:

* every side has its own window, `startpos[sd]` … `endpos[sd]` (`EgtbFile`). `getBufScore` reads `pBuf[sd][idx -
  startpos[sd]]`, and `setBufScore` / `setBufCell` **drop writes outside the window** (`egtbgenfile.h`);
* `readFromTmpFile(folder, side, fromIdx, toIdx, buf)` loads any **range** of one side from its temp file and sets
  the window (`egtbgenfile_tmp.cpp`).

Today the window is always the whole endgame, and the ranged reader is only called with `0, size`. So there is
nothing to switch on. It is a starting point.

### 3.3 Why one side is enough for backward generation

`gen_backward_thread(ply, sd, phase)` runs four passes per ply: phase 0 and phase 1, each for side 0 and side 1.

| pass | side `sd` (the one scanned) | side `xside` (the other) |
|---|---|---|
| phase 0 | read **in index order**: positions with the current mate value | **random writes**: their parents (retro moves), and their side/cap flags |
| phase 1 | read in index order (the side flags), **written back at the same index** | **random reads**: the children of each flagged position |

So at any moment, only `xside` is accessed at random. Side `sd` could stay in its temp file on the SSD and be streamed
in windows (read a window, process it, write it back: the window and ranged-read code of §3.2). Resident memory
becomes `xside`'s 2 bytes plus its 2 flag bits: **2.25 bytes per index** instead of 4.5. That is 20.1 GB for an 8.95 G
endgame. The streamed side costs one sequential read and write of 2 bytes × size per pass: 18 GB for the largest
endgame, about 3-5 s on an NVMe SSD, against minutes of computing per pass. The flag buffer has to be split by side
first, since today both sides share a byte.

What does not stream:

* **The mirror writes.** `setBufScore(rcd, idx, …)` also writes the symmetric index `idx2` (`getFlipIdx`,
  `needSymmetryFlip`) of the **same** side, and `idx2` is far away. Inside a window those writes are dropped. They
  have to go into a list and be applied when `idx2`'s window comes, or be recomputed at the end (the mirror holds the
  same value).
* **The perpetuation.** Every both-armed endgame runs it, and its search walks both sides at random. So does the
  verification. With today's DFS, **both sides must be resident for that phase**, which puts the peak back at 4.5
  bytes per index. Only after a redesign can it work on less: S1 of [PerpetualStudy.md](PerpetualStudy.md) needs per
  side only "unset", "won" and "lost" bits plus its own two pattern bitmaps, about 1 byte per index for both sides,
  with the scores of known positions read from the temp files in index order.
* **The verification** probes children of both sides. It can verify one side at a time, holding the other side
  whole (2 bytes per index) and streaming the one being checked: that is `-vbyside` ([Generation.md](Generation.md)).

### 3.4 How many endgames each layout allows

RAM for the generator: 12 GB (what a 16 GB computer can spare) and 26 GB (a 31 GB computer, less the system and the
sub-endgame caches).

| layout | bytes per index | fit in 12 GB | fit in 26 GB |
|---|---:|---:|---:|
| **today**: both sides, 2 bytes + flags | 4.5 | 626 (166 G indexes) | **660** (296 G); 6 left (53.7 G) |
| both sides, 1 byte + flags (codebook cells, [CodebookCells.md](CodebookCells.md)) | 2.5 | 648 | 666 |
| **one side resident**, 2 bytes + its flags (§3.3; perpetuation redesigned) | 2.25 | 657 | **666** |
| one side resident, 1 byte | 1.25 | 666 | 666 |

So on a 31 GB computer 4.5 bytes per index already reaches 660 of 666, and 2.5 or 2.25 reach all of them. On a
16 GB machine the one-side layout takes it from 626 to 657.

The **2-0 set** has the same layout question with no perpetuation (one side is unarmed). There the one-side
layout works without any redesign. Of its 289 endgames not made yet, 283 fit 4.5 bytes per index in 26 GB. With 2.25 bytes per index all 289 fit:
20.1 GB for the 8.95 G ones.


## 4. Virtual memory

The commit limit is 31 + 16 = 47 GB, so allocating 40 GB for an 8.95 G endgame would succeed. About 14 GB of it would
then live in the page file. **It would thrash.** The random side's accesses go all over the array (a retro move of
the piece that is high in the index order jumps by millions of indexes). With a third of the array out of RAM, about
a third of those accesses fault. A Windows page fault served from NVMe costs about 10-50 µs, against ~0.1 µs for a
RAM access. One pass makes on the order of 10^10 random accesses for an endgame of this size. Even with all 32
threads faulting in parallel, that is around an hour per pass, and an endgame has 2 × (its longest mate) passes,
a few hundred. **Weeks per endgame.** *(An estimate from those per-access costs, not a measurement.)*

The same applies to `mmap` / `MapViewOfFile` of the temp files. What makes disk usable is **order**: §3.3 streams
the side that is read in order and keeps the random side in RAM. That gives the memory saving without the faults.

Other ways, for later sets that are much bigger (the 2-1 set: 4,230 endgames, 83 T indexes, largest 805 G):

* **Split by a slow index component.** Order the index so that one piece's square is the top digit; moves of the
  other pieces then stay within one slice. Process slice by slice, and exchange only the moves of the top piece
  between slices (out-of-core retrograde analysis, as Wu and Beal did for xiangqi in 2001 with 1 GB machines).
* **Bit-based passes.** Won / lost / unknown at 2 bits per index per side. Write each ply's newly decided positions
  to disk as a list, and assemble the DTM values in one sequential pass at the end: about 0.6 bytes per index
  resident.
* **Keep the big sub-endgames whole.** Use RAM left over after the main buffers to load sub-endgames over 120 M
  whole, instead of in `tiny` mode. A capture into a 5.14 G sub-endgame then costs a memory read, not a block
  decode. Done: `-subram` ([MultiThread.md](MultiThread.md) §3).


## 5. Time

Generator-measured, the 55 endgames of 5 M indexes or more that the scan made (1.08 G indexes, 24 cores, the
perpetual search of that time):

| | seconds | rate |
|---|---:|---:|
| all | 12,928 | 0.083 M indexes/s |
| of which perpetuation | 12,257 (95%) | |
| backward generation only | 671 | 1.6 M indexes/s |

Perpetuation per pair (the slow cases): Cannon vs Cannon 360-1,036 s for 11-51 M (`kcaakcaa` 22 M: 1,029 s), Rook vs
Rook 206-759 s for 7-51 M (`krckr` 33 M: 713 s), Rook vs Cannon 0-511 s (`kraakcaa` 22 M: 511 s, `krbbkcb` 51 M: 13 s).
The node counts of these searches are not large (`kraakcaa`: 107 M nodes per lap, largest start 1,068). The time
goes into the cost per node, about 17,000 nodes/s per thread here (214 M nodes, 511 s, 24 threads), against the
~300,000 nodes/s of the check search measured in the study. That is R4 of [PerpetualStudy.md](PerpetualStudy.md): `XqChaseJudge::addBoard` rebuilds the chase lists from
the start of the path on every node.

Extrapolated to the 350 G indexes of the set: backward only, **~61 hours**. With the current perpetuation, **~49
days**, if the rate of the small endgames holds. It may not: the perpetuation cost grows with the number of
undecided positions, and with the defenders.


## 6. Recommendations

1. Fix the perpetuation first: S1 (Fang's fixed point) of [PerpetualStudy.md](PerpetualStudy.md), or at least S2d
   (chase judge O(1) per node). It is 95% of the time, and the cause of every explosion, verification failure and
   crash of [PerpetualExplosion.md](PerpetualExplosion.md). (Done since: the fast check search of
   [PerpetualCheckSearch.md](PerpetualCheckSearch.md).)
2. Generate into a folder on an SSD, in the generator's order (`-n 1-1 -subinfo`). Keep everything there until the
   set is done.
3. With 4.5 bytes per index, all but the six 8.95 G endgames. For those six, 2.5 bytes per index (codebook cells)
   or the one-side layout of §3.3.
4. Not virtual memory.
5. For long runs, take timings from the generator's own "Total time" lines, not the wall clock.


## 7. The run

An endgame that fails verification is not saved, and everything built on it cannot be made: those go to a fail
list. The run generated every 1-1 endgame in the generator's order, smallest first, with `-v`, a node limit for the
perpetual search, and at most 6 h per endgame.

### 7.1 Result

All 666 both-armed endgames are accounted for:

| | endgames | indexes | |
|---|---:|---:|---|
| **good**: generated and verified | **385** | 123.5 G | 18.31 GB, 1,155 files (`.w.fexq`, `.b.fexq`, `.txt`), checksum-stamped |
| fail list: failed `-v` | 58 | | 49 Rook/Cannon of [PerpetualExplosion.md](PerpetualExplosion.md) §3.3, 5 of its "slow" ones made later as sub-endgames (§3.2 there), `krkna`, `krknb`, `krakn`, `krbkn` |
| fail list: a sub-endgame failed | 160 | | |
| explodes (rc 3) | 2 | | `kcakn` (1.6 M, in 4 s!), `kcknaabb` (57.1 M) |
| blocked by an explosion | 54 | | 52 by `kcakn`, 2 by `kcknaabb`: most of Cannon against Horse |
| cut off (1 h in the scan, 6 h here) | 3 | | `kraabbkc`, `kcbbkcbb` (scan), `kpabbkpabb` (1.12 G, 6 h) |
| blocked by a cut-off one | 2 | | `kpaabbkpabb`, `kpaabbkpaabb`, both by `kpabbkpabb` |
| too big for 31 GB | 2 | 17.9 G | `knaabbknaabb`, `kcaabbknaabb` (8.95 G); the other four 8.95 G ones are on the fail list |
| fail + not generated, in all | 281 | 226.5 G | |

The other explosions and slow endgames of the scan are on the fail list too (a sub-endgame of theirs failed), so
they are counted there.

By pair (good / of the pair):

| pair | good | | pair | good |
|---|---:|---|---|---:|
| Rook-Pawn | **81 / 81** | | Horse-Horse | 44 / 45 (not `knaabbknaabb`, too big) |
| Cannon-Pawn | **81 / 81** | | Pawn-Pawn | 42 / 45 (not `kpabbkpabb` and its two parents) |
| Horse-Pawn | **81 / 81** | | Cannon-Horse | 24 / 81 (`kcakn` explodes) |
| Rook-Cannon | 16 / 81 | | Cannon-Cannon | 9 / 45 |
| Rook-Rook | 6 / 45 | | Rook-Horse | 1 / 81 (only `krkn`) |

So every endgame **with a Pawn** on one side and Rook, Cannon or Horse on the other is complete, with every
Advisor/Elephant combination. What is missing is the perpetual-heavy pairs, where the detector of that time was wrong (V), never
ended (E) or was too slow.

**Disk.** 18.31 GB for 123.5 G indexes: **0.148 bytes per index**, half the 0.28 measured on Rook/Cannon (§2.1),
because the new pairs are drawish:

| pair | bytes/index | | pair | bytes/index |
|---|---:|---|---|---:|
| Rook-Cannon | 0.461 | | Horse-Horse | 0.080 |
| Rook-Pawn | 0.425 | | Cannon-Horse | 0.082 |
| Rook-Rook | 0.179 | | Horse-Pawn, Pawn-Pawn | 0.038 |
| Cannon-Cannon | 0.081 | | Cannon-Pawn | 0.053 |

**Time.** The 347 endgames this run generated (122.7 G indexes): **53,970 s, 15.0 h** in all, with
verification, so 2.3 M indexes/s, against the 0.083 M/s of the Rook/Cannon scan (§5). Horse and Pawn pairs have
little perpetuation: Cannon-Pawn and Horse-Pawn 5.4 M/s, Rook-Pawn 2.8 M/s, Pawn-Pawn 2.6 M/s, Horse-Horse 0.87 M/s
(the slowest: `knaabbknabb`, 5.14 G, 3 h 05 min, the longest single run).

### 7.2 All 666

The endgames the first run could not make were generated again with the fast perpetual check search and the fixes
of [PerpetualCheckSearch.md](PerpetualCheckSearch.md) §8 (the biggest with codebook cells and their overflow table,
[CodebookCells.md](CodebookCells.md)). Then **every** 1-1 endgame was verified again with `fegtbxq -v`, smallest
first: **666 of 666 pass**, 350.0 G indexes a side, 7.6 h of verification in all (663 loaded whole, the three
8.95 G ones one side at a time).

| | |
|---|---:|
| endgames | 666, all verified |
| indexes a side | 350,011,645,400 |
| legal positions (both sides) | 435,196,327,976 |
| full set | 1,332 `.fexq` files, 99.49 GB (`.w` 54.70, `.b` 44.79) |
| one-side cut (`.w` with rebuild exceptions, [RebuildExceptions.md](RebuildExceptions.md)) | 20.50 GB, 20.6 % |
| biggest endgame | `kraabbknaabb`, 5.56 GB full, 1.24 GB cut |
| endgames with perpetual check or chase positions | 235 (53.8 M positions in the cycles; 660 M in a cycle or on a line toward one, in 253 endgames) |
| longest mate, White / Black to move | 233 moves (`kraabbkcabb`) / 87 (`kraabbkraab`) |

All endgames with perpetual values have a Rook or Cannon against a Rook, Cannon or Horse; the Pawn pairs and
Horse-Horse have none.

**Not proven exact at some starts.** 15 endgames were made with `-perpskip` (PerpetualCheckSearch.md §8.3): 2,224
check-search starts passed the node or memory limit and were left out. The verifier cannot see a missing perpetual
(both sides of it are consistent), so these endgames are exact except possibly at the positions those starts would
have given a perpetual-check value:

| endgame | skipped starts | | endgame | skipped starts |
|---|---:|---|---|---:|
| `krabbkcabb` | 513 | | `kraaknaabb` | 38 |
| `kraabkcabb` | 411 | | `krbbknabb` | 34 |
| `krabbknabb` | 376 | | `krbknaabb` | 33 |
| `kraabbknabb` | 371 | | `krabknabb` | 10 |
| `kraabbkcabb` | 279 | | `krbknabb` | 6 |
| `kraabknabb` | 60 | | `kraknaabb` | 2 |
| `kraabbknaabb` | 50 | | `kraabbkcaab` | 2 |
| `kraabknaabb` | 39 | | | |
