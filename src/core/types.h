#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rainbow {

using Bitboard = std::uint64_t;

constexpr int MAX_PLY = 128;
constexpr int MAX_MOVES = 256;
constexpr int MATE = 32000;
constexpr int MATE_IN_MAX_PLY = MATE - MAX_PLY;
constexpr int INFINITE = 32500;
constexpr int VALUE_NONE = 32001;

enum Color : int { WHITE = 0, BLACK = 1 };
inline constexpr Color operator~(Color c) { return static_cast<Color>(c ^ 1); }

enum PieceType : int {
    NO_PIECE_TYPE = 0,
    PAWN = 1,
    KNIGHT = 2,
    BISHOP = 3,
    ROOK = 4,
    QUEEN = 5,
    KING = 6
};

constexpr int PIECE_TYPE_NB = 6;

// Piece = color * 6 + (type - 1); NO_PIECE = 12.
using Piece = std::uint8_t;
constexpr Piece NO_PIECE = 12;

constexpr Piece makePiece(Color c, PieceType pt) {
    return static_cast<Piece>(static_cast<int>(c) * 6 + static_cast<int>(pt) - 1);
}
constexpr Color pieceColor(Piece p) { return static_cast<Color>(p / 6); }
constexpr PieceType pieceType(Piece p) {
    return p == NO_PIECE ? NO_PIECE_TYPE : static_cast<PieceType>(p % 6 + 1);
}
constexpr bool isValidPiece(Piece p) { return p < 12; }

using Square = int;
constexpr Square SQ_NONE = 64;
constexpr Square NO_SQUARE = 64;

constexpr Square makeSquare(int file, int rank) { return rank * 8 + file; }
constexpr int fileOf(Square s) { return s & 7; }
constexpr int rankOf(Square s) { return s >> 3; }
constexpr bool isValidSquare(Square s) { return s >= 0 && s < 64; }


enum Direction : int {
    NORTH = 8,
    EAST = 1,
    SOUTH = -8,
    WEST = -1
};

// Castling right bits.
enum CastlingRight : int {
    NO_CASTLING = 0,
    WHITE_OO = 1,
    WHITE_OOO = 2,
    BLACK_OO = 4,
    BLACK_OOO = 8,
    ANY_CASTLING = 15
};

enum MoveFlag : std::uint32_t {
    FLAG_NONE = 0,
    FLAG_CAPTURE = 1,
    FLAG_DOUBLE_PUSH = 2,
    FLAG_EN_PASSANT = 4,
    FLAG_CASTLE = 8,
    FLAG_PROMOTION = 16
};

// Packed move: from (6), to (6), promotion piece (3), flags (5).
class Move {
public:
    constexpr Move() = default;
    static constexpr Move make(Square from, Square to, PieceType promo = NO_PIECE_TYPE,
                               std::uint32_t flags = FLAG_NONE) {
        Move m;
        m.data_ = static_cast<std::uint32_t>(from) |
                  (static_cast<std::uint32_t>(to) << 6) |
                  (static_cast<std::uint32_t>(promo) << 12) |
                  (flags << 15);
        return m;
    }
    static constexpr Move none() { return Move(); }
    static constexpr Move fromData(std::uint32_t data) {
        Move m;
        m.data_ = data;
        return m;
    }

    constexpr Square from() const { return static_cast<Square>(data_ & 0x3F); }
    constexpr Square to() const { return static_cast<Square>((data_ >> 6) & 0x3F); }
    constexpr PieceType promotion() const { return static_cast<PieceType>((data_ >> 12) & 7); }
    constexpr std::uint32_t flags() const { return data_ >> 15; }
    constexpr bool isPromotion() const { return promotion() != NO_PIECE_TYPE; }
    constexpr bool isCapture() const { return (flags() & FLAG_CAPTURE) != 0; }
    constexpr bool isEnPassant() const { return (flags() & FLAG_EN_PASSANT) != 0; }
    constexpr bool isCastle() const { return (flags() & FLAG_CASTLE) != 0; }
    constexpr bool isDoublePush() const { return (flags() & FLAG_DOUBLE_PUSH) != 0; }
    constexpr bool isQuiet() const { return !isCapture() && !isPromotion(); }
    constexpr std::uint16_t raw16() const { return static_cast<std::uint16_t>(data_ & 0xFFFF); }
    constexpr std::uint32_t raw() const { return data_; }
    constexpr bool operator==(const Move& o) const { return data_ == o.data_; }
    constexpr bool operator!=(const Move& o) const { return data_ != o.data_; }
    constexpr explicit operator bool() const { return data_ != 0; }

private:
    std::uint32_t data_ = 0;
};

constexpr Move moveFromRaw16(std::uint16_t raw) {
    Move m;
    // Preserve the low 16 bits: from, to, and promotion. Flags are derived by
    // the caller when needed; TT moves use only from/to/promotion.
    return Move::make(static_cast<Square>(raw & 0x3F),
                      static_cast<Square>((raw >> 6) & 0x3F),
                      static_cast<PieceType>((raw >> 12) & 7));
}

inline std::string squareToString(Square s) {
    if(!isValidSquare(s)) return "-";
    std::string out;
    out += static_cast<char>('a' + fileOf(s));
    out += static_cast<char>('1' + rankOf(s));
    return out;
}

inline Square parseSquare(std::string_view s) {
    if(s.size() != 2) return SQ_NONE;
    int f = s[0] - 'a';
    int r = s[1] - '1';
    if(f < 0 || f > 7 || r < 0 || r > 7) return SQ_NONE;
    return makeSquare(f, r);
}

inline std::string moveToString(Move m) {
    if(!m) return "0000";
    std::string out = squareToString(m.from()) + squareToString(m.to());
    if(m.isPromotion()) {
        switch(m.promotion()) {
            case KNIGHT: out += 'n'; break;
            case BISHOP: out += 'b'; break;
            case ROOK: out += 'r'; break;
            case QUEEN: out += 'q'; break;
            default: out += '?'; break;
        }
    }
    return out;
}

inline std::optional<Move> parseMove(std::string_view text) {
    if(text.size() < 4 || text.size() > 5) return std::nullopt;
    Square from = parseSquare(text.substr(0, 2));
    Square to = parseSquare(text.substr(2, 2));
    if(from == SQ_NONE || to == SQ_NONE) return std::nullopt;
    PieceType promo = NO_PIECE_TYPE;
    if(text.size() == 5) {
        switch(text[4]) {
            case 'n': promo = KNIGHT; break;
            case 'b': promo = BISHOP; break;
            case 'r': promo = ROOK; break;
            case 'q': promo = QUEEN; break;
            default: return std::nullopt;
        }
    }
    return Move::make(from, to, promo);
}

inline Color pieceColorFromChar(char c) { return (c >= 'a' && c <= 'z') ? BLACK : WHITE; }

} // namespace rainbow
