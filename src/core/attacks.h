#pragma once

#include "core/bitboard.h"
#include "core/types.h"

namespace rainbow {

extern Bitboard PawnAttacks[2][64];
extern Bitboard KnightAttacks[64];
extern Bitboard KingAttacks[64];
extern Bitboard Rays[8][64]; // N, NE, E, SE, S, SW, W, NW

// Initializes all attack tables. Safe to call more than once.
void initAttacks();

// Sliding attacks with the classical ray-scan method. It is simple, portable
// and easy to verify against magic bitboards in tests.
Bitboard rookAttacks(Square sq, Bitboard occupied);
Bitboard bishopAttacks(Square sq, Bitboard occupied);
inline Bitboard queenAttacks(Square sq, Bitboard occupied) {
    return rookAttacks(sq, occupied) | bishopAttacks(sq, occupied);
}

inline Bitboard pawnAttacks(Color c, Square sq) { return PawnAttacks[c][sq]; }

// Attack set for a non-pawn piece type.
inline Bitboard pieceAttacks(PieceType pt, Square sq, Bitboard occupied) {
    switch(pt) {
        case KNIGHT: return KnightAttacks[sq];
        case BISHOP: return bishopAttacks(sq, occupied);
        case ROOK: return rookAttacks(sq, occupied);
        case QUEEN: return queenAttacks(sq, occupied);
        case KING: return KingAttacks[sq];
        default: return 0;
    }
}

extern const int DirectionOffsets[8];
// Returns the ray index for a step of (df, dr), or -1.
int rayIndex(int df, int dr);

} // namespace rainbow
