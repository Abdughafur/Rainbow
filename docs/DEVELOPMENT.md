# Developing Rainbow

## Toolchain

- C++20 compiler (tested with MinGW-w64 GCC 16.2 on Windows; MSVC and Clang
  should work from the same source).
- CMake 3.20 or newer.
- Python 3 for the UCI smoke test (standard library only).
- Optional: `python-chess` for the match runner, self-play and reference perft
  checks. It is not required to build or run Rainbow.

## Configure and build

MinGW on Windows:

```sh
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Visual Studio:

```sh
cmake -S . -B build
cmake --build build --config Release
```

Linux/macOS:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

CMake outputs:

- `rainbow` / `rainbow.exe` in `<build>/bin` (or `<build>/bin/<Config>` for
  multi-config generators)
- `rainbow_tests`, `rainbow_perft`, `rainbow_regression`, `rainbow_tactical`
  in `<build>`
- `rainbow_bench` in `<build>/bin`

MinGW builds add `-static` to the link so the executables do not need MSYS2
runtime DLLs on `PATH`.

### Optional LTO

```sh
cmake -S . -B build-lto -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DRAINBOW_ENABLE_LTO=ON
cmake --build build-lto -j
```

LTO is off by default. The build checks `CheckIPOSupported` and warns if the
toolchain cannot use it. The LTO configuration compiled with MinGW GCC 16.2 in
this release, but no speedup was measured. Measure before assuming an LTO build
is faster.

## Warnings and sanitizers

The `rainbow_set_warnings` CMake helper enables:

- MSVC: `/W4 /permissive- /utf-8`
- GCC/Clang: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`

Sanitizers:

```sh
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DRAINBOW_ENABLE_SANITIZERS=ON
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure
```

The sanitizer option uses `-fsanitize=address,undefined` on non-MSVC compilers.
MinGW-w64 UCRT64 lacks `libsanitizer.spec`, so enabling the option there fails
at link time. The sanitizer configuration is intended for Linux/macOS and was
not part of the verified test matrix in 0.1.1.

## Test suite

```sh
ctest --test-dir build --output-on-failure
```

or run directly (MinGW paths):

```sh
./build/rainbow_tests.exe
./build/rainbow_perft.exe --suite
./build/rainbow_regression.exe
./build/rainbow_tactical.exe
python tests/uci/uci_smoke.py build/bin/rainbow.exe
```

Perft divide:

```sh
./build/rainbow_perft.exe "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1" 3
```

If perft fails, compare the divide output with `python-chess` (or another
independent move generator) for the same FEN and depth. The first differing
root move narrows the bug to one child position; repeat until the position is
small.

## Match and self-play testing

Install the optional dependency:

```sh
pip install python-chess
```

Run a balanced match:

```sh
python match/run_match.py --engine-a build/bin/rainbow.exe \
    --engine-b build/bin/rainbow.exe --name-a Rainbow-A --name-b Rainbow-B \
    --games 10 --movetime 100 --pgn match/pgn/selfplay.pgn --log-dir match/logs
```

To compare two builds, build each in its own folder and pass the two paths.
The runner:

- uses a fixed opening set and swaps colours for each pair;
- supports `--movetime` or `--nodes`;
- records complete PGN games and optional per-engine UCI logs;
- writes a summary beside the PGN with W-D-L, score and an approximate Elo
  difference with a normal-approximation confidence interval;
- requires `python-chess` for rules and PGN writing.

With few games the Elo interval is very wide. Do not present a small match as
a stable rating. For an external reference engine, pass its executable as
`--engine-b`; the engine remains a separate program and is not part of Rainbow.

In 0.1.1, Stockfish was not installed on the development machine, so only
Rainbow-vs-Rainbow and Rainbow 0.1.1 vs Rainbow 0.1.0 games were recorded.

## Debugging

- Build with `-DCMAKE_BUILD_TYPE=Debug` for symbols and asserts.
- To inspect a position in UCI: `position fen ...`, then `go depth N` and read
  the `pv` from `info` lines. Play the PV moves and check the resulting position
  with `fen` locally through tests or a debug harness.
- Keep protocol output clean. If you need temporary diagnostics, send them to
  `stderr`, not `stdout`, and remove them before finishing.
- The search is asynchronous. Any new UCI option that touches the board,
  transposition table, threads, time manager or evaluator must call
  `ensureIdle()` first.
- Use `debug on` only for protocol acknowledgement; it does not enable noisy
  stdout logging.

## Adding a search feature

1. Put tunable constants in an anonymous namespace with a comment.
2. Guard depth-dependent pruning correctly: PV nodes, check nodes, root nodes
   and endgames with few pieces usually need different treatment.
3. Preserve fail-soft alpha-beta invariants and TT bound types.
4. Make sure `stopped()` is checked after recursive calls and that incomplete
   root iterations are discarded.
5. Run unit/regression/tactical tests, then a fixed-depth benchmark, then a
   controlled match before claiming an improvement.

## Adding an evaluation term

1. Add a small function in `src/evaluation/` taking `const Board&` and a colour.
2. Return `eval::EvalTerms` (MG and EG values) so both colours are treated
   symmetrically.
3. Add it to `evaluateColor` for both colours. Never special-case only white.
4. Add a unit check where the term changes the sign when colours are mirrored.

## NNUE work

The loader and inference path are in `src/nnue/nnue.*`. To train a network:

1. Generate legal positions with results using a trusted generator or Rainbow
   self-play (record WDL and side to move).
2. Train the equivalent floating-point architecture
   `768 -> 128 (clipped ReLU) -> 1`.
3. Quantize to int16 weights and int32 biases according to
   [EVALUATION.md](EVALUATION.md).
4. Validate file size, output scale and sign with the synthetic NNUE unit test
   pattern, then test strength in matches. Do not enable a new network by
   default or claim strength without match data.
5. Make the accumulator incremental only after the validated inference path
   and a trained network exist.

## Code style

- 4 spaces, no tabs, braces on the same line for control flow.
- `camelCase` functions and variables; `PascalCase` types and enum values for
  piece types/colours; constants often `UPPER_CASE` for tables and score
  thresholds.
- `rainbow` namespace for engine code; `rainbow::eval` for evaluation helpers;
  anonymous namespaces for file-local helpers.
- Prefer `constexpr`, `std::array`, fixed-size structures and RAII. Avoid
  exceptions in the search.
- Comments explain invariants and non-obvious chess rules, not line-by-line
  mechanics.

## Repository layout

See [ARCHITECTURE.md](ARCHITECTURE.md). In short: core/board/position/movegen
own chess state; evaluation and nnue own scoring; transposition owns the shared
table; search owns tree search, time management and threads; uci owns protocol
only. Match tooling lives in `match/` and is not part of the engine build.

## Continuation point (end of 0.1.1 work)

The engine is in a clean, buildable state with unit, perft, regression,
tactical and UCI smoke tests passing. Recorded self-play and 0.1.1-vs-0.1.0
games are under `match/pgn/`. Next work:

1. Run matches against Stockfish or other reference engines on a machine where
   they are installed; collect a larger baseline with fixed openings and time
   control.
2. Tune LMR, pruning and evaluation with self-play; keep speed and strength
   measurements separate.
3. Add singular extensions and other advanced selectivity only after measured
   validation.
4. Make NNUE incremental and train a real network; validate before enabling.
5. Add Syzygy tablebases, `searchmoves`, `go mate` and a stronger legal move
   generator (magic bitboards or direct legal generation) with the current
   generator kept as an oracle.
