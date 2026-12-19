#pragma once

#include "board/board.h"
#include "evaluation/evaluate.h"
#include "movegen/movegen.h"
#include "search/move_ordering.h"
#include "search/search.h"
#include "search/time_manager.h"
#include "transposition/transposition_table.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace rainbow {

// State shared by the main searcher and Lazy SMP helpers. Only atomics and a
// small mutex-protected best-move slot are shared between threads. TimeManager
// is configured before any worker starts and is read-only during search.
struct SearchShared {
    TranspositionTable* tt = nullptr;
    const Evaluator* evaluator = nullptr;
    SearchLimits limits;
    TimeManager timeManager;
    std::atomic<bool> stop{false};
    std::atomic<bool> pondering{false};
    std::atomic<std::uint64_t> nodes{0};
    std::atomic<std::uint64_t> startNs{0};
    std::atomic<std::uint64_t> hardDeadlineNs{0};
    std::atomic<std::uint64_t> softDeadlineNs{0};
    std::atomic<std::uint64_t> allocationNs{0};
    std::function<void(const std::string&)> info;
    std::mutex bestMutex;
    Move sharedBest;
    int sharedBestDepth = -1;
    int sharedBestScore = 0;
};

using Clock = std::chrono::steady_clock;

inline std::uint64_t nowNs() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count());
}

class Searcher {
public:
    Searcher(SearchShared& shared, int id, bool mainThread);

    // Runs iterative deepening and returns the best move found by this thread.
    // The root board is copied, so the caller's board is not modified.
    Move iterativeDeepening(Board root, int maxDepth, int multiPV);

    std::uint64_t nodes() const { return localNodes_; }
    int selDepth() const { return selDepth_; }

private:
    struct RootResult {
        int score = -INFINITE;
        Move best;
        std::vector<Move> pv;
        bool completed = false;
    };

    struct RootLine {
        int multiPV = 1;
        int score = 0;
        Move best;
        std::vector<Move> pv;
    };

    // Negamax with alpha-beta, PVS, TT, null move, LMR, SEE and futility pruning.
    int negamax(Board& board, int depth, int alpha, int beta, int ply, bool isPV);
    // Quiescence search over captures and promotions; evasions when in check.
    int quiescence(Board& board, int alpha, int beta, int ply);
    RootResult rootSearch(Board& board, int depth, int alpha, int beta,
                          const std::vector<Move>& excluded);

    void tick();
    bool stopped() const { return shared_.stop.load(std::memory_order_relaxed); }
    void updatePV(int ply, Move move);
    void updateSharedBest(Move move, int score, int depth);
    void emitInfo(int depth, const RootLine& line, int multiPVCount) const;
    void emitCurrMove(int depth, Move move, int number) const;
    int pullRootScore(Move move) const;
    void storeRootScore(Move move, int score);

    SearchShared& shared_;
    int id_;
    bool mainThread_;
    MoveOrderer orderer_;
    Move pvTable_[MAX_PLY][MAX_PLY]{};
    int pvLength_[MAX_PLY]{};
    int evalStack_[MAX_PLY]{};
    Move moveStack_[MAX_PLY]{};
    bool nullStack_[MAX_PLY]{};
    std::array<int, 32768> rootScores_{};
    Move previousBest_;
    int selDepth_ = 0;
    std::uint64_t localNodes_ = 0;
    std::uint64_t checkCounter_ = 0;
};

} // namespace rainbow
