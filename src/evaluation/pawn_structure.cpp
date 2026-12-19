#include "evaluation/pawn_structure.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace rainbow::eval {

namespace {

// Indexed by relative rank (0 = home rank). Values for ranks 2..7 are used.
constexpr int PassedMG[8] = {0, 2, 6, 12, 24, 42, 70, 0};
constexpr int PassedEG[8] = {0, 6, 15, 32, 60, 105, 170, 0};

constexpr int DoubledMG = -12;
constexpr int DoubledEG = -24;
constexpr int IsolatedMG = -14;
constexpr int IsolatedEG = -18;
constexpr int IslandMG = -8;
constexpr int IslandEG = -12;
constexpr int ConnectedPassedMG = 10;
constexpr int ConnectedPassedEG = 22;
constexpr int SupportedPawnMG = 4;
constexpr int SupportedPawnEG = 2;

int squareDistance(Square a, Square b) {
    return std::abs(fileOf(a) - fileOf(b)) + std::abs(rankOf(a) - rankOf(b));
}

} // namespace

EvalTerms evaluatePawns(const Board& board, Color color) {
    EvalTerms terms;
    const Color enemy = ~color;

    std::array<int, 8> ownCount{};
    std::array<int, 8> enemyCount{};
    std::array<std::array<bool, 8>, 8> ownOn{};
    const Bitboard ownPawns = board.pieces(color, PAWN);
    const Bitboard enemyPawns = board.pieces(enemy, PAWN);
    for(Bitboard b = ownPawns; b;) {
        const Square sq = popLSBSquare(b);
        const int f = fileOf(sq);
        const int r = rankOf(sq);
        ++ownCount[f];
        ownOn[static_cast<std::size_t>(f)][static_cast<std::size_t>(r)] = true;
    }
    for(Bitboard b = enemyPawns; b;) {
        ++enemyCount[fileOf(popLSBSquare(b))];
    }

    // Pawn islands: groups of files that contain at least one friendly pawn.
    int islands = 0;
    for(int f = 0; f < 8; ++f) {
        if(ownCount[f] > 0 && (f == 0 || ownCount[f - 1] == 0)) ++islands;
    }
    if(islands > 1) {
        terms.mg += IslandMG * (islands - 1);
        terms.eg += IslandEG * (islands - 1);
    }

    // Doubled pawns are penalised once per extra pawn on a file.
    for(int f = 0; f < 8; ++f) {
        if(ownCount[f] > 1) {
            terms.mg += DoubledMG * (ownCount[f] - 1);
            terms.eg += DoubledEG * (ownCount[f] - 1);
        }
    }

    Bitboard ownPawnAttacks = 0;
    for(Bitboard b = ownPawns; b;) {
        ownPawnAttacks |= pawnAttacks(color, popLSBSquare(b));
    }

    const Square ownKing = board.kingSquare(color);
    const Square enemyKing = board.kingSquare(enemy);
    const int promoRank = color == WHITE ? 7 : 0;

    for(Bitboard b = ownPawns; b;) {
        const Square sq = popLSBSquare(b);
        const int f = fileOf(sq);
        const int r = rankOf(sq);
        const int relRank = color == WHITE ? r : 7 - r;

        const bool left = f > 0 && ownCount[f - 1] > 0;
        const bool right = f < 7 && ownCount[f + 1] > 0;
        if(!left && !right) {
            terms.mg += IsolatedMG;
            terms.eg += IsolatedEG;
        }

        if(testBit(ownPawnAttacks, sq)) {
            terms.mg += SupportedPawnMG;
            terms.eg += SupportedPawnEG;
        }

        bool passed = true;
        for(Bitboard ep = enemyPawns; ep;) {
            const Square esq = popLSBSquare(ep);
            const int ef = fileOf(esq);
            const int er = rankOf(esq);
            if(std::abs(ef - f) <= 1 && ((color == WHITE && er > r) || (color == BLACK && er < r))) {
                passed = false;
                break;
            }
        }
        if(!passed) continue;

        terms.mg += PassedMG[relRank];
        terms.eg += PassedEG[relRank];

        // Connected passed pawns: an adjacent-file friendly pawn at roughly the
        // same stage supports the passer's advance.
        bool connected = false;
        for(int df = -1; df <= 1 && !connected; df += 2) {
            const int nf = f + df;
            if(nf < 0 || nf > 7) continue;
            for(int nr = 0; nr < 8; ++nr) {
                if(!ownOn[static_cast<std::size_t>(nf)][static_cast<std::size_t>(nr)]) continue;
                const int nRel = color == WHITE ? nr : 7 - nr;
                if(nRel >= relRank - 1 && nRel <= relRank + 1) {
                    connected = true;
                    break;
                }
            }
        }
        if(connected) {
            terms.mg += ConnectedPassedMG;
            terms.eg += ConnectedPassedEG;
        }

        // Endgame king proximity: the stronger side's king should escort the
        // passer, while the defending king should stand in front of it.
        if(relRank >= 4 && isValidSquare(ownKing) && isValidSquare(enemyKing)) {
            const Square promo = makeSquare(f, promoRank);
            const int ownDistance = squareDistance(ownKing, promo);
            const int enemyDistance = squareDistance(enemyKing, promo);
            const int proximity = (enemyDistance - ownDistance) * relRank;
            terms.mg += std::clamp(proximity / 2, -40, 40);
            terms.eg += std::clamp(proximity * 2, -120, 120);
        }
    }
    return terms;
}

} // namespace rainbow::eval
