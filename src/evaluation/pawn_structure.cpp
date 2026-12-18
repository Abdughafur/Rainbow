#include "evaluation/pawn_structure.h"

#include <array>
#include <cstdlib>

namespace rainbow::eval {

namespace {

// Indexed by relative rank (0 = home rank). Values for ranks 2..7 are used.
constexpr int PassedMG[8] = {0, 2, 6, 12, 24, 40, 65, 0};
constexpr int PassedEG[8] = {0, 6, 15, 32, 60, 100, 150, 0};

constexpr int DoubledMG = -12;
constexpr int DoubledEG = -24;
constexpr int IsolatedMG = -14;
constexpr int IsolatedEG = -18;

} // namespace

EvalTerms evaluatePawns(const Board& board, Color color) {
    EvalTerms terms;
    const Color enemy = ~color;

    std::array<int, 8> ownCount{};
    std::array<int, 8> enemyCount{};
    Bitboard ownPawns = board.pieces(color, PAWN);
    const Bitboard enemyPawns = board.pieces(enemy, PAWN);
    for(Bitboard b = ownPawns; b;) ownCount[fileOf(popLSBSquare(b))]++;
    for(Bitboard b = enemyPawns; b;) enemyCount[fileOf(popLSBSquare(b))]++;

    for(Bitboard b = ownPawns; b;) {
        const Square sq = popLSBSquare(b);
        const int f = fileOf(sq);
        const int r = rankOf(sq);
        const int relRank = color == WHITE ? r : 7 - r;

        if(ownCount[f] > 1) {
            terms.mg += DoubledMG;
            terms.eg += DoubledEG;
        }
        const bool left = f > 0 && ownCount[f - 1] > 0;
        const bool right = f < 7 && ownCount[f + 1] > 0;
        if(!left && !right) {
            terms.mg += IsolatedMG;
            terms.eg += IsolatedEG;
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
        if(passed) {
            terms.mg += PassedMG[relRank];
            terms.eg += PassedEG[relRank];
        }
    }
    return terms;
}

} // namespace rainbow::eval
