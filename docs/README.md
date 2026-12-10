# Felicity EGTB documentation

Start with [WhatsNew.md](WhatsNew.md) for what changed since the 2024 version, and [Build.md](Build.md) to build.

## Using it

| Page | What it is |
|---|---|
| [WhatsNew.md](WhatsNew.md) | what is new since the 2024 version |
| [WhyFelicity.md](WhyFelicity.md) | **why not, and why, Felicity EGTB**: Syzygy is smaller and faster; DTM gives the shortest mate where DTZ lines wander (examples with board pictures); smaller and faster than Gaviota/Nalimov; where to download |
| [Build.md](Build.md) | how to build (CMake, options), using only the prober in another program, build results |
| [Files.md](Files.md) | the source tree, endgame names and the data files |
| [Generation.md](Generation.md) | how endgames are generated and verified, memory for sub-endgames, `-vbyside` |
| [Checksum.md](Checksum.md) | **a 128-bit checksum in the header of every file**, like Syzygy's: format, `fegtbsum stamp/verify/show` |
| [OneSideCut.md](OneSideCut.md) | the prober reads a **one-side cut** set (one file per endgame, the other side rebuilt by a one-ply search) with the same code as a full set; 0 mismatches |
| [RebuildExceptions.md](RebuildExceptions.md) | the **xiangqi one-side cut made exact**: positions one ply cannot rebuild (inside perpetual cycles) listed in a small table at the end of the kept file; the 1-1 cut is 20.6 % of the full set, 0 mismatches |
| [Core.md](Core.md) | the board code `src/base`, `src/chess`, `src/xq`: what it is, what was kept and removed, the rules for changing it |

## Index spaces

| Page | What it is |
|---|---|
| [BoardIndex.md](BoardIndex.md), [ChessIndex.md](ChessIndex.md), [XiangqiIndex.md](XiangqiIndex.md) | the position index spaces |
| [NaiveIndex.md](NaiveIndex.md) | the plain 64^5 index (every piece 0-63, no symmetry) on 10 random 5-men endgames: 3.9-4.9x bigger at every block size, because compression cannot find the symmetric copies; piece order is worth 30-50% (defending side first is best) |

## Chess

| Page | What it is |
|---|---|
| [EnPassant.md](EnPassant.md) | en passant in the generator, the verifier and the prober: `kpkp` and the five 5-men endgames with pawns on both sides agree with Syzygy on every position compared |
| [KeySpeed.md](KeySpeed.md) | the index/key computation and the file lookup made 7-10x faster: a probe whose data is in memory costs 108-135 ns instead of 0.8-1.3 µs; same keys, no data change |
| [CompressionSummary.md](CompressionSummary.md) | **one table**: every compression method tried on the whole 145-endgame set, its size and its probe latency, with the bottom line |

## Xiangqi

| Page | What it is |
|---|---|
| [XqOneAttacker.md](XqOneAttacker.md) | the 324 endgames with one attacker: how they were generated, sizes, timings, probe speed, the block cache |
| [XqTwoAttackers.md](XqTwoAttackers.md) | **two attackers on one side** (1,134 endgames, 321 G indexes; 30 too big for 16 GB); the prober's open-file limit; tests in MoonRiver and the Banksia tournament manager |
| [XqOneVsOneSizes.md](XqOneVsOneSizes.md) | **one attacker against one attacker: disk, memory, time** (study and run): 666 new endgames, 350 G indexes; all 666 generated and verified, 99.5 GB |
| [PerpetualStudy.md](PerpetualStudy.md) | **why the perpetual check/chase detector gets stuck and what to try**: `krkcn` lap 1 never finishes, the cause, and the fixed point of Fang 2005 / hgm / xiangqitb |
| [PerpetualExplosion.md](PerpetualExplosion.md) | **which both-armed endgames the perpetual detector could not finish**: a node-limit probe (`-perplimit N`), explosions, verifier failures and crashes, each with a position |
| [PerpetualCheckSearch.md](PerpetualCheckSearch.md) | **the fast perpetual-check search**: positions instead of lines, memos, attractor; the propagation and verifier fixes; memory limits; `-perpskip`; all options |
| [BestLine.md](BestLine.md) | the best line of a perpetual position under the 60-move rule (`-bestline`) |
| [CodebookCells.md](CodebookCells.md) | **codebook cells** (`-cb`): 2.5 bytes per index while generating instead of 4.5, with an overflow table; same files |
| [SpeedUp.md](SpeedUp.md) | the generator, verifier and prober made faster with the files unchanged: direct-table keys, no allocations in the chase search, GCC + PGO; `krkcc` 2.34x less CPU |
| [MultiThread.md](MultiThread.md) | **all 32 threads busy**: the >2 GB read/write hang, big sub-endgames held whole, dynamic thread ranges, a pooled LZMA compressor, every serial pass made parallel; files byte-identical; `knaakpaabb` 75 -> 24 s |
