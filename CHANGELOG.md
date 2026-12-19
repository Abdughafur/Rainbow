# Changelog

All notable changes to Rainbow are recorded here. The project follows semantic
versioning once it reaches 1.0.

## [0.1.1] - 2026-12-19

Engineering and playing-strength upgrade over 0.1.0. The engine remains an
independent classical C++20 chess engine. No Stockfish source code was used or
copied, and no trained NNUE network is bundled.

### Added

- Static exchange evaluation (SEE) with least-valuable-attacker resolution.
  SEE is used for capture ordering, losing-capture ordering and quiescence
  pruning, with an early exit for captures by a strictly cheaper attacker.
- Capture history, countermove table, continuation history and piece-square
  history in `MoveOrderer`. Continuation history is indexed by the previous
  piece context and current piece context and is cleared per search.
- Dedicated `TimeManager` (`src/search/time_manager.cpp`) for movetime, clock
  and increment limits, `Move Overhead`, dynamic soft deadlines based on best
  move and score stability, and an iteration-start guard.
- `Move Overhead` UCI option (0-5000 ms, default 30).
- Richer tapered evaluation: pawn islands, supported pawns, connected passed
  pawns, passed-pawn king proximity, knight and bishop outposts, seventh-rank
  rooks, connected rooks, enemy pawn pressure on the king ring, and an endgame
  mop-up term for a lone defending king against queen/rook material.
- Shared pawn attack maps per evaluation instead of rebuilding them for each
  colour.
- In-place legal move generation (`generateLegal(Board&)`), removing a full
  board copy (including the undo vector) from every search node.
- Transposition table `hashfull()` sampling and UCI `hashfull` info field.
- UCI `currmove` / `currmovenumber` info lines for deeper root searches.
- UCI `debug on|off` handling and a synchronous `bench [depth] [threads]`
  command with UCI-clean `info string bench ...` output.
- Tactical test executable `rainbow_tactical` with nine forced tactical
  positions.
- Match and self-play runner `match/run_match.py` with fixed opening set,
  colour swapping, movetime or fixed-node control, PGN output, per-engine UCI
  logs and an approximate Elo confidence interval.
- Recorded self-play and Rainbow 0.1.1 vs Rainbow 0.1.0 PGN games under
  `match/pgn/`.
- Optional `RAINBOW_ENABLE_LTO` CMake option for Release builds.
- Improved search selectivity: improving flag, reverse-futility margins,
  futility and late-move pruning bounds, SEE-aware quiescence, history-aware
  LMR, and a parent-null-move guard.
- Expanded unit tests: SEE, move ordering, time manager, evaluation symmetry,
  connected passers, mop-up, tempo, TT hashfull, and info hashfull output.

### Fixed

- `setoption name Clear Hash` without a `value` field now clears the hash.
  The parser previously required at least five tokens and ignored the button.
- The shared search-state pointer is now guarded by a mutex while a search is
  starting or stopping, removing a startup data race between `go` and `stop`.
- Root and internal quiet-cutoff updates now use the correct pre-move board
  state and previous-move context.
- Time deadlines are recalculated correctly on `ponderhit` through the shared
  time manager.
- Version updated to 0.1.1 in the engine identity and build configuration.

### Verified

- Perft suite: all six reference positions exact (startpos depth 5 4,865,609;
  Kiwipete depth 4 4,085,603; positions 3-6 exact).
- Unit suite: 1,666 / 1,666 checks passed.
- Regression suite: 185 / 185 checks passed.
- Tactical suite: 9 / 9 positions solved at fixed depth.
- UCI smoke test: passed, including options, MultiPV, Threads=2, immediate
  stop, ponderhit, timing limits, debug, bench and output hygiene.
- Self-play: 4 recorded games at 100 ms/move; see
  `match/pgn/rainbow-0.1.1-selfplay.pgn`.
- Rainbow 0.1.1 vs Rainbow 0.1.0: 12 recorded games at 100 ms/move; see
  `match/pgn/rainbow-0.1.1-vs-0.1.0.pgn` and the summary below.
- LTO configuration compiled with MinGW GCC 16.2; no LTO speedup was measured.

### Match result: Rainbow 0.1.1 vs Rainbow 0.1.0

Twelve games at 100 ms/move with balanced openings, 0.1.1 as engine A, both
on the same machine:

- W-D-L for 0.1.1: 7-2-3 (66.67%).
- Approximate Elo difference 0.1.1 - 0.1.0: +120.4, 95% interval -51.6 to
  +395.8 (normal approximation).
- PGN: `match/pgn/rainbow-0.1.1-vs-0.1.0.pgn`; summary and UCI logs are in
  `match/pgn/` and `match/logs/`.

The point estimate favours 0.1.1, but the 95% interval includes zero and 12
games is a small sample. Treat this as a reproducible baseline, not a proven
rating gain. No Stockfish match was possible because Stockfish was not
installed.

Self-play: 4 games at 100 ms/move in
`match/pgn/rainbow-0.1.1-selfplay.pgn`, W-D-L for the A label 0-1-3. Same-engine
self-play is deterministic apart from colour and opening, so this is a workflow
check, not a strength measurement.

### Known limitations

- No trained NNUE network. The `RNBWNN01` loader and inference path remain
  functional and are tested with synthetic weights only; inference is still a
  full accumulator rebuild, not incremental. The classical evaluator is the
  default and fallback.
- No singular extensions, ProbCut or razoring yet. SEE does not resolve pins;
  quiescence uses it as a heuristic, not as a proof of legality.
- No Syzygy tablebases, opening book or Chess960.
- `go searchmoves` and `go mate` are not implemented.
- `TimeManager` uses a hand-selected move allocation (28 moves when
  `movestogo` is absent) and stability scaling. It is tested for limits and
  basic stability, not tuned across a large game corpus.
- The only controlled matches in this release are against Rainbow 0.1.0 and
  itself. Stockfish was not installed on the development machine, so no
  Stockfish games or Elo figure are claimed.
- AddressSanitizer/UndefinedBehaviorSanitizer still require a Linux/macOS
  toolchain; MinGW-w64 UCRT64 lacks `libsanitizer.spec`.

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
