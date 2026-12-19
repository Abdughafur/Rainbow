#pragma once

#include "board/board.h"
#include "evaluation/evaluate.h"
#include "transposition/transposition_table.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace rainbow {

struct SearchLimits {
    int depth = 0;          // 0 = no depth limit
    std::uint64_t nodes = 0; // 0 = no node limit
    int movetime = 0;       // milliseconds, 0 = none
    int wtime = 0;
    int btime = 0;
    int winc = 0;
    int binc = 0;
    int movestogo = 0;
    int moveOverhead = 30;  // milliseconds reserved for GUI/process latency
    bool infinite = false;
    bool ponder = false;
};

// Owns the shared transposition table state and the Lazy SMP worker threads.
class SearchManager {
public:
    SearchManager(TranspositionTable& tt, const Evaluator& evaluator);
    ~SearchManager();

    SearchManager(const SearchManager&) = delete;
    SearchManager& operator=(const SearchManager&) = delete;

    void setThreads(int threads);
    int threads() const;

    // Blocks until the search completes. info receives complete UCI info lines
    // (without a trailing newline).
    void search(const Board& root, const SearchLimits& limits, int multiPV,
                const std::function<void(const std::string&)>& info);

    // Clears any pending stop request. Call before launching a new search.
    void prepareSearch();

    // Requests an immediate stop. Safe to call from another thread.
    void stop();

    // Switches from pondering to normal timed search. Safe to call from
    // another thread.
    void ponderhit();

    Move bestMove() const;
    bool isSearching() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace rainbow
