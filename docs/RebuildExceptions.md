# One-side cut with rebuild exceptions (xiangqi)

The one-side cut ([OneSideCut.md](OneSideCut.md)) keeps one side's file of an endgame and rebuilds the other
side's score by a one-ply search over the kept side (`EgtbDb::getScoreOnePly`). For chess and for the xiangqi
endgames with one attacker that rebuild is exact (0 mismatches against the full set). For xiangqi endgames with
**one attacker on each side** (1-1) it is not, because of perpetual values. This page is why, and the fix: the
positions where the rebuild is not the true value are listed in a small table at the end of the kept file, and
the prober takes the listed value.

## 1. What the rebuild got wrong

Measured on the 60 smallest 1-1 endgames (all those of at most 3 M positions a side, with every smaller endgame
they capture into), cut to `.w`, checked at every position against the full set:

| | endgames exact | positions wrong (worst) | result (win/draw/loss) different |
|---|---:|---|---:|
| a plain one-ply search (child's best value, one ply less) | 46 of 60 | 0.43 % (`kraakn` 14,900 of 3.48 M) | 0 |
| with the generator's own rule (below) | 46 of 60 | 0.11 % (`kraakn` 3,765) | 0 |
| with the rule and the exception table | **60 of 60** | **0** (124,918,806 positions, 1,389,012,961 move scores) | 0 |

Every wrong value was a perpetual value whose *kind or distance* differed, never the result:

* **check cycle → chase cycle**: a plain rebuild takes one ply off a child's value; a child inside a perpetual
  check cycle has 8199 (`EGTB_SCORE_PERPETUAL_CHECK`), one ply less is 8198, which is the value of a *chase*
  cycle. The generator does not do that: `EgtbFile::revertScore` takes a check cycle child to 8197 ("toward",
  two plies), and a "toward" value past the 60-move rule to a draw. `getScoreOnePly` uses exactly that rule
  (`EgtbFile::pickBestFromRivalScore(best, child, true)`, the one `EgtbDb::probeByChildren` and the verifier use).
* **in the cycle / toward the cycle**: what is left are positions the generator marked as *inside* the cycle
  (8199 / 8198) whose children give the "toward" value. Their children cannot tell them apart from positions
  that lead into the cycle: the cycle is found by the perpetual search over lines, not by one ply. The verifier
  accepts these pairs too (`EgtbFile::matchChilrenScore`). No one-ply rule can rebuild them; they are the
  exceptions.

## 2. The table

`src/fegtb/fegtbfile.h`, header bit `EGTB_PROP_REBUILD_EXCEPTIONS` (1 << 11). The table is after the compressed
data of the kept side, at the end of the file:

```
payload                 LZMA (props byte below) of count u64 words, little endian:
                        word i = e[i] - e[i-1], e[-1] = 0, e = key << 16 | (u16)score, sorted by key
trailer, 32 bytes       u32 magic 0x58455846 "FXEX", u32 version 1, u64 count, u64 payload bytes,
                        u8 LZMA props (lc/lp/pb byte), u8 rebuilt side (0 black, 1 white), 6 bytes 0
```

`key` is the index of the position in the file's own index (its piece order, `EgtbFileHeader::order`), the one
`EgtbFile::getIdx` gives; `score` is the true value of the rebuilt side to move. Delta coding and LZMA make it
small: `kraakn` has 3,765 exceptions in 1,260 bytes (0.35 % of its 360,799-byte file).

* **Older probers** read the data by the block table, never by the file size, so the table is invisible to them:
  they give the rebuilt values (the result right, a cycle shown as "toward" where the table says otherwise).
  The checksum ([Checksum.md](Checksum.md), the whole file) covers the table.
* **The prober** (`EgtbDb::getScoreAndIdx`, the one-side branch): after `getScoreOnePly`, unless it says
  *missing*, `EgtbFile::getRebuildException(key, score)` replaces the value when the key is listed. The table is
  read whole on the first call (thread safe), kept as a sorted `std::vector<u64>`, looked up by binary search. A
  table that cannot be read (bad magic, sizes, LZMA, keys not sorted) leaves the rebuilt values and says why under
  `egtbVerbose`.

## 3. How a table is made

For each endgame of the cut set, **smallest first** (a capture leads into a smaller endgame whose rebuilt side
may need its table already), every position of the dropped side is probed through the cut set (rebuilt, with the
tables of the smaller endgames) and compared with the full set; every difference becomes an entry. Only positions
whose true value is a perpetual value need checking: the verifier (`fegtbxq -v`, [Generation.md](Generation.md))
has already checked that every other value is what its children give under the same rule. The table is appended,
the header bit set, and the file read back through the prober.

## 4. The whole 1-1 set

| | |
|---|---:|
| endgames | 666, all verified |
| full set (both sides) | 99.49 GB |
| one-side cut (`.w`) | 20.50 GB (20.6 %) |
| positions with a perpetual check or chase value | 53,773,757 in 235 endgames |
| rebuild exceptions in the cut | 28,407,126 |
| biggest endgame | `kraabbknaabb`, 5.56 GB full, 1.24 GB cut |

Checks of the cut against the full set, all **0 mismatches**:

| check | positions |
|---|---:|
| every 97th index, both sides | 4,486,569,440 |
| every 997th index, both sides, and every move's score | 436,503,124 (5,975,301,671 move scores) |
| every perpetual cycle position, and every 16th position toward a cycle | 471,249,469 in 253 endgames (6,328,094,976 move scores) |
| 500 random positions per endgame, both sides | 495,000 |

Probe time (one thread, files opened `tiny`/`onrequest`, warm OS cache, mean over the endgames):

| set | White to move | Black to move |
|---|---:|---:|
| full set (both sides) | 12.60 µs | 12.17 µs |
| **cut** | **9.07 µs** (kept) | **74.82 µs** (rebuilt) |

The cut of the 1-1 set is thus exact, at about a fifth of the full size; a rebuilt position costs about six
times a stored one.
