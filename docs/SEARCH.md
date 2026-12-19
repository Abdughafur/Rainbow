# Rainbow Search

## Overview

Search is iterative-deepening negamax with alpha-beta, principal variation
search and quiescence. `SearchManager` handles limits, Lazy SMP helpers and
best-move selection. `Searcher` contains the tree search for one thread, and
`TimeManager` (`src/search/time_manager.*`) owns deadline and allocation
policy.

## Limits and time management

`SearchLimits` supports `depth`, `nodes`, `movetime`, `wtime`/`btime`,
`winc`/`binc`, `movestogo`, `infinite`, `ponder` and `moveOverhead`.

`SearchManager` copies the side-to-move clock into canonical `wtime`/`winc`
fields before configuring `TimeManager`, so both colours use the same code.
`TimeManager::calculate()` produces three values in nanoseconds:

- `allocationNs`: the base move budget;
- `softNs`: the base point at which the main thread may stop between
  iterations;
- `hardNs`: the deadline checked during search, which stops even mid-iteration.

Rules:

- `movetime N`: subtract `min(Move Overhead, N/4)` as real overhead, with a
  1 ms floor. Hard and soft deadlines equal the effective budget. With the
  default 30 ms overhead, `go movetime 250` has a 220 ms effective budget.
- Clock with no `movestogo`: treat `wtime` as the side-to-move clock, subtract
  `Move Overhead`, assume 28 moves, and allocate
  `timeLeft / 28 + 0.75 * increment`. Allocation is capped at 72% of the
  remaining clock. Hard deadline is 95% of allocation; base soft deadline is
  58%.
- Clock with `movestogo M`: assume `M` moves, same formula, cap 90% when
  `M == 1`, otherwise 72%.
- `go infinite` and pondering have zero deadlines. Node and time limits are
  ignored during pondering until `ponderhit`.
- `ponderhit` resets the start time to now, switches off ponder mode and
  recalculates deadlines through the shared `TimeManager`.

Dynamic soft scaling: after depth 5, if the best move has stayed the same for
at least two completed iterations, soft moves to 70% of allocation; if the
score also stayed within 20 cp for two iterations, soft moves to 82%. It never
shortens below the base 58% soft deadline. Before starting a new iteration,
`shouldStartNextIteration()` refuses to start when less than
`max(lastIterationNs / 2, 2 ms)` remains before the hard deadline. Hard checks
run every 1024 nodes against the shared atomic deadline; node limits use the
same check interval.

`stop` sets a shared atomic flag and is also honoured through a pending-stop
flag if it arrives before the worker has installed its shared state. When a
search is interrupted, the last completed iterative-deepening result is kept;
if no iteration completed, the root fallback legal move is returned. The UCI
worker always emits `bestmove`.

## Iterative deepening and aspiration

Depths start at 1 for the main thread and at 1, 2 or 3 for helpers (based on
thread id) to diversify. For the first MultiPV line at depth 4 and later, the
root is searched with an aspiration window of +/-25 cp around the previous
score. On a fail-high or fail-low, the position is re-searched with a full
window. MultiPV root searches are not aspirated.

MultiPV searches the root once per line. After each line, its best root move is
excluded from the next root search. Helper threads also compute MultiPV lines
for code simplicity, although their lines are not printed.

During deeper root searches (depth >= 6), the main thread emits
`currmove` / `currmovenumber` info lines for every fourth root move after the
first. These lines include `nodes`, `nps`, `hashfull` and `time` so output
consumers always see complete timing context.

## Root search

`Searcher::rootSearch` generates legal moves in place, filters excluded moves,
and orders them by:

1. previous iteration's best move,
2. transposition-table move,
3. previous root score,
4. normal move ordering (SEE, capture history, killers, countermoves, history).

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
   exact/lower/upper entry at depth >= required depth. Mate scores are
   ply-corrected.
6. Compute static evaluation when not in check and derive the `improving` flag
   by comparing with the static evaluation two plies earlier.
7. At non-PV, non-check nodes:
   - Reverse futility pruning at depth <= 6: return static eval if
     `eval - (65 + (improving ? 25 : 0)) * depth >= beta`.
   - Null move pruning at depth >= 3 if static eval >= beta, the side has
     non-pawn material, beta is not a mate score and the parent was not a null
     move. Reduction is
     `2 + depth/4 + min(3, (eval - beta)/200)`, capped at `depth - 1`.
8. Generate legal moves and order them with `MoveOrderer`.
   No legal moves means checkmate (`-MATE + ply`) or stalemate (0).
9. Late quiet futility pruning at depth <= 5 when
   `staticEval + (improving ? 120 : 85) + 85 * depth <= alpha`.
   Late move pruning at depth <= 3 skips very late quiet non-PV moves when
   `staticEval + 120 + 80 * depth <= alpha` and `movesSearched >= 4 * depth`.
10. Search moves with PVS. Later quiet moves at depth >= 3 and after at least
    three moves get
    `reduction = 0.65 + log(depth) * log(movesSearched) / 2.25`, plus 0.75 for
    non-PV nodes, minus 0.40 when improving and minus 1.0 for killer/counter
    scores or better, clamped to `[0, depth - 2]`. A reduced search that beats
    alpha is re-searched at full depth.
11. On quiet beta cutoffs, update history, continuation history, killer and
    countermove tables. On capture cutoffs, update capture history.
12. Store the bound and best move in the transposition table.

## Quiescence

Quiescence searches captures and promotions only, except when in check, when
all legal evasions are searched. Without check, the static evaluation is the
initial score; if it reaches beta the node returns immediately. Captures with
negative SEE are skipped outside check. Delta pruning skips captures when
`standPat + victimValue + 200 < alpha`. Promotion moves are retained. Capture
and promotion ordering uses SEE, capture history, MVV-LVA and context history.
There are no quiet checks in quiescence yet.

## Static exchange evaluation

`staticExchangeEvaluation(board, move)` returns the material gain in centipawns
for the side to move after playing out the exchange on the destination square
with least-valuable-attacker choices. It handles en passant and promotions.
If a capturing piece is strictly cheaper than its victim, the function returns
the simple material gain without the full attacker loop; equal-value captures
run the full exchange so undefended pawn/piece captures outrank defended ones.
SEE ignores pins and does not prove legality; it is an ordering and pruning
heuristic.

## Move ordering

`MoveOrderer` is per-thread. `clear()` resets all tables at the start of each
search. It contains:

- transposition move: highest priority;
- winning/promotion captures: SEE plus MVV-LVA and capture history;
- equal-value captures: exact SEE result;
- promotions: high priority, with promotion value bonus;
- losing captures: below quiet moves;
- killers: two quiet moves per ply;
- countermoves: reply indexed by the previous move's from/to and current side;
- butterfly history: `history[color][from][to]`, increased by `depth^2`, halved
  when large;
- continuation history: `contHistory[prevPieceType][prevTo][curPieceType][to]`
  (stored as a flat 384 x 384 int16 table), increased by `depth^2` on quiet
  cutoffs and clamped to +/-16000;
- castling bonus over ordinary quiet history.

The capture history table is indexed by side, attacker type, destination and
victim type and is clamped to +/-4000.

## Transposition table usage

- Depth, score, bound, best move and generation are stored in two atomic
  64-bit words per entry. Probes read data before key and validate the key.
- Probe cutoffs apply only at non-PV nodes with sufficient depth. TT moves are
  always used for ordering when present.
- Mate scores are ply-corrected.
- Replacement policy: a same-key entry is kept if it is a deeper exact entry;
  otherwise it is replaced unless much deeper. Different-key slots are replaced
  unless the old entry is from the current generation and much deeper.
- `hashfull()` samples up to 1000 slots and returns occupied permille.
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
- A mutex guards the shared-state pointer while a search starts or stops, so an
  immediate `stop` cannot race with worker startup.

The benchmark did not show a reliable speedup from 2 threads at shallow depth
8. Lazy SMP typically needs greater depth to pay off. Do not treat 2-thread
scaling as established until measured properly.

## Verified search behaviour

Unit, regression and tactical tests check:

- mate in one (`Ra8#`) returns `a1a8` and `score mate 1`,
- Scholar's mate (`Qxf7#`) is found from the move sequence,
- a forced tactical suite of nine positions is solved at fixed depth,
- MultiPV returns multiple lines,
- node-limited search with two threads returns a legal move,
- stalemate returns `bestmove 0000`,
- insufficient material is scored 0,
- SEE returns expected values for defended, undefended, en passant and
  promotion cases,
- `TimeManager` deadlines and dynamic soft scaling follow the documented
  policy.

These are correctness checks, not strength measurements. See the match
summaries under `match/pgn/` for the recorded 0.1.1 games.

## Planned improvements

1. Singular extensions and other advanced selectivity after controlled testing.
2. Use SEEC or pin-aware legality checks in quiescence pruning.
3. Further time-management tuning using larger game corpora.
4. Shared history tables and NUMA-aware thread placement for large machines.
5. Move generation speed with magic bitboards while keeping ray scans as an
   oracle.
