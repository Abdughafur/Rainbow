#include "search/move_ordering.h"

#include "movegen/movegen.h"

#include <algorithm>

namespace rainbow {

void MoveOrderer::clear() {
    for(auto& byColor : history_) {
        for(auto& from : byColor) {
            for(int& v : from) v = 0;
        }
    }
    for(auto& k : killers_) {
        k[0] = Move::none();
        k[1] = Move::none();
    }
}

void MoveOrderer::ageHistory() {
    for(auto& byColor : history_) {
        for(auto& from : byColor) {
            for(int& v : from) v /= 2;
        }
    }
}

void MoveOrderer::updateKiller(Move move, int ply) {
    if(ply < 0 || ply >= MAX_PLY || move.isCapture()) return;
    if(killers_[ply][0] != move) {
        killers_[ply][1] = killers_[ply][0];
        killers_[ply][0] = move;
    }
}

void MoveOrderer::updateQuiet(const Board& board, Move move, int depth, int ply) {
    if(!move.isQuiet()) return;
    // The board is in the pre-move state when this is called.
    const Color us = board.sideToMove();
    int& h = history_[us][move.from()][move.to()];
    h += depth * depth;
    if(h > 8000) {
        for(auto& byColor : history_) {
            for(auto& from : byColor) {
                for(int& v : from) v /= 2;
            }
        }
    }
    updateKiller(move, ply);
}

namespace {

int mvvLva(const Board& board, Move move) {
    const PieceType attacker = pieceType(board.pieceOn(move.from()));
    PieceType victim = pieceType(board.pieceOn(move.to()));
    if(move.isEnPassant()) victim = PAWN;
    static constexpr int values[7] = {0, 1, 3, 3, 5, 9, 0};
    return values[victim] * 16 - values[attacker];
}

} // namespace

int MoveOrderer::score(const Board& board, Move move, Move ttMove, int ply) const {
    if(sameMove(move, ttMove) && ttMove) return TT_SCORE;

    const Color us = board.sideToMove();
    if(move.isCapture()) {
        int s = WINNING_CAPTURE + mvvLva(board, move) * 100;
        if(move.isPromotion()) s += static_cast<int>(move.promotion()) * 1000;
        return s;
    }
    if(move.isPromotion()) {
        return PROMOTION + static_cast<int>(move.promotion()) * 100;
    }
    if(ply >= 0 && ply < MAX_PLY) {
        if(killers_[ply][0] == move) return KILLER_1;
        if(killers_[ply][1] == move) return KILLER_2;
    }
    if(move.isCastle()) return 50'000;
    return std::min(history_[us][move.from()][move.to()], 60'000);
}

} // namespace rainbow
