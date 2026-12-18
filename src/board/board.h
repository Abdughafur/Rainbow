#pragma once

#include "core/attacks.h"
#include "core/bitboard.h"
#include "core/types.h"
#include "board/zobrist.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rainbow {

// Information needed to undo one move or null move. Irreversible state is
// copied instead of reconstructed, which keeps unmake trivial and safe.
struct Undo {
    Bitboard key = 0;
    Move move;
    Square capturedSq = SQ_NONE;
    Square ep = SQ_NONE;
    Piece captured = NO_PIECE;
    std::uint8_t castling = 0;
    int halfmove = 0;
    int fullmove = 1;
    bool nullMove = false;
};

class Board {
public:
    Board();

    // --- Setup -------------------------------------------------------------
    void clear();
    bool setFromFen(std::string_view fen, std::string* error = nullptr);
    void setStartPosition();
    std::string fen() const;

    // --- Accessors ---------------------------------------------------------
    Piece pieceOn(Square sq) const { return mailbox_[sq]; }
    const std::array<Piece, 64>& mailbox() const { return mailbox_; }
    Bitboard pieces(Color c, PieceType pt) const { return bb_[c][pt - 1]; }
    Bitboard pieces(Color c) const { return occ_[c]; }
    Bitboard occupied() const { return all_[0]; }
    Bitboard occupancy() const { return occ_[0] | occ_[1]; }
    Bitboard allPieces() const { return occupied(); }
    Square kingSquare(Color c) const { return lsb(bb_[c][KING - 1]); }
    Color sideToMove() const { return side_; }
    int castlingRights() const { return castling_; }
    Square enPassantSquare() const { return epSquare_; }
    int halfmoveClock() const { return halfmoveClock_; }
    int fullmoveNumber() const { return fullmoveNumber_; }
    Bitboard key() const { return key_; }
    std::size_t historySize() const { return undo_.size(); }

    bool isAttacked(Square sq, Color by) const;
    bool inCheck(Color c) const { return isAttacked(kingSquare(c), ~c); }
    bool inCheck() const { return inCheck(side_); }

    // --- Make / unmake -----------------------------------------------------
    void makeMove(Move m);
    void unmakeMove();
    void makeNullMove();
    void unmakeNullMove();

    // --- Rules -------------------------------------------------------------
    // True when the current position has already occurred once earlier in the
    // reversible history. Search treats this as a draw (twofold repetition).
    bool isRepetition() const;
    int repetitionCount() const;
    bool isInsufficientMaterial() const;
    bool isFiftyMoveDraw() const { return halfmoveClock_ >= 100; }
    bool isDraw() const { return isFiftyMoveDraw() || isInsufficientMaterial() || isRepetition(); }

    Bitboard attackersTo(Square sq, Color by) const;
    Bitboard computeHash() const;

    // Exposed for move generation.
    bool canCastle(Color c, bool kingSide) const;

private:
    void placePiece(Color c, Piece p, Square sq);
    void removePiece(Color c, Piece p, Square sq);
    void clearBoard();
    static std::uint8_t castlingMaskFor(Square sq);

    std::array<Piece, 64> mailbox_{};
    Bitboard bb_[2][6]{};
    Bitboard occ_[2]{};
    Bitboard all_[2]{}; // all_[0] == all pieces; all_[1] unused (cache padding).
    Color side_ = WHITE;
    std::uint8_t castling_ = 0;
    Square epSquare_ = SQ_NONE;
    int halfmoveClock_ = 0;
    int fullmoveNumber_ = 1;
    Bitboard key_ = 0;
    std::vector<Undo> undo_;
};

} // namespace rainbow
