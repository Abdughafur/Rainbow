# Rainbow UCI Interface

## Output rules

- Only UCI lines go to stdout: `id`, `option`, `uciok`, `readyok`, `info`
  and `bestmove`.
- No debug output is written to stdout. Fatal startup errors would use stderr;
  protocol-level problems from user input appear as `info string`.
- Output is serialized with a mutex so a search `info` line and a `readyok`
  reply cannot interleave within a line.

## Startup handshake

```
uci
id name Rainbow 0.1.0
id author Rainbow Chess Engine contributors
option name Hash type spin default 32 min 1 max 65536
option name Threads type spin default 1 min 1 max 256
option name Clear Hash type button
option name MultiPV type spin default 1 min 1 max 8
option name Ponder type check default false
option name EvalFile type string default <empty>
uciok
```

`isready` is answered with `readyok` immediately, even while searching.

## Commands

### `position`

```
position startpos moves e2e4 e7e5 g1f3
position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1 moves e1g1
```

- FEN is validated strictly. Invalid FENs or illegal moves produce
  `info string position error: ...` and leave the previous position unchanged.
- A UCI move must match a legal move. Promotion letters are `n`, `b`, `r`, `q`.
- If called while a search is running, the search is stopped and joined first.

### `go`

```
go depth 10
go nodes 100000
go movetime 1000
go wtime 60000 btime 60000 winc 1000 binc 1000 movestogo 40
go infinite
go ponder wtime 60000 btime 60000 winc 1000 binc 1000
```

Supported fields: `depth` (1-64), `nodes`, `movetime`, `wtime`, `btime`, `winc`,
`binc`, `movestogo`, `infinite`, `ponder`.

- If no field is given at all, the search is infinite.
- `go` starts a worker thread. The UCI command loop remains free to read
  `isready`, `stop`, `ponderhit` and `quit`.
- A new `go` while a previous search is still finishing joins the old worker
  after stopping it.
- `searchmoves` and `mate` are not implemented. Their tokens are ignored.
  Do not rely on `go mate` to search for a mate in N moves.

### `stop`

Requests an immediate stop. The worker prints `bestmove` using the last completed
iteration, or a legal fallback move if no iteration completed (including when
`stop` arrives immediately after `go`).

### `ponderhit`

Leaves ponder mode: the search start is reset to now and normal time limits
are computed from the saved `go` fields. Time and node limits were ignored
while pondering.

### `ucinewgame`

Stops any running search, clears the transposition table and sets the board to
the start position.

### `quit`

Stops the search, joins the worker thread and exits.

### Unknown commands

Ignored, which is the recommended behaviour for UCI engines.

## Options

### `Hash`

Size of the transposition table in MiB. Clamped to 1..65536. The actual entry
count is rounded down to a power of two. Changing it stops any current search
and clears the table.

### `Threads`

Number of search threads, 1..256. Uses Lazy SMP. One thread is the reference
configuration. Changing it stops any current search.

### `Clear Hash`

Clears the table and resets the generation counter. Stops any current search.

### `MultiPV`

Number of principal variations, 1..8. Each extra line excludes the best moves
of previous lines at the root, so cost grows with MultiPV.

### `Ponder`

Boolean option advertised to GUIs. `go ponder` / `ponderhit` work independent
of this setting; the option records the GUI preference.

### `EvalFile`

Path to an `RNBWNN01` NNUE network. Empty value or `<empty>` clears the network.
On success the engine sends:

```
info string NNUE network loaded: <path>
```

On failure the classical evaluator stays active and the engine sends:

```
info string NNUE network rejected (<reason>); using classical evaluation
```

No trained network is bundled. See [EVALUATION.md](EVALUATION.md) for the format.

## Info output

```
info depth 8 seldepth 15 score cp 31 nodes 50219 nps 580000 time 86 multipv 1 pv b1c3 b8c6 g1f3
```

- `depth`: completed nominal iteration depth.
- `seldepth`: maximum ply reached in that iteration, including quiescence and
  extensions.
- `multipv`: printed when MultiPV > 1.
- `score cp N`: centipawns from the side to move's point of view.
- `score mate N`: mate in N moves; negative means the side to move is being
  mated.
- `nodes`, `nps`, `time` (milliseconds): cumulative since the search started.
  For a pondering search, time restarts at `ponderhit`.
- `pv`: principal variation from the root. Moves use long algebraic notation.

`bestmove` is always emitted after a search ends, including node/time limits,
infinite search with `stop`, ponder with `ponderhit`, and stalemate/checkmate
positions (`bestmove 0000`).

## Timing policy

- `movetime N`: hard deadline `N - min(N/20, 20) ms`.
- Clock with no `movestogo`: assume 28 moves; allocate
  `time/28 + 0.75 * increment`, capped at 80% of remaining time. Soft stop at
  55%, hard stop at 88% of the allocation.
- Clock with `movestogo M`: allocate `time/M + 0.75 * increment`, capped at 80%
  of remaining time.
- The soft deadline is tested between iterations. The hard deadline is tested
  every 1024 nodes.
- A move overhead option is not implemented. Short movetime values still leave
  up to 20 ms safety margin.

## Compatibility notes

- Chess960 is not supported. Castling rights are interpreted as standard
  chess (king e1/e8, rooks a1/h1/a8/h8).
- `searchmoves`, `mate`, MultiPV > 8 and hash sizes outside 1..65536 are not
  supported.
- The engine does not print `option name Move Overhead` or Syzygy options.
- Tested with Rainbow's own UCI smoke test. Compatibility with a specific GUI
  should be verified by the user; no GUI has been run as part of this release.
