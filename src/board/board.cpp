#include "board/board.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <sstream>

namespace rainbow {

namespace {

constexpr PieceType charToPieceType(char c) {
    switch(std::tolower(static_cast<unsigned char>(c))) {
        case 'p': return PAWN;
        case 'n': return KNIGHT;
        case 'b': return BISHOP;
        case 'r': return ROOK;
        case 'q': return QUEEN;
        case 'k': return KING;
        default: return NO_PIECE_TYPE;
    }
}

char pieceToChar(Piece p) {
    constexpr char chars[] = "PNBRQKpnbrqk";
    return p < 12 ? chars[p] : '?';
}

} // namespace

Board::Board() {
    initAttacks();
    initZobrist();
    // Default construction is an empty board. This is important because
    // setFromFen() builds a temporary Board to validate input; constructing a
    // start position here would recurse forever. Callers that need a game use
    // setStartPosition() or setFromFen().
    clearBoard();
    // Search and perft repeatedly make and unmake moves. Keeping capacity for
    // a long line avoids vector reallocations in the hot path. Copies still
    // carry their own history, which is required for repetition detection.
    undo_.reserve(256);
}

void Board::clearBoard() {
    mailbox_.fill(NO_PIECE);
    for(int c = 0; c < 2; ++c) {
        for(int t = 0; t < 6; ++t) bb_[c][t] = 0;
        occ_[c] = 0;
        all_[c] = 0;
    }
    side_ = WHITE;
    castling_ = 0;
    epSquare_ = SQ_NONE;
    halfmoveClock_ = 0;
    fullmoveNumber_ = 1;
    key_ = 0;
    undo_.clear();
}

void Board::clear() {
    clearBoard();
    key_ = computeHash();
}

void Board::placePiece(Color c, Piece p, Square sq) {
    mailbox_[sq] = p;
    const Bitboard b = squareBB(sq);
    bb_[c][pieceType(p) - 1] |= b;
    occ_[c] |= b;
    all_[0] |= b;
}

void Board::removePiece(Color c, Piece p, Square sq) {
    mailbox_[sq] = NO_PIECE;
    const Bitboard b = squareBB(sq);
    bb_[c][pieceType(p) - 1] &= ~b;
    occ_[c] &= ~b;
    all_[0] &= ~b;
}

void Board::setStartPosition() {
    setFromFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

bool Board::setFromFen(std::string_view fenView, std::string* error) {
    auto fail = [&](const char* msg) {
        if(error) *error = msg;
        return false;
    };

    std::string fen(fenView);
    std::istringstream in(fen);
    std::string placement, active, castlingText, epText;
    int halfmove = 0;
    int fullmove = 1;
    if(!(in >> placement >> active >> castlingText >> epText)) {
        return fail("FEN must contain at least four fields");
    }
    if(in >> halfmove) {
        if(!(in >> fullmove)) fullmove = 1;
    }
    std::string extra;
    if(in >> extra) return fail("FEN has too many fields");
    if(halfmove < 0) return fail("halfmove clock is negative");
    if(fullmove < 1) return fail("fullmove number is less than 1");

    // Parse into a temporary board so a failed parse never corrupts this board.
    Board tmp;
    tmp.clearBoard();

    int rank = 7;
    int file = 0;
    int whiteKings = 0, blackKings = 0;
    int whitePawns = 0, blackPawns = 0;
    for(char c : placement) {
        if(c == '/') {
            if(file != 8) return fail("rank does not contain 8 squares");
            --rank;
            file = 0;
            if(rank < 0) return fail("too many ranks");
            continue;
        }
        if(c >= '1' && c <= '8') {
            file += c - '0';
            if(file > 8) return fail("rank has more than 8 squares");
            continue;
        }
        const PieceType pt = charToPieceType(c);
        if(pt == NO_PIECE_TYPE) return fail("invalid piece character");
        if(file >= 8 || rank < 0) return fail("piece outside board");
        const Color color = pieceColorFromChar(c);
        const Square sq = makeSquare(file, rank);
        if(pt == PAWN && (rank == 0 || rank == 7)) return fail("pawn on first or last rank");
        if(pt == KING) (color == WHITE ? whiteKings : blackKings)++;
        if(pt == PAWN) (color == WHITE ? whitePawns : blackPawns)++;
        tmp.placePiece(color, makePiece(color, pt), sq);
        ++file;
    }
    if(rank != 0 || file != 8) return fail("placement does not describe 8 ranks of 8 squares");
    if(whiteKings != 1 || blackKings != 1) return fail("each side must have exactly one king");

    if(active == "w") tmp.side_ = WHITE;
    else if(active == "b") tmp.side_ = BLACK;
    else return fail("active color must be w or b");

    std::uint8_t castling = 0;
    if(castlingText != "-") {
        for(char c : castlingText) {
            std::uint8_t bit = 0;
            switch(c) {
                case 'K': bit = WHITE_OO; break;
                case 'Q': bit = WHITE_OOO; break;
                case 'k': bit = BLACK_OO; break;
                case 'q': bit = BLACK_OOO; break;
                default: return fail("invalid castling character");
            }
            if(castling & bit) return fail("duplicate castling right");
            castling |= bit;
        }
    }
    // Rights must agree with the actual king and rook placement.
    if((castling & WHITE_OO) && (tmp.pieceOn(makeSquare(4, 0)) != makePiece(WHITE, KING) ||
                                  tmp.pieceOn(makeSquare(7, 0)) != makePiece(WHITE, ROOK)))
        return fail("white kingside castling right without king and rook");
    if((castling & WHITE_OOO) && (tmp.pieceOn(makeSquare(4, 0)) != makePiece(WHITE, KING) ||
                                   tmp.pieceOn(makeSquare(0, 0)) != makePiece(WHITE, ROOK)))
        return fail("white queenside castling right without king and rook");
    if((castling & BLACK_OO) && (tmp.pieceOn(makeSquare(4, 7)) != makePiece(BLACK, KING) ||
                                  tmp.pieceOn(makeSquare(7, 7)) != makePiece(BLACK, ROOK)))
        return fail("black kingside castling right without king and rook");
    if((castling & BLACK_OOO) && (tmp.pieceOn(makeSquare(4, 7)) != makePiece(BLACK, KING) ||
                                   tmp.pieceOn(makeSquare(0, 7)) != makePiece(BLACK, ROOK)))
        return fail("black queenside castling right without king and rook");
    tmp.castling_ = castling;

    if(epText != "-") {
        const Square ep = parseSquare(epText);
        if(ep == SQ_NONE) return fail("invalid en passant square");
        const int expectedRank = (tmp.side_ == WHITE) ? 5 : 2;
        if(rankOf(ep) != expectedRank) return fail("en passant square is on the wrong rank");
        if(tmp.pieceOn(ep) != NO_PIECE) return fail("en passant square is not empty");
        if(tmp.side_ == WHITE) {
            // Black just played a double push; black pawn sits one square below ep.
            if(rankOf(ep) != 5 || tmp.pieceOn(ep - 8) != makePiece(BLACK, PAWN) ||
               tmp.pieceOn(ep + 8) != NO_PIECE)
                return fail("en passant square has no double-pushed pawn");
        } else {
            if(rankOf(ep) != 2 || tmp.pieceOn(ep + 8) != makePiece(WHITE, PAWN) ||
               tmp.pieceOn(ep - 8) != NO_PIECE)
                return fail("en passant square has no double-pushed pawn");
        }
        tmp.epSquare_ = ep;
    }

    (void)whitePawns;
    (void)blackPawns;

    tmp.halfmoveClock_ = halfmove;
    tmp.fullmoveNumber_ = fullmove;
    tmp.key_ = tmp.computeHash();

    // The side that is not to move may not be in check in a legal position.
    if(tmp.inCheck(~tmp.side_)) return fail("side not to move is in check");

    *this = std::move(tmp);
    return true;
}

std::string Board::fen() const {
    std::string out;
    for(int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for(int file = 0; file < 8; ++file) {
            const Piece p = mailbox_[makeSquare(file, rank)];
            if(p == NO_PIECE) {
                ++empty;
            } else {
                if(empty > 0) {
                    out += static_cast<char>('0' + empty);
                    empty = 0;
                }
                out += pieceToChar(p);
            }
        }
        if(empty > 0) out += static_cast<char>('0' + empty);
        if(rank > 0) out += '/';
    }
    out += side_ == WHITE ? " w " : " b ";
    if(castling_ == 0) {
        out += '-';
    } else {
        if(castling_ & WHITE_OO) out += 'K';
        if(castling_ & WHITE_OOO) out += 'Q';
        if(castling_ & BLACK_OO) out += 'k';
        if(castling_ & BLACK_OOO) out += 'q';
    }
    out += ' ';
    out += epSquare_ == SQ_NONE ? "-" : squareToString(epSquare_);
    out += ' ';
    out += std::to_string(halfmoveClock_);
    out += ' ';
    out += std::to_string(fullmoveNumber_);
    return out;
}

Bitboard Board::attackersTo(Square sq, Color by) const {
    Bitboard attackers = 0;
    const Bitboard occ = occupancy();
    // Pawns: a white pawn attacks sq if it stands on a square attacked by a
    // black pawn from sq, and vice versa.
    attackers |= PawnAttacks[~by][sq] & bb_[by][PAWN - 1];
    attackers |= KnightAttacks[sq] & bb_[by][KNIGHT - 1];
    attackers |= KingAttacks[sq] & bb_[by][KING - 1];
    attackers |= bishopAttacks(sq, occ) & (bb_[by][BISHOP - 1] | bb_[by][QUEEN - 1]);
    attackers |= rookAttacks(sq, occ) & (bb_[by][ROOK - 1] | bb_[by][QUEEN - 1]);
    return attackers;
}

bool Board::isAttacked(Square sq, Color by) const {
    if(PawnAttacks[~by][sq] & bb_[by][PAWN - 1]) return true;
    if(KnightAttacks[sq] & bb_[by][KNIGHT - 1]) return true;
    if(KingAttacks[sq] & bb_[by][KING - 1]) return true;
    const Bitboard occ = occupancy();
    if(bishopAttacks(sq, occ) & (bb_[by][BISHOP - 1] | bb_[by][QUEEN - 1])) return true;
    if(rookAttacks(sq, occ) & (bb_[by][ROOK - 1] | bb_[by][QUEEN - 1])) return true;
    return false;
}

bool Board::canCastle(Color c, bool kingSide) const {
    const int rank = c == WHITE ? 0 : 7;
    const std::uint8_t right = c == WHITE ? (kingSide ? WHITE_OO : WHITE_OOO)
                                          : (kingSide ? BLACK_OO : BLACK_OOO);
    if(!(castling_ & right)) return false;
    const Square kingFrom = makeSquare(4, rank);
    const Square rookFrom = makeSquare(kingSide ? 7 : 0, rank);
    if(pieceOn(kingFrom) != makePiece(c, KING)) return false;
    if(pieceOn(rookFrom) != makePiece(c, ROOK)) return false;
    if(inCheck(c)) return false;

    const int step = kingSide ? 1 : -1;
    const Square kingTo = makeSquare(4 + 2 * step, rank);
    // Every square between king and rook must be empty, including b1/b8 for
    // queenside castling. The king may not pass through or land on an attacked
    // square.
    if(kingSide) {
        if(pieceOn(makeSquare(5, rank)) != NO_PIECE) return false;
        if(pieceOn(makeSquare(6, rank)) != NO_PIECE) return false;
    } else {
        for(int f = 1; f <= 3; ++f) {
            if(pieceOn(makeSquare(f, rank)) != NO_PIECE) return false;
        }
    }
    for(int f = 4; f != 4 + 2 * step + step; f += step) {
        if(isAttacked(makeSquare(f, rank), ~c)) return false;
    }
    (void)kingTo;
    return true;
}

std::uint8_t Board::castlingMaskFor(Square sq) {
    switch(sq) {
        case 0: return static_cast<std::uint8_t>(~WHITE_OOO & ANY_CASTLING);
        case 7: return static_cast<std::uint8_t>(~WHITE_OO & ANY_CASTLING);
        case 56: return static_cast<std::uint8_t>(~BLACK_OOO & ANY_CASTLING);
        case 63: return static_cast<std::uint8_t>(~BLACK_OO & ANY_CASTLING);
        default: return static_cast<std::uint8_t>(ANY_CASTLING);
    }
}

void Board::makeMove(Move m) {
    Undo u;
    u.key = key_;
    u.move = m;
    u.ep = epSquare_;
    u.castling = castling_;
    u.halfmove = halfmoveClock_;
    u.fullmove = fullmoveNumber_;

    const Color us = side_;
    const Color them = ~us;
    const Square from = m.from();
    const Square to = m.to();
    const Piece moving = mailbox_[from];
    const PieceType movingType = pieceType(moving);
    const Zobrist& z = zobrist();

    // Remove old en passant hash component first.
    if(epSquare_ != SQ_NONE) key_ ^= z.enPassantFile[fileOf(epSquare_)];
    epSquare_ = SQ_NONE;

    Square capturedSq = to;
    if(m.isEnPassant()) capturedSq = static_cast<Square>(to + (us == WHITE ? -8 : 8));
    const Piece captured = mailbox_[capturedSq];
    u.captured = captured;
    u.capturedSq = capturedSq;

    if(captured != NO_PIECE) {
        removePiece(them, captured, capturedSq);
        key_ ^= z.piece[captured][capturedSq];
    }

    // Update castling rights. This must look at the original from-square and
    // the capture square, regardless of whether the move is a castle.
    const int oldCastling = castling_;
    if(movingType == KING) {
        castling_ &= static_cast<std::uint8_t>(us == WHITE ? ~(WHITE_OO | WHITE_OOO) & 15
                                                           : ~(BLACK_OO | BLACK_OOO) & 15);
    }
    castling_ &= castlingMaskFor(from);
    if(captured != NO_PIECE) castling_ &= castlingMaskFor(capturedSq);
    key_ ^= z.castling[oldCastling] ^ z.castling[castling_];

    removePiece(us, moving, from);
    key_ ^= z.piece[moving][from];

    Piece placed = moving;
    if(m.isPromotion()) placed = makePiece(us, m.promotion());
    placePiece(us, placed, to);
    key_ ^= z.piece[placed][to];

    if(m.isCastle()) {
        const int rank = rankOf(from);
        const bool kingSide = fileOf(to) > fileOf(from);
        const Square rookFrom = makeSquare(kingSide ? 7 : 0, rank);
        const Square rookTo = makeSquare(kingSide ? 5 : 3, rank);
        const Piece rook = makePiece(us, ROOK);
        removePiece(us, rook, rookFrom);
        key_ ^= z.piece[rook][rookFrom];
        placePiece(us, rook, rookTo);
        key_ ^= z.piece[rook][rookTo];
    }

    if(m.isDoublePush()) {
        epSquare_ = static_cast<Square>((from + to) / 2);
        key_ ^= z.enPassantFile[fileOf(epSquare_)];
    }

    if(movingType == PAWN || captured != NO_PIECE) halfmoveClock_ = 0;
    else ++halfmoveClock_;

    if(us == BLACK) ++fullmoveNumber_;

    side_ = them;
    key_ ^= z.sideToMove;
    undo_.push_back(u);
}

void Board::unmakeMove() {
    Undo u = undo_.back();
    undo_.pop_back();

    side_ = ~side_;
    const Color us = side_;
    const Color them = ~us;

    if(u.nullMove) {
        key_ = u.key;
        epSquare_ = u.ep;
        castling_ = u.castling;
        halfmoveClock_ = u.halfmove;
        fullmoveNumber_ = u.fullmove;
        return;
    }

    const Move m = u.move;
    const Square from = m.from();
    const Square to = m.to();

    const Piece placed = mailbox_[to];
    removePiece(us, placed, to);
    if(m.isPromotion()) {
        placePiece(us, makePiece(us, PAWN), from);
    } else {
        placePiece(us, placed, from);
    }

    if(m.isCastle()) {
        const int rank = rankOf(from);
        const bool kingSide = fileOf(to) > fileOf(from);
        const Square rookFrom = makeSquare(kingSide ? 7 : 0, rank);
        const Square rookTo = makeSquare(kingSide ? 5 : 3, rank);
        const Piece rook = makePiece(us, ROOK);
        removePiece(us, rook, rookTo);
        placePiece(us, rook, rookFrom);
    }

    if(u.captured != NO_PIECE) {
        placePiece(them, u.captured, u.capturedSq);
    }

    key_ = u.key;
    epSquare_ = u.ep;
    castling_ = u.castling;
    halfmoveClock_ = u.halfmove;
    fullmoveNumber_ = u.fullmove;
}

void Board::makeNullMove() {
    Undo u;
    u.key = key_;
    u.nullMove = true;
    u.ep = epSquare_;
    u.castling = castling_;
    u.halfmove = halfmoveClock_;
    u.fullmove = fullmoveNumber_;
    undo_.push_back(u);

    const Zobrist& z = zobrist();
    if(epSquare_ != SQ_NONE) {
        key_ ^= z.enPassantFile[fileOf(epSquare_)];
        epSquare_ = SQ_NONE;
    }
    side_ = ~side_;
    key_ ^= z.sideToMove;
}

void Board::unmakeNullMove() {
    const Undo u = undo_.back();
    undo_.pop_back();
    side_ = ~side_;
    key_ = u.key;
    epSquare_ = u.ep;
    castling_ = u.castling;
    halfmoveClock_ = u.halfmove;
    fullmoveNumber_ = u.fullmove;
}

int Board::repetitionCount() const {
    int count = 0;
    const int limit = std::min<int>(halfmoveClock_, static_cast<int>(undo_.size()));
    for(int i = 0; i < limit; ++i) {
        const Undo& u = undo_[undo_.size() - 1 - static_cast<std::size_t>(i)];
        if(u.nullMove) break;
        if(u.key == key_) ++count;
    }
    return count;
}

bool Board::isRepetition() const {
    return repetitionCount() >= 1;
}

bool Board::isInsufficientMaterial() const {
    const Bitboard pawns = bb_[WHITE][PAWN - 1] | bb_[BLACK][PAWN - 1];
    const Bitboard rooks = bb_[WHITE][ROOK - 1] | bb_[BLACK][ROOK - 1];
    const Bitboard queens = bb_[WHITE][QUEEN - 1] | bb_[BLACK][QUEEN - 1];
    if(pawns || rooks || queens) return false;

    const Bitboard knights = bb_[WHITE][KNIGHT - 1] | bb_[BLACK][KNIGHT - 1];
    const Bitboard bishops = bb_[WHITE][BISHOP - 1] | bb_[BLACK][BISHOP - 1];
    const int minorCount = popcount(knights) + popcount(bishops);
    if(minorCount <= 1) return true;
    // Only bishops remain: if every bishop is on the same colour complex, no
    // mate is possible by any sequence of legal moves.
    if(knights == 0) {
        if((bishops & DARK_SQUARES_BB) == 0 || (bishops & LIGHT_SQUARES_BB) == 0) return true;
    }
    // K+NN vs K is not a forced mate, but checkmate remains possible with
    // cooperation. Rainbow follows the FIDE dead-position definition here.
    return false;
}

Bitboard Board::computeHash() const {
    const Zobrist& z = zobrist();
    Bitboard h = 0;
    for(int sq = 0; sq < 64; ++sq) {
        const Piece p = mailbox_[sq];
        if(p != NO_PIECE) h ^= z.piece[p][sq];
    }
    if(side_ == BLACK) h ^= z.sideToMove;
    h ^= z.castling[castling_];
    if(epSquare_ != SQ_NONE) h ^= z.enPassantFile[fileOf(epSquare_)];
    return h;
}

} // namespace rainbow
