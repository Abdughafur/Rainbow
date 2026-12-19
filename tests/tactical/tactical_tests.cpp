#include "board/board.h"
#include "movegen/movegen.h"
#include "search/search.h"
#include "transposition/transposition_table.h"

#include <iostream>
#include <string>
#include <vector>

using namespace rainbow;

namespace {

struct TacticalCase {
    const char* name;
    const char* fen;
    const char* expectedMove;
    bool expectsMateInOne;
    int depth;
};

// Forced tactical positions. Every expected move is a proven win or mate; the
// suite measures whether the search finds it, not an engine rating.
const std::vector<TacticalCase> Suite = {
    {"rook_mate_in_one", "6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1", "a1a8", true, 4},
    {"back_rank_mate", "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8", true, 4},
    {"queen_mate_in_one", "6k1/5ppp/8/8/8/8/5PPP/3Q2K1 w - - 0 1", "d1d8", true, 4},
    {"rook_mate_from_e1", "7k/6pp/8/8/8/8/5PPP/4R1K1 w - - 0 1", "e1e8", true, 4},
    {"rook_mate_from_b1", "6k1/5ppp/8/8/8/8/5PPP/1R4K1 w - - 0 1", "b1b8", true, 4},
    {"capture_hanging_queen",
     "rnb1kbnr/pppp1ppp/8/4p3/6q1/5P2/PPPPP1PP/RNBQKBNR w KQkq - 0 1", "f3g4", false, 6},
    {"promote_to_queen", "4k3/1P6/8/8/8/8/8/4K3 w - - 0 1", "b7b8q", false, 6},
    {"skewer_rook_with_check", "4k3/8/8/8/4r3/8/4Q3/4K3 w - - 0 1", "e2e4", false, 6},
    {"capture_undefended_queen", "4k3/8/8/3q4/8/2N5/8/4K3 w - - 0 1", "c3d5", false, 6},
};

} // namespace

int main() {
    TranspositionTable tt;
    tt.resize(32);
    Evaluator eval;
    SearchManager manager(tt, eval);
    manager.setThreads(1);

    int passed = 0;
    int failed = 0;
    for(const TacticalCase& tc : Suite) {
        Board board;
        if(!board.setFromFen(tc.fen)) {
            std::cerr << "FAIL " << tc.name << ": invalid FEN\n";
            ++failed;
            continue;
        }
        SearchLimits limits;
        limits.depth = tc.depth;
        std::vector<std::string> infos;
        manager.search(board, limits, 1, [&](const std::string& line) { infos.push_back(line); });
        const Move best = manager.bestMove();
        const std::string bestText = moveToString(best);
        bool mateReported = false;
        for(const std::string& line : infos) {
            if(line.find("score mate 1") != std::string::npos) mateReported = true;
        }
        const bool legal = static_cast<bool>(findLegalMove(board, best));
        const bool mateOk = !tc.expectsMateInOne || mateReported;
        const bool ok = legal && bestText == tc.expectedMove && mateOk;
        std::cout << (ok ? "PASS " : "FAIL ") << tc.name << " depth " << tc.depth
                  << " best " << bestText << " expected " << tc.expectedMove << '\n';
        if(ok) ++passed;
        else ++failed;
    }
    std::cout << (failed == 0 ? "PASS" : "FAIL") << ": " << passed << "/" << Suite.size()
              << " tactical positions solved\n";
    return failed == 0 ? 0 : 1;
}
