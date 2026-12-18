#pragma once

#include "core/types.h"

#include <bit>
#include <cstdint>

namespace rainbow {

constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
constexpr Bitboard FILE_B_BB = FILE_A_BB << 1;
constexpr Bitboard FILE_C_BB = FILE_A_BB << 2;
constexpr Bitboard FILE_D_BB = FILE_A_BB << 3;
constexpr Bitboard FILE_E_BB = FILE_A_BB << 4;
constexpr Bitboard FILE_F_BB = FILE_A_BB << 5;
constexpr Bitboard FILE_G_BB = FILE_A_BB << 6;
constexpr Bitboard FILE_H_BB = FILE_A_BB << 7;
constexpr Bitboard RANK_1_BB = 0xFFULL;
constexpr Bitboard RANK_2_BB = RANK_1_BB << 8;
constexpr Bitboard RANK_3_BB = RANK_1_BB << 16;
constexpr Bitboard RANK_4_BB = RANK_1_BB << 24;
constexpr Bitboard RANK_5_BB = RANK_1_BB << 32;
constexpr Bitboard RANK_6_BB = RANK_1_BB << 40;
constexpr Bitboard RANK_7_BB = RANK_1_BB << 48;
constexpr Bitboard RANK_8_BB = RANK_1_BB << 56;
constexpr Bitboard DARK_SQUARES_BB = 0xAA55AA55AA55AA55ULL;
constexpr Bitboard LIGHT_SQUARES_BB = ~DARK_SQUARES_BB;
constexpr Bitboard CENTER_BB = (FILE_D_BB | FILE_E_BB) & (RANK_4_BB | RANK_5_BB);
constexpr Bitboard ALL_BB = ~0ULL;

constexpr Bitboard squareBB(Square s) { return 1ULL << s; }
constexpr Bitboard fileBB(int f) { return FILE_A_BB << f; }
constexpr Bitboard rankBB(int r) { return RANK_1_BB << (r * 8); }

constexpr bool testBit(Bitboard b, Square s) { return ((b >> s) & 1ULL) != 0; }
inline void setBit(Bitboard& b, Square s) { b |= squareBB(s); }
inline void clearBit(Bitboard& b, Square s) { b &= ~squareBB(s); }
inline void toggleBit(Bitboard& b, Square s) { b ^= squareBB(s); }

inline int popcount(Bitboard b) { return std::popcount(b); }
inline Square lsb(Bitboard b) { return static_cast<Square>(std::countr_zero(b)); }
inline Square msb(Bitboard b) { return static_cast<Square>(63 - std::countl_zero(b)); }
inline Bitboard popLSB(Bitboard& b) {
    const Bitboard low = b & (~b + 1);
    b ^= low;
    return low;
}
inline Square popLSBSquare(Bitboard& b) {
    const Square s = lsb(b);
    b &= b - 1;
    return s;
}

inline int fileOfBB(Bitboard b) {
    // Caller must pass a non-empty bitboard; returns the file of the least
    // significant set bit.
    return fileOf(lsb(b));
}

constexpr Bitboard shiftNorth(Bitboard b) { return b << 8; }
constexpr Bitboard shiftSouth(Bitboard b) { return b >> 8; }
inline Bitboard shiftEast(Bitboard b) { return (b & ~FILE_H_BB) << 1; }
inline Bitboard shiftWest(Bitboard b) { return (b & ~FILE_A_BB) >> 1; }
inline Bitboard shiftNorthEast(Bitboard b) { return (b & ~FILE_H_BB) << 9; }
inline Bitboard shiftNorthWest(Bitboard b) { return (b & ~FILE_A_BB) << 7; }
inline Bitboard shiftSouthEast(Bitboard b) { return (b & ~FILE_H_BB) >> 7; }
inline Bitboard shiftSouthWest(Bitboard b) { return (b & ~FILE_A_BB) >> 9; }

} // namespace rainbow
