#include "evaluation/evaluate.h"

#include "evaluation/king_safety.h"
#include "evaluation/pawn_structure.h"

#include <algorithm>
#include <cstdlib>

namespace rainbow {

namespace {

using eval::EvalTerms;

// Material values in centipawns, indexed by PieceType.
constexpr int MaterialMG[7] = {0, 100, 320, 330, 500, 900, 0};
constexpr int MaterialEG[7] = {0, 120, 300, 320, 520, 950, 0};

// Phase weights; total non-pawn material is 24 in the opening.
constexpr int PhaseWeight[7] = {0, 0, 1, 1, 2, 4, 0};
constexpr int TotalPhase = 24;

// Mobility bonus per attacked square, indexed by PieceType.
constexpr int MobilityMG[7] = {0, 0, 4, 3, 2, 1, 0};
constexpr int MobilityEG[7] = {0, 0, 4, 3, 4, 2, 0};

// Piece-square tables. Each table is written visually from rank 8 to rank 1.
// White reads it through sq ^ 56, black through sq directly.
constexpr int PST_MG[6][64] = {
    { // Pawn
        0,  0,  0,  0,  0,  0,  0,  0,
       50, 50, 50, 50, 50, 50, 50, 50,
       10, 10, 20, 30, 30, 20, 10, 10,
        5,  5, 10, 25, 25, 10,  5,  5,
        0,  0,  0, 20, 20,  0,  0,  0,
        5, -5,-10,  0,  0,-10, -5,  5,
        5, 10, 10,-20,-20, 10, 10,  5,
        0,  0,  0,  0,  0,  0,  0,  0},
    { // Knight
      -50,-40,-30,-30,-30,-30,-40,-50,
      -40,-20,  0,  0,  0,  0,-20,-40,
      -30,  0, 10, 15, 15, 10,  0,-30,
      -30,  5, 15, 20, 20, 15,  5,-30,
      -30,  0, 15, 20, 20, 15,  0,-30,
      -30,  5, 10, 15, 15, 10,  5,-30,
      -40,-20,  0,  5,  5,  0,-20,-40,
      -50,-40,-30,-30,-30,-30,-40,-50},
    { // Bishop
      -20,-10,-10,-10,-10,-10,-10,-20,
      -10,  0,  0,  0,  0,  0,  0,-10,
      -10,  0,  5, 10, 10,  5,  0,-10,
      -10,  5,  5, 10, 10,  5,  5,-10,
      -10,  0, 10, 10, 10, 10,  0,-10,
      -10, 10, 10, 10, 10, 10, 10,-10,
      -10,  5,  0,  0,  0,  0,  5,-10,
      -20,-10,-10,-10,-10,-10,-10,-20},
    { // Rook
        0,  0,  0,  0,  0,  0,  0,  0,
       10, 15, 15, 15, 15, 15, 15, 10,
       -5,  0,  0,  0,  0,  0,  0, -5,
       -5,  0,  0,  0,  0,  0,  0, -5,
       -5,  0,  0,  0,  0,  0,  0, -5,
       -5,  0,  0,  0,  0,  0,  0, -5,
       -5,  0,  0,  0,  0,  0,  0, -5,
        0,  0,  0,  5,  5,  0,  0,  0},
    { // Queen
      -20,-10,-10, -5, -5,-10,-10,-20,
      -10,  0,  0,  0,  0,  0,  0,-10,
      -10,  0,  5,  5,  5,  5,  0,-10,
       -5,  0,  5,  5,  5,  5,  0, -5,
        0,  0,  5,  5,  5,  5,  0, -5,
      -10,  5,  5,  5,  5,  5,  0,-10,
      -10,  0,  5,  0,  0,  0,  0,-10,
      -20,-10,-10, -5, -5,-10,-10,-20},
    { // King
      -30,-40,-40,-50,-50,-40,-40,-30,
      -30,-40,-40,-50,-50,-40,-40,-30,
      -30,-40,-40,-50,-50,-40,-40,-30,
      -30,-40,-40,-50,-50,-40,-40,-30,
      -20,-30,-30,-40,-40,-30,-30,-20,
      -10,-20,-20,-20,-20,-20,-20,-10,
       20, 20,  0,  0,  0,  0, 20, 20,
       20, 30, 10,  0,  0, 10, 30, 20}
};

constexpr int PST_EG[6][64] = {
    { // Pawn
        0,  0,  0,  0,  0,  0,  0,  0,
       80, 80, 80, 80, 80, 80, 80, 80,
       50, 50, 50, 50, 50, 50, 50, 50,
       30, 30, 30, 30, 30, 30, 30, 30,
       15, 15, 15, 15, 15, 15, 15, 15,
        5,  5,  5,  5,  5,  5,  5,  5,
        0,  0,  0,  0,  0,  0,  0,  0,
        0,  0,  0,  0,  0,  0,  0,  0},
    { // Knight
      -40,-30,-20,-20,-20,-20,-30,-40,
      -30,-10,  0,  0,  0,  0,-10,-30,
      -20,  0, 10, 15, 15, 10,  0,-20,
      -20,  5, 15, 20, 20, 15,  5,-20,
      -20,  0, 15, 20, 20, 15,  0,-20,
      -20,  5, 10, 15, 15, 10,  5,-20,
      -30,-10,  0,  5,  5,  0,-10,-30,
      -40,-30,-20,-20,-20,-20,-30,-40},
    { // Bishop
      -15,-10,-10,-10,-10,-10,-10,-15,
      -10,  0,  0,  0,  0,  0,  0,-10,
      -10,  0,  5, 10, 10,  5,  0,-10,
      -10,  5,  5, 10, 10,  5,  5,-10,
      -10,  0, 10, 10, 10, 10,  0,-10,
      -10, 10, 10, 10, 10, 10, 10,-10,
      -10,  5,  0,  0,  0,  0,  5,-10,
      -15,-10,-10,-10,-10,-10,-10,-15},
    { // Rook
        0,  0,  0,  0,  0,  0,  0,  0,
       10, 10, 10, 10, 10, 10, 10, 10,
        0,  0,  0,  0,  0,  0,  0,  0,
        0,  0,  0,  0,  0,  0,  0,  0,
        0,  0,  0,  0,  0,  0,  0,  0,
        0,  0,  0,  0,  0,  0,  0,  0,
        0,  0,  0,  0,  0,  0,  0,  0,
        0,  0,  0,  0,  0,  0,  0,  0},
    { // Queen
      -15,-10,-10, -5, -5,-10,-10,-15,
      -10,  0,  0,  0,  0,  0,  0,-10,
      -10,  0,  5,  5,  5,  5,  0,-10,
       -5,  0,  5, 10, 10,  5,  0, -5,
       -5,  0,  5, 10, 10,  5,  0, -5,
      -10,  0,  5,  5,  5,  5,  0,-10,
      -10,  0,  0,  0,  0,  0,  0,-10,
      -15,-10,-10, -5, -5,-10,-10,-15},
    { // King
      -50,-40,-30,-20,-20,-30,-40,-50,
      -30,-20,-10,  0,  0,-10,-20,-30,
      -30,-10, 20, 30, 30, 20,-10,-30,
      -30,-10, 30, 40, 40, 30,-10,-30,
      -30,-10, 30, 40, 40, 30,-10,-30,
      -30,-10, 20, 30, 30, 20,-10,-30,
      -30,-30,  0,  0,  0,  0,-30,-30,
      -50,-30,-30,-30,-30,-30,-30,-50}
};

constexpr int pstIndex(Color c, Square sq) { return c == WHITE ? (sq ^ 56) : sq; }

int relativeRank(Color c, Square sq) {
    return c == WHITE ? rankOf(sq) : 7 - rankOf(sq);
}

Bitboard pawnAttackMap(const Board& board, Color color) {
    Bitboard map = 0;
    Bitboard pawns = board.pieces(color, PAWN);
    while(pawns) {
        map |= pawnAttacks(color, popLSBSquare(pawns));
    }
    return map;
}

EvalTerms evaluateColor(const Board& board, Color color, Bitboard ownPawnAttacks,
                        Bitboard enemyPawnAttacks) {
    EvalTerms total;
    const Color enemy = ~color;
    const Bitboard ownOcc = board.pieces(color);
    const Bitboard occupied = board.occupied();

    // Material, piece-square tables, bishop pair, mobility, outposts and
    // rook coordination.
    int bishops = 0;
    bool connectedRooks = false;
    for(int ptInt = PAWN; ptInt <= KING; ++ptInt) {
        const PieceType pt = static_cast<PieceType>(ptInt);
        Bitboard pieces = board.pieces(color, pt);
        while(pieces) {
            const Square sq = popLSBSquare(pieces);
            const int idx = pstIndex(color, sq);
            total.mg += MaterialMG[pt] + PST_MG[pt - 1][idx];
            total.eg += MaterialEG[pt] + PST_EG[pt - 1][idx];

            if(pt == BISHOP) ++bishops;
            if(pt != PAWN && pt != KING) {
                const int mobility = popcount(pieceAttacks(pt, sq, occupied) & ~ownOcc);
                total.mg += MobilityMG[pt] * mobility;
                total.eg += MobilityEG[pt] * mobility;

                // Outpost: a minor piece on an advanced central square that no
                // enemy pawn can attack and that a friendly pawn defends.
                if(pt == KNIGHT || pt == BISHOP) {
                    const int rel = relativeRank(color, sq);
                    if(rel >= 3 && rel <= 5 && !testBit(enemyPawnAttacks, sq) &&
                       testBit(ownPawnAttacks, sq)) {
                        total.mg += pt == KNIGHT ? 22 : 10;
                        total.eg += pt == KNIGHT ? 12 : 8;
                    }
                }
            }
        }
    }
    if(bishops >= 2) {
        total.mg += 30;
        total.eg += 45;
    }

    // Rook activity: open/semi-open files, seventh rank and connected rooks.
    Bitboard rooks = board.pieces(color, ROOK);
    while(rooks) {
        const Square sq = popLSBSquare(rooks);
        const Bitboard file = fileBB(fileOf(sq));
        if((file & board.pieces(color, PAWN)) == 0) {
            if((file & board.pieces(enemy, PAWN)) == 0) {
                total.mg += 20;
                total.eg += 12;
            } else {
                total.mg += 10;
                total.eg += 6;
            }
        }
        if(relativeRank(color, sq) == 6) {
            total.mg += 15;
            total.eg += 25;
        }
        if(!connectedRooks && (rookAttacks(sq, occupied) & (board.pieces(color, ROOK) & ~squareBB(sq)))) {
            total.mg += 10;
            total.eg += 8;
            connectedRooks = true;
        }
    }

    // Space: advanced central pawns restrict the opponent.
    Bitboard pawns = board.pieces(color, PAWN);
    while(pawns) {
        const Square sq = popLSBSquare(pawns);
        const int f = fileOf(sq);
        const int rel = relativeRank(color, sq);
        if(f >= 2 && f <= 5 && rel >= 3 && rel <= 5) {
            total.mg += 8;
            total.eg += 3;
        }
    }

    total += eval::evaluatePawns(board, color);
    total += eval::evaluateKingShield(board, color);
    total += eval::evaluateKingSafety(board, color);
    return total;
}

// Endgame mop-up term: with a lone defending king against heavy material, the
// stronger side is rewarded for driving the king to the edge and bringing its
// own king close. This helps convert won endgames and find mates faster.
int mopUpBonus(const Board& board, Color strong) {
    const Color weak = ~strong;
    const Bitboard weakMen = board.pieces(weak, PAWN) | board.pieces(weak, KNIGHT) |
                             board.pieces(weak, BISHOP) | board.pieces(weak, ROOK) |
                             board.pieces(weak, QUEEN);
    if(weakMen != 0) return 0;
    const Bitboard heavy = board.pieces(strong, QUEEN) | board.pieces(strong, ROOK);
    if(heavy == 0) return 0;

    const Square weakKing = board.kingSquare(weak);
    const Square strongKing = board.kingSquare(strong);
    if(!isValidSquare(weakKing) || !isValidSquare(strongKing)) return 0;

    const int edgeDistance = std::min(fileOf(weakKing), 7 - fileOf(weakKing)) +
                             std::min(rankOf(weakKing), 7 - rankOf(weakKing));
    const int kingDistance = std::abs(fileOf(weakKing) - fileOf(strongKing)) +
                             std::abs(rankOf(weakKing) - rankOf(strongKing));
    return (6 - edgeDistance) * 18 + (14 - kingDistance) * 8;
}

} // namespace

int Evaluator::evaluateWhite(const Board& board) const {
    if(network_.loaded()) return network_.evaluateWhite(board);

    // Pawn attack maps are shared by both colours instead of being rebuilt for
    // every evaluation term.
    const Bitboard whitePawnAttacks = pawnAttackMap(board, WHITE);
    const Bitboard blackPawnAttacks = pawnAttackMap(board, BLACK);
    const EvalTerms white = evaluateColor(board, WHITE, whitePawnAttacks, blackPawnAttacks);
    const EvalTerms black = evaluateColor(board, BLACK, blackPawnAttacks, whitePawnAttacks);
    const int phase = std::clamp(gamePhase(board), 0, TotalPhase);
    const int mg = white.mg - black.mg;
    const int eg = white.eg - black.eg;
    int score = (mg * phase + eg * (TotalPhase - phase)) / TotalPhase;

    // Endgame conversion term applies mainly in low-phase positions.
    const int mop = mopUpBonus(board, WHITE) - mopUpBonus(board, BLACK);
    score += mop * (TotalPhase - phase) / TotalPhase;

    // Small side-to-move bonus (tempo).
    score += board.sideToMove() == WHITE ? 10 : -10;
    return score;
}

int Evaluator::evaluate(const Board& board) const {
    const int white = evaluateWhite(board);
    return board.sideToMove() == WHITE ? white : -white;
}

bool Evaluator::loadNetwork(const std::string& path, std::string* error) {
    return network_.load(path, error);
}

int Evaluator::gamePhase(const Board& board) const {
    int phase = 0;
    for(Color c : {WHITE, BLACK}) {
        for(PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN}) {
            phase += PhaseWeight[pt] * popcount(board.pieces(c, pt));
        }
    }
    return phase;
}

int Evaluator::nonPawnMaterial(const Board& board, Color color) {
    int value = 0;
    for(PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN}) {
        value += MaterialMG[pt] * popcount(board.pieces(color, pt));
    }
    return value;
}

} // namespace rainbow
