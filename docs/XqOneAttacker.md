# The xiangqi one-attacker set

All 324 xiangqi endgames in which **one side has exactly one attacker** (Rook, Cannon, Horse or Pawn) and
neither side has any other attacker, generated with this code. They are the set the Banksia tournament manager and
MoonRiver were tested against; see the "Using them" section.

Machine: MacBook Pro, Apple Silicon (arm64), 8 cores, 16 GB, macOS 26.5.1, Apple clang 21.0.0.
Binary: `fegtbxq`, CMake Release (`cmake -S . -B build -DFEGTB_BUILD_CHESS=OFF`).


## 1. What was generated

```sh
mkdir -p xqegtb
build/bin/fegtbxq -n 1 -d xqegtb -g -core 8
```

`-n 1` means "every endgame with one attacker": the attacker with every combination of Advisors and Elephants
on both sides, from `krk` to `kraabbkaabb`. Sub-endgames are generated first, automatically.

| | |
|---|---|
| endgames | **324** (`-n 1 -subinfo` lists them) |
| files | 648 (`NAME.w.fexq` + `NAME.b.fexq`) plus 324 `NAME.txt` statistics files |
| total index size | 2,017,954,701 positions |
| largest endgame | `kraabbkaabb`, `knaabbkaabb`, `kcaabbkaabb` — 99,405,000 indexes each |
| on disk | **416 MB** (393 MB of `.fexq`, the rest statistics) |
| generation | **1,614 s** (27 min) with 8 cores, verification included, 0 failures |
| verification afterwards | `fegtbxq -n 1 -d xqegtb -v -core 8`: **324 of 324 passed**, 758 s |

By attacker:

| attacker | files | size |
|---|---:|---:|
| Rook (`r`) | 162 | 280.1 MB |
| Cannon (`c`) | 162 | 46.9 MB |
| Horse (`n`) | 162 | 43.2 MB |
| Pawn (`p`) | 162 | 22.9 MB |

The Rook files dominate because a Rook wins most positions and the distance-to-mate values are long and varied;
a lone Horse or Cannon mostly draws against Advisors and Elephants, which compresses well.

The generator writes into subfolders by attacker count, so everything here landed in `xqegtb/1/`.
`gen.log` in the folder is the generator's own log (kept: it records the size, timing and statistics of every
endgame).


## 2. Spot checks against xiangqi theory

`fegtbxq -d xqegtb -fen "..."`:

| position | score | meaning | theory |
|---|---|---|---|
| `3ak4/4a4/9/9/9/9/9/9/4R4/4K4 w` | 9999 | mate in 1 | yes |
| `3aka3/9/4b4/9/9/9/9/4B4/4A4/3AK1R2 w` | 9977 | mate in 12 | Rook beats Advisor+Elephant |
| `3aka3/9/4b4/9/9/9/9/4B4/4A4/3AK1C2 w` | 0 | draw | a lone Cannon cannot win against Advisor+Elephant |
| `3aka3/9/4b4/9/9/9/9/4B4/4A4/3AK1N2 w` | 0 | draw | nor a lone Horse |
| `3aka3/9/4b4/9/9/9/4P4/4B4/4A4/3AK4 w` | 0 | draw | nor a lone Pawn |

## 3. Probing: speed and memory

`EgtbDb::preload()` of the whole folder, then probes of one endgame. `tiny` is what a tournament manager or GUI would
use; `all` and `smart` hold the endgame in memory.

| memory mode | preload (324 files) | probes/s (random) | probes/s (sequential) | peak RSS |
|---|---|---:|---:|---:|
| `tiny` | 4 ms | see below | 21,978,021 | 4-10 MB |
| `smart` | 4 ms | 19,417,475 | - | 235 MB |
| `all` | 4 ms | 21,505,376 | - | 235 MB |

Only the headers and block tables are read at `preload()`; data is read when an endgame is first probed.

### The block cache

A probe outside the block in memory has to decompress one: about 60 us of LZMA, which a profile shows is 96%
of the cost. `tiny` mode used to keep exactly one block per side and to reopen the data file for each one, so
every probe that left the block paid both. It now keeps a cache of blocks (1 MB per side by default, 64 MB for
all endgames together) and holds the file open. Measured on 200,000 probes:

| endgame | probe pattern | one block, file reopened | file kept open | + 1 MB cache per side |
|---|---|---:|---:|---:|
| `kckaabb` (4.4 M indexes, 4.3 MB of blocks) | random | 50,300 | 107,411 | **28,571,428** |
| `kckaabb` | 256 positions over and over | - | 109,950 | **33,333,333** |
| `kraabbkaabb` (99.4 M indexes, 97 MB) | random | 13,311 | 15,245 | 15,749 |
| `kraabbkaabb` | 256 positions over and over | - | 15,494 | **34,088** |
| `kraabbkaabb`, full `EgtbDb::probe()` calls (position + every legal move) | random positions | - | 1,862/s | 1,932/s |

What that says: a cache helps exactly as far as it covers what is being probed. An endgame whose blocks fit in
it (most of this set - 4.3 MB of blocks against a 1 MB cache is already 570 times faster) runs at memory speed;
a working set that fits (the 256-position case) doubles even on the largest endgame; uniformly random probes
over 97 MB of blocks are barely helped, because 1 MB covers 1% of them. For that, `smart` or `all` is the
answer - and the numbers above show `all` is only ~30% faster than a cache that fits, at 235 MB instead of 2 MB.

`EgtbFile::setBlockCacheBytes(perSide)` and `setBlockCacheBudget(total)` change the two limits (0 keeps one
block, the old behaviour); they must be set before probing, as the caches are built on the first miss of each
endgame and side. The cache is per endgame **and** per side, allocated only when that side is probed, and
returned to the budget when the file's buffers are released.

Keeping the file open had a cost: nothing closed it, so a program that probed more than ~255 endgames on both
sides ran out of file handles (512 streams in MSVC's C runtime, 256 descriptors for a macOS app) and every later
probe answered "missing". Now at most 128 files are open at once (`EgtbFile::setMaxOpenFiles`), the least recently
used closed first; see [XqTwoAttackers.md](XqTwoAttackers.md) §4.2. This set was also generated on a Windows PC,
with the same counts and sizes as here.

8 threads × 200,000 random probes in `tiny` mode compared against a fully loaded copy: 0 mismatches for
`kraabbkaabb`, `kcaabbkaabb` and `kpaabbkaabb`; a dump of every index gives byte-identical output in `tiny`, `smart`
and `all`.


## 4. Using them with the Banksia tournament manager

In a tournament json:

```jsonc
"endgames": {
  "egtbpath": "/path/to/xqegtb",
  "adjudicationmode": true
},
"game adjudication": {
  "mode": true,
  "tablebase": true
}
```

Then `banksia-xq -t tour.json` prints `Endgame database: 324 file(s) from ...` and games that reach a covered
position end with `[Termination "adjudication by egtb"]`.


## 5. Reproducing

```sh
cmake -S . -B build -DFEGTB_BUILD_CHESS=OFF && cmake --build build -j
mkdir -p xqegtb
build/bin/fegtbxq -n 1 -d xqegtb -g -core 8      # 27 min here
build/bin/fegtbxq -n 1 -d xqegtb -v -core 8      # 13 min, exit code 0
```

Generation needs about `size * 4` bytes of RAM for the endgame being built (the largest here, 99.4 M indexes,
peaked around 450 MB) and no more disk than the result: the generator deletes an endgame's working files (`*_tmp`, `*.tmt`) once it has
been saved (the 2024 version left **8.5 GB** of them next to 416 MB of data).
