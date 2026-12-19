#include "uci/uci.h"

#include "position/position.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <sstream>

namespace rainbow {

namespace {

constexpr const char* ENGINE_NAME = "Rainbow 0.1.1";
constexpr const char* ENGINE_AUTHOR = "Rainbow Chess Engine contributors";

bool parseInt(const std::string& text, long long& out) {
    if(text.empty()) return false;
    long long value = 0;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto res = std::from_chars(begin, end, value);
    if(res.ec != std::errc{} || res.ptr != end) return false;
    out = value;
    return true;
}

} // namespace

UCI::UCI() : tt_(), evaluator_(), manager_(tt_, evaluator_), board_() {
    tt_.resize(32);
    board_.setStartPosition();
}

UCI::~UCI() {
    quitSearchThread();
}

void UCI::quitSearchThread() {
    quitting_.store(true);
    manager_.stop();
    if(searchThread_.joinable()) searchThread_.join();
}

std::vector<std::string> UCI::split(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> tokens;
    std::string token;
    while(in >> token) tokens.push_back(token);
    return tokens;
}

std::string UCI::lower(std::string s) {
    for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void UCI::sendLine(const std::string& line) {
    std::lock_guard<std::mutex> lock(outputMutex_);
    std::cout << line << '\n' << std::flush;
}

void UCI::loop() {
    std::string line;
    while(std::getline(std::cin, line)) {
        handleCommand(line);
        if(quitting_.load()) break;
    }
    quitSearchThread();
}

void UCI::ensureIdle() {
    if(searchThread_.joinable()) {
        manager_.stop();
        searchThread_.join();
    }
}

void UCI::handleCommand(const std::string& line) {
    const std::vector<std::string> tokens = split(line);
    if(tokens.empty()) return;
    const std::string cmd = tokens[0];

    if(cmd == "uci") cmdUci();
    else if(cmd == "isready") cmdIsReady();
    else if(cmd == "setoption") cmdSetOption(tokens);
    else if(cmd == "position") cmdPosition(tokens);
    else if(cmd == "go") cmdGo(tokens);
    else if(cmd == "stop") cmdStop();
    else if(cmd == "ponderhit") cmdPonderHit();
    else if(cmd == "ucinewgame") cmdNewGame();
    else if(cmd == "debug") cmdDebug(tokens);
    else if(cmd == "bench") cmdBench(tokens);
    else if(cmd == "quit") cmdQuit();
    // Unknown commands are ignored, as required for robustness with GUIs.
}

void UCI::cmdUci() {
    sendLine(std::string("id name ") + ENGINE_NAME);
    sendLine(std::string("id author ") + ENGINE_AUTHOR);
    sendLine("option name Hash type spin default 32 min 1 max 65536");
    sendLine("option name Threads type spin default 1 min 1 max 256");
    sendLine("option name Clear Hash type button");
    sendLine("option name MultiPV type spin default 1 min 1 max 8");
    sendLine("option name Ponder type check default false");
    sendLine("option name Move Overhead type spin default 30 min 0 max 5000");
    sendLine("option name EvalFile type string default <empty>");
    sendLine("uciok");
}

void UCI::cmdIsReady() {
    // isready must be answered even while a search is still running.
    sendLine("readyok");
}

void UCI::cmdSetOption(const std::vector<std::string>& tokens) {
    if(tokens.size() < 3 || lower(tokens[1]) != "name") return;

    std::size_t i = 2;
    std::string name;
    while(i < tokens.size() && lower(tokens[i]) != "value") {
        if(!name.empty()) name += ' ';
        name += tokens[i];
        ++i;
    }
    std::string value;
    if(i < tokens.size() && lower(tokens[i]) == "value") {
        for(++i; i < tokens.size(); ++i) {
            if(!value.empty()) value += ' ';
            value += tokens[i];
        }
    }
    name = lower(name);
    const std::string lowerValue = lower(value);

    if(name == "clear hash") {
        ensureIdle();
        tt_.clear();
        return;
    }
    if(name == "hash") {
        long long v = 0;
        if(!parseInt(value, v)) return;
        ensureIdle();
        hashMB_ = static_cast<int>(std::clamp<long long>(v, 1, 65536));
        tt_.resize(static_cast<std::size_t>(hashMB_));
        return;
    }
    if(name == "threads") {
        long long v = 0;
        if(!parseInt(value, v)) return;
        ensureIdle();
        threads_ = static_cast<int>(std::clamp<long long>(v, 1, 256));
        manager_.setThreads(threads_);
        return;
    }
    if(name == "multipv") {
        long long v = 0;
        if(!parseInt(value, v)) return;
        multiPV_ = static_cast<int>(std::clamp<long long>(v, 1, 8));
        return;
    }
    if(name == "ponder") {
        ponderEnabled_ = (lowerValue == "true");
        return;
    }
    if(name == "move overhead") {
        long long v = 0;
        if(!parseInt(value, v)) return;
        moveOverhead_ = static_cast<int>(std::clamp<long long>(v, 0, 5000));
        return;
    }
    if(name == "evalfile") {
        ensureIdle();
        if(value.empty() || value == "<empty>") {
            evaluator_.clearNetwork();
            evalFile_.clear();
            sendLine("info string NNUE network cleared; using classical evaluation");
            return;
        }
        std::string error;
        if(evaluator_.loadNetwork(value, &error)) {
            evalFile_ = value;
            sendLine("info string NNUE network loaded: " + value);
        } else {
            sendLine("info string NNUE network rejected (" + error + "); using classical evaluation");
        }
        return;
    }
}

void UCI::cmdPosition(const std::vector<std::string>& tokens) {
    ensureIdle();
    if(tokens.size() < 2) return;

    bool startpos = false;
    std::string fen;
    std::vector<std::string> moves;
    std::size_t i = 1;
    if(tokens[i] == "startpos") {
        startpos = true;
        i = 2;
    } else if(tokens[i] == "fen") {
        ++i;
        while(i < tokens.size() && tokens[i] != "moves") {
            if(!fen.empty()) fen += ' ';
            fen += tokens[i];
            ++i;
        }
    } else {
        return;
    }
    if(i < tokens.size() && tokens[i] == "moves") {
        for(++i; i < tokens.size(); ++i) moves.push_back(tokens[i]);
    }

    Board next;
    std::string error;
    if(!position::setup(next, startpos, fen, moves, &error)) {
        sendLine("info string position error: " + error);
        return;
    }
    board_ = std::move(next);
}

void UCI::cmdGo(const std::vector<std::string>& tokens) {
    ensureIdle();

    SearchLimits limits;
    bool anyLimit = false;
    for(std::size_t i = 1; i < tokens.size(); ++i) {
        const std::string& t = tokens[i];
        auto nextInt = [&](long long& out) -> bool {
            if(i + 1 >= tokens.size()) return false;
            return parseInt(tokens[++i], out);
        };
        long long v = 0;
        if(t == "depth") {
            if(nextInt(v)) {
                limits.depth = static_cast<int>(std::clamp<long long>(v, 1, 64));
                anyLimit = true;
            }
        } else if(t == "nodes") {
            if(nextInt(v)) {
                limits.nodes = static_cast<std::uint64_t>(std::max<long long>(1, v));
                anyLimit = true;
            }
        } else if(t == "movetime") {
            if(nextInt(v)) {
                limits.movetime = static_cast<int>(std::clamp<long long>(v, 1, 86'400'000));
                anyLimit = true;
            }
        } else if(t == "wtime") {
            if(nextInt(v)) limits.wtime = static_cast<int>(std::max<long long>(0, v));
        } else if(t == "btime") {
            if(nextInt(v)) limits.btime = static_cast<int>(std::max<long long>(0, v));
        } else if(t == "winc") {
            if(nextInt(v)) limits.winc = static_cast<int>(std::max<long long>(0, v));
        } else if(t == "binc") {
            if(nextInt(v)) limits.binc = static_cast<int>(std::max<long long>(0, v));
        } else if(t == "movestogo") {
            if(nextInt(v)) limits.movestogo = static_cast<int>(std::max<long long>(1, v));
        } else if(t == "infinite") {
            limits.infinite = true;
            anyLimit = true;
        } else if(t == "ponder") {
            limits.ponder = true;
            anyLimit = true;
        }
        // "searchmoves" and "mate" are not implemented; tokens after them are
        // ignored by the loop above, which is safe because they do not match
        // any recognised keyword except by chance. GUIs normally send standard
        // fields only.
    }
    if(!anyLimit && limits.wtime == 0 && limits.btime == 0) limits.infinite = true;
    limits.moveOverhead = moveOverhead_;

    const Board root = board_;
    if(searchThread_.joinable()) searchThread_.join();
    manager_.prepareSearch();
    searchActive_.store(true, std::memory_order_release);
    searchThread_ = std::thread(&UCI::runSearch, this, root, limits);
}

void UCI::runSearch(Board root, SearchLimits limits) {
    manager_.search(root, limits, multiPV_, [this](const std::string& line) { sendLine(line); });
    const Move best = manager_.bestMove();
    sendLine("bestmove " + moveToString(best));
    searchActive_.store(false, std::memory_order_release);
}

void UCI::cmdStop() {
    // Ignore a late stop that arrives after bestmove has already been sent.
    if(searchActive_.load(std::memory_order_acquire)) manager_.stop();
}

void UCI::cmdPonderHit() {
    manager_.ponderhit();
}

void UCI::cmdNewGame() {
    ensureIdle();
    tt_.clear();
    board_.setStartPosition();
}

void UCI::cmdDebug(const std::vector<std::string>& tokens) {
    if(tokens.size() < 2) return;
    const std::string mode = lower(tokens[1]);
    if(mode == "on") {
        debug_ = true;
        sendLine("info string debug on");
    } else if(mode == "off") {
        debug_ = false;
        sendLine("info string debug off");
    }
}

void UCI::cmdBench(const std::vector<std::string>& tokens) {
    ensureIdle();
    long long depthValue = 8;
    long long threadValue = 1;
    if(tokens.size() >= 2) parseInt(tokens[1], depthValue);
    if(tokens.size() >= 3) parseInt(tokens[2], threadValue);
    const int depth = static_cast<int>(std::clamp<long long>(depthValue, 1, 32));
    const int threads = static_cast<int>(std::clamp<long long>(threadValue, 1, 256));

    struct BenchPosition {
        const char* name;
        const char* fen;
    };
    static constexpr BenchPosition Positions[] = {
        {"startpos", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"},
        {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"},
        {"endgame", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"},
        {"middlegame", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"},
    };

    const std::size_t previousHashMB = tt_.sizeMB();
    const int previousThreads = manager_.threads();
    tt_.resize(64);
    tt_.clear();
    manager_.setThreads(threads);

    std::uint64_t totalNodes = 0;
    std::uint64_t totalMs = 0;
    for(const BenchPosition& pos : Positions) {
        Board root;
        if(!root.setFromFen(pos.fen)) continue;
        SearchLimits limits;
        limits.depth = depth;
        std::uint64_t lastNodes = 0;
        const auto start = std::chrono::steady_clock::now();
        manager_.search(root, limits, 1, [&](const std::string& line) {
            const std::size_t p = line.find(" nodes ");
            if(p != std::string::npos) {
                try {
                    lastNodes = std::stoull(line.substr(p + 7));
                } catch(...) {
                }
            }
        });
        const std::uint64_t ms = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start)
                .count());
        totalNodes += lastNodes;
        totalMs += ms;
        sendLine(std::string("info string bench position ") + pos.name + " depth " +
                 std::to_string(depth) + " bestmove " + moveToString(manager_.bestMove()) +
                 " nodes " + std::to_string(lastNodes) + " time " + std::to_string(ms) + "ms");
    }
    const double seconds = static_cast<double>(totalMs) / 1000.0;
    const std::uint64_t nps = seconds > 0.0
                                  ? static_cast<std::uint64_t>(static_cast<double>(totalNodes) / seconds)
                                  : 0;
    sendLine("info string bench threads " + std::to_string(threads) + " hash 64 depth " +
             std::to_string(depth) + " nodes " + std::to_string(totalNodes) + " time " +
             std::to_string(totalMs) + "ms nps " + std::to_string(nps));

    manager_.setThreads(previousThreads);
    tt_.resize(previousHashMB);
    tt_.clear();
}

void UCI::cmdQuit() {
    quitting_.store(true);
    if(searchActive_.load(std::memory_order_acquire)) manager_.stop();
}

} // namespace rainbow
