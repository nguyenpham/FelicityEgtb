# All methods tried, whole set, sizes and latencies

A single summary of every method tried on the **whole 145-endgame chess set** (3-5 men, both sides,
34,752,525,696 cells; today's production file total is **8,115,282,903 bytes**, LZMA 4K cells). Sample-only
findings (single-endgame experiments) are not repeated here — only sizes measured, converted and verified as
real files across all 145 endgames. **The size numbers below are true whole-set totals; the latency numbers
are not** — no format was probe-latency-tested on all 145 endgames (that would just re-measure the same codec
behaviour 145 times), so every latency figure here is from 6-10 sample endgames (`kbbk kpkp kbnkn krrpk kqpkp
kqrpk`, warm OS cache, 1 MB block-cache budget, random-probe workload unless noted). The whole-set sizes were
re-verified independently, bit for bit.

## A. Whole DTM set, exact (a complete replacement for production)

Sorted by size.

| method | bytes (both sides) | vs today | random-probe latency (µs, rand / walk) | note |
|---|---:|---:|---|---|
| combined cells, LZMA 64M + one-side cut | 1,878,648,101 | **0.231** | no random access — whole-block decode, well under 1s (LZMA decodes 100-180 MB/s) | smallest **exact** DTM set measured |
| combined cells, LZMA 16M + one-side cut | ~2.01 GB (rounded; exact bytes not separately recorded) | 0.247 | no random access | |
| smallest file per endgame, any format (floor) | 2,030,774,036 | 0.250 | n/a | not a usable policy: a capture into an endgame whose kept side differs needs a 2-ply cross-endgame rebuild |
| F5 (LZMA 1M) + one-side cut | 2,183,107,798 | 0.269 | not separately measured; kept side ≈ F5's 5,368/3,265 whole-block cost, dropped side rebuilt on top of that | archive tier + cut |
| **LZMA 4K, piece order per endgame, don't-care illegal cells, lc=0/pb=0 + one-side cut** | 2,778,025,452 | 0.342 | Apple M1 Pro, not the Windows workload: kept 31.6, rebuilt 285.7 (the current cut on the same run: 42.0 / 259.1) | real files of the production format (signature 556683), read by the prober; same block size as today |
| **F2 (zstd-19 16K) + one-side cut** | 3,126,915,946 | 0.385 | kept (white) side 25.4, rebuilt (black) side 113.5 | adds ~25-45 µs to the *average* probe if both sides are probed equally; smallest set that stays random-access resident on disk |
| combined cells, LZMA 64M (no cut) | 4,150,208,269 | 0.511 | no random access | archive/distribution tier |
| combined cells, LZMA 16M (no cut) | 4,391,902,759 | 0.541 | no random access | archive tier |
| **F5**: combined cells, LZMA 1M (no cut) | 4,934,115,566 | 0.608 | 5,368 / 3,265 | practically `all`-mode (decode-to-RAM) only |
| **F4**: combined cells, LZMA 64K | 5,948,984,637 | 0.733 | 432.3 / 337.3 | |
| **F3**: combined cells, zstd-19 64K | 6,650,818,725 | 0.820 | 84.9 / 65.5 | |
| **F2**: combined cells, zstd-19 16K | 7,218,929,739 | 0.890 | 28.3 / 24.1 | **recommended balanced default** |
| **F8**: split, WDL 16K + MAG 64K (zstd-19) | 7,622,862,229 | 0.939 | value 46.0 / 36.1; WDL-only 23.5 / 17.7 | split; still 5.5% bigger than combined F2 at the same block sizes |
| **F1**: combined cells, zstd-19 4K | 8,021,622,902 | 0.988 | **12.4 / 10.5** (8.7 with `--mmap`) | **drop-in replacement, essentially free, 3.6x faster than today** |
| **production (current)** | 8,115,282,903 | 1.000 | 45.0 / 40.1 | LZMA, 4K cells — today's baseline |
| **F7**: split, WDL 4K + MAG 16K (zstd-19) | 8,461,954,009 | 1.043 | value 20.0 / 16.9; WDL-only 10.6 / 8.7 | split; *larger than production itself* |

Two extra reference points, same warm/1 MB-cache measurement: the fully decoded, all-in-RAM case is
**0.8 µs** for any format (the ceiling everything else approaches as cache size grows); a 4 KB random read
that is cold on an SSD costs **~105 µs** on top of whichever decode cost above applies.

**The split (F7/F8) never wins on size at whole-set scale**, and its value-probe latency is *worse* than the
equivalent combined format (F7 value 20.0 µs vs. F2 combined 28.3 µs is close, but F1 combined at 12.4 µs beats
both). Split only pays where a **cheap win/draw/loss answer alone** is wanted (its WDL-only latency, 10.6-23.5 µs,
beats a full value probe) — see section B.

## B. WDL-only (win/draw/loss, no distances — not a full DTM replacement)

Measured as a possible companion/accelerator alongside a full DTM set, or standalone for the 8% of information
that is win/draw/loss. Sizes are true whole-set totals; latencies are the same 6-endgame sample as above.

| variant | bytes (both sides) | vs Syzygy `.rtbw` (396,105,616) | WDL-probe latency (µs, rand / walk) | note |
|---|---:|---:|---|---|
| V0 exact (illegal cells keep their own symbol) | 694,042,096 – 1,118,278,485 | 1.75x – 2.82x | — | depending on codec/block |
| V1 (illegal cells don't-care) | 475,233,882 – 711,131,071 | 1.20x – 1.80x | — | |
| V2 (V1 + capture-reachable cells also don't-care) | 357,580,117 – 490,004,328 | 0.90x – 1.24x | — | |
| **best coder per endgame (real files, verified)** | **353,937,382** | **0.89x** | — | smallest measured; LZMA 1M or zstd 1M per endgame |
| F9 (lz4, 4K WDL blocks, sample-config) | (sample-scale only) | — | **4.5 / 3.3** | fastest WDL probe measured |
| F7 (zstd 16K WDL / 4K MAG, whole-set size above) | 7,622,862,229 total w/ MAG | — | 10.6 / 8.7 | |
| F8 (zstd 64K WDL / 16K MAG, whole-set size above) | as F8 row above | — | 23.5 / 17.7 | |

## C. The complete packages (DTM + optional WDL), whole set

| package | total bytes | vs today |
|---|---:|---:|
| combined cells LZMA 1M + WDL-only V2 | 5,291,701,809 | 0.652 |
| combined cells LZMA 16M + WDL-only V2 | 4,749,489,002 | 0.585 |
| **combined cells LZMA 64M + WDL-only V2** | **4,507,794,512** | **0.555** |
| ...with the one-side cut on the DTM | 2,236,234,344 | 0.276 |
| zstd-19 16K (interactive tier) + WDL-only (zstd 64K) | ~7.71 GB | ~0.95 |

## For scale: other tablebase formats (not our methods — reference only)

| format | metric | bytes, same 145 endgames | warm random-probe latency |
|---|---|---:|---|
| Syzygy | WDL only | 396,105,616 | **~0.5-1 µs** (incl. capture search) |
| Syzygy | WDL + DTZ | 983,957,920 | DTZ probe 1-6 µs |
| Gaviota | DTM (same metric as Felicity) | 7,025,792,015 | **~200 µs** (large blocks, CP4 decodes a whole block per miss) |
| **Felicity, production (today)** | DTM | 8,115,282,903 | 45.0 / 40.1 µs (rand / walk, warm, 1 MB cache) |

## What was tried and did not pay (spot-checked on individual endgames, not worth its own row above)

Syzygy-style pair-symbol + canonical-Huffman + 64-byte fixed-output-block coding (1.6x larger than LZMA on
this data), neighbour prediction (long-range exact repeats beat local smoothness), stronger general
compressors beyond LZMA's big window (PPMd, bzip2, brotli all behind; xz -9e ~2% ahead but not tried at
scale), interleaving the two sides (+14-17%), illegal-cell don't-cares inside an already-combined stream
(no effect — the illegal pattern is already cheap there), split with compacted (decisive-only) distances
(helps only when few cells are decisive).

## Bottom line

**Ship F1 or F2** (zstd-19, 4K or 16K cells, combined — no split) for the size/speed win with no format
redesign beyond versioning the header: F1 is a 12.4 µs probe (3.6x faster than
today) at essentially no size cost; F2 is -11% size at 28.3 µs. **Use the LZMA 64M archive tier** (optionally
with the one-side cut) if what's wanted is the smallest distributable/downloadable file, not random
probing — it has no per-cell random access at all. **Don't build the split** as a storage format: it is never
smaller than the equivalent combined stream and its value-probe latency doesn't beat F1/F2 either; build it
only if a search specifically wants WDL answers cheaper and independent of the exact distance (10-23 µs for
win/draw/loss alone, vs. 12-28 µs for the full value).
