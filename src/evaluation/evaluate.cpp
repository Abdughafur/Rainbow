#include "evaluation/evaluate.h"

#include "evaluation/king_safety.h"
#include "evaluation/pawn_structure.h"

#include <algorithm>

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

// Tapered tables combined with material for fast lookup where useful.
constexpr int pstIndex(Color c, Square sq) { return c == WHITE ? (sq ^ 56) : sq; }

EvalTerms evaluateColor(const Board& board, Color color) {
    EvalTerms total;
    const Color enemy = ~color;
    const Bitboard ownOcc = board.pieces(color);
    const Bitboard occupied = board.occupied();

    // Material, piece-square tables, bishop pair and mobility.
    int bishops = 0;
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
            }
        }
    }
    if(bishops >= 2) {
        total.mg += 30;
        total.eg += 45;
    }

    // Rook activity on open and semi-open files.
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
    }

    // Space: advanced central pawns restrict the opponent.
    Bitboard pawns = board.pieces(color, PAWN);
    while(pawns) {
        const Square sq = popLSBSquare(pawns);
        const int f = fileOf(sq);
        const int r = rankOf(sq);
        const int relRank = color == WHITE ? r : 7 - r;
        if(f >= 2 && f <= 5 && relRank >= 3 && relRank <= 5) {
            total.mg += 8;
            total.eg += 3;
        }
    }

    total += eval::evaluatePawns(board, color);
    total += eval::evaluateKingShield(board, color);
    total += eval::evaluateKingSafety(board, color);
    return total;
}

} // namespace

int Evaluator::evaluateWhite(const Board& board) const {
    if(network_.loaded()) return network_.evaluateWhite(board);

    const EvalTerms white = evaluateColor(board, WHITE);
    const EvalTerms black = evaluateColor(board, BLACK);
    const int phase = std::clamp(gamePhase(board), 0, TotalPhase);
    const int mg = white.mg - black.mg;
    const int eg = white.eg - black.eg;
    int score = (mg * phase + eg * (TotalPhase - phase)) / TotalPhase;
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
