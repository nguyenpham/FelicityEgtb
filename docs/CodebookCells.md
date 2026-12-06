# Codebook cells: one byte per position and side while generating

The aim: generate all xiangqi 1-1 endgames (one attacker each side) on a computer with 31 GB of memory. The six
largest 1-1 endgames (`knaabbknaabb`, `kcaabbknaabb`, `kcaabbkcaabb`, `kraabbknaabb`, `kraabbkcaabb`,
`kraabbkraabb`, 8,946,450,000 indexes each) need 4.5 bytes per index today, about 43 GB with a safety margin. Code: `src/fegtbgen/egtbgenfile.h/.cpp` (`codebook*`, `saveFileCodebook`),
`compresslib.cpp` (`compressAllBlocksFn`), `egtbgenfile_tmp.cpp`, `egtbgendb.cpp` (`gen_single`, `gen_finish`).

## 1. Why not "one side in memory" as designed

[XqOneVsOneSizes.md](XqOneVsOneSizes.md) §3.3 keeps only the side that a pass reads at random in memory and
streams the other one from its temp file: 2.25 bytes per index. That works for the backward generation (each pass
reads one side in index order and the other at random). It does not cut the **peak**: the perpetuation searches
(check and chase) and the verifier read **both** sides at random (§3.3 says so: "both sides must be resident for that
phase, which puts the peak back at 4.5 bytes per index"), and every one of the six is both-armed. Making them
stream needs a different perpetuation (S1 of [PerpetualStudy.md](PerpetualStudy.md)) and a different verifier.

## 2. What was done instead: codebook cells

The memory goes into the **width of a cell**, not into the number of sides. A 2-byte item is needed today only
because a few scores (perpetual values, very long mates) have no 1-byte code. But an endgame only ever holds a few
hundred **different** scores: the mate distances up to its longest mate, the four perpetual values, and their
"toward" distances, which the 60-move rule caps at 120 ([PerpetualCheckSearch.md](PerpetualCheckSearch.md) §6). So while generating:

* every cell is **one byte, a code**; a table `cbScore[256]` maps a code to its score, and `cbCode[]` (one entry
  per possible score, −10010…10010) maps a score to its code;
* the codes of ILLEGAL (0), UNSET (1), MISSING (2) and DRAW (`TB_DRAW`) are fixed (the 1-byte cells' codes), the
  other 252 are handed out the first time a score is written (under a mutex; the score is stored before the code is
  published, so a reader that sees a code finds its score);
* everything else is unchanged: all reads and writes of the generator go through `getBufScore` / `setBufScore`,
  and the readers of `EgtbFile` (the verifier, the stats) through the virtual `cellToScore`, which decodes the code.
  The hot path is inline (one byte read and one table read; one table read and one byte write).

Both sides stay in memory: **2 bytes per index plus the 0.5 of the flags = 2.5 bytes per index**, against 4.5:
**22.4 GB** for an 8.95 G endgame (24.5 GB with a margin). The backward generation, the perpetuation and
the verifier run as before, on both sides.

More than 252 different scores in one endgame stopped the generator with a message (exit code 7, "generate it
without -cb"); the 17 endgames of the comparison list use 4-51 codes. Now the scores past the codes go to an overflow table
instead (§7).

## 3. Saving

The files are written in the **usual format**, 1 byte per item when every score fits the 1-byte cell, else 2 bytes
(the same test and message as `checkAndConvert2bytesTo1`). Converting the buffers first would need a whole side in
the output format (17.9 GB for one side of an 8.95 G endgame in 2-byte items) next to the codes, and the old saver
also allocates a compressed buffer as large as the side. So `saveFileCodebook` compresses **block by block**:
`CompressLib::compressAllBlocksFn` asks a callback for each block's bytes (made from the codes in the output format),
compresses it, and keeps each block's result on its own; then the header, the block table and the blocks are
written. The block rules (compressed when 128+ bytes smaller, else raw; 5-byte table items, cut to 4 bytes when the
data is small) are those of `compressAllBlocks`, so the bytes are the same. After the stats file is written, the
endgame leaves codebook mode and takes its files' format, since it is read again from its files as a sub-endgame
of the next endgames (`removeAllProbedBuffers` drops all buffers at the start of each endgame).

**Temp files.** They hold the codes; the codebook is written beside them (`*.tmt.cbk`, 256 scores). Resuming reads
it back; temp files of the other kind (codes without a codebook, cells with one) are not used.

## 4. When it is used

`-cb` always, `-nocb` never. Without either, `gen_single` switches to it by itself when the 2-byte items (4.5 bytes
per index with the flags, + 2 GB) do not fit the free memory, and says so.

## 5. Tests

* **Byte test**, a comparison list of 17 endgames (50 files: both sides armed with and without defenders, two alike
  pieces, pawns): `-cb` against the build before: **50 identical, 0 different**; without `-cb`: 50 identical. 4 to 51 codes used; 2 of the 17
  saved with 2-byte items (perpetual scores), the others with 1 byte.
* **Speed**: measured while another generation used every core, so only the pairs are comparable: `-cb` and normal
  within about 10% (`krnkc` 20.1 / 21.6 s, `krbkcb` 19.9 / 18.0 s, `krrkn` 10.9 / 10.7 s). The first version decoded
  through an out-of-line, virtual call and was 2-3 times slower in the backward generation; the inline hot path
  fixed it.
* **The six 8.95 G endgames** are made with `-cb`; the rest of the 1-1 set as before (the files are the same either
  way).

## 6. Overflow table: 2 bytes (8, in fact) only for the cells that need it

**Why.** When generating the 1-1 set, `kraabbknaabb` and `kraabbkcaabb` stopped with exit code 7 after
17-22 s: *"needs more than 252 different scores (score -9840 / 8161)"*. The init (the captures into the
sub-endgames) already writes the long mates and the perpetual distances of 39 sub-endgames. Without `-cb` they need
43.3 GB (4.5 bytes per index), so on a 31 GB computer 2 bytes for every cell is not possible. The answer: 2 bytes
only for the cells that need them.

**How.** Code 255 (`EgtbGenFile::CbEscape`) is no longer a score; it says "the score of this cell is in the overflow
table". The other codes are handed out as before, so **251** codes for scores (was 252). When they are all taken, a
new score gets the mark `CbSlotOverflow` in `cbCode` (looked at without the lock from then on), and every cell
written with it takes the byte 255 plus a word in the table:

* the table: `calloc`ed on the first escaped cell, a power of two of 8-byte words, at most `-cbovf MB` (default
  2048 MB = 268 M words; pages are taken from the OS only when touched). A word is
  `(idx * 2 + side + 1) << 16 | (u16)score` (the key needs 35 bits for 8.95 G indexes), 0 = empty;
* open addressing with linear probing (a 64-bit mixer for the hash), lock-free: an empty word is taken with a
  compare-exchange, a word of the same key is overwritten. No deletion: when a cell gets a coded score again its
  word goes stale and is never read (its byte is no longer 255). Past 3/4 full the generator stops with exit code 7
  and says to give more with `-cbovf` (or to make the endgame without `-cb`);
* order: the word is stored **before** the byte 255, so a reader that sees 255 finds the word. Two writers of the
  same cell race as they did before with the plain byte writes (the last one wins);
* reads: `getBufScore` (the generator's hot path) has one more compare (`code == 255`); the readers through
  `EgtbFile::getScore` go through a new virtual `cellToScoreAt(cell, idx, side)` (`fegtb/fegtbfile.h`), which
  `EgtbGenFile` overrides to look the escaped cells up; `saveFileCodebook` decodes them by index too. `cellToScore`
  without an index asserts that it never sees 255;
* temp files: the table's non-empty words are written to `*.tmt.cbo` beside `*.tmt.cbk`, read back on resume, and
  removed with the other temp files;
* after saving, `gen_finish` frees the table with the buffers (`codebookFree`), as the endgame leaves codebook mode.

The files written are the usual ones (1 or 2 bytes per item), the same bytes as without `-cb`. The log says when
the codes run out (*"the 251 codes are given out (score ...); cells of new scores go to the overflow table"*) and,
at the end, how many scores and words the table took.

**Tests.** `-cbcodes N` (tests only) hands out at most N codes, so the table takes all the other scores; see §6.1.

### 6.1 Test results

All on a 16-core computer busy with another generation (so times are only comparable within a row), the 17
endgames of the comparison list (8 cores, 50 files), base = the build before:

| run (new build) | files vs base | note |
|---|---|---|
| `-cb` | 50 identical, 0 different | no table needed (4-51 codes) |
| `-cb -cbcodes 8` | **50 identical, 0 different** | 21 of the 17 x sides ran out of codes; up to 75 scores and 12.2 M words in the table; 1- and 2-byte outputs both met |
| `-nocb` | 50 identical, 0 different | |
| `-cb -cbcodes 8`, verify on (`krkc kckn krakr kcaakc krbkcb`) | 20 identical, verify passed | the verifier reads escaped cells through `cellToScoreAt` |

Time with `-cbcodes 8` (most cells escaped, a worst case): 1.2-1.8x the base (e.g. `krkcc` 27.0 → 39.7 s,
`krbkcb` 28.1 → 34.8 s); with only the rare scores escaped, as in the big endgames, the cost is small. Not tested:
resuming from temp files with a table (`*.tmt.cbo`); the code path is simple (write the words, put them back).
