#pragma once

#include "board/board.h"
#include "evaluation/pawn_structure.h"
#include "nnue/nnue.h"

#include <string>

namespace rainbow {

// Classical tapered evaluation plus optional NNUE inference. The classical
// evaluator is always available and is used when no valid network is loaded.
class Evaluator {
public:
    // Score in centipawns from the side-to-move's point of view.
    int evaluate(const Board& board) const;

    // Score in centipawns from white's point of view.
    int evaluateWhite(const Board& board) const;

    bool loadNetwork(const std::string& path, std::string* error = nullptr);
    void clearNetwork() { network_.clear(); }
    bool hasNetwork() const { return network_.loaded(); }

    // Static exchange-free material count used by search pruning. Returns
    // non-pawn material for one side in pawn-equivalent units.
    static int nonPawnMaterial(const Board& board, Color color);

    int gamePhase(const Board& board) const;

private:
    nnue::Network network_;
};

} // namespace rainbow
