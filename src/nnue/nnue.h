#pragma once

// Rainbow NNUE inference module.
//
// The on-disk format is a small, self-contained quantized network:
//   768 -> H (clipped ReLU 0..255) -> 1
// It uses the side to move as perspective and 2 x 6 x 64 piece-square inputs.
// No network is bundled with Rainbow. A network is used only when a valid file
// is loaded explicitly through the UCI EvalFile option. The classical
// evaluation remains the default and the fallback.

#include "board/board.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rainbow::nnue {

constexpr int INPUTS = 768;
constexpr int HIDDEN = 128;

class Network {
public:
    // Loads and validates a network file. On failure the previous network is
    // left unchanged and error explains why.
    bool load(const std::string& path, std::string* error = nullptr);
    void clear();
    bool loaded() const { return loaded_; }

    // Returns an evaluation in centipawns from white's point of view.
    int evaluateWhite(const Board& board) const;

    // Hidden state size in bytes; useful for diagnostics.
    std::size_t memoryBytes() const { return weights1_.size() * sizeof(std::int16_t) + 2 * HIDDEN * sizeof(std::int32_t); }

private:
    bool loaded_ = false;
    std::int32_t bias1_[HIDDEN]{};
    std::vector<std::int16_t> weights1_; // INPUTS * HIDDEN
    std::int32_t bias2_ = 0;
    std::int32_t weights2_[HIDDEN]{};
};

} // namespace rainbow::nnue
