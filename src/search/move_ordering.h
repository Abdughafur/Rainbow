#pragma once

#include "board/board.h"
#include "core/types.h"

#include <array>

namespace rainbow {

// Per-thread move ordering state: transposition move, kill moves, MVV-LVA and
// butterfly history. Scores are higher-is-better.
class MoveOrderer {
public:
    MoveOrderer() { clear(); }

    void clear();
    void ageHistory();

    int score(const Board& board, Move move, Move ttMove, int ply) const;

    void updateQuiet(const Board& board, Move move, int depth, int ply);
    void updateKiller(Move move, int ply);

    static constexpr int TT_SCORE = 2'000'000;
    static constexpr int WINNING_CAPTURE = 1'000'000;
    static constexpr int PROMOTION = 900'000;
    static constexpr int KILLER_1 = 800'000;
    static constexpr int KILLER_2 = 700'000;

private:
    int history_[2][64][64]{};
    Move killers_[MAX_PLY][2]{};
};

} // namespace rainbow
