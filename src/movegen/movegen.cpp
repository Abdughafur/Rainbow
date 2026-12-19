#include "movegen/movegen.h"

#include <algorithm>

namespace rainbow {

void MoveList::sortByScore(std::array<int, MAX_MOVES>& scores) {
    // Insertion sort: stable, allocation-free, and fast for short lists.
    for(int i = 1; i < size_; ++i) {
        const Move m = moves_[i];
        const int s = scores[i];
        int j = i - 1;
        while(j >= 0 && scores[j] < s) {
            moves_[j + 1] = moves_[j];
            scores[j + 1] = scores[j];
            --j;
        }
        moves_[j + 1] = m;
        scores[j + 1] = s;
    }
}

bool sameMove(Move a, Move b) {
    return a.from() == b.from() && a.to() == b.to() && a.promotion() == b.promotion();
}

namespace {

constexpr PieceType promotionTypes[4] = {QUEEN, ROOK, BISHOP, KNIGHT};

void addPawnMove(MoveList& out, Square from, Square to, bool capture, bool promotion) {
    if(promotion) {
        for(PieceType pt : promotionTypes) {
            out.add(Move::make(from, to, pt,
                               (capture ? FLAG_CAPTURE : FLAG_NONE) | FLAG_PROMOTION));
        }
    } else {
        out.add(Move::make(from, to, NO_PIECE_TYPE, capture ? FLAG_CAPTURE : FLAG_NONE));
    }
}

} // namespace

void generatePseudoLegal(const Board& board, MoveList& out) {
    out.clear();
    const Color us = board.sideToMove();
    const Color them = ~us;
    const Bitboard ownOcc = board.pieces(us);
    const Bitboard enemyOcc = board.pieces(them);
    const Bitboard occupied = board.occupied();

    // --- Pawns -------------------------------------------------------------
    Bitboard pawns = board.pieces(us, PAWN);
    const int push = us == WHITE ? 8 : -8;
    const int startRank = us == WHITE ? 1 : 6;
    // Rank on which a pawn lands when promoting (rank 8 for white, rank 1 for black).
    const int promoRank = us == WHITE ? 7 : 0;

    while(pawns) {
        const Square from = popLSBSquare(pawns);
        const Square one = static_cast<Square>(from + push);
        if(!testBit(occupied, one)) {
            addPawnMove(out, from, one, false, rankOf(one) == promoRank);
            if(rankOf(from) == startRank) {
                const Square two = static_cast<Square>(from + 2 * push);
                if(!testBit(occupied, two)) {
                    out.add(Move::make(from, two, NO_PIECE_TYPE, FLAG_DOUBLE_PUSH));
                }
            }
        }

        Bitboard captures = pawnAttacks(us, from) & enemyOcc;
        while(captures) {
            const Square to = popLSBSquare(captures);
            if(board.pieceOn(to) != NO_PIECE && pieceType(board.pieceOn(to)) == KING) continue;
            addPawnMove(out, from, to, true, rankOf(to) == promoRank);
        }

        if(board.enPassantSquare() != SQ_NONE) {
            const Bitboard epBB = squareBB(board.enPassantSquare());
            if(pawnAttacks(us, from) & epBB) {
                out.add(Move::make(from, board.enPassantSquare(), NO_PIECE_TYPE,
                                   FLAG_CAPTURE | FLAG_EN_PASSANT));
            }
        }
    }

    // --- Pieces ------------------------------------------------------------
    for(PieceType pt : {KNIGHT, BISHOP, ROOK, QUEEN, KING}) {
        Bitboard pieces = board.pieces(us, pt);
        while(pieces) {
            const Square from = popLSBSquare(pieces);
            const Bitboard attacks = pieceAttacks(pt, from, occupied) & ~ownOcc;
            Bitboard targets = attacks;
            while(targets) {
                const Square to = popLSBSquare(targets);
                if(testBit(enemyOcc, to) && pieceType(board.pieceOn(to)) == KING) continue;
                const bool capture = testBit(enemyOcc, to);
                out.add(Move::make(from, to, NO_PIECE_TYPE, capture ? FLAG_CAPTURE : FLAG_NONE));
            }
        }
    }

    // --- Castling ----------------------------------------------------------
    const int rank = us == WHITE ? 0 : 7;
    if(board.canCastle(us, true)) {
        out.add(Move::make(makeSquare(4, rank), makeSquare(6, rank), NO_PIECE_TYPE, FLAG_CASTLE));
    }
    if(board.canCastle(us, false)) {
        out.add(Move::make(makeSquare(4, rank), makeSquare(2, rank), NO_PIECE_TYPE, FLAG_CASTLE));
    }
}

MoveList generateLegal(Board& board) {
    MoveList pseudo;
    generatePseudoLegal(board, pseudo);
    MoveList legal;
    const Color us = board.sideToMove();
    const Color them = ~us;
    for(Move m : pseudo) {
        board.makeMove(m);
        const bool legalMove = !board.isAttacked(board.kingSquare(us), them);
        board.unmakeMove();
        if(legalMove) legal.add(m);
    }
    return legal;
}

MoveList generateLegal(const Board& board) {
    Board copy = board;
    return generateLegal(copy);
}

Move findLegalMove(const Board& board, Move candidate) {
    const MoveList moves = generateLegal(board);
    for(Move m : moves) {
        if(sameMove(m, candidate)) return m;
    }
    return Move::none();
}

std::uint64_t perft(Board board, int depth, std::uint64_t* nodesOut) {
    if(depth <= 0) return 1;
    const MoveList moves = generateLegal(board);
    if(depth == 1) {
        if(nodesOut) *nodesOut += static_cast<std::uint64_t>(moves.size());
        return static_cast<std::uint64_t>(moves.size());
    }
    std::uint64_t nodes = 0;
    for(Move m : moves) {
        board.makeMove(m);
        nodes += perft(board, depth - 1);
        board.unmakeMove();
    }
    if(nodesOut) *nodesOut += nodes;
    return nodes;
}

} // namespace rainbow
