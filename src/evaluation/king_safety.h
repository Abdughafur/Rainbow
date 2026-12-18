#pragma once

#include "evaluation/pawn_structure.h"

namespace rainbow::eval {

// Pawn shelter directly in front of the king.
EvalTerms evaluateKingShield(const Board& board, Color color);

// Attack pressure from enemy pieces against the king ring.
EvalTerms evaluateKingSafety(const Board& board, Color color);

} // namespace rainbow::eval
