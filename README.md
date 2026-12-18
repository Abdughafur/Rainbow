# Rainbow Chess Engine

<p align="center">
  <img src="logo.png" alt="Rainbow Chess Engine Logo" width="420">
</p>

<h3 align="center">Independent Chess Engine. Built for Precision.</h3>

<p align="center">
  An ambitious open-source chess engine project focused on correctness, performance, and intelligent search.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Project-Early%20Development-blue" alt="Development Status">
  <img src="https://img.shields.io/badge/Language-C%2B%2B-blue" alt="Language">
  <img src="https://img.shields.io/badge/Protocol-UCI-green" alt="UCI">
  <img src="https://img.shields.io/badge/Platform-Cross--Platform-lightgrey" alt="Platform">
</p>

---

## ♟️ About Rainbow

**Rainbow** is an independent chess engine project with a long-term goal of developing a highly competitive engine capable of challenging the strongest chess engines in the world.

The project is built around three fundamental principles:

- **Correctness** — reliable move generation, accurate calculations, and consistent chess rules.
- **Performance** — efficient algorithms, optimized search, and effective memory management.
- **Playing Strength** — advanced evaluation, intelligent search techniques, and continuous improvement.

Rainbow is being developed with an engineering-first philosophy: correctness comes before optimization, and optimization comes before claims of strength.

## 🎯 Vision

The long-term vision is to build a complete chess engine with:

- Advanced search algorithms.
- Accurate position evaluation.
- Efficient board representation.
- High-performance move generation.
- Multi-threaded search.
- Modern evaluation techniques.
- Compatibility with popular chess interfaces.

The ultimate ambition is to compete with engines such as Stockfish through independent engineering and measurable progress.

## 🧠 Planned Architecture

Rainbow is intended to use a modular architecture that separates the chess rules, search system, evaluation, and communication layers.

| Module | Responsibility |
|---|---|
| Core | Board representation and fundamental chess structures |
| Move Generation | Legal move generation and validation |
| Position | Position management, rules, and game state |
| Search | Alpha-Beta, PVS, and iterative deepening |
| Evaluation | Position scoring and evaluation techniques |
| Move Ordering | Improving search efficiency |
| Transposition Table | Reusing previously analyzed positions |
| NNUE | Neural network-based position evaluation |
| UCI | Communication with chess interfaces |
| Testing | Perft, regression, and correctness testing |

*This architecture describes the intended direction, not a list of already implemented features.*

## 🔬 Engineering & Testing

Correctness is a central requirement of Rainbow.

Planned testing methods include:

- **Perft Testing** — validating move generation against established reference results.
- **Differential Testing** — comparing positions and legal moves with trusted chess engines.
- **Regression Testing** — preventing previously fixed bugs from returning.
- **Fuzz Testing** — testing unusual and edge-case positions.
- **Benchmarking** — measuring search speed and performance.
- **Engine Matches** — evaluating playing strength through controlled matches.

No engine can be assumed to be error-free without extensive testing and verification.

## 🛠️ Development Principles

Rainbow follows these development principles:

1. Correctness before speed.
2. Modular and maintainable architecture.
3. Efficient memory and CPU usage.
4. Reproducible benchmarks.
5. Automated testing wherever possible.
6. Clear documentation.
7. Independent implementation and engineering.

## 🚧 Project Status

Rainbow is currently in its early development stage.

The project is being established with a focus on its architecture, core chess logic, testing infrastructure, and long-term development roadmap.

Features will be documented as they are implemented and verified.

## 🗺️ Roadmap

- [ ] Establish the project architecture.
- [ ] Implement the chess board representation.
- [ ] Develop legal move generation.
- [ ] Build the UCI communication layer.
- [ ] Implement Perft testing.
- [ ] Develop the initial search algorithm.
- [ ] Implement position evaluation.
- [ ] Add transposition tables.
- [ ] Improve move ordering and search efficiency.
- [ ] Introduce advanced evaluation techniques.
- [ ] Add multi-threaded search.
- [ ] Establish reproducible engine benchmarks.
- [ ] Conduct competitive engine testing.

## 🤝 Contributing

Contributions, technical discussions, bug reports, and suggestions are welcome.

Before contributing, please:

- Read the project documentation.
- Follow the established coding conventions.
- Include tests for new functionality.
- Provide reproducible steps when reporting bugs.
- Avoid introducing unverified performance claims.

Contribution guidelines will be expanded as the project develops.

## 📜 License

The project's license will be specified when the licensing decision is finalized.

---

<p align="center">
  <strong>Rainbow Chess Engine</strong><br>
  Precision. Intelligence. Performance.
</p>

<p align="center">
  Built with ambition. Verified through engineering.
</p>