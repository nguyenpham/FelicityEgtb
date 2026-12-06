# A 128-bit checksum in every Felicity file

A Felicity file carries its own 128-bit checksum at the end, so a program can check a whole set.

## 1. Format

| item | value |
|---|---|
| where | bytes 112..127 of the 128-byte header: `EgtbFileHeader::checksum` (8 bytes) and the first 8 of `reserver` (`fegtbfile.h`). All zero in files written by older versions, never read by the prober or the generator, so **the file does not grow, the signature does not change, and an old prober still reads a stamped file** |
| value | the first 16 bytes of the SHA-256 of the whole file, **with bytes 112..127 taken as zero** (so that writing the value does not change what it is the hash of) |
| none yet | all 16 bytes zero |
| code | `src/fegtb/fegtbchecksum.{h,cpp}` (own SHA-256, no libraries), `static_assert` of the offsets in `EgtbFileHeader::checkLayout()`; `fegtb::verifyFileChecksum` for programs that use the prober |

Why SHA-256 cut to 128 bits and not CityHash like Syzygy's: it has no hardware requirement (`CityHashCrc` needs
SSE4.2), is checkable with any `shasum`/Python (`hashlib.sha256(file with bytes 112..127 zeroed).hexdigest()[:32]`),
and a file's full SHA-256 in a `SHA256SUMS` list stays a separate, stronger check.

## 2. Stamping is a separate process: `fegtbsum`

```
fegtbsum stamp  [-f] PATH...    write the checksum into every file that has none (-f: replace it as well)
fegtbsum verify PATH...         recompute and compare; exit code 1 if any file is bad
fegtbsum show   PATH...         stored value, computed value, file
```

`PATH` is a `.fegtb` / `.fexq` file or a folder (recursive). One thread, one read of each file, only the 16 header
bytes are written, so it can run on a busy machine at any time after the files were generated. It has no board code
(`src/fegtbsum.cpp` + `src/fegtb/fegtbchecksum.cpp`); CMake builds it with the rest (`build/bin/fegtbsum`), or
directly:

```sh
c++ -std=c++20 -O2 -Isrc src/fegtbsum.cpp src/fegtb/fegtbchecksum.cpp -o fegtbsum
```

The generator writes new files with zero there; stamp them afterwards. A file that is rewritten must be stamped
again.

## 3. Checked

* `fegtbsum` against Python's `hashlib` on `knkn.w.fegtb`: the same 32 hex digits.
* `cmp -l` between a stamped and the original file shows exactly 16 differing bytes.
* The chess 3-5 men sets (3 x 145 files) and the xiangqi sets with one and two attackers (1,690 files) were stamped
  and verified: all good.
* A file with one byte changed after stamping is reported bad.

Note: stamping changes a file's full SHA-256, so a `SHA256SUMS` list must be made after stamping.
