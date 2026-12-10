# Felicity EGTB: why not, and why

Felicity EGTB is an endgame tablebase that stores the exact **distance to mate (DTM)** for both sides to move, for
chess (3-5 men) and for xiangqi. This page gives the honest case against it first, then the case for it, with the
numbers we measured and five worked examples.

---

# Part 1. Why not Felicity EGTB

## 1.1 Syzygy is the gold standard, and it is smaller and faster

Syzygy is the tablebase of computer chess: every strong engine, GUI and tournament manager reads it. On the chess
3-5 men set it is in another class for size and speed:

| 145 endgames, 3-5 men | Syzygy | Felicity | ratio |
|---|---|---|---:|
| what a cell stores | WDL (5 values) + DTZ50, DTZ only for one side | DTM, both sides | |
| size | 0.98 GB (WDL 0.40 GB + DTZ 0.59 GB) | 8.12 GB full as generated, 6.77 GB full optimised, 2.78 GB one-side cut set | 2.8-8.3x |
| one probe, block not yet decoded | 0.5-1 µs (WDL), 1-6 µs (DTZ) | about 45 µs | 45-90x |

(Ryzen 7 1700, one thread, files in the OS cache.)

## 1.2 We tried to close the gap, and could not

A lot of work went into making Felicity's files as small and fast as Syzygy's. Each attempt was measured on the real
files and verified cell by cell:

| attempt | result |
|---|---|
| smaller and larger blocks, zstd instead of LZMA | same size and 3.6x faster (zstd-19, 4K blocks), or -11 % and 1.6x faster (16K blocks) |
| **a Syzygy-style split: a WDL file + a DTM file** | 1.4-2.6x smaller on samples, but on the whole set never smaller than one combined stream |
| Syzygy's own coder (pair symbols + canonical Huffman + 64-byte fixed-output blocks) | 1.6x **larger** than LZMA on this data |
| our own entropy coder, neighbour prediction, PPMd, bzip2, brotli, delta coding, interleaving the sides | all behind LZMA |
| piece order chosen per endgame, illegal cells as don't-cares | -22 % |
| the **one-side cut**: keep White to move only, rebuild Black to move by a one-ply search | -56 %, exact |
| huge archive blocks (LZMA, 64M cells) + cut | 1.88 GB, the smallest exact DTM set, but no random access |
| a faster index | 7-10x faster key, 108-135 ns per probe from memory |

The gap shrank from 8.3x to 2.8x in size, but it cannot close, because the two tables do not store the same thing.
**A Felicity cell holds more information than a Syzygy cell.** Felicity stores the exact distance to mate for both
sides to move; Syzygy stores whether the position is won, and only for one side how far it is to the next capture or
pawn move. When we split our own data the same way, the win/draw/loss part alone came to **0.89x of Syzygy's WDL**
(354 MB against 396 MB), so the technique is not what is missing: the win/draw/loss is only about 8 % of Felicity's
information, the distances are the other 92 %. Syzygy is small because it does not keep them.

## 1.3 Other limits

* **DTM ignores the 50-move rule.** A few DTM wins are draws under it (Syzygy's "cursed wins"). Syzygy's DTZ50 knows
  them; with Felicity a program must check the rule itself (see §2.5 for how adjudication does it safely).
* **The cut set's rebuilt side is slower.** In the 2.78 GB set only White to move is stored; a Black-to-move probe is
  rebuilt by a one-ply search and costs about 286 µs instead of about 32 µs (Apple M1 Pro).
* **Inside an engine, Syzygy is the right choice.** If a tablebase is wanted in an engine's search, Syzygy's size and
  speed win, and its DTZ50 is exactly what an engine needs to convert under the 50-move rule.

---

# Part 2. Why Felicity EGTB

## 2.1 Tablebases no longer make engines stronger

Today a strong engine with an NNUE evaluation plays 5-men endgames almost perfectly without any tablebase; Syzygy
6-men gives a top chess engine only a few Elo. We measured the same in xiangqi, where we expected tablebases to matter
more:

* 4,000 games of a strong NNUE xiangqi engine with Felicity's xiangqi tables against the same engine without them:
  **+0.3 Elo**, 95 % [−1.8, +2.3].
* Played out without tables, two strong engines converted every won table position and lost only 3 drawn ones in
  220 games.

So nobody needs a tablebase to make an engine stronger, and the size and speed that make Syzygy the right choice
inside an engine count for much less.

## 2.2 Where tablebases are still useful: studying and looking things up

People still open a tablebase to learn an endgame, to check an analysis, to see whether a position is won and how.
There the metric matters more than the size:

* **DTM** (Felicity, Gaviota, Nalimov): the winner takes the shortest way to mate, the loser resists as long as
  possible. "Mate in 19" means mate in 19.
* **DTZ50** (Syzygy): the winner takes the shortest way to the next capture or pawn move (by either side) that keeps
  the win under the 50-move rule. That is exactly what an engine needs, but the line does not try to mate: it pushes
  pawns early, lets the opponent promote, underpromotes, and wanders for dozens of moves.

How the examples were made: the winning side (White) plays the Felicity DTM move, or the Syzygy DTZ move as a Syzygy
program does (a winning capture or pawn move first, else the smallest DTZ); Black defends by DTM (the longest mate)
in **both** lines, so only White's choice differs.

The pictures below are from a chess GUI with both tablebases loaded. Every legal move gets two bubbles on its
target square: **Syzygy's on top, Felicity's under it**. A gold ring marks each tablebase's best move.

| bubble | Syzygy | Felicity |
|---|---|---|
| a win | `+C3`: a win; the next capture or pawn move (by either side) comes 3 half-moves away, counting this move. `+C1`: the move itself is a capture or pawn move | `+M14`: a win; after this move, mate in 14 more moves |
| a draw | `D` | `D` |
| a loss | `L` | `-M8`: a loss; after this move, mated in 8 moves |

### Example 1. `kppkp` `8/8/8/1p6/5P2/8/2k2PK1/8 w` — mate in 19 against mate in 81

Both sides queen: 1.f5 b4 2.f6 b3 3.f7 b2 4.f8=Q b1=Q.

![Example 1 after 4...b1=Q, White to move: Syzygy's best move is a pawn move (+C1 on f4 and f3), Felicity's is 5.Qf5+ (+M14)](img/why-example1.png)

*After 4...b1=Q, White to move (`5Q2/8/8/8/8/8/2k2PK1/1q6 w`). Syzygy's best moves are the pawn pushes f4 and f3
(`+C1`, gold rings on f4 and f3): a pawn move at once resets the counter. Felicity's best move is **5.Qf5+** (`+M14`,
gold ring on f5), which skewers the new queen; Syzygy gives the same move only `+C3`. After the pawn push f4 Felicity
shows `+M62`: still a win, but 48 moves longer. (On f4 and f3 the pawn's and the queen's moves share a square, so
their bubbles overlap.)*

* **Felicity**: 5.Qf5+! skewers the new queen: 5...Kb2 6.Qxb1+ Kxb1 7.f4 Kc2 8.Kf3 Kd3 9.f5 Kd4 10.f6 Ke5 11.f7 Ke6
  12.f8=Q Kd7 13.Qh6 Ke7 14.Qc6 Kf8 15.Qd7 Kg8 16.Kg4 Kh8 17.Kh5 Kg8 18.Kg6 Kh8 19.Qe8#.
* **Syzygy**: 5.f4 (a pawn move resets the counter) misses the skewer. White then sits through more than 50 moves of
  queen checks, underpromotes **61.f8=R**, trades queens on move 68 and mates with the rook on **move 81**.

### Example 2. `kppkp` `8/k7/5K2/p1P5/5P2/8/8/8 w` — mate in 19 against mate in 55

![Example 2, White to move: Syzygy's best move is 1.f5 (+C1), Felicity's is 1.Ke5 (+M18)](img/why-example2.png)

*White to move. Syzygy's best move is **1.f5** (`+C1`, gold ring on f5), which Felicity scores `+M46`. Felicity's best
move is **1.Ke5** (`+M18`, gold ring on e5), which Syzygy scores only `+C3`, the same as Ke6 (`+M41`) and Ke7
(`+M44`): Syzygy cannot tell these three king moves apart, Felicity can.*

* **Felicity**: the king walks over and eats the pawn before it runs: 1.Ke5 a4 2.Kd4 Kb8 3.Kc4 Kc8 4.Kb4 Kd7
  5.Kxa4, then 9.c6 … 12.c8=Q+ and 19.f8=Q#.
* **Syzygy**: 1.f5 a4 2.Ke7 a3 3.c6 a2 4.c7 a1=Q 5.c8=Q: a pawn race that gives Black a queen, then 50 moves of a
  queen ending before the mate on move 55.

### Example 3. `kqkp` `8/1K6/8/8/2Q5/8/1k1p4/8 w` — mate in 18 against mate in 25

The textbook queen-against-pawn win; both lines agree for 13 moves (the queen checks the king in front of the pawn and
the White king comes closer).

* **Felicity**: 14.Qe3+ Kd1 15.Kd3 Kc1 16.Qxd2+ Kb1 17.Kc3 Ka1 18.Qb2#, the classic finish.
* **Syzygy**: 14.Qf3+ Ke1 15.Ke3 and lets Black promote, **15...d1=N+** (a knight with check). For DTZ a promotion is a
  zeroing move like any other, so allowing it is "progress". White then hunts the knight, 22.Qxa4, and mates on move 25.

### Example 4. `knpkp` `8/5K2/k2p4/8/8/8/1P6/5N2 w` — mate in 18 against mate in 32

* **Felicity**: 1.Ke6 Ka5 2.Kxd6: take Black's only pawn first, then 6.b3 … 18.b8=Q#.
* **Syzygy**: 1.b3 (a pawn move), lets the d-pawn run to d3, takes it only on move 11, later lets the Black king take the
  knight (23...Kxc4) and mates with the new queen on move 32.

### Example 5. `krpkb` `8/8/3k4/1b6/8/2R5/2K2P2/8 w` — mate in 25 against mate in 47

* **Felicity**: 1.Re3 cuts the king off first, the pawn advances only when the king supports it; 19.Rxe8+ wins the
  bishop and 25.Re8# ends it.
* **Syzygy**: 1.f3 2.f4 at once, pushes the pawn to f7 where the bishop takes it (31...Bxf7+), and mates in KRK on move 47.

### It is not rare

Random won positions (mate in 16 moves or more), White to move, both lines played out as above:

| sample | positions | DTM line, mean | DTZ line, mean | DTZ longer | DTZ shorter |
|---|---:|---:|---:|---:|---:|
| `kbbkn kbpkn kppkp kqkr kqpkq kqpkr krbkr krpkb krpkr` | 138 | 25.5 moves | 30.5 moves | 102 | 0 |
| `kbpkp knpkp kqkp kqkrp krkp krnkr`, 8 each | 48 | 18.7 moves | 21.9 moves | 29 | 0 |
| **all** | **186** | **23.7 moves** | **28.3 moves** | **131 (70 %)** | **0** |

The DTZ line is never shorter, and longer in 70 % of the positions. The gap is largest where pawns can move (pawn
endings, `knpkp`, `kbpkp`, `kqpkq`) and almost nil in endgames without pawns (`krkp` 2 of 8, `krnkr` 1 of 8,
`krbkr` 4 of 15): there DTZ counts toward a capture or the mate itself, which is close to DTM.

For a human, the DTM line is shorter, more direct and closer to how a teacher would play it: take the pawn, skewer the
queen, mate. A GUI that shows "mate in N" needs DTM to tell the truth.

## 2.3 Among DTM tablebases, Felicity is smaller and faster

If DTM is wanted, the choice is between Nalimov, Gaviota and Felicity:

| 3-5 men, both sides | Nalimov | Gaviota | Felicity, full as generated | Felicity, full optimised | Felicity, one-side cut set |
|---|---|---|---|---|---|
| size | about 7.05 GB (published figure) | 7.03 GB | 8.12 GB | **6.77 GB** | **2.78 GB** |
| one probe, block not yet decoded | not compared | about 200 µs | about 45 µs | White to move 31.9 µs, Black to move 44.5 µs (M1 Pro) | stored side 31.6 µs, rebuilt side 286 µs (M1 Pro) |

* **Size.** The full set as generated is a little larger than Gaviota's. Optimised without cutting (piece order chosen
  per endgame, illegal cells as don't-cares, tuned LZMA settings, still 4K blocks) it is **6.77 GB, about 0.96 of
  Gaviota and Nalimov**, and faster to probe than before. The one-side cut set (only White to move stored, Black to
  move rebuilt exactly by a one-ply search) is **2.78 GB, 2.5x smaller than Gaviota or Nalimov**, with the same
  answers as the full set (0 mismatches).
* **Speed.** On the same machine and workload a Felicity probe costs about 45 µs, Gaviota's about 200 µs: **4.5x
  faster**. Both use LZMA; Gaviota decodes a block four times larger on every cache miss.

## 2.4 What the older formats lack

* A 128-bit checksum in every file header.
* Safe probing from many threads.
* En passant handled exactly.
* The whole chess set checked position by position against Syzygy and Gaviota.
* **Xiangqi** tablebases (one attacker; one against one; two against none): as far as we know, the only downloadable
  ones.

## 2.5 For testers: Felicity works like Syzygy in a tournament manager

A tournament manager can adjudicate chess games by Felicity just as by Syzygy. The adjudication rule makes DTM safe
under the 50-move rule: a win is given only when *plies since the last capture or pawn move + plies to mate ≤ 100*;
otherwise the game goes on and is adjudicated later. A verdict is never wrong; sometimes it comes a few moves later
than Syzygy's.

Checked on the whole chess set (the cut files against Syzygy 3-5 men): 230,237 positions, **0 different
win/draw/loss values, 0 wrong verdicts, 0 verdicts different from Syzygy's**, and 3,757,326 move scores checked with
0 errors.

---

# Part 3. Where to download

All files are on GitHub, free. Each set unpacks into one folder (`felicity-chess` or `felicity-xq`); point the
program at that folder, it searches the sub-folders. The zips are stored, not compressed: the files inside are
LZMA-compressed already. Every file also carries its own checksum in its header, and each release has a
`SHA256SUMS.txt` for the zips and every file in them.

The tablebases are read by the Felicity prober, open source: https://github.com/nguyenpham/FelicityEgtb

## Chess, 3-5 men

145 endgames, one-side cut, **2.78 GB** in all. Release page:
https://github.com/nguyenpham/BanksiaChessHub/releases/tag/felicity-chess5men

| file | what | endgames | size |
|---|---|---:|---:|
| [felicity-chess-3-4men.zip](https://github.com/nguyenpham/BanksiaChessHub/releases/download/felicity-chess5men/felicity-chess-3-4men.zip) | all 3 and 4 men | 35 | 12.8 MB |
| [felicity-chess-5men-part1.zip](https://github.com/nguyenpham/BanksiaChessHub/releases/download/felicity-chess5men/felicity-chess-5men-part1.zip) | 5 men: one piece against two (e.g. kqkrp), three against a bare king (e.g. kbbnk) | 55 | 1.03 GB |
| [felicity-chess-5men-part2.zip](https://github.com/nguyenpham/BanksiaChessHub/releases/download/felicity-chess5men/felicity-chess-5men-part2.zip) | 5 men: two pieces against one (e.g. krpkr) | 55 | 1.73 GB |

A 5-men part needs the 3-4 men zip (after a capture the prober looks into the smaller tables); each part works
without the other.

## Xiangqi

Distance to mate with the perpetual-check and perpetual-chase rules; only the Red-to-move file of each endgame is
stored, Black to move is answered by a one-ply search (and, in 1-1, an exception table for positions in perpetual
cycles).

| set | what | endgames | download | size |
|---|---|---:|---|---:|
| **1-0** | one attacker (Rook, Cannon, Horse or Pawn) against none, any advisors and elephants | 324 | [felicity-xq-1-0.zip](https://github.com/nguyenpham/MoonRiverChineseChessHub/releases/download/felicity-xq-1-0/felicity-xq-1-0.zip), one zip; [release page](https://github.com/nguyenpham/MoonRiverChineseChessHub/releases/tag/felicity-xq-1-0) | 55.9 MB |
| **1-1** | one attacker on each side | 666 | 13 zips, `felicity-xq-1-1-part01.zip` … `part13.zip` (each at most 1.9 GB): [release page](https://github.com/nguyenpham/MoonRiverChineseChessHub/releases/tag/felicity-xq-1-1) | 20.50 GB |
| **2-0** | two attackers against none | 810 | 14 zips, `felicity-xq-2-0-part01.zip` … `part14.zip` (each at most 1.9 GB): [release page](https://github.com/nguyenpham/MoonRiverChineseChessHub/releases/tag/felicity-xq-2-0) | 25.25 GB |

The 1-1 and 2-0 sets **need the 1-0 set** (a capture of an attacker leads into a 1-0 endgame): download 1-0 first.
Download every zip of a set and unpack them all into the same `felicity-xq` folder. All three sets together:
**45.8 GB**.

---

# Summary

| | Syzygy | Felicity |
|---|---|---|
| inside an engine | **the right choice**: smallest, fastest; but today it hardly adds strength | possible, no gain |
| studying, looking things up, "mate in N" in a GUI | lines wander: 70 % of won positions longer, up to 4.4x | **the shortest mate, the best defence** |
| among DTM tables | — | full set optimised a little smaller than Gaviota and Nalimov (6.77 against 7.03 / 7.05 GB), cut set 2.5x smaller; 4.5x faster than Gaviota |
| adjudication in a tournament manager | yes | yes, same verdicts |
| xiangqi | no | yes |

**Felicity EGTB is for people: studying, looking things up, and showing the real distance to mate. For testers it
does the job of Syzygy in a tournament manager.**

## How the numbers were measured

* Size and speed against Syzygy and Gaviota: Ryzen 7 1700, one thread, files in the OS cache. Felicity's optimised
  and cut sets: Apple M1 Pro, one thread, files in the OS cache. The Nalimov size is the commonly published figure
  for the 3-5 men set, not a measurement; Nalimov's speed was not compared.
* Optimised and cut sets: every legal cell compared with the original files, plus probes through the library on both
  sides (0 mismatches).
* DTM against DTZ lines: random legal positions, White to move, a Syzygy win (not cursed) and a Felicity mate in 16
  moves or more. Black defends by DTM in both lines: with Black defending by DTZ too, the defenders would differ and
  the comparison would mean nothing.
