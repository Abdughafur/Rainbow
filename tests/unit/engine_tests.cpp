#include "board/board.h"
#include "core/attacks.h"
#include "evaluation/evaluate.h"
#include "movegen/movegen.h"
#include "position/position.h"
#include "search/move_ordering.h"
#include "search/search.h"
#include "search/time_manager.h"
#include "transposition/transposition_table.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace rainbow;

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        ++g_checks;                                                                      \
        if(!(cond)) {                                                                    \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #cond << '\n';  \
            ++g_failures;                                                                \
        }                                                                                \
    } while(false)

#define CHECK_EQ(a, b)                                                                   \
    do {                                                                                 \
        ++g_checks;                                                                      \
        const auto va = (a);                                                             \
        const auto vb = (b);                                                             \
        if(!(va == vb)) {                                                                \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " #a " == " #b     \
                      << " (" << va << " vs " << vb << ")\n";                            \
            ++g_failures;                                                                \
        }                                                                                \
    } while(false)

void testAttacks() {
    initAttacks();
    CHECK_EQ(popcount(KnightAttacks[makeSquare(0, 0)]), 2);
    CHECK_EQ(popcount(KnightAttacks[makeSquare(3, 3)]), 8);
    CHECK_EQ(popcount(bishopAttacks(makeSquare(3, 3), 0)), 13);
    CHECK_EQ(popcount(rookAttacks(makeSquare(0, 0), 0)), 14);
    CHECK_EQ(popcount(queenAttacks(makeSquare(3, 3), 0)), 27);
    CHECK_EQ(PawnAttacks[WHITE][makeSquare(4, 1)], squareBB(makeSquare(3, 2)) | squareBB(makeSquare(5, 2)));
    CHECK_EQ(PawnAttacks[BLACK][makeSquare(4, 6)], squareBB(makeSquare(3, 5)) | squareBB(makeSquare(5, 5)));
    // A blocker on e5 stops the d4 bishop's north-east ray after e5.
    const Square e5 = makeSquare(4, 4);
    const Bitboard occ = squareBB(e5);
    const Bitboard b = bishopAttacks(makeSquare(3, 3), occ);
    CHECK(testBit(b, makeSquare(2, 4)));
    CHECK(testBit(b, e5));
    CHECK(!testBit(b, makeSquare(5, 5)));
}

void testFen() {
    Board b;
    b.setStartPosition();
    CHECK_EQ(b.fen(), "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
    CHECK_EQ(b.key(), b.computeHash());

    const std::string kiwipete = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
    CHECK(b.setFromFen(kiwipete));
    CHECK_EQ(b.fen(), kiwipete);
    CHECK_EQ(b.key(), b.computeHash());
    CHECK(testBit(b.pieces(WHITE, KNIGHT), makeSquare(4, 4)));

    std::string error;
    CHECK(!b.setFromFen("8/8/8/8/8/8/8/8 w - - 0 1", &error));
    CHECK(!b.setFromFen("4k3/8/8/8/8/8/8/4K3 w KQ - 0 1", &error));
    CHECK(!b.setFromFen("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1 extra", &error));
    CHECK(!b.setFromFen("4k3/4R3/8/8/8/8/8/4K3 w - - 0 1", &error)); // side not to move in check
    // Failed parsing must not modify the previous position.
    CHECK_EQ(b.fen(), kiwipete);
}

void testMakeUnmakeConsistency() {
    const std::vector<std::string> fens = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "4k3/8/8/8/8/8/8/4K3 w - - 0 1"
    };
    for(const std::string& fen : fens) {
        Board b;
        CHECK(b.setFromFen(fen));
        const std::string before = b.fen();
        const Bitboard beforeKey = b.key();
        const MoveList moves = generateLegal(b);
        for(Move m : moves) {
            for(int side = 0; side < 2; ++side) {
                b.makeMove(m);
                CHECK_EQ(b.key(), b.computeHash());
                const MoveList replies = generateLegal(b);
                if(side == 1 && !replies.empty()) {
                    const Move r = replies[0];
                    b.makeMove(r);
                    CHECK_EQ(b.key(), b.computeHash());
                    b.unmakeMove();
                    CHECK_EQ(b.key(), b.computeHash());
                }
                b.unmakeMove();
                CHECK_EQ(b.key(), beforeKey);
                CHECK_EQ(b.fen(), before);
            }
        }
        // Null move round trip.
        b.makeNullMove();
        CHECK_EQ(b.key(), b.computeHash());
        b.unmakeNullMove();
        CHECK_EQ(b.key(), beforeKey);
        CHECK_EQ(b.fen(), before);
    }
}

void testPerft() {
    struct Case {
        const char* fen;
        int depth;
        std::uint64_t expected;
    };
    const Case cases[] = {
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 1, 20},
        {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 4, 197281},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 1, 48},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 3, 97862},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 4, 43238},
        {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 3, 9467},
        {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3, 62379},
        {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 3, 89890},
    };
    for(const Case& c : cases) {
        Board b;
        CHECK(b.setFromFen(c.fen));
        const std::uint64_t got = perft(b, c.depth);
        if(got != c.expected) {
            std::cerr << "perft mismatch for " << c.fen << " depth " << c.depth
                      << ": got " << got << ", expected " << c.expected << '\n';
        }
        CHECK_EQ(got, c.expected);
        // Perft must leave the board unchanged.
        CHECK_EQ(b.fen(), std::string(c.fen));
        CHECK_EQ(b.key(), b.computeHash());
    }
}

void testDrawRules() {
    Board b;
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK(b.isInsufficientMaterial());
    CHECK(b.isDraw());

    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4KB2 w - - 0 1"));
    CHECK(b.isInsufficientMaterial());
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4KN2 w - - 0 1"));
    CHECK(b.isInsufficientMaterial());
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4KNN1 w - - 0 1"));
    CHECK(!b.isInsufficientMaterial()); // FIDE: mate is still possible with help
    CHECK(b.setFromFen("2b1k3/8/8/8/8/8/8/4KB2 w - - 0 1"));
    CHECK(b.isInsufficientMaterial()); // bishops on same colour complex
    CHECK(b.setFromFen("1b2k3/8/8/8/8/8/8/4KB2 w - - 0 1"));
    CHECK(!b.isInsufficientMaterial()); // opposite coloured bishops
    CHECK(b.setFromFen("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1"));
    CHECK(!b.isInsufficientMaterial());
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4K3 w - - 100 1"));
    CHECK(b.isFiftyMoveDraw());

    // Twofold repetition after Nf3 Nf6 Ng1 Ng8 Nf3 Nf6 Ng1 Ng8.
    b.setStartPosition();
    const std::vector<std::string> moves = {"g1f3", "g8f6", "f3g1", "f6g8", "g1f3", "g8f6", "f3g1", "f6g8"};
    CHECK(position::applyUciMoves(b, moves));
    CHECK_EQ(b.repetitionCount(), 2);
    CHECK(b.isRepetition());
    CHECK(b.isDraw());

    // Position parser rejects illegal moves and accepts promotions.
    CHECK(b.setFromFen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK(position::applyUciMove(b, "a7a8q"));
    CHECK(b.pieceOn(makeSquare(0, 7)) == makePiece(WHITE, QUEEN));
    CHECK(!position::applyUciMove(b, "e8e7x"));
}

void testEvaluation() {
    Board b;
    Evaluator eval;
    b.setStartPosition();
    const int start = eval.evaluateWhite(b);
    CHECK(std::abs(start) < 60);
    // White up a queen against a rook should be clearly winning.
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/3QK2r w - - 0 1"));
    CHECK(eval.evaluateWhite(b) > 300);
    CHECK(eval.evaluate(b) > 300);
    CHECK(b.setFromFen("4k3/8/8/8/8/8/7r/3QK3 b - - 0 1"));
    CHECK(eval.evaluate(b) < -300);
    // Material balance is reflected in the right direction.
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4K2R w - - 0 1"));
    CHECK(eval.evaluateWhite(b) > 300);

    // Tempo: the same position with the other side to move differs by twice
    // the tempo bonus from white's point of view.
    CHECK(b.setFromFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"));
    const int whiteToMove = eval.evaluateWhite(b);
    CHECK(b.setFromFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR b KQkq - 0 1"));
    CHECK_EQ(eval.evaluateWhite(b), whiteToMove - 20);

    // Connected passers should be worth more than two isolated passers with
    // the same material and king placement.
    CHECK(b.setFromFen("4k3/8/8/2PP4/8/8/8/4K3 w - - 0 1"));
    const int connected = eval.evaluateWhite(b);
    CHECK(b.setFromFen("4k3/8/8/P3P3/8/8/8/4K3 w - - 0 1"));
    const int isolated = eval.evaluateWhite(b);
    CHECK(connected > isolated);

    // Endgame mop-up: a lone king near the edge and close to the attacking
    // king should score higher than a central lone king.
    CHECK(b.setFromFen("8/k7/8/8/8/8/8/3QK3 w - - 0 1"));
    const int cornered = eval.evaluateWhite(b);
    CHECK(b.setFromFen("8/8/8/4k3/8/8/8/3QK3 w - - 0 1"));
    const int central = eval.evaluateWhite(b);
    CHECK(cornered > central);

    // Evaluation must be mirrored for the black side and return side-to-move
    // relative scores.
    CHECK(b.setFromFen("r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4"));
    const int whiteView = eval.evaluateWhite(b);
    CHECK_EQ(eval.evaluate(b), whiteView);
    CHECK(b.setFromFen("r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 4 4"));
    CHECK_EQ(eval.evaluate(b), -eval.evaluateWhite(b));
}

void testTranspositionTable() {
    TranspositionTable tt;
    tt.resize(1);
    CHECK(tt.sizeMB() == 1);
    CHECK(tt.sizeEntries() >= 1024);
    CHECK((tt.sizeEntries() & (tt.sizeEntries() - 1)) == 0);
    tt.clear();
    tt.newSearch();
    const Bitboard key = 0x123456789ABCDEF0ULL;
    const Move best = Move::make(makeSquare(4, 1), makeSquare(4, 3), NO_PIECE_TYPE, FLAG_DOUBLE_PUSH);
    tt.store(key, 7, -123, BOUND_EXACT, best);
    const TTProbe p = tt.probe(key);
    CHECK(p.hit);
    CHECK_EQ(p.depth, 7);
    CHECK_EQ(p.score, -123);
    CHECK(p.bound == BOUND_EXACT);
    CHECK_EQ(p.move.raw16(), best.raw16());
    CHECK(!tt.probe(key ^ 0x8000000000000000ULL).hit);
    CHECK(tt.hashfull() >= 0 && tt.hashfull() <= 1000);
    tt.clear();
    CHECK_EQ(tt.hashfull(), 0);
}

void testSee() {
    Board b;
    // A rook takes a defended pawn: 100 - 500 = -400.
    CHECK(b.setFromFen("3r2k1/8/8/8/8/8/3p4/3R2K1 w - - 0 1"));
    const Square d1 = makeSquare(3, 0), d2 = makeSquare(3, 1);
    const Move rxd2 = Move::make(d1, d2, NO_PIECE_TYPE, FLAG_CAPTURE);
    CHECK_EQ(staticExchangeEvaluation(b, rxd2), -400);

    // An undefended pawn capture and an en passant capture win a pawn.
    CHECK(b.setFromFen("4k3/8/8/4p3/3P4/8/8/4K3 w - - 0 1"));
    CHECK_EQ(staticExchangeEvaluation(b, Move::make(makeSquare(3, 3), makeSquare(4, 4),
                                                   NO_PIECE_TYPE, FLAG_CAPTURE)), 100);
    CHECK(b.setFromFen("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"));
    CHECK_EQ(staticExchangeEvaluation(b, Move::make(makeSquare(4, 4), makeSquare(3, 5),
                                                   NO_PIECE_TYPE, FLAG_CAPTURE | FLAG_EN_PASSANT)), 100);

    // A defended pawn capture is an equal exchange.
    CHECK(b.setFromFen("4k3/8/5p2/4p3/3P4/8/8/4K3 w - - 0 1"));
    CHECK_EQ(staticExchangeEvaluation(b, Move::make(makeSquare(3, 3), makeSquare(4, 4),
                                                   NO_PIECE_TYPE, FLAG_CAPTURE)), 0);

    // A quiet promotion gains the difference between the promoted piece and
    // the pawn. A quiet non-promotion move has zero exchange value.
    CHECK(b.setFromFen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK(staticExchangeEvaluation(b, Move::make(makeSquare(0, 6), makeSquare(0, 7), QUEEN,
                                                FLAG_PROMOTION)) >= 700);
    CHECK(b.setFromFen("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
    CHECK_EQ(staticExchangeEvaluation(b, Move::make(makeSquare(4, 0), makeSquare(4, 1))), 0);
}

void testMoveOrdering() {
    Board b;
    b.setStartPosition();
    MoveOrderer orderer;
    const Move quiet = Move::make(makeSquare(6, 0), makeSquare(5, 2)); // Ng1-f3
    const Move push = Move::make(makeSquare(4, 1), makeSquare(4, 3), NO_PIECE_TYPE,
                                 FLAG_DOUBLE_PUSH); // e2-e4
    const int quietBefore = orderer.score(b, quiet, Move::none(), 0);
    CHECK(orderer.score(b, push, Move::none(), 0) == quietBefore);
    CHECK_EQ(orderer.score(b, quiet, quiet, 0), MoveOrderer::TT_SCORE);

    orderer.updateQuiet(b, quiet, 4, 3, Move::none());
    const int quietAfter = orderer.score(b, quiet, Move::none(), 3);
    CHECK(quietAfter > quietBefore);
    CHECK_EQ(quietAfter, MoveOrderer::KILLER_1);

    // Countermove: a quiet cutoff is remembered against the previous move.
    const Move prev = Move::make(makeSquare(0, 6), makeSquare(0, 5)); // a7-a6
    const Move reply = Move::make(makeSquare(3, 1), makeSquare(3, 3), NO_PIECE_TYPE,
                                  FLAG_DOUBLE_PUSH); // d2-d4
    orderer.updateQuiet(b, reply, 3, 1, prev);
    CHECK_EQ(orderer.score(b, reply, Move::none(), 0, prev), MoveOrderer::COUNTERMOVE);
}

void testTimeManager() {
    TimeManager tm;
    SearchLimits limits;
    limits.movetime = 1000;
    tm.configure(limits, 30);
    TimeDeadlines d = tm.calculate(0, false);
    CHECK_EQ(d.allocationNs, 970'000'000ULL);
    CHECK_EQ(d.hardNs, 970'000'000ULL);
    CHECK_EQ(d.softNs, d.hardNs);
    CHECK(tm.shouldStartNextIteration(0, d.hardNs, 0));

    limits.movetime = 10;
    tm.configure(limits, 30);
    d = tm.calculate(0, false);
    CHECK(d.hardNs > 0);
    CHECK(d.hardNs < 10'000'000ULL);

    limits = SearchLimits{};
    limits.wtime = 1000;
    limits.winc = 0;
    limits.movestogo = 0;
    tm.configure(limits, 30);
    d = tm.calculate(0, false);
    CHECK(d.allocationNs > 0);
    CHECK(d.softNs < d.hardNs);
    CHECK(d.hardNs < d.allocationNs);
    CHECK(d.hardNs < 970'000'000ULL);
    CHECK(tm.hasClockLimit());

    const std::uint64_t stableSoft =
        tm.dynamicSoft(0, d.softNs, d.hardNs, d.allocationNs, 8, true, true);
    const std::uint64_t unstableSoft =
        tm.dynamicSoft(0, d.softNs, d.hardNs, d.allocationNs, 8, false, false);
    CHECK(stableSoft > unstableSoft);
    CHECK(stableSoft <= d.hardNs);

    CHECK(!tm.shouldStartNextIteration(d.hardNs - 100'000ULL, d.hardNs, 2'000'000ULL));
    CHECK(tm.shouldStartNextIteration(0, d.hardNs, 1'000'000ULL));

    limits = SearchLimits{};
    limits.infinite = true;
    tm.configure(limits, 30);
    d = tm.calculate(0, false);
    CHECK_EQ(d.hardNs, 0);
    CHECK_EQ(d.softNs, 0);
}

void writeU32(std::vector<unsigned char>& out, std::uint32_t v) {
    out.push_back(static_cast<unsigned char>(v & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 8) & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 16) & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 24) & 0xFF));
}
void writeU16(std::vector<unsigned char>& out, std::uint16_t v) {
    out.push_back(static_cast<unsigned char>(v & 0xFF));
    out.push_back(static_cast<unsigned char>((v >> 8) & 0xFF));
}

void testNnue() {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "rainbow_unit_nnue.bin";
    std::vector<unsigned char> bytes;
    const char magic[8] = {'R', 'N', 'B', 'W', 'N', 'N', '0', '1'};
    bytes.insert(bytes.end(), magic, magic + 8);
    writeU32(bytes, 1);
    writeU32(bytes, 768);
    writeU32(bytes, 128);
    writeU32(bytes, 1);
    for(int h = 0; h < 128; ++h) writeU32(bytes, 1); // bias1 = 1
    for(int i = 0; i < 768 * 128; ++i) writeU16(bytes, 0); // weights1 = 0
    for(int h = 0; h < 128; ++h) writeU32(bytes, 512); // weights2 = 512
    writeU32(bytes, 0); // bias2 = 0
    {
        std::ofstream f(path, std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    Evaluator eval;
    Board b;
    b.setStartPosition();
    CHECK(!eval.hasNetwork());
    CHECK(eval.evaluateWhite(b) != 1);
    std::string error;
    CHECK(eval.loadNetwork(path.string(), &error));
    CHECK(eval.hasNetwork());
    // 128 hidden units * clamp(1,0,255) * 512 / 65536 = 1 centipawn.
    CHECK_EQ(eval.evaluateWhite(b), 1);
    eval.clearNetwork();
    CHECK(!eval.hasNetwork());
    CHECK(eval.evaluateWhite(b) != 1);

    // A corrupt file must be rejected and keep the classical evaluator usable.
    std::filesystem::remove(path);
    std::ofstream bad(path, std::ios::binary);
    bad << "not a network";
    bad.close();
    CHECK(!eval.loadNetwork(path.string(), &error));
    CHECK(!error.empty());
    std::filesystem::remove(path);
}

void testSearch() {
    TranspositionTable tt;
    tt.resize(16);
    Evaluator eval;
    SearchManager manager(tt, eval);

    // Mate in one: Ra8#.
    Board root;
    CHECK(root.setFromFen("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1"));
    std::vector<std::string> infos;
    SearchLimits limits;
    limits.depth = 4;
    manager.search(root, limits, 1, [&](const std::string& line) { infos.push_back(line); });
    CHECK_EQ(moveToString(manager.bestMove()), std::string("a1a8"));
    bool foundMate = false;
    for(const std::string& info : infos) {
        if(info.find("score mate 1") != std::string::npos) foundMate = true;
        CHECK(info.find(" hashfull ") != std::string::npos);
        CHECK(info.rfind("info ", 0) == 0);
    }
    CHECK(foundMate);
    CHECK(!infos.empty());

    // MultiPV must report at least two distinct root moves.
    CHECK(root.setFromFen("4k3/8/8/8/8/8/8/4K2R w - - 0 1"));
    infos.clear();
    manager.search(root, limits, 2, [&](const std::string& line) { infos.push_back(line); });
    CHECK(!manager.bestMove() == false);
    CHECK(findLegalMove(root, manager.bestMove()).operator bool());
    int lastDepthMultipv = 0;
    for(const std::string& info : infos) {
        if(info.find(" multipv ") != std::string::npos) ++lastDepthMultipv;
    }
    CHECK(lastDepthMultipv >= 2);

    // Node limit with Lazy SMP must still return a legal move promptly.
    manager.setThreads(2);
    CHECK(root.setFromFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    limits = SearchLimits{};
    limits.nodes = 3000;
    infos.clear();
    manager.search(root, limits, 1, [&](const std::string& line) { infos.push_back(line); });
    CHECK(findLegalMove(root, manager.bestMove()).operator bool());
    CHECK(!manager.isSearching());

    // Stalemate has no legal moves: bestmove must be 0000.
    manager.setThreads(1);
    CHECK(root.setFromFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"));
    limits = SearchLimits{};
    limits.depth = 2;
    infos.clear();
    manager.search(root, limits, 1, [&](const std::string& line) { infos.push_back(line); });
    CHECK_EQ(moveToString(manager.bestMove()), std::string("0000"));
}

} // namespace

int runAll() {
    testAttacks();
    testFen();
    testMakeUnmakeConsistency();
    testPerft();
    testDrawRules();
    testEvaluation();
    testTranspositionTable();
    testSee();
    testMoveOrdering();
    testTimeManager();
    testNnue();
    testSearch();

    std::cout << (g_failures == 0 ? "PASS" : "FAIL") << ": " << (g_checks - g_failures)
              << "/" << g_checks << " checks passed";
    if(g_failures > 0) std::cout << " (" << g_failures << " failed)";
    std::cout << '\n';
    return g_failures == 0 ? 0 : 1;
}

int main() {
    return runAll();
}
