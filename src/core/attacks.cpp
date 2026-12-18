#include "core/attacks.h"

namespace rainbow {

Bitboard PawnAttacks[2][64];
Bitboard KnightAttacks[64];
Bitboard KingAttacks[64];
Bitboard Rays[8][64];

const int DirectionOffsets[8] = {8, 9, 1, -7, -8, -9, -1, 7};

namespace {

constexpr int RayDf[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr int RayDr[8] = {1, 1, 0, -1, -1, -1, 0, 1};

Bitboard stepAttacks(Square sq, const int* df, const int* dr, int count) {
    Bitboard result = 0;
    const int f = fileOf(sq);
    const int r = rankOf(sq);
    for(int i = 0; i < count; ++i) {
        const int nf = f + df[i];
        const int nr = r + dr[i];
        if(nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
            setBit(result, makeSquare(nf, nr));
        }
    }
    return result;
}

} // namespace

int rayIndex(int df, int dr) {
    for(int i = 0; i < 8; ++i) {
        if(RayDf[i] == df && RayDr[i] == dr) return i;
    }
    return -1;
}

void initAttacks() {
    static constexpr int knightDf[8] = {1, 2, 2, 1, -1, -2, -2, -1};
    static constexpr int knightDr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
    static constexpr int kingDf[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int kingDr[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    static constexpr int whitePawnDf[2] = {-1, 1};
    static constexpr int whitePawnDr[2] = {1, 1};
    static constexpr int blackPawnDr[2] = {-1, -1};

    for(int sq = 0; sq < 64; ++sq) {
        KnightAttacks[sq] = stepAttacks(sq, knightDf, knightDr, 8);
        KingAttacks[sq] = stepAttacks(sq, kingDf, kingDr, 8);
        PawnAttacks[WHITE][sq] = stepAttacks(sq, whitePawnDf, whitePawnDr, 2);
        PawnAttacks[BLACK][sq] = stepAttacks(sq, whitePawnDf, blackPawnDr, 2);

        const int f = fileOf(sq);
        const int r = rankOf(sq);
        for(int d = 0; d < 8; ++d) {
            Bitboard ray = 0;
            int nf = f + RayDf[d];
            int nr = r + RayDr[d];
            while(nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                setBit(ray, makeSquare(nf, nr));
                nf += RayDf[d];
                nr += RayDr[d];
            }
            Rays[d][sq] = ray;
        }
    }
}

namespace {

Bitboard rayAttacks(Square sq, Bitboard occupied, const int directions[4]) {
    Bitboard attacks = 0;
    for(int i = 0; i < 4; ++i) {
        const int d = directions[i];
        const Bitboard ray = Rays[d][sq];
        const Bitboard blockers = ray & occupied;
        if(blockers != 0) {
            // N, E, NE and SE rays increase square index; the other four
            // decrease it. The first blocker is the LSB for positive
            // directions and the MSB for negative directions.
            const Square first = (DirectionOffsets[d] > 0) ? lsb(blockers) : msb(blockers);
            attacks |= ray ^ Rays[d][first];
        } else {
            attacks |= ray;
        }
    }
    return attacks;
}

} // namespace

Bitboard rookAttacks(Square sq, Bitboard occupied) {
    static constexpr int dirs[4] = {0, 2, 4, 6}; // N, E, S, W
    return rayAttacks(sq, occupied, dirs);
}

Bitboard bishopAttacks(Square sq, Bitboard occupied) {
    static constexpr int dirs[4] = {1, 3, 5, 7}; // NE, SE, SW, NW
    return rayAttacks(sq, occupied, dirs);
}

} // namespace rainbow
