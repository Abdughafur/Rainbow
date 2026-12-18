#include "position/position.h"

namespace rainbow::position {

bool applyUciMove(Board& board, std::string_view text, std::string* error) {
    const auto parsed = parseMove(text);
    if(!parsed) {
        if(error) *error = "cannot parse move: " + std::string(text);
        return false;
    }
    const Move legal = findLegalMove(board, *parsed);
    if(!legal) {
        if(error) *error = "illegal move: " + std::string(text);
        return false;
    }
    board.makeMove(legal);
    return true;
}

bool applyUciMoves(Board& board, const std::vector<std::string>& moves, std::string* error) {
    for(const std::string& text : moves) {
        if(!applyUciMove(board, text, error)) return false;
    }
    return true;
}

bool setup(Board& board, bool startpos, std::string_view fen,
           const std::vector<std::string>& moves, std::string* error) {
    Board next;
    if(startpos) {
        next.setStartPosition();
    } else {
        std::string fenError;
        if(!next.setFromFen(fen, &fenError)) {
            if(error) *error = "invalid FEN: " + fenError;
            return false;
        }
    }
    if(!applyUciMoves(next, moves, error)) return false;
    board = std::move(next);
    return true;
}

std::string validateFen(std::string_view fen) {
    Board b;
    std::string error;
    if(!b.setFromFen(fen, &error)) return error;
    return {};
}

} // namespace rainbow::position
