# Rainbow Chess Engine

<p align="center">
  <img src="logo.png" alt="Rainbow Chess Engine Logo" width="420">
</p>

<h3 align="center">Independent Chess Engine. Built for Precision.</h3>

<p align="center">
  A from-scratch C++20 chess engine with a complete UCI interface, legal move
  generation, tapered classical evaluation, SEE-guided ordering and a
  multi-threaded alpha-beta search.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Version-0.1.1-blue" alt="Version">
  <img src="https://img.shields.io/badge/Language-C%2B%2B20-blue" alt="Language">
  <img src="https://img.shields.io/badge/Protocol-UCI-green" alt="UCI">
  <img src="https://img.shields.io/badge/License-MIT-yellow" alt="License">
</p>

---

## Overview

Rainbow is an independent, bitboard-based chess engine. It is not a chess GUI
and not a chess game. It speaks UCI, so it can run inside standard chess
interfaces and match tools.

The long-term ambition is to challenge strong engines through independent
engineering. Rainbow 0.1.1 is an engineering upgrade over 0.1.0 with verified
tests and recorded games. In a 12-game 100 ms/move match it scored 66.67%
against 0.1.0 (estimated Elo +120.4, 95% interval -51.6 to +395.8). That
interval includes zero, so this README does not claim a proven rating gain. It
is not presented as Stockfish strength, and this README makes no Stockfish
comparison claim.

What changed in 0.1.1:

- Static exchange evaluation (SEE) for capture ordering and quiescence pruning.
- Capture history, countermoves, continuation history and improved LMR/LMP/RFP
  selectivity.
- Dedicated time management with `Move Overhead`, dynamic soft deadlines and an
  iteration-start guard.
- Richer evaluation: pawn islands, supported and connected passers, passed-pawn
  king proximity, outposts, seventh-rank and connected rooks, enemy pawn
  pressure on the king ring, and endgame mop-up.
- Legal move generation no longer copies the board at every search node.
- `hashfull`, `currmove`/`currmovenumber`, `debug` and built-in `bench` UCI
  support.
- Tactical test suite, match/self-play runner and recorded PGN games.
- Fix for `setoption name Clear Hash` when no `value` field is sent.

See [CHANGELOG.md](CHANGELOG.md) for the complete 0.1.1 list.

## Current status

| Area | Status |
|---|---|
| Board, bitboards, make/unmake, FEN, Zobrist | Implemented and tested |
| Legal move generation and all chess rules | Implemented; perft verified |
| Draw detection (repetition, fifty-move, material) | Implemented |
| Classical evaluation | Implemented and enabled by default |
| Search (PVS, quiescence, SEE, TT, ordering, pruning, LMR) | Implemented and tested |
| Transposition table | Implemented; `Hash` option, `hashfull` info |
| Multi-threading | Lazy SMP; `Threads` option |
| Time management | Dedicated `TimeManager`; `Move Overhead` option |
| NNUE inference | Implemented; no trained network shipped |
| UCI interface | Implemented; smoke tested; `debug`, `bench` added |
| Perft, unit, regression, tactical, UCI tests | Implemented; passing |
| Benchmark tool and UCI `bench` command | Implemented |
| Match / self-play runner and PGN output | Implemented; games recorded |
| Controlled match vs Rainbow 0.1.0 | Recorded; see Matches below |
| Controlled match vs Stockfish | Not done; Stockfish was not available |
| Syzygy tablebases, opening book, Chess960 | Not implemented |

## Features

### Chess foundation

- 64-bit bitboards for pieces and occupancy; mailbox for fast square lookup.
- Portable ray-scan sliding attacks. Simple to verify; perft reaches roughly
  9-14 million nodes per second on the development machine depending on load.
- Zobrist keys updated incrementally, with a consistency test against a full
  recomputation after every move in the test positions.
- FEN validation: piece placement, castling rights, en passant square, side
  not to move in check, and field checks.
- Move encoding with from, to, promotion and flags.
- Legal generation makes and unmakes moves in place on a mutable board, so the
  search hot path does not copy the board or its undo vector.

### Search

- Iterative deepening with aspiration windows.
- Negamax alpha-beta and principal variation search (PVS).
- Quiescence search with check evasions, delta pruning and SEE-based skipping
  of losing captures outside check.
- Transposition table with depth, score, bound, best move and generation; mate
  scores are ply-corrected on store and probe.
- Move ordering: TT move, SEE winning captures, capture history, promotions,
  killers, countermoves, butterfly history, continuation history and castling.
- Selectivity: null move pruning (with a parent-null guard), improving-aware
  reverse futility pruning, futility pruning, late move pruning, history-aware
  late move reductions, delta pruning, mate-distance pruning and check
  extensions.
- Dedicated `TimeManager` covering fixed depth, fixed nodes, movetime, clock
  with increments, `movestogo`, infinite analysis and pondering. Stable best
  moves and scores can extend the soft deadline; a hard deadline always
  preserves the last completed iteration when stopped.
- MultiPV (1-8 lines) via excluded root moves.
- Lazy SMP with a shared lockless transposition table.

### Evaluation

Classical evaluation is always available and is the default:

- Tapered material values and piece-square tables.
- Mobility per piece type.
- Bishop pair.
- Knight and bishop outposts on advanced squares that enemy pawns cannot
  attack and friendly pawns defend.
- Doubled, isolated and supported pawns, pawn islands, passed pawns,
  connected passers and endgame king proximity for advanced passers.
- Rook activity on open and semi-open files, seventh-rank rooks and connected
  rooks.
- Space from advanced central pawns.
- King pawn shelter and enemy attack pressure on the king ring, including
  enemy pawn attacks.
- Endgame mop-up: with a lone defending king against queen/rook material, the
  stronger side is rewarded for driving the king to the edge and bringing its
  own king closer.
- Tempo bonus.

NNUE support is modular:

- Format `RNBWNN01`: `768 -> 128` hidden layer with clipped ReLU `0..255`,
  then a single output; int16 first-layer weights, int32 biases and output
  weights; little-endian.
- The loader checks magic, version, shape and exact file size.
- Inference returns centipawns. It is still a full accumulator rebuild, not
  incremental.
- Load a network with `setoption name EvalFile value <path>`. If loading fails,
  the engine keeps the classical evaluator.
- **No trained network is included or claimed.** The NNUE path is tested only
  with a synthetic network in the unit tests. Its playing strength is unknown.

## Build

Requirements: CMake 3.20 or newer and a C++20 compiler. On Windows, either
MinGW-w64 (MSYS2 UCRT64) or Visual Studio works.

### Windows with MinGW-w64

```sh
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

The engine is at `build/bin/rainbow.exe`. MinGW builds link the C++ runtime
statically, so the executable can run without MSYS2 DLLs on the PATH.

> If CMake picks `nmake` by default and fails, pass `-G "MinGW Makefiles"`.

### Windows with Visual Studio

```sh
cmake -S . -B build
cmake --build build --config Release
```

With a multi-config generator the engine is at
`build/bin/Release/rainbow.exe` (or the configuration name you built).

### Linux and macOS

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/rainbow
```

### Debug, sanitizers and LTO

```sh
cmake -S . -B build-debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j

# GCC/Clang on Linux or macOS (needs the sanitizer runtime):
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DRAINBOW_ENABLE_SANITIZERS=ON
cmake --build build-asan -j

# Optional link-time optimization in Release builds:
cmake -S . -B build-lto -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DRAINBOW_ENABLE_LTO=ON
cmake --build build-lto -j
```

MinGW-w64 UCRT64 does not ship `libsanitizer.spec`, so the sanitizer build
failed to link in this environment. The sanitizer configuration is provided for
Linux/macOS toolchains and was not executed here. LTO is optional and is not
enabled by default. The LTO configuration was compiled with MinGW GCC 16.2;
no speedup was measured for it.

Useful CMake options:

- `-DRAINBOW_BUILD_TESTS=OFF` disables test executables.
- `-DRAINBOW_BUILD_BENCHMARKS=OFF` disables the benchmark tool.
- `-DRAINBOW_ENABLE_SANITIZERS=ON` enables AddressSanitizer and
  UndefinedBehaviorSanitizer on non-MSVC compilers.
- `-DRAINBOW_ENABLE_LTO=ON` enables link-time optimization for non-MSVC Release
  builds when the toolchain supports it.

## UCI usage

Run `rainbow.exe` and send UCI commands on stdin, or point a chess GUI at the
executable. Typical session:

```
uci
isready
ucinewgame
position startpos moves e2e4 e7e5
go wtime 60000 btime 60000 winc 1000 binc 1000
```

Search output uses standard UCI `info` lines:

```
info depth 8 seldepth 18 score cp 31 nodes 50219 nps 380000 hashfull 12 time 132 pv b1c3 b8c6 g1f3 g8f6
bestmove b1c3
```

### Commands

| Command | Notes |
|---|---|
| `uci` | Identifies the engine and lists options. |
| `isready` | Answers `readyok`, including during a search. |
| `ucinewgame` | Stops the current search, clears the hash and resets the board. |
| `position startpos [moves ...]` | Standard start position plus moves. |
| `position fen <fen> [moves ...]` | Validated FEN plus moves. |
| `go` | Supports `depth`, `nodes`, `movetime`, `wtime`, `btime`, `winc`, `binc`, `movestogo`, `infinite`, `ponder`. |
| `stop` | Stops the search and prints `bestmove`. Works even immediately after `go`. |
| `ponderhit` | Switches a ponder search to normal timing. |
| `debug on\|off` | Acknowledges debug mode with an `info string` line. |
| `bench [depth] [threads]` | Runs four fixed positions synchronously and prints `info string bench ...` lines. |
| `quit` | Stops search and exits. |
| `setoption` | See options below. |

### Options

| Option | Type | Default | Range |
|---|---|---|---|
| `Hash` | spin | 32 | 1 to 65536 MiB, rounded down to a power-of-two entry count |
| `Threads` | spin | 1 | 1 to 256 (Lazy SMP) |
| `Clear Hash` | button | - | Clears the transposition table |
| `MultiPV` | spin | 1 | 1 to 8 |
| `Ponder` | check | false | Advertised for GUIs |
| `Move Overhead` | spin | 30 | 0 to 5000 ms reserved for GUI/process latency |
| `EvalFile` | string | `<empty>` | Path to an `RNBWNN01` network file |

`go searchmoves` and `go mate` are not implemented. See [docs/UCI.md](docs/UCI.md)
for details on timing, info fields and limitations. An actual captured session
is in `docs/uci_timing_example.txt` (movetime 250 measured 220.0 ms; clock
1000 ms with 10 ms increment measured 41.9 ms; stop-to-bestmove 1.7 ms).

## Testing

From the project root on Windows with MinGW:

```sh
.\build\rainbow_tests.exe
.\build\rainbow_perft.exe --suite
.\build\rainbow_regression.exe
.\build\rainbow_tactical.exe
python tests\uci\uci_smoke.py build\bin\rainbow.exe
ctest --test-dir build --output-on-failure
```

On Linux/macOS, run the same commands without `.exe` and with forward slashes.

What the tests cover:

- **Unit** (`tests/unit/engine_tests.cpp`, 1,666 checks): attack tables, FEN
  validation and round trips, hash consistency after every legal move in six
  positions plus a two-ply sample, null-move round trips, perft subsets, draw
  rules, evaluation sanity and symmetry, tempo, connected passers, mop-up,
  transposition table and hashfull, SEE, move ordering, time manager, NNUE
  loader/inference and search (mate in one, MultiPV, node limit with two
  threads, stalemate, info fields).
- **Perft** (`tests/perft`): startpos depth 5, Kiwipete depth 4, positions 3-6
  from the Chess Programming Wiki reference set.
- **Regression** (`tests/regression`, 185 checks): 40-ply make/unmake and
  unwind, castling rights and illegal castles, en passant pin,
  underpromotion/queen promotion, a mate search and a promotion search.
- **Tactical** (`tests/tactical`, 9 positions): forced mates in one, a hanging
  queen capture, promotion, skewer and undefended-queen capture at fixed depth.
- **UCI smoke** (`tests/uci/uci_smoke.py`): option list, debug, MultiPV, Lazy
  SMP, `isready` during search, `stop`, immediate `stop`, node/time limits,
  `Move Overhead` timing behavior, `bench`, `ponderhit`, mate in one from FEN,
  invalid FEN robustness and output hygiene.

The release build passed these suites on 2026-12-19; see the final task report
for the exact commands and observed results.

## Matches and self-play

`match/run_match.py` plays balanced games between two UCI engines. It uses a
fixed internal opening set, swaps colours, supports `--movetime` or `--nodes`,
writes PGN games, optional UCI logs and a summary with an approximate Elo
confidence interval. It uses `python-chess` for rules and PGN writing; Rainbow
itself does not depend on Python.

```sh
pip install python-chess

# Self-play (Rainbow vs Rainbow)
python match/run_match.py --engine-a build/bin/rainbow.exe \
    --engine-b build/bin/rainbow.exe --name-a Rainbow-A --name-b Rainbow-B \
    --games 4 --movetime 100 --pgn match/pgn/selfplay.pgn --log-dir match/logs

# Two different builds or engines
python match/run_match.py --engine-a build/bin/rainbow.exe \
    --engine-b /path/to/other-engine --games 20 --movetime 1000 \
    --pgn match/pgn/match.pgn --log-dir match/logs
```

Recorded in 0.1.1 (all at 100 ms/move, balanced openings):

- `match/pgn/rainbow-0.1.1-selfplay.pgn`: 4 self-play games. W-D-L for the A
  label was 0-1-3; this is a workflow check, not a strength measurement.
- `match/pgn/rainbow-0.1.1-vs-0.1.0.pgn`: 12 games of Rainbow 0.1.1 against
  Rainbow 0.1.0, built from the original 0.1.0 commit. Rainbow 0.1.1 scored
  7-2-3 (66.67%), approximate Elo difference +120.4 with a 95% interval of
  -51.6 to +395.8.
- The point estimate favours 0.1.1, but the 95% interval includes zero and 12
  games is a small sample. Treat this as a reproducible baseline, not a proven
  rating gain. The 0.1.1 improvements are also verified by correctness tests,
  tactical tests and engineering measurements. Small game counts give wide
  intervals; treat them as a baseline, not a rating.
- No Stockfish games were run: Stockfish was not installed on the development
  machine. The runner can use Stockfish as `--engine-b` when it is available.

## Benchmarks

```sh
.\build\bin\rainbow_bench.exe 8 1   # depth 8, one thread
.\build\bin\rainbow_bench.exe 8 2   # depth 8, two threads
```

The benchmark searches four fixed positions (startpos, Kiwipete, an endgame
and a middlegame) to a fixed depth and reports nodes, time and NPS. The same
four positions are available synchronously in UCI with `bench [depth] [threads]`.

In final 0.1.1 verification runs, single-thread depth 8 searched about 380,000
nodes in 823-1,204 ms (315,848-462,280 NPS) with a 64 MiB hash. NPS varies
strongly with CPU load on the development machine, so compare runs under
similar conditions. Perft reached roughly 9.4-13.7 million nodes per second.
The 0.1.1 evaluation and ordering are richer than 0.1.0; always measure search
speed and playing strength separately before drawing conclusions.

## Architecture

```
Rainbow/
├── CMakeLists.txt
├── README.md, LICENSE, CONTRIBUTING.md, CHANGELOG.md, logo.png
├── docs/                    architecture, search, evaluation, UCI, development
├── match/                   match runner, PGN files and UCI logs
├── src/
│   ├── main.cpp             entry point
│   ├── core/                types, bitboards, attack tables
│   ├── board/               Board, FEN, make/unmake, Zobrist
│   ├── position/            UCI move application and position setup
│   ├── movegen/             legal move generation, perft
│   ├── evaluation/          classical evaluator, pawns, king safety
│   ├── nnue/                quantized neural network loader and inference
│   ├── transposition/       atomic transposition table
│   ├── search/              search manager, searcher, time manager, ordering
│   └── uci/                 protocol front end
├── tests/unit, perft, regression, tactical, uci
└── benchmarks/bench.cpp
```

The architecture is described in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).
The `src/threading/` directory listed in the original project sketch is not
present: Lazy SMP lives in `src/search/search.cpp` and would not fill a module
by itself. Time management now has its own `src/search/time_manager.*` module.

## Roadmap

Implemented in 0.1.1: SEE, capture/counter/continuation history, dedicated
time management with `Move Overhead`, stronger tapered evaluation, in-place
legal generation, UCI `hashfull`/`currmove`/`debug`/`bench`, tactical tests,
match runner and recorded games.

Next steps, in priority order:

1. Run controlled matches against external reference engines on machines where
   they are installed; collect a larger baseline with fixed openings and time
   control.
2. Add singular extensions and other advanced selectivity only after measured
   self-play validation.
3. Tune LMR, pruning and evaluation parameters with self-play; keep speed and
   strength measurements separate.
4. Make NNUE incremental and train a real network on legal, self-generated or
   public-domain data; validate strength in matches before enabling it by
   default.
5. Move generation speed: magic bitboards or another fast sliding attack
   scheme, with the ray-scan implementation kept as a reference oracle.
6. Syzygy tablebases, opening book, `searchmoves`, `go mate`.
7. Deeper testing: randomized perft comparisons against an independent move
   generator, sanitizer runs in CI and longer match suites.

## Independence and license

Rainbow is implemented from scratch. It does not wrap, rename or copy
Stockfish or another engine. The algorithms used are published chess-engine
techniques. Any external reference engine used for testing remains a separate
program and is not shipped as part of Rainbow.

Rainbow is released under the MIT License. See [LICENSE](LICENSE).

---

<p align="center">
  <strong>Rainbow Chess Engine</strong><br>
  Precision. Intelligence. Performance.
</p>
