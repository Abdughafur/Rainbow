# Rainbow Architecture

## Design goals

1. Correct chess rules first. Speed is useful only after correctness is tested.
2. Clear module boundaries with small public interfaces.
3. No hidden allocations in the search hot path.
4. Portable C++20, Windows first, no external runtime dependencies.
5. Room for NNUE and stronger search without rewriting the board or UCI layer.

## Module map

| Module | Files | Responsibility |
|---|---|---|
| Core | `src/core/types.*`, `bitboard.*`, `attacks.*` | Piece/Color/Square/Move types, bit helpers, precomputed leaper attacks and sliding ray scans. |
| Board | `src/board/board.*`, `zobrist.*` | Position state, FEN, make/unmake, null move, attacks on squares, repetition, insufficient material, incremental Zobrist hash. |
| Position | `src/position/position.*` | Parse and apply UCI moves, set up startpos/FEN positions, find legal moves by from/to/promotion. |
| Move generation | `src/movegen/movegen.*` | Pseudo-legal generation, legality filtering, castling rules, perft/divide support. |
| Evaluation | `src/evaluation/evaluate.*`, `pawn_structure.*`, `king_safety.*` | Tapered classical evaluation and evaluator facade with optional NNUE. |
| NNUE | `src/nnue/nnue.*` | Validate and load `RNBWNN01` networks, quantized forward pass. |
| Transposition table | `src/transposition/transposition_table.*` | Power-of-two shared table with atomic key/data words, generation aging and hashfull sampling. |
| Search | `src/search/search.*`, `searcher.*`, `move_ordering.*`, `time_manager.*` | SearchManager (Lazy SMP, limits, best move), Searcher (negamax, quiescence, root, PV, MultiPV), move ordering and SEE, and time management. |
| UCI | `src/uci/uci.*` | stdin command loop, options, async search thread, debug/bench commands, output serialization. |
| Entry point | `src/main.cpp` | Constructs UCI and runs the loop. |
| Test tooling | `tests/unit`, `tests/perft`, `tests/regression`, `tests/tactical`, `tests/uci`, `match/run_match.py` | Correctness, perft, regression, tactical, UCI smoke and match/self-play tooling. |

`src/threading/` is not a separate directory in 0.1.1. Lazy SMP is small enough
that its thread management sits in `SearchManager` (`src/search/search.cpp`).
Adding an empty module would not improve the design. If a persistent thread
pool, NUMA control or shared history tables are added later, they can move
into `src/threading/` with a real interface. Time management is large enough to
have its own `src/search/time_manager.*` module.

## Board representation

- Squares are `0..63`, with a1 = 0 and h8 = 63. `Square` is an `int` alias and
  `SQ_NONE` is 64.
- Pieces are `color * 6 + (type - 1)`, so 0..11 are valid pieces and 12 is
  `NO_PIECE`. `PieceType` is `PAWN=1 .. KING=6`.
- `Board` stores six bitboards per colour, occupancy per colour, one combined
  occupancy bitboard, and a 64-entry mailbox.
- Sliding attacks are computed by table-driven ray scans (`src/core/attacks.cpp`).
  Four directions are scanned per slider. This is slower than magic bitboards
  but small, portable and easy to test. Perft reaches roughly 9-14 Mnps on
  the development machine depending on load.
- The board keeps an undo stack. `Undo` stores the previous key, move, captured
  piece and square, castling rights, en passant square, halfmove clock and
  fullmove number. Unmake restores state directly instead of recomputing it.
  `Board` reserves undo capacity for a long search line to avoid reallocations
  in the hot path.
- The incremental Zobrist key covers pieces, side to move, castling rights and
  the en passant file. Tests compare it with a full recomputation after moves.

## Move encoding

A `Move` packs into 32 bits:

- bits 0-5: from square
- bits 6-11: to square
- bits 12-14: promotion piece type (0 = none, 2..5 = knight..queen)
- bits 15-19: flags (capture, double push, en passant, castle, promotion)

The low 16 bits (from, to, promotion) are stored in the transposition table.
Equality for TT and UCI matching uses from/to/promotion and ignores flags
(`sameMove`), because flags are reconstructed by legal move generation.

## Move generation

1. `generatePseudoLegal` emits pawn pushes, double pushes, captures, en passant,
   four promotion pieces per promotion move, knight/bishop/rook/queen/king
   moves and castling.
2. `generateLegal(Board&)` copies nothing: it makes each pseudo-legal move on
   the supplied board, checks that the moving side's king is not attacked,
   then unmakes the move. `generateLegal(const Board&)` makes one board copy
   and calls the same generator for callers with a const board.
3. Castling has extra checks in `Board::canCastle`: rights, king and rook on
   home squares, all squares between them empty (including b1/b8 for
   queenside), king not in check, and no attacked transit or destination square.

Search calls the mutable overload at every node, avoiding the board and undo
vector copy that was present in 0.1.0. The const overload remains as a safe
convenience for `findLegalMove` and test code.

## Draw rules

- **Fifty-move rule**: halfmove clock >= 100 in `Board::isFiftyMoveDraw`.
- **Insufficient material** (`K vs K`, `K+minor vs K`, only bishops on one
  colour complex). `K+NN vs K` is not treated as dead because checkmate remains
  possible with cooperation.
- **Repetition**: `Board::repetitionCount` scans prior Zobrist keys back to the
  last irreversible move or null-move boundary. Search treats a position that
  has occurred once earlier as a draw (twofold). The engine reports scores, not
  threefold claims; GUIs handle claims.

## Transposition table

The table is an array of entries, each holding an atomic 64-bit key and an
atomic 64-bit data word. Data packs the best move, score, depth, bound and
6-bit generation. Probes read data, then key, and validate the key before use,
so torn concurrent updates cannot return an unverified entry. Replacement
keeps deeper entries within a small margin and prefers matching keys and the
current generation. Sizes are rounded down to a power of two. `resize` and
`clear` happen only while idle (UCI calls `ensureIdle`). `hashfull()` samples
up to 1000 slots and reports occupied permille for UCI info.

## Search and threading

`SearchManager` owns the shared state: transposition table, evaluator, limits,
time manager, stop flag, node counter, deadlines, and a mutex-protected
best-move slot. `Searcher` is per-thread and owns its board copy, move orderer,
killers, history, capture history, continuation history, countermove table, PV
table and node check counter. Helpers run the same iterative deepening with
different start depths and write completions to the shared slot. The main
thread emits UCI info and its best move is preferred; a fallback move
guarantees a legal `bestmove` even if a search is stopped immediately.

A mutex guards the shared pointer during search startup and stop/ponderhit, so
an immediate `stop` cannot race with a worker installing its shared state.
`TimeManager` is configured before worker threads start and is read-only while
they run. See [SEARCH.md](SEARCH.md).

## UCI threading model

UCI's command loop never blocks on a search. `go` starts a worker thread running
`SearchManager::search`. The worker prints `info` lines and finally `bestmove`.
The command loop stays free to answer `isready` and to receive `stop`,
`ponderhit`, `debug` or `quit`. `ensureIdle` is called before commands that
must not race with a search (`position`, `setoption`, `ucinewgame`, a new `go`,
`bench`). Output is serialized by a mutex at line granularity, so protocol
lines cannot be interleaved mid-line. The `bench` command runs synchronously
while idle and emits only `info string bench ...` summary lines.

## Error handling and memory

- FEN validation uses a temporary board; a rejected FEN never corrupts the
  current board. UCI reports failures as `info string` lines.
- The transposition table uses RAII (`unique_ptr<Entry[]>`); no manual `new`.
- Search does not allocate per node except `std::vector` root line results.
  Move lists are fixed arrays on the stack.
- NNUE files are checked for magic, version, shape and exact byte size before
  replacing the active network.

## Known architectural limits

- No SEE-aware pin detection, no singular extensions, no incremental NNUE
  accumulator, no tablebases, no book.
- Move generation still uses make/unmake legality filtering rather than a
  direct legal generator. This is correct and reasonably fast but computes
  more work than a specialized generator.
- Board copies at the root still copy their undo history (needed for
  repetition detection). Search nodes avoid copies through in-place generation.
- Zobrist keys always include an en passant file after a double push, even when
  no enemy pawn can capture. This is legal for FEN and does not break
  repetition detection after irreversible pawn moves, but it makes some
  equivalent positions hash differently.
