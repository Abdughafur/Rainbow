#include "board/zobrist.h"

#include <array>

namespace rainbow {

namespace {

// SplitMix64: deterministic and portable pseudo-random generator. Zobrist keys
// only need good distribution and reproducibility, not cryptographic quality.
std::uint64_t splitmix64(std::uint64_t& state) {
    std::uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

} // namespace

void Zobrist::init() {
    if(initialized) return;
    std::uint64_t state = 0x5241494E424F5755ULL; // "RAINBOW"
    for(int p = 0; p < 12; ++p) {
        for(int sq = 0; sq < 64; ++sq) {
            piece[p][sq] = splitmix64(state);
        }
    }
    for(int i = 0; i < 16; ++i) castling[i] = splitmix64(state);
    for(int i = 0; i < 8; ++i) enPassantFile[i] = splitmix64(state);
    sideToMove = splitmix64(state);
    initialized = true;
}

Zobrist& zobrist() {
    static Zobrist table;
    if(!table.initialized) table.init();
    return table;
}

void initZobrist() { static_cast<void>(zobrist()); }

} // namespace rainbow
