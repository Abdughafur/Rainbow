# Developing Rainbow

## Toolchain

- C++20 compiler (tested with MinGW-w64 GCC 16.2 on Windows; MSVC and Clang
  should work from the same source).
- CMake 3.20 or newer.
- Python 3 for the UCI smoke test (standard library only).
- Optional: `python-chess` for ad-hoc self-play or reference perft checks.
  It is not required to build or test Rainbow.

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
- `rainbow_tests`, `rainbow_perft`, `rainbow_regression` in `<build>`
- `rainbow_bench` in `<build>/bin`

MinGW builds add `-static` to the link so the executables do not need MSYS2
runtime DLLs on `PATH`.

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
not part of the verified test matrix.

## Test suite

```sh
ctest --test-dir build --output-on-failure
```

or run directly (MinGW paths):

```sh
./build/rainbow_tests.exe
./build/rainbow_perft.exe --suite
./build/rainbow_regression.exe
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

## Debugging

- Build with `-DCMAKE_BUILD_TYPE=Debug` for symbols and asserts.
- To inspect a position in UCI: `position fen ...`, then `go depth N` and read
  the `pv` from `info` lines. Play the PV moves and check the resulting position
  with `fen` locally through tests or a debug harness.
- Keep protocol output clean. If you need temporary diagnostics, send them to
  `stderr`, not `stdout`, and remove them before finishing.
- The search is asynchronous. Any new UCI option that touches the board,
  transposition table, threads or evaluator must call `ensureIdle()` first.

## Adding a search feature

1. Put tunable constants in an anonymous namespace with a comment.
2. Guard depth-dependent pruning correctly: PV nodes, check nodes, root nodes
   and endgames with few pieces usually need different treatment.
3. Preserve fail-soft alpha-beta invariants and TT bound types.
4. Make sure `stopped()` is checked after recursive calls and that incomplete
   root iterations are discarded.
5. Run unit/regression tests, then a fixed-depth benchmark, then a controlled
   match before claiming an improvement.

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
table; search owns tree search and threads; uci owns protocol only. Keep chess
rules out of the UCI layer and protocol code out of search.

## Continuation point (end of 0.1.0 work)

The engine is in a clean, buildable state with all functional suites passing.
The most valuable next work is measurement:

1. Add a match runner (possibly `tools/run_match.py` using python-chess) that
   plays fixed-time games between Rainbow and reference engines, colour-swapped
   and with opening diversity.
2. Establish a baseline Elo against a few fixed opponents.
3. Use that baseline to evaluate SEE, better move ordering, LMR tuning and an
   incremental trained NNUE.
