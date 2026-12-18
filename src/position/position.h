#pragma once

#include "board/board.h"
#include "movegen/movegen.h"

#include <string>
#include <string_view>
#include <vector>

namespace rainbow::position {

// Applies one legal UCI move (for example "e2e4" or "e7e8q").
bool applyUciMove(Board& board, std::string_view text, std::string* error = nullptr);

// Applies a sequence of UCI moves. Stops at the first illegal move.
bool applyUciMoves(Board& board, const std::vector<std::string>& moves,
                   std::string* error = nullptr);

// Sets up "startpos" or a FEN, then applies the moves.
bool setup(Board& board, bool startpos, std::string_view fen,
           const std::vector<std::string>& moves, std::string* error = nullptr);

// Parses a FEN without throwing. Empty string means success.
std::string validateFen(std::string_view fen);

} // namespace rainbow::position
