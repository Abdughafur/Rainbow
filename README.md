# Rainbow Chess Engine

<p align="center">
  <img src="logo.png" alt="Rainbow Chess Engine Logo" width="420">
</p>

<h3 align="center">Independent Chess Engine. Built for Precision.</h3>

<p align="center">
  A from-scratch C++20 chess engine with a complete UCI interface, legal move
  generation, classical evaluation and a multi-threaded alpha-beta search.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Version-0.1.0-blue" alt="Version">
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
engineering. The current release is a correct, modular classical engine. It is
not yet at Stockfish strength, and this README does not claim that it is.

Version 0.1.0 includes:

- Legal move generation for every standard rule, including castling, en
  passant, promotions, pins, checks, checkmate and stalemate.
- FEN parsing and serialization, position validation and Zobrist hashing.
- Tapered classical evaluation with pawn, piece, mobility and king-safety terms.
- Principal variation search, quiescence search, transposition table,
  aspiration windows, null move pruning, late move reductions and more.
- Lazy SMP multi-threading with a shared lockless transposition table.
- Complete UCI command handling with an asynchronous search thread.
- An optional NNUE inference module. No trained network is bundled.

## Current status

| Area | Status |
|---|---|
| Board, bitboards, make/unmake, FEN, Zobrist | Implemented and tested |
| Legal move generation and all chess rules | Implemented; perft verified |
| Draw detection (repetition, fifty-move, material) | Implemented |
| Classical evaluation | Implemented and enabled by default |
| Search (PVS, quiescence, TT, ordering, pruning, LMR) | Implemented and tested |
| Transposition table | Implemented; `Hash` option |
| Multi-threading | Lazy SMP; `Threads` option |
| NNUE inference | Implemented; no trained network shipped |
| UCI interface | Implemented; smoke tested |
| Perft, unit, regression, UCI tests | Implemented; passing |
| Benchmark tool | Implemented |
| Syzygy tablebases, opening book, Chess960 | Not implemented |
| Controlled matches against external engines | Not done yet |

See [CHANGELOG.md](CHANGELOG.md) for details and known limitations.

## Features

### Chess foundation

- 64-bit bitboards for pieces and occupancy; mailbox for fast square lookup.
- Portable ray-scan sliding attacks. They are simple to verify and reach about
  10-12 million perft nodes per second on the development machine.
- Zobrist keys updated incrementally, with a consistency test against a full
  recomputation after every move in the test positions.
- FEN validation: piece placement, castling rights, en passant square, side
  not to move in check, and field checks.
- Move encoding with from, to, promotion and flags.

### Search

- Iterative deepening with aspiration windows.
- Negamax alpha-beta and principal variation search (PVS).
- Quiescence search with delta pruning and full check evasions.
- Transposition table with depth, score, bound, best move and generation.
- Move ordering: TT move, MVV-LVA captures, promotions, killer moves, butterfly
  history and castling.
- Selectivity: null move pruning, reverse futility pruning, late move
  reductions, late quiet futility pruning, delta pruning, mate-distance
  pruning and check extensions.
- MultiPV (1-8 lines) via excluded root moves.
- Soft and hard time management; `depth`, `nodes`, `movetime`, `wtime`/`btime`
  with increments, `movestogo`, `infinite` and `ponder` limits.

### Evaluation

Classical evaluation is always available and is the default:

- Tapered material values and piece-square tables.
- Mobility per piece type.
- Bishop pair.
- Doubled, isolated and passed pawns.
- Rook activity on open and semi-open files.
- Space from advanced central pawns.
- King pawn shelter and enemy attack pressure on the king ring.
- Tempo bonus.

NNUE support is modular:

- Format `RNBWNN01`: `768 -> 128` hidden layer with clipped ReLU `0..255`,
  then a single output; int16 first-layer weights, int32 biases and output
  weights; little-endian.
- The loader checks magic, version, shape and exact file size.
- Inference returns centipawns. It is not incremental yet.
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

### Debug and sanitizers

```sh
cmake -S . -B build-debug -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j

# GCC/Clang on Linux or macOS (needs the sanitizer runtime):
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DRAINBOW_ENABLE_SANITIZERS=ON
cmake --build build-asan -j
```

MinGW-w64 UCRT64 does not ship `libsanitizer.spec`, so the sanitizer build
failed to link in this environment. The sanitizer configuration is provided for
Linux/macOS toolchains and was not executed here.

Useful CMake options:

- `-DRAINBOW_BUILD_TESTS=OFF` disables test executables.
- `-DRAINBOW_BUILD_BENCHMARKS=OFF` disables the benchmark tool.
- `-DRAINBOW_ENABLE_SANITIZERS=ON` enables AddressSanitizer and
  UndefinedBehaviorSanitizer on non-MSVC compilers.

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
info depth 8 seldepth 14 score cp 31 nodes 50219 nps 580000 time 86 pv b1c3 b8c6 g1f3 g8f6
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
| `quit` | Stops search and exits. |
| `setoption` | See options below. |

### Options

| Option | Type | Default | Range |
|---|---|---|---|
| `Hash` | spin | 32 | 1 to 65536 MiB, rounded down to a power of two entries |
| `Threads` | spin | 1 | 1 to 256 (Lazy SMP) |
| `Clear Hash` | button | - | Clears the transposition table |
| `MultiPV` | spin | 1 | 1 to 8 |
| `Ponder` | check | false | Advertised for GUIs |
| `EvalFile` | string | `<empty>` | Path to an `RNBWNN01` network file |

`go searchmoves` and `go mate` are not implemented. See [docs/UCI.md](docs/UCI.md)
for details on timing and limitations.

## Testing

From the build directory on Windows with MinGW:

```sh
.\build\rainbow_tests.exe
.\build\rainbow_perft.exe --suite
.\build\rainbow_regression.exe
python tests\uci\uci_smoke.py build\bin\rainbow.exe
ctest --test-dir build --output-on-failure
```

On Linux/macOS, run the same commands without `.exe` and with forward slashes.

What the tests cover:

- **Unit** (`tests/unit/engine_tests.cpp`): attack tables, FEN validation and
  round trips, hash consistency after every legal move in six positions plus a
  two-ply sample, null-move round trips, perft subsets, draw rules, evaluation
  sanity, transposition table, NNUE loader/inference and search (mate in one,
  MultiPV, node limit with two threads, stalemate).
- **Perft** (`tests/perft`): startpos depth 5, Kiwipete depth 4, positions 3-6
  from the Chess Programming Wiki reference set.
- **Regression** (`tests/regression`): 40-ply make/unmake and unwind, castling
  rights and illegal castles, en passant pin, underpromotion/queen promotion,
  a mate search and a promotion search.
- **UCI smoke** (`tests/uci/uci_smoke.py`): option list, MultiPV, Lazy SMP,
  `isready` during search, `stop`, immediate `stop`, node/time limits,
  `ponderhit`, mate in one from FEN, invalid FEN robustness and output hygiene.
- **Perft CLI**: `rainbow_perft.exe "<fen>" <depth>` prints root divide.

The release build passed these suites on 2026-12-18; see the final task report
for the exact commands and observed results.

## Benchmarks

```sh
.\build\bin\rainbow_bench.exe 8 1   # depth 8, one thread
.\build\bin\rainbow_bench.exe 8 2   # depth 8, two threads
```

The benchmark searches four fixed positions (startpos, Kiwipete, an endgame,
and a middlegame) to a fixed depth and reports nodes, time and NPS. On the
development machine, observed single-threaded depth-8 runs were 0.34-0.45
million nodes per second with a 64 MiB hash; the exact value varies with system
load. Perft reached roughly 9.5-12.8 million nodes per second. Always measure on
your own machine before drawing conclusions.

## Architecture

```
Rainbow/
├── CMakeLists.txt
├── README.md, LICENSE, CONTRIBUTING.md, CHANGELOG.md, logo.png
├── docs/                    architecture, search, evaluation, UCI, development
├── src/
│   ├── main.cpp             entry point
│   ├── core/                types, bitboards, attack tables
│   ├── board/               Board, FEN, make/unmake, Zobrist
│   ├── position/            UCI move application and position setup
│   ├── movegen/             legal move generation, perft
│   ├── evaluation/          classical evaluator, pawns, king safety
│   ├── nnue/                quantized neural network loader and inference
│   ├── transposition/       atomic transposition table
│   ├── search/              search manager, searcher, Lazy SMP, move ordering
│   └── uci/                 protocol front end
├── tests/unit, perft, regression, uci
└── benchmarks/bench.cpp
```

The architecture is described in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).
The `src/threading/` directory listed in the original project sketch is
intentionally not present: Lazy SMP currently lives in `src/search/search.cpp`
and splitting it out would add an empty module. It can move there when thread
pool control grows.

## Roadmap

Implemented in 0.1.0: foundation, legal move generation, classical evaluation,
PVS search with TT and pruning, Lazy SMP, UCI, perft/unit/regression/UCI tests,
benchmark tool, optional NNUE inference.

Next steps, in priority order:

1. Run controlled matches against reference engines and collect a baseline
   Elo estimate with fixed time control.
2. Add static exchange evaluation (SEE) for capture pruning and ordering.
3. Add countermove and follow-up history; improve LMR and pruning with
   evaluation-based margins; tune parameters with self-play.
4. Make NNUE incremental and train a real network on legal, self-generated or
   public-domain data; validate strength in matches before enabling it by
   default.
5. Move generation speed: magic bitboards or another fast sliding attack
   scheme, with the ray-scan implementation kept as a reference oracle.
6. Syzygy tablebases, move overhead option, `searchmoves`, `go mate`.
7. Deeper testing: randomized perft comparisons against an independent move
   generator, sanitizer runs in CI and longer match suites.

## Independence and license

Rainbow is implemented from scratch. It does not wrap, rename or copy
Stockfish or another engine. The algorithms used are published chess-engine
techniques. Any future external reference engine used for testing will remain
a separate program and will not be shipped as part of Rainbow.

Rainbow is released under the MIT License. See [LICENSE](LICENSE).

---

<p align="center">
  <strong>Rainbow Chess Engine</strong><br>
  Precision. Intelligence. Performance.
</p>
