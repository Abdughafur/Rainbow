#include "evaluation/king_safety.h"

#include "core/attacks.h"

#include <algorithm>
#include <cstdlib>

namespace rainbow::eval {

namespace {

int fileDistance(int a, int b) {
    const int d = std::abs(a - b);
    return d;
}

} // namespace

EvalTerms evaluateKingShield(const Board& board, Color color) {
    EvalTerms terms;
    const Square king = board.kingSquare(color);
    if(!isValidSquare(king)) return terms;
    const int kf = fileOf(king);
    const int kr = rankOf(king);
    const int ahead = color == WHITE ? 1 : -1;
    const PieceType ownPawn = PAWN;

    for(int df = -1; df <= 1; ++df) {
        const int f = kf + df;
        if(f < 0 || f > 7) continue;
        bool foundNear = false;
        for(int step = 1; step <= 2; ++step) {
            const int r = kr + ahead * step;
            if(r < 0 || r > 7) continue;
            const Piece p = board.pieceOn(makeSquare(f, r));
            if(p == makePiece(color, ownPawn)) {
                foundNear = true;
                terms.mg += step == 1 ? 14 : 8;
                terms.eg += step == 1 ? 5 : 3;
                break;
            }
        }
        // A pawn far away or absent on a wing file is a shelter weakness.
        if(!foundNear) {
            terms.mg -= std::abs(df) == 0 ? 16 : 8;
        }
    }

    // King in the centre before the endgame is usually exposed.
    if(fileDistance(kf, 3) <= 1) {
        terms.mg -= 12;
    }
    return terms;
}

EvalTerms evaluateKingSafety(const Board& board, Color color) {
    EvalTerms terms;
    const Square king = board.kingSquare(color);
    if(!isValidSquare(king)) return terms;
    const Color enemy = ~color;
    const Bitboard ring = KingAttacks[king] | squareBB(king);
    const Bitboard occupied = board.occupied();

    int units = 0;
    int attackers = 0;
    static constexpr int weights[6] = {0, 0, 4, 3, 4, 7};

    // Pawn pressure on the king ring opens lines for the heavier pieces.
    Bitboard enemyPawns = board.pieces(enemy, PAWN);
    while(enemyPawns) {
        const Square sq = popLSBSquare(enemyPawns);
        const int hits = popcount(PawnAttacks[enemy][sq] & ring);
        if(hits > 0) {
            units += 2 * hits;
            ++attackers;
        }
    }

    for(PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN}) {
        Bitboard pieces = board.pieces(enemy, pt);
        while(pieces) {
            const Square sq = popLSBSquare(pieces);
            const int hits = popcount(pieceAttacks(pt, sq, occupied) & ring);
            if(hits > 0) {
                units += weights[pt] * hits;
                ++attackers;
            }
        }
    }
    if(units == 0) return terms;
    int danger = units * units / 10 + units;
    if(attackers >= 2) danger += attackers * 6;
    // King danger matters most with queens and rooks still on the board.
    danger = std::min(danger, 500);
    terms.mg -= danger;
    terms.eg -= danger / 4;
    return terms;
}

} // namespace rainbow::eval
