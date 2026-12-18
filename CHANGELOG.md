# Changelog

All notable changes to Rainbow are recorded here. The project follows semantic
versioning once it reaches 1.0.

## [0.1.0] - 2026-12-18

First working release. It is a complete classical chess engine with a UCI
interface, but it is not yet competitive with top engines.

### Added

- Bitboard board representation, Zobrist hashing, FEN parsing and
  serialization, and position validation.
- Legal move generation for all standard chess rules: captures, castling, en
  passant, promotions, checks, pins and checkmate/stalemate detection.
- Make/unmake with an undo stack, null-move support and hash consistency tests.
- Draw detection: threefold repetition tracking (twofold inside search),
  fifty-move rule and insufficient material.
- Classical tapered evaluation: material, piece-square tables, mobility, pawn
  structure, passed pawns, bishop pair, rook file activity, space and king
  safety.
- Modular NNUE inference module (`768 -> 128 -> 1`, quantized, custom `RNBWNN01`
  format) with a validated file loader and UCI `EvalFile` option. No trained
  network is shipped.
- Negamax search with alpha-beta, principal variation search, quiescence
  search, iterative deepening, aspiration windows, transposition table, null
  move pruning, late move reductions, reverse futility pruning, futility
  pruning, delta pruning, mate-distance pruning, check extensions, killer
  moves, history heuristic and MVV-LVA ordering.
- Power-of-two transposition table with atomic entries, depth, score, bound,
  best move, generation aging and configurable hash size.
- Lazy SMP multi-threaded search sharing the transposition table.
- UCI front end with `uci`, `isready`, `ucinewgame`, `position`, `go`, `stop`,
  `ponderhit` and `quit`; options `Hash`, `Threads`, `Clear Hash`, `MultiPV`,
  `Ponder` and `EvalFile`.
- Asynchronous search thread so `isready` and `stop` work during a search.
- Perft, unit, regression and UCI integration tests, plus a benchmark tool.
- CMake build with Release and Debug modes, warnings, optional sanitizers and
  static MinGW runtime.

### Verified

- Perft suite for six standard reference positions (all exact).
- Unit suite (1,613 checks), regression suite (185 checks) and UCI smoke test.
- Benchmark at depth 8 on the development machine.

### Known limitations

- No trained NNUE network. NNUE inference is functional but its playing
  strength is not validated.
- No SEE, no countermove/follow-up history, no singular extensions or other
  advanced selectivity.
- Only one evaluation network shape is supported, and it is rebuilt from
  scratch at every evaluation (no incremental accumulator).
- No Syzygy tablebases, no opening book, no Chess960.
- `go searchmoves` and `go mate` are not implemented.
- No controlled match results against external engines yet.
- Move generation uses classical ray scans rather than magic bitboards.
- The AddressSanitizer/UndefinedBehaviorSanitizer build option was not run:
  the MinGW-w64 UCRT64 toolchain lacks `libsanitizer.spec` and failed to link.
  Use it with a Linux/macOS GCC or Clang toolchain.
