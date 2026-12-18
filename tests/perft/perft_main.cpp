#include "board/board.h"
#include "movegen/movegen.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace rainbow;

namespace {

struct PerftCase {
    const char* name;
    const char* fen;
    int depth;
    std::uint64_t expected;
};

const std::vector<PerftCase> Suite = {
    {"startpos", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609},
    {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603},
    {"position3", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624},
    {"position4", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333},
    {"position5", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487},
    {"position6", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594},
};

int runCase(Board& b, const PerftCase& c) {
    if(!b.setFromFen(c.fen)) {
        std::cerr << c.name << ": invalid FEN\n";
        return 1;
    }
    const auto t0 = std::chrono::steady_clock::now();
    const std::uint64_t nodes = perft(b, c.depth);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const std::uint64_t nps = seconds > 0 ? static_cast<std::uint64_t>(static_cast<double>(nodes) / seconds) : 0;
    const bool ok = nodes == c.expected;
    std::cout << (ok ? "PASS " : "FAIL ") << c.name << " depth " << c.depth
              << " nodes " << nodes << " expected " << c.expected
              << " time " << seconds << "s nps " << nps << '\n';
    return ok ? 0 : 1;
}

void printDivide(Board b, int depth) {
    const MoveList moves = generateLegal(b);
    std::uint64_t total = 0;
    for(Move m : moves) {
        b.makeMove(m);
        const std::uint64_t n = perft(b, depth - 1);
        b.unmakeMove();
        total += n;
        std::cout << moveToString(m) << ": " << n << '\n';
    }
    std::cout << "total: " << total << '\n';
}

} // namespace

int main(int argc, char** argv) {
    Board b;
    if(argc >= 2 && std::string(argv[1]) == "--suite") {
        int failures = 0;
        for(const PerftCase& c : Suite) failures += runCase(b, c);
        return failures == 0 ? 0 : 1;
    }
    if(argc >= 3) {
        std::string fen = argv[1];
        const int depth = std::atoi(argv[2]);
        if(depth <= 0 || !b.setFromFen(fen)) {
            std::cerr << "usage: rainbow_perft <fen> <depth> | --suite\n";
            return 2;
        }
        printDivide(b, depth);
        return 0;
    }
    std::cerr << "usage: rainbow_perft <fen> <depth> | --suite\n";
    return 2;
}
