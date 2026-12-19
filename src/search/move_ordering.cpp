#include "search/move_ordering.h"

#include "core/attacks.h"
#include "movegen/movegen.h"

#include <algorithm>
#include <cstdlib>

namespace rainbow {

namespace {

constexpr int PieceValue[7] = {0, 100, 320, 330, 500, 900, 20000};

int pieceValue(PieceType pt) {
    const int i = static_cast<int>(pt);
    return (i >= 0 && i <= 6) ? PieceValue[i] : 0;
}

int mvvLva(const Board& board, Move move) {
    const PieceType attacker = pieceType(board.pieceOn(move.from()));
    PieceType victim = pieceType(board.pieceOn(move.to()));
    if(move.isEnPassant()) victim = PAWN;
    static constexpr int values[7] = {0, 1, 3, 3, 5, 9, 0};
    const int a = static_cast<int>(attacker);
    const int v = static_cast<int>(victim);
    if(a < 0 || a > 6 || v < 0 || v > 6) return 0;
    return values[v] * 16 - values[a];
}

Bitboard attackersWithOccupancy(const Board& board, Square sq, Bitboard occ, Color by) {
    Bitboard attackers = 0;
    attackers |= PawnAttacks[~by][sq] & board.pieces(by, PAWN);
    attackers |= KnightAttacks[sq] & board.pieces(by, KNIGHT);
    attackers |= KingAttacks[sq] & board.pieces(by, KING);
    attackers |= bishopAttacks(sq, occ) &
                 (board.pieces(by, BISHOP) | board.pieces(by, QUEEN));
    attackers |= rookAttacks(sq, occ) &
                 (board.pieces(by, ROOK) | board.pieces(by, QUEEN));
    // A piece used earlier in the exchange was removed from the occupancy
    // argument but still exists in the board's piece bitboard. Intersecting
    // with the current occupancy prevents it from being selected twice.
    return attackers & occ;
}

} // namespace

int staticExchangeEvaluation(const Board& board, Move move) {
    if(!move || move.isCastle()) return 0;
    const Piece moving = board.pieceOn(move.from());
    if(moving == NO_PIECE) return 0;

    const Color us = board.sideToMove();
    const Color them = ~us;
    const Piece captured = move.isEnPassant() ? makePiece(them, PAWN)
                                              : board.pieceOn(move.to());
    if(captured == NO_PIECE && !move.isPromotion()) return 0;

    // If the attacker is strictly cheaper than the victim, the exchange can
    // never lose material even if every attacker is recaptured. The simple
    // material gain is enough for ordering and pruning. Equal-value captures
    // still run the full exchange because an undefended pawn or piece capture
    // should outrank a defended one.
    if(move.isCapture() && !move.isPromotion()) {
        const int attackerValue = pieceValue(pieceType(moving));
        const int victimValue = pieceValue(pieceType(captured));
        if(attackerValue < victimValue) return victimValue - attackerValue;
    }

    int gain[32] = {};
    const int victimValue = captured == NO_PIECE ? 0 : pieceValue(pieceType(captured));
    PieceType occupantType = pieceType(moving);
    if(move.isPromotion()) {
        occupantType = move.promotion();
        gain[0] = victimValue + pieceValue(occupantType) - pieceValue(PAWN);
    } else {
        gain[0] = victimValue;
    }

    Bitboard occupied = board.occupied();
    occupied &= ~squareBB(move.from());
    Square capturedSquare = move.to();
    if(move.isEnPassant()) {
        capturedSquare = static_cast<Square>(move.to() + (us == WHITE ? -8 : 8));
    }
    occupied &= ~squareBB(capturedSquare);

    int occupantValue = pieceValue(occupantType);
    Color stm = them;
    int depth = 0;
    while(depth < 30) {
        Bitboard attackers = attackersWithOccupancy(board, move.to(), occupied, stm);
        if(!attackers) break;

        int bestValue = PieceValue[6] + 1;
        Square bestFrom = SQ_NONE;
        while(attackers) {
            const Square from = popLSBSquare(attackers);
            const int value = pieceValue(pieceType(board.pieceOn(from)));
            if(value < bestValue) {
                bestValue = value;
                bestFrom = from;
            }
        }
        if(bestFrom == SQ_NONE) break;

        ++depth;
        gain[depth] = occupantValue - gain[depth - 1];
        occupantValue = bestValue;
        occupied &= ~squareBB(bestFrom);
        stm = ~stm;
    }

    // Negamax backward pass over the sequence of least-valuable attackers.
    // Include the depth == 1 case: one recapture must still replace gain[0]
    // with the minimax result of accepting or declining that recapture.
    for(int i = depth; i > 0; --i) {
        gain[i - 1] = -std::max(-gain[i - 1], gain[i]);
    }
    return gain[0];
}

void MoveOrderer::clear() {
    for(auto& byColor : history_) {
        for(auto& from : byColor) {
            for(int& v : from) v = 0;
        }
    }
    for(auto& byColor : captureHistory_) {
        for(auto& byAttacker : byColor) {
            for(auto& byTo : byAttacker) {
                for(int& v : byTo) v = 0;
            }
        }
    }
    contHistory_.fill(0);
    for(auto& k : killers_) {
        k[0] = Move::none();
        k[1] = Move::none();
    }
    for(auto& byColor : counterMoves_) {
        for(auto& from : byColor) {
            for(Move& m : from) m = Move::none();
        }
    }
}

void MoveOrderer::halveHistories() {
    for(auto& byColor : history_) {
        for(auto& from : byColor) {
            for(int& v : from) v /= 2;
        }
    }
    for(std::int16_t& v : contHistory_) v = static_cast<std::int16_t>(v / 2);
}

void MoveOrderer::ageHistory() {
    halveHistories();
}

void MoveOrderer::updateKiller(Move move, int ply) {
    if(ply < 0 || ply >= MAX_PLY || !move.isQuiet()) return;
    if(killers_[ply][0] != move) {
        killers_[ply][1] = killers_[ply][0];
        killers_[ply][0] = move;
    }
}

int MoveOrderer::contextIndex(const Board& board, Move move) const {
    const PieceType pt = pieceType(board.pieceOn(move.from()));
    const int p = static_cast<int>(pt);
    if(p < 1 || p > 6) return -1;
    return (p - 1) * 64 + move.to();
}

int MoveOrderer::previousContextIndex(const Board& board, Move prevMove) const {
    if(!prevMove) return -1;
    const PieceType pt = pieceType(board.pieceOn(prevMove.to()));
    const int p = static_cast<int>(pt);
    if(p < 1 || p > 6) return -1;
    return (p - 1) * 64 + prevMove.to();
}

void MoveOrderer::updateQuiet(const Board& board, Move move, int depth, int ply, Move prevMove) {
    if(!move.isQuiet()) return;
    // The board is in the pre-move state when this is called.
    const Color us = board.sideToMove();
    const int bonus = depth * depth;
    int& h = history_[us][move.from()][move.to()];
    h += bonus;

    const int prev = previousContextIndex(board, prevMove);
    const int cur = contextIndex(board, move);
    if(prev >= 0 && cur >= 0) {
        const std::size_t index = static_cast<std::size_t>(prev) * CONTEXT_STATES +
                                  static_cast<std::size_t>(cur);
        const int updated = std::clamp(static_cast<int>(contHistory_[index]) + bonus, -16000, 16000);
        contHistory_[index] = static_cast<std::int16_t>(updated);
    }

    if(prevMove) {
        counterMoves_[us][prevMove.from()][prevMove.to()] = move;
    }

    if(h > 12000 || h < -12000) halveHistories();
    updateKiller(move, ply);
}

void MoveOrderer::updateCapture(const Board& board, Move move, int depth) {
    if(!move.isCapture()) return;
    const Color us = board.sideToMove();
    const PieceType attacker = pieceType(board.pieceOn(move.from()));
    PieceType victim = pieceType(board.pieceOn(move.to()));
    if(move.isEnPassant()) victim = PAWN;
    const int a = static_cast<int>(attacker);
    const int v = static_cast<int>(victim);
    if(a < 1 || a > 6 || v < 1 || v > 6) return;
    int& h = captureHistory_[us][a - 1][move.to()][v - 1];
    h = std::clamp(h + depth * depth, -4000, 4000);
}

int MoveOrderer::score(const Board& board, Move move, Move ttMove, int ply, Move prevMove) const {
    if(sameMove(move, ttMove) && ttMove) return TT_SCORE;

    const Color us = board.sideToMove();
    const PieceType attacker = pieceType(board.pieceOn(move.from()));

    if(move.isCapture() || move.isPromotion()) {
        const int see = staticExchangeEvaluation(board, move);
        if(move.isPromotion()) {
            const int promo = static_cast<int>(move.promotion()) * 1000;
            if(see >= 0) {
                return 1'500'000 + std::clamp(see, -4000, 4000) * 64 + promo + mvvLva(board, move) * 8;
            }
            return 500'000 + promo + mvvLva(board, move) * 8;
        }
        PieceType victim = pieceType(board.pieceOn(move.to()));
        if(move.isEnPassant()) victim = PAWN;
        const int a = static_cast<int>(attacker);
        const int v = static_cast<int>(victim);
        int captureBonus = 0;
        if(a >= 1 && a <= 6 && v >= 1 && v <= 6) {
            captureBonus = captureHistory_[us][a - 1][move.to()][v - 1];
        }
        if(see >= 0) {
            return WINNING_CAPTURE + std::clamp(see, 0, 4000) * 64 +
                   mvvLva(board, move) * 100 + std::clamp(captureBonus, -2000, 2000);
        }
        return LOSING_CAPTURE + mvvLva(board, move) * 100 + std::clamp(captureBonus, -1000, 1000);
    }

    if(ply >= 0 && ply < MAX_PLY) {
        if(prevMove && counterMoves_[us][prevMove.from()][prevMove.to()] == move) {
            return COUNTERMOVE;
        }
        if(killers_[ply][0] == move) return KILLER_1;
        if(killers_[ply][1] == move) return KILLER_2;
    }
    if(move.isCastle()) return 50'000;

    int quietScore = std::clamp(history_[us][move.from()][move.to()], -50'000, 60'000);
    const int prev = previousContextIndex(board, prevMove);
    const int cur = contextIndex(board, move);
    if(prev >= 0 && cur >= 0) {
        quietScore += contHistory_[static_cast<std::size_t>(prev) * CONTEXT_STATES +
                                   static_cast<std::size_t>(cur)] / 2;
    }
    return quietScore;
}

} // namespace rainbow
