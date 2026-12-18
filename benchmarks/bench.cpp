#include "evaluation/evaluate.h"
#include "search/search.h"
#include "transposition/transposition_table.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

using namespace rainbow;

namespace {

struct BenchPosition {
    const char* name;
    const char* fen;
};

const std::vector<BenchPosition> Positions = {
    {"startpos", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
    {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"},
    {"endgame", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"},
    {"middlegame", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"},
};

} // namespace

int main(int argc, char** argv) {
    int depth = 8;
    int threads = 1;
    if(argc >= 2) depth = std::max(1, std::atoi(argv[1]));
    if(argc >= 3) threads = std::max(1, std::atoi(argv[2]));

    TranspositionTable tt;
    tt.resize(64);
    Evaluator eval;
    SearchManager manager(tt, eval);
    manager.setThreads(threads);

    std::uint64_t totalNodes = 0;
    std::uint64_t totalTimeMs = 0;
    for(const auto& pos : Positions) {
        Board b;
        if(!b.setFromFen(pos.fen)) {
            std::cerr << "Invalid benchmark FEN: " << pos.name << '\n';
            return 1;
        }
        SearchLimits limits;
        limits.depth = depth;
        std::uint64_t lastNodes = 0;
        const auto t0 = std::chrono::steady_clock::now();
        manager.search(b, limits, 1, [&](const std::string& line) {
            const std::size_t p = line.find(" nodes ");
            if(p != std::string::npos) {
                try {
                    lastNodes = std::stoull(line.substr(p + 7));
                } catch(...) {
                }
            }
        });
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - t0)
                            .count();
        totalNodes += lastNodes;
        totalTimeMs += static_cast<std::uint64_t>(ms);
        std::cout << pos.name << ": depth " << depth << " bestmove " << moveToString(manager.bestMove())
                  << " nodes " << lastNodes << " time " << ms << "ms\n";
    }
    const double seconds = static_cast<double>(totalTimeMs) / 1000.0;
    const std::uint64_t nps = seconds > 0 ? static_cast<std::uint64_t>(static_cast<double>(totalNodes) / seconds) : 0;
    std::cout << "bench: threads " << threads << " depth " << depth << " nodes " << totalNodes
              << " time " << totalTimeMs << "ms nps " << nps << '\n';
    return 0;
}
