#pragma once

#include "board/board.h"

namespace rainbow::eval {

struct EvalTerms {
    int mg = 0;
    int eg = 0;
    EvalTerms& operator+=(const EvalTerms& o) {
        mg += o.mg;
        eg += o.eg;
        return *this;
    }
    EvalTerms& operator-=(const EvalTerms& o) {
        mg -= o.mg;
        eg -= o.eg;
        return *this;
    }
};

// Pawn structure terms for one colour: doubled, isolated and passed pawns.
EvalTerms evaluatePawns(const Board& board, Color color);

} // namespace rainbow::eval
