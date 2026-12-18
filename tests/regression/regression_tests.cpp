#include "board/board.h"
#include "evaluation/evaluate.h"
#include "movegen/movegen.h"
#include "position/position.h"
#include "search/search.h"
#include "transposition/transposition_table.h"

#include <iostream>
#include <string>
#include <vector>

using namespace rainbow;

namespace {

int failures = 0;
int checks = 0;

#define EXPECT(cond)                                                                     \
    do {                                                                                 \
        ++checks;                                                                        \
        if(!(cond)) {                                                                    \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond << '\n';  \
            ++failures;                                                                  \
        }                                                                                \
    } while(false)

#define EXPECT_EQ(a, b)                                                                  \
    do {                                                                                 \
        ++checks;                                                                        \
        const auto va = (a);                                                             \
        const auto vb = (b);                                                             \
        if(!(va == vb)) {                                                                \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #a " == " #b     \
                      << " (" << va << " vs " << vb << ")\n";                            \
            ++failures;                                                                  \
        }                                                                                \
    } while(false)

void regressionLongMakeUnmake() {
    Board b;
    EXPECT(b.setFromFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    const std::string startFen = b.fen();
    std::vector<std::string> fens;
    fens.push_back(b.fen());
    // Play 40 plies, always taking the last legal move so that castles,
    // captures, checks and promotions are likely to be touched, then unwind.
    for(int ply = 0; ply < 40; ++ply) {
        const MoveList moves = generateLegal(b);
        if(moves.empty()) break;
        const Move m = moves[moves.size() - 1];
        b.makeMove(m);
        EXPECT_EQ(b.key(), b.computeHash());
        fens.push_back(b.fen());
    }
    while(b.historySize() > 0) {
        b.unmakeMove();
        fens.pop_back();
        EXPECT_EQ(b.key(), b.computeHash());
        EXPECT_EQ(b.fen(), fens.back());
    }
    EXPECT_EQ(b.fen(), startFen);
}

void regressionCastlingRights() {
    Board b;
    EXPECT(b.setFromFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"));
    EXPECT(position::applyUciMove(b, "e1g1"));
    EXPECT_EQ(b.castlingRights(), BLACK_OO | BLACK_OOO);
    EXPECT(b.pieceOn(makeSquare(6, 0)) == makePiece(WHITE, KING));
    EXPECT(b.pieceOn(makeSquare(5, 0)) == makePiece(WHITE, ROOK));
    EXPECT(b.pieceOn(makeSquare(7, 0)) == NO_PIECE);
    EXPECT(b.fen().find(" b kq ") != std::string::npos);
    EXPECT(position::applyUciMove(b, "e8c8"));
    EXPECT_EQ(b.castlingRights(), 0);
    EXPECT(b.pieceOn(makeSquare(2, 7)) == makePiece(BLACK, KING));
    EXPECT(b.pieceOn(makeSquare(3, 7)) == makePiece(BLACK, ROOK));
    EXPECT_EQ(b.key(), b.computeHash());

    // Capturing a rook on its home square removes the opponent's right.
    EXPECT(b.setFromFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"));
    EXPECT(position::applyUciMove(b, "a1a8"));
    EXPECT_EQ(b.castlingRights(), WHITE_OO | BLACK_OO);
    EXPECT_EQ(b.key(), b.computeHash());

    // Castling through check is illegal.
    EXPECT(b.setFromFen("r3k2r/8/8/8/8/8/5r2/R3K2R w KQkq - 0 1"));
    EXPECT(!position::applyUciMove(b, "e1g1"));
    // Castling while in check is illegal.
    EXPECT(b.setFromFen("r3k2r/8/8/8/8/8/4r3/R3K2R w KQkq - 0 1"));
    EXPECT(!position::applyUciMove(b, "e1g1"));
}

void regressionEnPassantAndPromotion() {
    Board b;
    b.setStartPosition();
    EXPECT(position::applyUciMove(b, "e2e4"));
    EXPECT_EQ(b.enPassantSquare(), makeSquare(4, 2));
    EXPECT_EQ(b.key(), b.computeHash());
    EXPECT(position::applyUciMove(b, "g8f6"));
    EXPECT_EQ(b.enPassantSquare(), SQ_NONE);
    EXPECT_EQ(b.key(), b.computeHash());

    EXPECT(b.setFromFen("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"));
    EXPECT(position::applyUciMove(b, "e5d6"));
    EXPECT(b.pieceOn(makeSquare(3, 5)) == makePiece(WHITE, PAWN));
    EXPECT(b.pieceOn(makeSquare(3, 4)) == NO_PIECE);
    EXPECT(b.pieceOn(makeSquare(4, 4)) == NO_PIECE);
    EXPECT_EQ(b.key(), b.computeHash());

    // En passant capture that exposes the king along the rank is illegal.
    EXPECT(b.setFromFen("8/8/8/K2pP2r/8/8/8/4k3 w - d6 0 1"));
    EXPECT(!position::applyUciMove(b, "e5d6"));
    EXPECT(b.pieceOn(makeSquare(4, 4)) == makePiece(WHITE, PAWN));
    EXPECT(!b.isAttacked(b.kingSquare(WHITE), BLACK));

    for(const char* promo : {"a7a8q", "a7a8r", "a7a8b", "a7a8n"}) {
        EXPECT(b.setFromFen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1"));
        EXPECT(position::applyUciMove(b, promo));
        const PieceType pt = pieceType(b.pieceOn(makeSquare(0, 7)));
        const char p = promo[4];
        const PieceType expected = p == 'q' ? QUEEN : p == 'r' ? ROOK : p == 'b' ? BISHOP : KNIGHT;
        EXPECT_EQ(pt, expected);
        EXPECT(b.pieceOn(makeSquare(0, 6)) == NO_PIECE);
        EXPECT_EQ(b.key(), b.computeHash());
    }
}

void regressionTactics() {
    TranspositionTable tt;
    tt.resize(8);
    Evaluator eval;
    SearchManager manager(tt, eval);

    // Scholar's mate: Qxf7# from the starting move sequence.
    Board b;
    b.setStartPosition();
    EXPECT(position::applyUciMoves(b, {"e2e4", "e7e5", "f1c4", "b8c6", "d1h5", "g8f6"}));
    SearchLimits limits;
    limits.depth = 5;
    std::vector<std::string> infos;
    manager.search(b, limits, 1, [&](const std::string& line) { infos.push_back(line); });
    EXPECT_EQ(moveToString(manager.bestMove()), std::string("h5f7"));
    bool mateFound = false;
    for(const std::string& line : infos) {
        if(line.find("score mate 1") != std::string::npos) mateFound = true;
    }
    EXPECT(mateFound);

    // Promotion position: the engine must choose a legal promotion and be
    // clearly winning. The exact promotion piece is not fixed.
    EXPECT(b.setFromFen("4k3/1P6/8/8/8/8/8/4K3 w - - 0 1"));
    limits.depth = 6;
    infos.clear();
    manager.search(b, limits, 1, [&](const std::string& line) { infos.push_back(line); });
    const std::string best = moveToString(manager.bestMove());
    EXPECT(best == "b7b8q" || best == "b7b8r" || best == "b7b8b" || best == "b7b8n");

    // Repetition draw: the engine should not score a drawn repetition as win.
    // Position is already a draw by insufficient material.
    EXPECT(b.setFromFen("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
    limits = SearchLimits{};
    limits.depth = 4;
    infos.clear();
    manager.search(b, limits, 1, [&](const std::string& line) { infos.push_back(line); });
    bool zeroScore = false;
    for(const std::string& line : infos) {
        if(line.find("score cp 0") != std::string::npos) zeroScore = true;
    }
    EXPECT(zeroScore);
}

} // namespace

int main() {
    regressionLongMakeUnmake();
    regressionCastlingRights();
    regressionEnPassantAndPromotion();
    regressionTactics();
    std::cout << (failures == 0 ? "PASS" : "FAIL") << ": " << (checks - failures) << "/" << checks
              << " regression checks passed\n";
    return failures == 0 ? 0 : 1;
}
