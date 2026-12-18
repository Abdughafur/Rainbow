# Rainbow Search

## Overview

Search is iterative-deepening negamax with alpha-beta, principal variation
search and quiescence. `SearchManager` handles limits, time, Lazy SMP helpers
and best-move selection. `Searcher` contains the tree search for one thread.

## Limits and time management

`SearchLimits` supports `depth`, `nodes`, `movetime`, `wtime`/`btime`,
`winc`/`binc`, `movestogo`, `infinite` and `ponder`.

- The side to move's clock is copied into canonical `wtime`/`winc` fields by
  `SearchManager`, so the deadline code handles both colours identically.
- With `movetime N`, the hard deadline is `start + N ms - min(N/20, 20 ms)`.
- With a clock and no `movestogo`, Rainbow assumes 28 moves for the current
  phase. Allocation is `time / moves + 0.75 * increment`, capped at 80% of the
  remaining clock. The soft deadline is 55% and the hard deadline is 88% of
  that allocation.
- The soft deadline is checked between iterations. The hard deadline is checked
  every 1024 nodes.
- Node limits are checked every 1024 nodes against the shared atomic counter.
- During `go ponder`, node and time limits are ignored until `ponderhit`.
  `ponderhit` sets the start time to now and computes deadlines from the saved
  limits.
- `go infinite` searches to depth 64 and then waits for `stop`. `stop` is also
  honoured if it arrives before the search thread has fully started, through a
  pending-stop flag consumed at search start.
- Maximum nominal depth is 64; check extensions can push the selective depth
  higher. `MAX_PLY` is 128 and protects against stack overflow.

## Iterative deepening and aspiration

Depths start at 1 for the main thread and at 1, 2 or 3 for helpers (based on
thread id) to diversify. For the first MultiPV line at depth 4 and later, the
root is searched with an aspiration window of +/-25 cp around the previous
score. On a fail-high or fail-low the position is re-searched with a full
window. This is simple and safe; widening windows instead of a full re-search
would save some nodes.

MultiPV searches the root once per line. After each line, its best root move is
excluded from the next root search. Helper threads also compute MultiPV lines
for code simplicity, although their lines are not printed.

## Root search

`Searcher::rootSearch` generates legal moves, filters excluded moves, and
orders them by:

1. previous iteration's best move,
2. transposition-table move,
3. previous root score,
4. normal move ordering.

At the root, the first move is searched with the full window, later moves with
a null-window PVS search and a re-search when they beat alpha. The principal
variation is stored in a triangular PV table. Completed root searches store an
exact, upper or lower bound in the transposition table.

## Negamax

At each node:

1. Check stop/time; count the node.
2. At non-root nodes, declare a draw for fifty-move, insufficient material or
   repetition, and apply mate-distance pruning.
3. If depth <= 0, enter quiescence.
4. Extend by one ply when in check.
5. Probe the transposition table. At non-PV nodes, return on a sufficient
   exact/lower/upper entry at depth >= required depth.
6. Compute static evaluation when not in check.
7. At non-PV, non-check nodes:
   - Reverse futility pruning at depth <= 6: return static eval if
     `eval - 80 * depth >= beta`.
   - Null move pruning at depth >= 3 if static eval >= beta, the side has
     non-pawn material and beta is not a mate score. Reduction is
     `2 + depth/4 + min(3, (eval - beta)/200)`.
8. Generate and order legal moves. No legal moves means checkmate
   (`-MATE + ply`) or stalemate (0).
9. Search moves with PVS. Later quiet moves at depth >= 3 and after at least
   three moves get a reduction of 1, plus one more after six moves, plus one
   more after twelve moves at depth >= 6. Reduced searches are re-searched at
   full depth when they beat alpha.
10. Store the bound and best move in the transposition table.

Futility pruning skips late quiet moves when not in check, at depth <= 5, and
`staticEval + 100 + 85 * depth <= alpha`.

Mate scores are converted between tree-relative and table-relative values by
adding or subtracting the ply on store and probe.

## Quiescence

Quiescence searches captures and promotions only, except when in check, when
all legal evasions are searched. Without check, the static evaluation is the
initial score; if it reaches beta the node returns immediately. Captures that
cannot raise alpha even after adding the victim value plus 200 cp are skipped
(delta pruning). Capture ordering uses MVV-LVA via the move orderer. There is no
SEE, so losing captures are searched (and pruned only by delta pruning).

## Move ordering

`MoveOrderer` is per-thread:

- TT move: highest priority.
- Captures: MVV-LVA, scaled above quiet moves; en passant uses a pawn victim.
- Promotions: high priority.
- Killers: two quiet moves per ply.
- Castling: small bonus over history.
- History: `history[color][from][to]`, increased by `depth^2` on a quiet beta
  cutoff, halved when any entry exceeds 8000.

History is indexed only by from/to, not by piece, which is simple but less
selective than piece-to history. There are no countermoves or follow-up moves
yet.

## Transposition table usage

- Depth, score, bound, best move and generation are stored.
- Probe cutoffs apply only at non-PV nodes with sufficient depth. TT moves are
  always used for ordering when present.
- Mate scores are ply-corrected.
- Replacement policy: a same-key entry is kept if it is a deeper exact entry;
  otherwise it is replaced unless much deeper. Different-key slots are replaced
  unless the old entry is from the current generation and much deeper.
- The table is shared by all threads through atomics. See
  [ARCHITECTURE.md](ARCHITECTURE.md).

## Lazy SMP

- `Threads = 1` is the default and the reference configuration.
- With more threads, helpers run the same search on their own board and
  heuristics. They share the transposition table, stop flag, node counter and a
  mutex-protected best move plus depth.
- The main thread prints UCI info. Its final best move is used; if it has none
  (for example because of an immediate `stop`), the best shared move is used,
  then a legal fallback from the root.
- Helpers stop when the main search ends because the stop flag is set before
  they are joined.
- No shared history or shared killer tables are used, so helper diversity
  comes from different start depths and search timing.

The current development benchmark did not show a reliable speedup from 2
threads at shallow depth 8; Lazy SMP typically needs greater depth to pay off.
Do not treat 2-thread scaling as established until measured properly.

## Verified search behaviour

Unit and regression tests check:

- mate in one (`Ra8#`) returns `a1a8` and `score mate 1`,
- Scholar's mate (`Qxf7#`) is found from the move sequence,
- MultiPV returns multiple lines,
- node-limited search with two threads returns a legal move,
- stalemate returns `bestmove 0000`,
- insufficient material is scored 0.

These are correctness checks, not strength measurements. No Elo rating has
been measured yet.

## Planned improvements

1. SEE for losing-capture pruning and ordering.
2. Countermove, follow-up and piece-to history.
3. Better time management using stability of best move and score.
4. Singular extensions, razoring, probcut only after controlled testing.
5. Tapered/tuned LMR and futility margins from self-play.
6. Shared history tables and NUMA-aware thread placement for large machines.
7. Optional separate thread pool module once threading grows beyond Lazy SMP.
