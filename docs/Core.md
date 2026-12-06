# The board core (`src/base`, `src/chess`, `src/xq`)

See [Build.md](Build.md) for building.


## 1. What it is

Felicity EGTB needs a board: pieces, a piece list, move generation, make/takeback, FEN, flips and
check detection. The 2024 version had its own (`bslib`, in `src/base/funcs.*`, `types.*`, `base.*`).
It now uses a **simplified version of the board code of the Banksia tournament manager**:

| folder | what | namespace |
|---|---|---|
| `src/base/` | types, helpers, the board common to both families | `banksia` |
| `src/chess/` | the chess board | `banksia` |
| `src/xq/` | the xiangqi board and the chase judge | `banksia` |

The class, function and member names are Banksia's (`BoardData`, `BoardCore`, `ChessBoard`, `XqBoard`,
`Piece`, `Move`, `MoveFull`, `Hist`, `Side`, `FlipMode`, `ResultType`, `_make`/`make`, `_gen`/`gen`,
`_isIncheck`/`isIncheck`, `pieceList`, `getFen`/`setFen`, ...). That is the point: the prober in `src/fegtb/`
compiles unchanged in Felicity EGTB and in the programs built on Banksia's board (Banksia GUI, MoonRiver, the
Banksia tournament manager).

The core is compiled twice: `_CHESS_` gives a 64-square board and `PieceType` = `PieceTypeStd`; `_XIANGQI_`
gives 90 squares and `PieceTypeXq`. Felicity EGTB also defines `_FELICITY_CHESS_` / `_FELICITY_XQ_`, which the
tablebase code uses. `CMakeLists.txt` sets both pairs.


## 2. What was kept, what was removed

Everything is Banksia's code, cut down. Nothing was rewritten except where the table says so.

### `src/base`

| file | lines | kept | removed |
|---|---|---|---|
| `types.h` | 134 | integer aliases (`i16`..`u64`), `ChessVariant` (same order as Banksia: xq, jieqi, standard, chess960, none), `PieceTypeStd`, `PieceTypeXq`, the `PieceType`/`BOARD_SZ` macros, `Side`, `ResultType`, `ReasonType`, `FlipMode` | engine protocols, time controls, notation and PGN enums, Jieqi `COVER`, `EditDuty` |
| `comm.h/.cpp` | 101+239 | `Obj`, `chessVariant`, piece letters and coordinate names of both families, `isChessFamily`/`isXqFamily`, `getOriginFen`, `chessVariant2String`, `resultType2String`, `reasonType2String`, `side2String`/`string2Side`, `printText` | file-system hooks, app names, the rest of the string tables |
| `strutil.h/.cpp` | 57+149 | `toLower`, `toUpper`, `trim`, `rtrim`, `startsWith`, `endsWith`, `replaceString`, `splitString` (both overloads) | the rest |
| `fileutil.h/.cpp` | 55+172 | `getFileName`, `getFileNameAndExt`, `getFolder`, `listdir`, `getFileSize`, `fileExists` | process control, working folder, path conversion and the other helpers |
| `enginescore.h` | 220 | `Result`, `Piece` (type, idx, side), `Move`, `MoveFull` (with `score`, `hasPromotion`), `HistBasic`, a lean `Hist` (move, cap, enpassant, castled, castleRights, quietCnt, flag) | `EngineScore`, PV, node/depth statistics, the `Hist` fields for hash keys, SAN, clocks, comments |
| `base.h/.cpp` | 374+510 | `BoardData`, `BoardCore`: pieces, piece list, FEN, make/takeback, gen, isIncheck, flip, validity | see below |

Differences of `BoardData` / `BoardCore` from Banksia, all for speed or because nothing here uses them:

- `pieces` is a fixed array `Piece pieces[BOARD_SZ]`, not a `std::vector`.
- **No mutex.** In Banksia the functions without a leading underscore take a lock and call the underscore
  version; here both do the same, without a lock. A board is used by one thread at a time (the generator
  gives every thread its own boards).
- **No hash key** (no `hashKey`, no Zobrist tables, no incremental key update in `make`). A tablebase index
  replaces it.
- No status, no rule adjudication, no result by repetition/50 moves, no PGN/EPD/SAN/other notations.
- `findKing()` reads `pieceList[side][0]` instead of scanning the board.
- `flip()` moves only the pieces of the piece list and rebuilds the list in square order (the same list and piece
  indexes as a full-board swap plus `pieceList_setupAll()`); the generator flips a board for almost every
  position, so a full-board flip was the largest speed loss. It doesn't keep a history.
- `isLegal()` is a pure virtual (the tablebase code asks whether a set-up position is legal) and `perft()`
  is added for testing.
- `attackerCnt()` and `hasAttackers()` are pure virtual, defined by each board; `movesCarryPromotion()` (chess)
  and `flipSwapsSides()` (xiangqi) replace tests of the variant in the common code.

### `src/chess`

| file | lines | notes |
|---|---|---|
| `chess.h/.cpp` | 157+1383 | standard chess only: no Chess960, hash, ECO, Syzygy guard, SAN, SEE, status or move formats |

- `_gen()` iterates the piece list instead of the board.
- `isLegal()`: Kings must not be next to each other (file and rank distance both at most 1 is illegal).
- `flip()` clears castling rights and en passant, then calls `BoardCore::flip`, which maps every piece with
  `csFlip()`; that also knows the diagonal modes `flipVH`, `flipHV`, `rotate90`, `rotate270` used by the
  pawnless tablebase keys.
- The composition tables `flipflip_h`/`flipflip_v` are corrected (six entries were wrong in the 2024 version).
- The take-back of a promotion keeps the pawn's piece index.
- `_setFenComplete()` stays protected.

### `src/xq`

| file | lines | notes |
|---|---|---|
| `xq.h/.cpp` | 119+986 | xiangqi only: no Jieqi, no covered pieces, hash, ECO, SAN, SEE, captured-piece counts |
| `xqchasejudge.*`, `xqchaselist.*`, `xqchaserecord.*` | 1332 | **not** Banksia's versions: Felicity's own chase judge, with the `banksia` names |

- `_gen()` iterates the piece list.
- `_isIncheck()` checks only the pieces that can give check (not Advisors and Elephants).
- `isValid()` does not require the captured-piece counts that Banksia keeps for Jieqi.
- `isLegal()` checks that the Kings don't face each other on an open file.
- `ruleRepetition()` calls `XqChaseJudge::evaluate`.
- `pieceList_isDraw()` checks piece-list slots 5..15 of both sides (all attackers); the 2024 version checked
  slots 4..7.

The chase judge is the one exception to "Banksia's code": the generator's perpetual check/chase detection
(`src/fegtbgen/perpetuation_xq.cpp`) drives it through `addBoard`/`removeLastBoard` and `XqChaseListPair`,
which Banksia's version (built for game adjudication) does not have. The generated files depend on this code, so
it stays as it was; only names and warnings changed.


## 3. What was added for Felicity EGTB

- `perft()` in `BoardCore` (used by `fegtb -perft N -fen ...`).
- `isLegal()` as described above.
- In the generator, not the core: `src/fegtbgen/defs.h` adds `getXSide`, `ROOK`, `FirstAttacker`, `COL`,
  `ROW` and `STRING_PATH_SLASH`; `src/fegtbgen/genlib.*` adds `now`, `isInteger`, `flip` (both overloads),
  `charactorToPieceType` and `pieceTypeName`, which came from the old `bslib::Funcs`.


## 4. Rules for changing it

1. **Don't add Banksia features back** (hash keys, locks, notations, ECO, Jieqi). If the generator needs a
   helper, put it in `src/fegtbgen/genlib.*` or `defs.h`.
2. **Keep the names.** The prober in `src/fegtb/` must keep compiling with Banksia's board; renaming a core
   function here breaks that. The prober is also compiled into Qt applications, so `slots`, `signals` and
   `emit` must not be used as identifiers - Qt defines them as macros.
3. Includes are written from the source root (`"base/comm.h"`, not `"../base/comm.h"`); every build passes
   `-I src`.
4. Test a change with perft (`fegtb -perft 5`: 4,865,609 nodes; `fegtbxq -perft 4`: 3,290,240) and by comparing
   generated files byte for byte with those of the build before.


## 5. Licence

The files carry Felicity EGTB's MIT header. The code is derived from Banksia, which is GPLv3; all of it is by
the author of both projects, who publishes it here under MIT. Code contributed to Banksia by anyone else must
not be copied into this tree without that person's permission.
