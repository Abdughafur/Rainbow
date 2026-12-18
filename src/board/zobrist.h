#pragma once

#include "core/types.h"

namespace rainbow {

// Deterministic Zobrist keys. Initialization is idempotent.
struct Zobrist {
    Bitboard piece[12][64]{};
    Bitboard castling[16]{};
    Bitboard enPassantFile[8]{};
    Bitboard sideToMove = 0;
    bool initialized = false;

    void init();
};

Zobrist& zobrist();
void initZobrist();

} // namespace rainbow
