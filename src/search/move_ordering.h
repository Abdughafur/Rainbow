#pragma once

#include "board/board.h"
#include "core/types.h"

#include <array>
#include <cstdint>

namespace rainbow {

// Static exchange evaluation (SEE) for a move. Returns the material gain in
// centipawns for the side to move if the exchange on the destination square is
// played out with least-valuable-attacker choices. Quiet non-promotion moves
// return 0. SEE is a heuristic: it does not resolve pins or check legality.
int staticExchangeEvaluation(const Board& board, Move move);

// Per-thread move ordering state: transposition move, winning captures (SEE),
// capture history, killers, countermoves, butterfly history and continuation
// history. Scores are higher-is-better.
class MoveOrderer {
public:
    MoveOrderer() { clear(); }

    void clear();
    void ageHistory();

    // prevMove is the move that led to the current position (or none at root).
    int score(const Board& board, Move move, Move ttMove, int ply,
              Move prevMove = Move::none()) const;

    // The board must be in the pre-move state when these are called.
    void updateQuiet(const Board& board, Move move, int depth, int ply,
                     Move prevMove = Move::none());
    void updateCapture(const Board& board, Move move, int depth);
    void updateKiller(Move move, int ply);

    static constexpr int TT_SCORE = 2'000'000;
    static constexpr int WINNING_CAPTURE = 1'000'000;
    static constexpr int PROMOTION = 900'000;
    static constexpr int KILLER_1 = 800'000;
    static constexpr int KILLER_2 = 700'000;
    static constexpr int COUNTERMOVE = 650'000;
    static constexpr int LOSING_CAPTURE = -600'000;

private:
    static constexpr int CONTEXT_STATES = 6 * 64; // piece type x destination square

    void halveHistories();
    int contextIndex(const Board& board, Move move) const;
    int previousContextIndex(const Board& board, Move prevMove) const;

    int history_[2][64][64]{};
    int captureHistory_[2][6][64][6]{};
    std::array<std::int16_t, CONTEXT_STATES * CONTEXT_STATES> contHistory_{};
    Move killers_[MAX_PLY][2]{};
    Move counterMoves_[2][64][64]{};
};

} // namespace rainbow
