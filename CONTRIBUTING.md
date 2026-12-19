# Contributing to Rainbow

Rainbow is an independent chess engine. Contributions that improve
correctness, clarity or measured playing strength are welcome.

## Ground rules

- Do not copy source code from Stockfish or any other engine.
- Do not present another engine under the Rainbow name.
- Do not add fabricated networks, fake benchmark numbers or unverified claims.
- Keep changes small and focused. One logical change per commit is preferred.
- Preserve the existing code style: C++20, 4-space indentation, `rainbow`
  namespace, no exceptions in hot paths, RAII, explicit ownership.

## Before you open a pull request

1. Build in Release mode and make sure there are no new compiler warnings.
2. Run all tests:

   ```sh
   ctest --test-dir build --output-on-failure
   ```

3. For move generation, search or evaluation changes, add a focused test that
   would fail without your change.
4. For strength changes, run a reproducible match with fixed time or depth
   control and record the result honestly. Do not claim a speedup without a
   measurement.
5. Update `CHANGELOG.md` and, when behaviour changes, `README.md` or `docs/`.

## Testing tools

- `rainbow_tests.exe`: unit tests for attacks, FEN, hashing, make/unmake,
  draws, evaluation, SEE, move ordering, time manager, transposition table,
  NNUE loading and search.
- `rainbow_perft.exe --suite`: reference perft suite.
- `rainbow_perft.exe "<fen>" <depth>`: divide output for debugging.
- `rainbow_regression.exe`: long make/unmake, castling, en passant, promotion
  and tactical regression checks.
- `rainbow_tactical.exe`: forced tactical positions at fixed depth.
- `python tests/uci/uci_smoke.py <engine>`: UCI integration test. It needs
  Python 3 (standard library only).
- `rainbow_bench.exe [depth] [threads]`: fixed-depth benchmark. The engine
  also accepts the synchronous UCI command `bench [depth] [threads]`.
- `python match/run_match.py`: balanced match and self-play runner with PGN,
  logs and an approximate Elo interval. It needs the optional `python-chess`
  package; the engine itself does not depend on Python.

## License

By contributing, you agree that your contributions are licensed under the MIT
License in `LICENSE`.
