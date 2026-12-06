# Felicity EGTB - Generation and probe code for chess, Xiangqi and Jieqi


Overview
========

Felicity EGTB (Endgame database/tablebase) is an open source for generating and probing EGTB. All code is written in C++ (using the standard C++20 library). It supports some chess variants: chess, Xiangqi, and Jieqi.

From testing, EGTB doesn't help chess engines much, in terms of strength/Elo gaining. 6 men-Syzygy EGTB can help Stockfish to gain smaller than 13 Elo. However, we believe EGTB can help much more for Xiangqi/Jieqi engines because the endgames of those chess variants are much more complicated, with a lot of exceptions/tricky wins, which are much harder for humans/programs to learn. However, we don't have real statistics. We need to build some good EGTB first before measuring.

This project focuses on Xiangqi and Jieqi. But we support chess too, for testing, learning and comparing.

The name Felicity is inspired by the song Felicità by Al Bano & Romina Power.


Why use Felicity tablebases
===========================

Felicity stores **DTM** (distance to mate): for every position it knows how many moves the winner needs to mate
against the best defence. A program that follows it plays the **shortest way to checkmate**, move by move, and the
loser resists as long as possible. These are the lines a human wants to see: short, direct, often beautiful,
with every move meaning something.

Syzygy, the tablebase used by most chess engines, stores **WDL + DTZ50** instead (win/draw/loss, and the distance
to the next capture or pawn move, under the 50-move rule). DTZ is excellent for an engine: it is tiny, fast, and it
guarantees the win within the 50-move rule. But it does not try to mate. A DTZ line pushes a pawn or makes a capture
as soon as possible, then starts counting again, so it often wanders: the king walks around, a pawn is promoted at
the first chance even when a quicker mate is on the board, and the game ends many moves later than it should. That
makes DTZ lines long, ugly and confusing for studying an endgame, and they do not answer the question a player asks:
"how do I win this, and how quickly?"

An example, `8/8/8/1p6/5P2/8/2k2PK1/8 w - - 0 1` (White: Kg2, pawns f2, f4; Black: Kc2, pawn b5). Both sides
promote. In both lines below Black defends as long as possible (by DTM); only White's choice of moves differs.

* **Felicity (DTM), mate in 19.** The new black queen is lost at once to a skewer, and the second pawn queens:

  1.f5 b4 2.f6 b3 3.f7 b2 4.f8=Q b1=Q **5.Qf5+ Kb2 6.Qxb1+** Kxb1 7.f4 Kc2 8.Kf3 Kd3 9.f5 Kd4 10.f6 Ke5 11.f7 Ke6
  12.f8=Q Kd7 13.Qh6 Ke7 14.Qc6 Kf8 15.Qd7 Kg8 16.Kg4 Kh8 17.Kh5 Kg8 18.Kg6 Kh8 19.Qe8#

* **Following Syzygy (DTZ), mate in 81.** At move 5 White pushes the pawn (a pawn move resets the DTZ counter) and
  misses the skewer. Then more than 50 moves of queen checks follow, the pawn underpromotes to a rook (61.f8=R), the queens
  are traded, and the rook mates at move 81.

  <details><summary>The whole DTZ line</summary>

  1.f5 b4 2.f6 b3 3.f7 b2 4.f8=Q b1=Q 5.f4 Qb7+ 6.Kg3 Qb6 7.Qf5+ Kc1 8.Qc8+ Kb1 9.f5 Qg1+ 10.Kh4 Qh2+ 11.Kg5 Qg3+
  12.Kh6 Qh4+ 13.Kg7 Qg5+ 14.Kf7 Qh5+ 15.Ke7 Qh7+ 16.Kd6 Qh2+ 17.Kd7 Qd2+ 18.Ke8 Qe2+ 19.Qe6 Qb5+ 20.Kf8 Qb8+
  21.Qe8 Qd6+ 22.Qe7 Qb8+ 23.Kf7 Qb3+ 24.Kg6 Qd3 25.Qb4+ Kc2 26.Qf4 Kb1 27.Kg7 Qd7+ 28.Kh6 Qe7 29.f6 Qf8+ 30.Kh5
  Qf7+ 31.Kg4 Qg6+ 32.Qg5 Qe4+ 33.Kh5 Qh7+ 34.Qh6 Qf5+ 35.Kh4 Kb2 36.Qd2+ Kb1 37.Qg5 Qd3 38.Qg1+ Kb2 39.Qb6+ Ka1
  40.Qa7+ Kb2 41.f7 Qe4+ 42.Kg5 Qe5+ 43.Kg6 Qg3+ 44.Kf6 Qd6+ 45.Kg7 Qe5+ 46.Kf8 Qh8+ 47.Ke7 Qh4+ 48.Ke8 Qh5 49.Qa6
  Qe5+ 50.Kd7 Qf5+ 51.Ke7 Qe4+ 52.Kf6 Qd4+ 53.Kg6 Qg4+ 54.Kh7 Qd7 55.Kg7 Qc7 56.Kg8 Qg3+ 57.Kh7 Qc7 58.Qg6 Ka3
  59.Qd3+ Ka4 60.Kg8 Qc6 61.f8=R Qe6+ 62.Kg7 Qg4+ 63.Kf6 Qf4+ 64.Qf5 Qh4+ 65.Kg6 Qg3+ 66.Kh5 Qh2+ 67.Kg5 Qg3+
  68.Qg4+ Qxg4+ 69.Kxg4 Kb5 70.Rc8 Kb6 71.Kf5 Kb7 72.Rc5 Kb6 73.Re5 Kc7 74.Ke6 Kc6 75.Ke7 Kc7 76.Re6 Kc8 77.Kd6 Kb7
  78.Kd7 Kb8 79.Kc6 Ka8 80.Kb6 Kb8 81.Re8#

  </details>

This is not a rare case. In 138 random won positions of nine 4-5 men endgames (White to move, mate in 16 or more, Black always defending by DTM),
the DTZ line was longer in 102 (74 %), and never shorter:

| endgame | positions | DTM line, moves (mean) | DTZ line, moves (mean) |
|---|---:|---:|---:|
| `kbbkn` | 15 | 25.8 | 26.7 |
| `kbpkn` | 15 | 18.9 | 23.3 |
| `kppkp` | 15 | 23.8 | 35.1 |
| `kqkr` | 15 | 26.6 | 27.8 |
| `kqpkq` | 15 | 42.9 | 52.2 |
| `kqpkr` | 15 | 17.4 | 24.6 |
| `krbkr` | 15 | 30.2 | 30.8 |
| `krpkb` | 15 | 19.0 | 25.2 |
| `krpkr` | 18 | 24.7 | 29.1 |
| all | 138 | 25.5 | 30.5 |

The winner of the DTZ line plays as a program that follows Syzygy does: a winning capture or pawn move first, else
the move to the smallest DTZ. The longest gaps are in pawn endgames, where DTZ keeps choosing pawn moves (19 against
81 moves above).

So Felicity is the tablebase to use when the line itself matters: in a GUI for analysis and training, for
teaching and studying endgames, for adjudicating and annotating games with "mate in N", and for checking the
endgame knowledge of engines and humans.

Restart
=======

April 2024: restart the project. Plan to rewrite all. Support chess, Xiangqi, Jieqi


Progress reports
================
It is not a ready-to-use EGTB but a work in progress for studying/researching. It is not stuck immediately to specific things such as metrics, board presentations, algorithms for compressing, or backward/forward generators. Instead, it tries testing as much as possible with multiple options to find the best ones. Not every attempt/work is successful. The project creates reports on some forums to report all attempts, works and results.


Info
====
All info will be updated in this repository and forum:

https://banksiagui.com/forums/viewforum.php?f=20


Attempts
========
Attempts 1-7: Test speeds of some basic functions move generator, make, takaback, incheck and compare with Stockfish family.

Concluded for current mailbox board representation:
- simple: all code is short, clear, easy to understand and maintenance
- easy to support different chess variants, from small to huge boards
- fast (for basic functions such as in/out, move generators, make, takeback, incheck...) enough for chess, be faster than ones with bitboards for huge board

Attempt 8: We compare the access speeds of some arrays in memory:
- created some huge arrays in memory (about 7 GB) using 3 ways: malloc, std::vector and std::array
- create random values and set them to random locations in those arrays
- measure time
Conclusion: their speeds are quite similar. We can use any of them.

Attempt 9: Position indexes work for both Chess and Xiangqi/Jieqi.

Attempt 10: Calculate position indexes for Xiangqi/Jieqi.

Attempt 11: Calculate 5-men Index space for chess.

Attempt 12: Generating all 5-men endgames for chess, using the forward method. Total time: 3 days 15 hours (generating time only). Total size: 8.88 GB, endgames: 145, files: 190. Hardware: AMD Ryzen 7 1700 8-Core 16 threads, 16 GB RAM, ran with 12 threads and took about 85% of the computer's power.

Attempt 13: Generate all 5-men endgames for chess using the backward method. Total time: 21 hours (generating time only), 4 times faster than Attempt 12.

Attempt 14: Improve the speed of generating all 5-man endgames for chess with the backward method. Total time: 17 hours (generating time only), 5 times faster than Attempt 12.

Attempt 15: Calculate index spaces for more men for chess. Some code has been added to make sure the generator can generate 7 men and get information to 9-man. Some variants (unsigned 64-bit) starts being overflowed when working with 10 and 11 men.

Attempt 16: Store whole board data in Hist record when making a move, thus the takeback function could be simplified by copying back the stored board. Chess perft 5 took 523 ms, 161% longer (slower) than Attempt 7. The code is in the branch "wholeboardinhist".

Attempt 17: Use the table move generator. It could speed up Perft to 10%. If using table move data for incheck function, the speed up is about 5% (slower). The result is good but not enough to use immediately. The code is in the branch "tablemovegen".

Attempt 18: Create a test EPD file from all existent endgames. The test file will be used to verify the correctness of an EGTB later.

Attempt 19: more compact for chess index space. For 5 men chess EGTB, the index space sank about 13%. The size becomes 7.5 GB, a 15.5% reduction (compared with the previous size of 8.88 GB). However, the time to generate is about 29% longer (22 hours vs 17 hours). We are still not clear yet why/where the speed was lost.

Attempt 20: Xiangqi generator has been added. It can generate endgames with a side has up to 2 attackers and one side has no attacker (armless). E.g., kraabkaabb, kcnaabbkaabb, kcpakaab.

Status
======

Version 1.0. The generator, the verifier and the prober work for chess and Xiangqi. Files written by the 2024 version can still be read. What changed since then: [docs/WhatsNew.md](docs/WhatsNew.md).

- Chess: it generates and verifies all 145 endgames of 3-5 men, en passant included. 6-man is possible but not verified yet
- Xiangqi: it generates endgames when one side is armless and the other side has 1 or 2 attackers, and all 666 endgames with one attacker on each side; the prober reads one-side cut sets (about a fifth of the full size), exact for xiangqi too; some bigger endgames with attackers on both sides are still too slow for the perpetual check/chase search
- Jieqi: no code yet


Chess 3-5 men: Felicity, Syzygy and Gaviota
===========================================

The same 145 endgames of 3-5 men in the three formats:

| | Syzygy | Gaviota | Felicity |
|---|---|---|---|
| metric | WDL + DTZ50 | DTM | DTM |
| shows the shortest mate | no | yes | yes |
| size on disk | WDL 396 MB + DTZ 588 MB = **0.98 GB** | **7.03 GB** | **8.12 GB** both sides; **3.55 GB** one-side cut; **2.78 GB** cut as published (below) |
| probe, block not yet decoded | WDL **0.5-1 µs**, DTZ **1-6 µs** | **~200 µs** | **~45 µs** |
| probe, block already decoded | (memory-mapped, as above) | | **0.1-0.3 µs** |

How the probe times were measured: one thread, 20,000 uniformly random positions per endgame (ten endgames from
`knk` to `kqrpk`), the files already in the operating system's cache, so the time is the decoding and the lookup,
not the disk. Syzygy probed by Fathom, Gaviota by libgtb 0.4.5 with a 32 MB cache, Felicity by its own prober with
the default 1 MB block cache. AMD Ryzen 7 1700, 16 GB, Windows 10. The last row (Felicity with the block already in
memory) is the cost of computing the index plus a memory read, 108-135 ns when the board is in the CPU cache.

What the table says:

* **Syzygy is in another class for size and speed**, because it stores much less: win/draw/loss, and only the
  distance to the next capture or pawn move, for one side to move in the DTZ files. It is the right choice inside
  an engine's search. It cannot give the shortest mate.
* **Gaviota and Felicity store the same thing** (DTM, both sides to move) and their sizes are close. Felicity
  probes about **4.5 times faster**: both use LZMA, but Gaviota decodes a block of 16,384 cells on every cache
  miss, Felicity a block of 4,096 bytes.
* **The one-side cut** keeps only the White-to-move files (44 % of the full set) and gives exactly the same values:
  a Black-to-move position is rebuilt from its children, about 20 times slower than a direct probe, still fast
  enough for a GUI or for adjudication. The published set is the cut repacked with a better piece order per
  endgame: 2.78 GB.

Details: [docs/CompressionSummary.md](docs/CompressionSummary.md), [docs/KeySpeed.md](docs/KeySpeed.md),
[docs/OneSideCut.md](docs/OneSideCut.md).


Chess tablebases to download
============================

The chess 3-5 men set (145 endgames, DTM, one-side cut, 2.78 GB) is published as the release
[`felicity-chess5men`](https://github.com/nguyenpham/BanksiaChessHub/releases/tag/felicity-chess5men) of
<https://github.com/nguyenpham/BanksiaChessHub>, free under the MIT license:

| file | what | endgames | size |
|---|---|---:|---:|
| `felicity-chess-3-4men.zip` | all 3 and 4 men | 35 | 12.8 MB |
| `felicity-chess-5men-part1.zip` | 5 men: one piece against two, three pieces against a bare king | 55 | 1.03 GB |
| `felicity-chess-5men-part2.zip` | 5 men: two pieces against one | 55 | 1.73 GB |

A 5-men part needs the 3-4 men. All zips unpack into the same folder `felicity-chess/`; point the program at that
folder. `SHA256SUMS.txt` lists the zips and every file inside them, and every file also carries its own checksum
(`fegtbsum verify FOLDER`). The Banksia GUI downloads and uses them directly (*Tools › Download › Felicity*).

These files need the prober of version 1.0 (`src/fegtb` of this repository); the 2024 prober refuses them.


Xiangqi tablebases to download
==============================

As far as we know, these are the **only xiangqi endgame tablebases that anyone can download** and use: other
xiangqi tablebases have stayed private or inside closed programs. Xiangqi is also much harder than chess for a
tablebase: perpetual check and perpetual chase lose, so a value depends on the whole cycle of moves, not only on
the children of a position. Felicity handles these rules, and its tables give the exact result, including the
positions won because the other side is not allowed to check or chase forever.

They are published as one-side cut sets (exact for both sides, as for chess) in the releases of
<https://github.com/nguyenpham/MoonRiverChineseChessHub/releases>, free under the MIT license:

| release | endgames | size (cut) |
|---|---|---:|
| `felicity-xq-1-0` | one attacker (a Rook, Cannon, Horse or Pawn) against Advisors and Elephants: 324 | 55.9 MB |
| `felicity-xq-1-1` | one attacker on each side: 666 | 20.5 GB |
| `felicity-xq-2-0` | two attackers on one side: 810 more | 25.3 GB |

About 46 GB in all. The MoonRiver GUI downloads and uses them directly (*Tools › Download › Felicity*), and the
Banksia tournament manager uses them to adjudicate games. Any program can probe them with the code in `src/fegtb`.
Details: [docs/XqOneAttacker.md](docs/XqOneAttacker.md), [docs/XqTwoAttackers.md](docs/XqTwoAttackers.md),
[docs/XqOneVsOneSizes.md](docs/XqOneVsOneSizes.md).


Building
========

```sh
cmake -S . -B build
cmake --build build -j
build/bin/fegtb -h       # chess
build/bin/fegtbxq -h     # Xiangqi
```

Details and options: [docs/Build.md](docs/Build.md).
All documentation: [docs/README.md](docs/README.md).
What's new since the 2024 version: [docs/WhatsNew.md](docs/WhatsNew.md).


Code shared with Banksia
========================

The board code (`src/base`, `src/chess`, `src/xq`) is a simplified version of the board code of the Banksia tournament manager (hash keys, locks, notations and other features an endgame generator doesn't need are removed), so the probing code in `src/fegtb` compiles unchanged in Banksia, Banksia GUI and MoonRiver. See [docs/Core.md](docs/Core.md).


Terms of use
============

Our code and data (endgame files) are released under the liberal [MIT license](LICENSE), so basically you can use it with almost no restrictions. The LZMA code in `src/3rdparty/lzma` is the public-domain LZMA SDK.


Credits
=======

Felicity Egtb was written by Nguyen Hong Pham (github@nguyenpham).


