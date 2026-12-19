#pragma once

#include "board/board.h"
#include "core/types.h"

#include <array>
#include <cassert>

namespace rainbow {

class MoveList {
public:
    constexpr MoveList() = default;
    void add(Move m) {
        if(size_ < MAX_MOVES) moves_[size_++] = m;
    }
    int size() const { return size_; }
    bool empty() const { return size_ == 0; }
    Move operator[](int i) const { return moves_[i]; }
    Move& operator[](int i) { return moves_[i]; }
    const Move* begin() const { return moves_.data(); }
    const Move* end() const { return moves_.data() + size_; }
    Move* begin() { return moves_.data(); }
    Move* end() { return moves_.data() + size_; }
    void clear() { size_ = 0; }
    void sortByScore(std::array<int, MAX_MOVES>& scores);

private:
    std::array<Move, MAX_MOVES> moves_{};
    int size_ = 0;
};

// Pseudo-legal move generation. The caller must filter for legality.
void generatePseudoLegal(const Board& board, MoveList& out);

// Fully legal move generation. Castling legality, pins, en passant discovered
// checks and king safety are all handled.
//
// The mutable overload makes and unmakes moves in place, restoring the board
// exactly. It avoids copying the board and its undo history at every search
// node. The const overload copies the board and calls the same generator.
MoveList generateLegal(Board& board);
MoveList generateLegal(const Board& board);

// True when from/to/promotion are equal. Flags are ignored, so this also
// matches a transposition-table move (which stores only 16 bits).
bool sameMove(Move a, Move b);

// Finds the matching legal move in a legal move list.
Move findLegalMove(const Board& board, Move candidate);

// Perft node counter. Divides at the root when divide is non-null.
std::uint64_t perft(Board board, int depth, std::uint64_t* nodesOut = nullptr);

} // namespace rainbow
