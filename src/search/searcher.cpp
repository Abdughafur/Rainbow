#include "search/searcher.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <thread>

namespace rainbow {

namespace {

constexpr std::uint64_t Ms = 1'000'000ULL;

} // namespace

Searcher::Searcher(SearchShared& shared, int id, bool mainThread)
    : shared_(shared), id_(id), mainThread_(mainThread) {
    rootScores_.fill(-INFINITE);
}

void Searcher::tick() {
    ++localNodes_;
    shared_.nodes.fetch_add(1, std::memory_order_relaxed);
    if((++checkCounter_ & 1023ULL) != 0) return;
    if(shared_.stop.load(std::memory_order_relaxed)) return;

    const bool pondering = shared_.pondering.load(std::memory_order_relaxed);
    if(!pondering) {
        const std::uint64_t nodes = shared_.nodes.load(std::memory_order_relaxed);
        if(shared_.limits.nodes > 0 && nodes >= shared_.limits.nodes) {
            shared_.stop.store(true, std::memory_order_relaxed);
            return;
        }
    }
    if(!shared_.limits.infinite && !pondering) {
        const std::uint64_t hard = shared_.hardDeadlineNs.load(std::memory_order_relaxed);
        if(hard != 0 && nowNs() >= hard) {
            shared_.stop.store(true, std::memory_order_relaxed);
        }
    }
}

void Searcher::updatePV(int ply, Move move) {
    pvTable_[ply][ply] = move;
    int childLen = pvLength_[ply + 1];
    if(childLen < ply + 1) childLen = ply + 1;
    if(childLen > MAX_PLY - 1) childLen = MAX_PLY - 1;
    for(int i = ply + 1; i < childLen; ++i) pvTable_[ply][i] = pvTable_[ply + 1][i];
    pvLength_[ply] = childLen;
}

int Searcher::pullRootScore(Move move) const {
    return rootScores_[move.raw16() & 0x7FFF];
}

void Searcher::storeRootScore(Move move, int score) {
    rootScores_[move.raw16() & 0x7FFF] = score;
}

void Searcher::updateSharedBest(Move move, int score, int depth) {
    if(!move) return;
    std::lock_guard<std::mutex> lock(shared_.bestMutex);
    if(depth > shared_.sharedBestDepth || shared_.sharedBestDepth < 0) {
        shared_.sharedBest = move;
        shared_.sharedBestDepth = depth;
        shared_.sharedBestScore = score;
    }
}

Searcher::RootResult Searcher::rootSearch(Board& board, int depth, int alpha, int beta,
                                          const std::vector<Move>& excluded) {
    RootResult result;
    const MoveList legal = generateLegal(board);
    if(legal.empty()) {
        result.completed = true;
        result.score = board.inCheck() ? -MATE : 0;
        return result;
    }

    TTProbe rootProbe = shared_.tt->probe(board.key());
    const Move ttMove = rootProbe.hit ? rootProbe.move : Move::none();

    struct OrderedMove {
        Move move;
        int score;
    };
    std::array<OrderedMove, MAX_MOVES> ordered{};
    int count = 0;
    for(Move m : legal) {
        bool skip = false;
        for(Move e : excluded) {
            if(sameMove(m, e)) {
                skip = true;
                break;
            }
        }
        if(skip) continue;
        int s = orderer_.score(board, m, ttMove, 0);
        const int prev = pullRootScore(m);
        if(prev > -INFINITE) s = 2'000'000 + std::clamp(prev, -30000, 30000);
        if(previousBest_ && sameMove(m, previousBest_)) s = 3'000'000;
        if(ttMove && sameMove(m, ttMove)) s = std::max(s, 2'900'000);
        ordered[static_cast<std::size_t>(count)] = {m, s};
        ++count;
    }
    if(count == 0) {
        result.completed = true;
        result.score = board.inCheck() ? -MATE : 0;
        return result;
    }
    std::stable_sort(ordered.begin(), ordered.begin() + count,
                     [](const OrderedMove& a, const OrderedMove& b) { return a.score > b.score; });

    const int alphaOrig = alpha;
    int bestScore = -INFINITE;
    Move bestMove;
    bool cutoff = false;

    for(int i = 0; i < count; ++i) {
        const Move m = ordered[static_cast<std::size_t>(i)].move;
        if(mainThread_ && depth >= 6 && i > 0 && (i % 4 == 0)) {
            emitCurrMove(depth, m, i + 1);
        }
        moveStack_[0] = m;
        board.makeMove(m);
        int score;
        if(i == 0) {
            score = -negamax(board, depth - 1, -beta, -alpha, 1, true);
        } else {
            score = -negamax(board, depth - 1, -alpha - 1, -alpha, 1, false);
            if(score > alpha && score < beta) {
                score = -negamax(board, depth - 1, -beta, -alpha, 1, true);
            }
        }
        board.unmakeMove();
        if(stopped()) {
            result.completed = false;
            return result;
        }
        storeRootScore(m, score);
        if(score > bestScore) {
            bestScore = score;
            bestMove = m;
            if(score > alpha) {
                alpha = score;
                result.pv.clear();
                result.pv.push_back(m);
                const int len = std::clamp(pvLength_[1], 1, MAX_PLY);
                for(int k = 1; k < len; ++k) result.pv.push_back(pvTable_[1][k]);
                if(alpha >= beta) {
                    if(m.isQuiet()) orderer_.updateQuiet(board, m, depth, 0);
                    else if(m.isCapture()) orderer_.updateCapture(board, m, depth);
                    cutoff = true;
                    break;
                }
            }
        }
    }

    result.completed = true;
    result.score = bestScore;
    result.best = bestMove;
    // Keep the best move of the main line at the front for the next iteration;
    // excluded MultiPV searches must not overwrite it.
    if(excluded.empty()) previousBest_ = bestMove;

    Bound bound = BOUND_EXACT;
    if(bestScore <= alphaOrig) bound = BOUND_UPPER;
    else if(bestScore >= beta || cutoff) bound = BOUND_LOWER;
    shared_.tt->store(board.key(), depth, bestScore, bound, bestMove);
    return result;
}

int Searcher::quiescence(Board& board, int alpha, int beta, int ply) {
    pvLength_[ply] = ply;
    tick();
    if(stopped()) return 0;
    if(ply > selDepth_) selDepth_ = ply;
    if(ply >= MAX_PLY - 1) return shared_.evaluator->evaluate(board);

    if(ply > 0 && (board.isFiftyMoveDraw() || board.isInsufficientMaterial() || board.isRepetition())) {
        return 0;
    }

    const bool inCheck = board.inCheck();
    int bestScore;
    int standPat = -INFINITE;
    if(!inCheck) {
        standPat = shared_.evaluator->evaluate(board);
        if(standPat >= beta) return standPat;
        if(standPat > alpha) alpha = standPat;
        bestScore = standPat;
    } else {
        bestScore = -INFINITE;
    }

    MoveList moves = generateLegal(board);
    if(moves.empty()) {
        return inCheck ? -MATE + ply : 0;
    }

    const Move prevMove = ply > 0 ? moveStack_[ply - 1] : Move::none();
    // Order captures and promotions first. Quiet moves are only considered as
    // evasions when the side to move is in check.
    std::array<int, MAX_MOVES> scores{};
    for(int i = 0; i < moves.size(); ++i) {
        const Move m = moves[i];
        int s = orderer_.score(board, m, Move::none(), ply, prevMove);
        if(!inCheck && m.isQuiet()) s = -1'000'000;
        scores[static_cast<std::size_t>(i)] = s;
    }
    moves.sortByScore(scores);

    static constexpr int victimValue[7] = {0, 100, 320, 330, 500, 900, 0};
    for(int i = 0; i < moves.size(); ++i) {
        const Move m = moves[i];
        if(!inCheck && m.isQuiet()) continue;
        if(!inCheck && m.isCapture() && !m.isPromotion()) {
            // Skip exchanges that lose material and captures that cannot lift
            // alpha even with a generous margin.
            if(staticExchangeEvaluation(board, m) < 0) continue;
            const PieceType victim = m.isEnPassant() ? PAWN : pieceType(board.pieceOn(m.to()));
            if(standPat + victimValue[victim] + 200 < alpha) continue;
        } else if(!inCheck && m.isPromotion()) {
            // A promotion can raise alpha even without a capture; keep it.
        }

        moveStack_[ply] = m;
        nullStack_[ply] = false;
        board.makeMove(m);
        const int score = -quiescence(board, -beta, -alpha, ply + 1);
        board.unmakeMove();
        if(stopped()) return 0;

        if(score > bestScore) {
            bestScore = score;
            if(score > alpha) {
                alpha = score;
                updatePV(ply, m);
                if(alpha >= beta) {
                    if(m.isCapture()) orderer_.updateCapture(board, m, 1);
                    break;
                }
            }
        }
    }
    return bestScore;
}

int Searcher::negamax(Board& board, int depth, int alpha, int beta, int ply, bool isPV) {
    pvLength_[ply] = ply;
    tick();
    if(stopped()) return 0;
    if(ply > selDepth_) selDepth_ = ply;
    if(ply >= MAX_PLY - 1) return shared_.evaluator->evaluate(board);

    if(ply > 0) {
        if(board.isFiftyMoveDraw() || board.isInsufficientMaterial() || board.isRepetition()) {
            return 0;
        }
        // Mate distance pruning: no line can beat a mate already found closer
        // to the root, and no score can exceed MATE at this ply.
        alpha = std::max(alpha, -MATE + ply);
        beta = std::min(beta, MATE - ply - 1);
        if(alpha >= beta) return alpha;
    }

    const bool parentWasNull = ply > 0 && nullStack_[ply - 1];
    nullStack_[ply] = false;

    const bool inCheck = board.inCheck();
    if(depth <= 0) return quiescence(board, alpha, beta, ply);
    if(inCheck && ply < MAX_PLY - 8) ++depth; // check extension

    const Color us = board.sideToMove();
    TTProbe tt = shared_.tt->probe(board.key());
    Move ttMove = tt.hit ? tt.move : Move::none();
    if(tt.hit) {
        if(!isPV && tt.depth >= depth) {
            int score = tt.score;
            if(score > MATE_IN_MAX_PLY) score -= ply;
            else if(score < -MATE_IN_MAX_PLY) score += ply;
            if(tt.bound == BOUND_EXACT) return score;
            if(tt.bound == BOUND_LOWER && score >= beta) return score;
            if(tt.bound == BOUND_UPPER && score <= alpha) return score;
        }
    }

    int staticEval = VALUE_NONE;
    if(!inCheck) {
        staticEval = shared_.evaluator->evaluate(board);
    }
    evalStack_[ply] = staticEval;
    const bool improving = !inCheck && ply >= 2 && evalStack_[ply - 2] != VALUE_NONE &&
                           staticEval > evalStack_[ply - 2];

    if(!isPV && !inCheck && beta > -MATE_IN_MAX_PLY) {
        // Reverse futility pruning: if static evaluation is far above beta,
        // assume the position is already good enough.
        if(depth <= 6) {
            const int margin = (65 + (improving ? 25 : 0)) * depth;
            if(staticEval - margin >= beta) return staticEval;
        }

        // Null move pruning. Not used in check, after a null move, in
        // zugzwang-prone pawn-only endings, or when beta is already a mate.
        const bool nonPawn = Evaluator::nonPawnMaterial(board, us) > 0;
        if(!parentWasNull && depth >= 3 && staticEval >= beta && nonPawn &&
           beta < MATE_IN_MAX_PLY) {
            int reduction = 2 + depth / 4 + std::min(3, (staticEval - beta) / 200);
            reduction = std::min(reduction, depth - 1);
            nullStack_[ply] = true;
            moveStack_[ply] = Move::none(); // no real previous move in a null line
            board.makeNullMove();
            const int score = -negamax(board, depth - 1 - reduction, -beta, -beta + 1, ply + 1, false);
            board.unmakeNullMove();
            nullStack_[ply] = false;
            if(stopped()) return 0;
            if(score >= beta) {
                return score > MATE_IN_MAX_PLY ? beta : score;
            }
        }
    }

    MoveList moves = generateLegal(board);
    if(moves.empty()) {
        return inCheck ? -MATE + ply : 0;
    }

    const Move prevMove = ply > 0 ? moveStack_[ply - 1] : Move::none();
    std::array<int, MAX_MOVES> scores{};
    for(int i = 0; i < moves.size(); ++i) {
        scores[static_cast<std::size_t>(i)] = orderer_.score(board, moves[i], ttMove, ply, prevMove);
    }
    moves.sortByScore(scores);

    const int alphaOrig = alpha;
    int bestScore = -INFINITE;
    Move bestMove;
    int movesSearched = 0;

    for(int i = 0; i < moves.size(); ++i) {
        const Move m = moves[i];
        const int moveScore = scores[static_cast<std::size_t>(i)];
        const bool quiet = m.isQuiet();

        // Futility pruning for late quiet moves. Applies only at shallow depth
        // and when not in check; captures and promotions are never pruned here.
        if(!isPV && !inCheck && movesSearched > 0 && depth <= 5 && quiet &&
           staticEval != VALUE_NONE &&
           staticEval + (improving ? 120 : 85) + 85 * depth <= alpha) {
            continue;
        }
        // Late move pruning: very late quiet moves in shallow non-PV nodes are
        // skipped only when static evaluation is clearly below alpha.
        if(!isPV && !inCheck && quiet && depth <= 3 && movesSearched >= 4 * depth &&
           staticEval != VALUE_NONE && staticEval + 120 + 80 * depth <= alpha) {
            continue;
        }

        moveStack_[ply] = m;
        nullStack_[ply] = false;
        board.makeMove(m);
        int score;
        if(movesSearched == 0) {
            score = -negamax(board, depth - 1, -beta, -alpha, ply + 1, isPV);
        } else {
            int reduction = 0;
            if(depth >= 3 && movesSearched >= 3 && quiet && !inCheck) {
                double r = 0.65 + std::log(static_cast<double>(depth)) *
                                    std::log(static_cast<double>(movesSearched)) / 2.25;
                if(!isPV) r += 0.75;
                if(improving) r -= 0.40;
                if(moveScore >= MoveOrderer::KILLER_2) r -= 1.0;
                reduction = std::clamp(static_cast<int>(r), 0, std::max(0, depth - 2));
            }
            score = -negamax(board, depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, false);
            if(score > alpha && reduction > 0) {
                score = -negamax(board, depth - 1, -alpha - 1, -alpha, ply + 1, false);
            }
            if(score > alpha && score < beta) {
                score = -negamax(board, depth - 1, -beta, -alpha, ply + 1, isPV);
            }
        }
        board.unmakeMove();
        if(stopped()) return 0;
        ++movesSearched;

        if(score > bestScore) {
            bestScore = score;
            bestMove = m;
            if(score > alpha) {
                alpha = score;
                if(isPV) updatePV(ply, m);
                if(alpha >= beta) {
                    if(quiet) orderer_.updateQuiet(board, m, depth, ply, prevMove);
                    else if(m.isCapture()) orderer_.updateCapture(board, m, depth);
                    break;
                }
            }
        }
    }

    Bound bound = BOUND_EXACT;
    if(bestScore <= alphaOrig) bound = BOUND_UPPER;
    else if(bestScore >= beta) bound = BOUND_LOWER;

    int storeScore = bestScore;
    if(storeScore > MATE_IN_MAX_PLY) storeScore += ply;
    else if(storeScore < -MATE_IN_MAX_PLY) storeScore -= ply;
    shared_.tt->store(board.key(), depth, storeScore, bound, bestMove);

    return bestScore;
}

void Searcher::emitInfo(int depth, const RootLine& line, int multiPVCount) const {
    if(!shared_.info) return;
    const std::uint64_t start = shared_.startNs.load(std::memory_order_relaxed);
    const std::uint64_t now = nowNs();
    const std::uint64_t elapsedNs = now > start ? now - start : 1;
    const std::uint64_t elapsedMs = std::max<std::uint64_t>(1, elapsedNs / Ms);
    const std::uint64_t nodes = shared_.nodes.load(std::memory_order_relaxed);
    const std::uint64_t nps = start > 0 ? (nodes * 1'000'000'000ULL) / elapsedNs : 0;

    std::string out = "info depth " + std::to_string(depth);
    out += " seldepth " + std::to_string(selDepth_);
    if(multiPVCount > 1) out += " multipv " + std::to_string(line.multiPV);

    const int score = line.score;
    if(score > MATE_IN_MAX_PLY) {
        out += " score mate " + std::to_string((MATE - score + 1) / 2);
    } else if(score < -MATE_IN_MAX_PLY) {
        out += " score mate -" + std::to_string((MATE + score) / 2);
    } else {
        out += " score cp " + std::to_string(score);
    }
    out += " nodes " + std::to_string(nodes);
    out += " nps " + std::to_string(nps);
    out += " hashfull " + std::to_string(shared_.tt->hashfull());
    out += " time " + std::to_string(elapsedMs);
    out += " pv";
    for(Move m : line.pv) out += " " + moveToString(m);
    shared_.info(out);
}

void Searcher::emitCurrMove(int depth, Move move, int number) const {
    if(!mainThread_ || !shared_.info) return;
    const std::uint64_t start = shared_.startNs.load(std::memory_order_relaxed);
    const std::uint64_t now = nowNs();
    const std::uint64_t elapsedNs = now > start ? now - start : 1;
    const std::uint64_t elapsedMs = std::max<std::uint64_t>(1, elapsedNs / Ms);
    const std::uint64_t nodes = shared_.nodes.load(std::memory_order_relaxed);
    const std::uint64_t nps = start > 0 ? (nodes * 1'000'000'000ULL) / elapsedNs : 0;
    std::string out = "info depth " + std::to_string(depth);
    out += " seldepth " + std::to_string(selDepth_);
    out += " nodes " + std::to_string(nodes);
    out += " nps " + std::to_string(nps);
    out += " hashfull " + std::to_string(shared_.tt->hashfull());
    out += " time " + std::to_string(elapsedMs);
    out += " currmove " + moveToString(move);
    out += " currmovenumber " + std::to_string(number);
    shared_.info(out);
}

Move Searcher::iterativeDeepening(Board root, int maxDepth, int multiPV) {
    orderer_.clear();
    rootScores_.fill(-INFINITE);
    previousBest_ = Move::none();
    selDepth_ = 0;
    checkCounter_ = 0;
    for(int i = 0; i < MAX_PLY; ++i) {
        moveStack_[i] = Move::none();
        nullStack_[i] = false;
        evalStack_[i] = VALUE_NONE;
    }

    const int kLines = std::clamp(multiPV, 1, 8);
    const int startDepth = mainThread_ ? 1 : 1 + (id_ % 3);
    int lastCompletedScore = 0;
    bool hasCompletedScore = false;
    Move threadBest;
    int completedDepth = 0;
    Move stabilityBest;
    int stabilityScore = 0;
    bool hasStabilityScore = false;
    int bestStableCount = 0;
    int scoreStableCount = 0;
    std::uint64_t lastIterationNs = 0;

    int depth = startDepth;
    for(; depth <= maxDepth; ++depth) {
        if(stopped()) break;
        if(mainThread_) {
            const bool unlimited = shared_.limits.infinite ||
                                   shared_.pondering.load(std::memory_order_relaxed);
            if(!unlimited) {
                const std::uint64_t now = nowNs();
                const std::uint64_t start = shared_.startNs.load(std::memory_order_relaxed);
                const std::uint64_t hard = shared_.hardDeadlineNs.load(std::memory_order_relaxed);
                const std::uint64_t alloc = shared_.allocationNs.load(std::memory_order_relaxed);
                const bool bestStable = bestStableCount >= 2;
                const bool scoreStable = scoreStableCount >= 2;
                const std::uint64_t soft = shared_.timeManager.dynamicSoft(
                    start, shared_.softDeadlineNs.load(std::memory_order_relaxed),
                    hard, alloc, completedDepth, bestStable, scoreStable);
                if((soft != 0 && now >= soft && completedDepth > 0) ||
                   !shared_.timeManager.shouldStartNextIteration(now, hard, lastIterationNs)) {
                    break;
                }
            }
        }

        const std::uint64_t iterationStart = nowNs();
        std::vector<RootLine> lines;
        std::vector<Move> excluded;
        bool iterationComplete = true;
        const bool useAspiration = depth >= 4 && hasCompletedScore && !shared_.limits.ponder;
        constexpr int AspirationDelta = 25;

        for(int k = 0; k < kLines; ++k) {
            RootResult rr;
            if(k == 0 && useAspiration) {
                const int alpha = std::max(-INFINITE, lastCompletedScore - AspirationDelta);
                const int beta = std::min(INFINITE, lastCompletedScore + AspirationDelta);
                rr = rootSearch(root, depth, alpha, beta, excluded);
                if(rr.completed && (rr.score <= alpha || rr.score >= beta)) {
                    rr = rootSearch(root, depth, -INFINITE, INFINITE, excluded);
                }
            } else {
                rr = rootSearch(root, depth, -INFINITE, INFINITE, excluded);
            }
            if(!rr.completed || stopped()) {
                iterationComplete = false;
                break;
            }
            RootLine line;
            line.multiPV = k + 1;
            line.score = rr.score;
            line.best = rr.best;
            line.pv = rr.pv;
            lines.push_back(std::move(line));
            excluded.push_back(rr.best);
        }
        if(!iterationComplete || lines.empty()) break;

        const bool stableBest = completedDepth > 0 && sameMove(stabilityBest, lines[0].best);
        const bool stableScore = hasStabilityScore &&
                                 std::abs(lines[0].score - stabilityScore) <= 20;
        if(completedDepth == 0) {
            bestStableCount = 0;
            scoreStableCount = 0;
        } else {
            bestStableCount = stableBest ? bestStableCount + 1 : 0;
            scoreStableCount = stableScore ? scoreStableCount + 1 : 0;
        }
        stabilityBest = lines[0].best;
        stabilityScore = lines[0].score;
        hasStabilityScore = true;

        lastCompletedScore = lines[0].score;
        hasCompletedScore = true;
        threadBest = lines[0].best;
        completedDepth = depth;
        lastIterationNs = nowNs() > iterationStart ? nowNs() - iterationStart : 1;
        updateSharedBest(lines[0].best, lines[0].score, depth);

        if(mainThread_) {
            for(const RootLine& line : lines) emitInfo(depth, line, kLines);
            const int softDepthLimit = shared_.limits.depth;
            if(!shared_.pondering.load(std::memory_order_relaxed) && softDepthLimit > 0 &&
               depth >= softDepthLimit) {
                break;
            }
        }
    }

    // For "go infinite" the search does not end at depth 64: wait for stop.
    // For pondering, wait for ponderhit first. If depth 64 was already reached,
    // there is nothing deeper to search, so after ponderhit we wait for the hard
    // deadline (or an immediate stop when the go command had no clock).
    if(mainThread_ && !stopped()) {
        if(shared_.limits.infinite) {
            while(!stopped()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } else if(shared_.pondering.load(std::memory_order_relaxed)) {
            while(!stopped() && shared_.pondering.load(std::memory_order_relaxed)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if(!stopped()) {
                const std::uint64_t hard = shared_.hardDeadlineNs.load(std::memory_order_relaxed);
                if(hard != 0) {
                    while(!stopped() && nowNs() < hard) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }
                }
            }
        }
    }

    return threadBest;
}

} // namespace rainbow
