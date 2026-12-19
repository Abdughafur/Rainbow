#pragma once

#include "board/board.h"
#include "evaluation/evaluate.h"
#include "search/search.h"
#include "transposition/transposition_table.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rainbow {

// UCI protocol front end. All standard output goes through sendLine so that
// search info and protocol replies can never interleave mid-line.
class UCI {
public:
    UCI();
    ~UCI();

    // Reads commands from stdin until "quit" or end of input.
    void loop();

private:
    void handleCommand(const std::string& line);
    void quitSearchThread();
    void cmdUci();
    void cmdIsReady();
    void cmdSetOption(const std::vector<std::string>& tokens);
    void cmdPosition(const std::vector<std::string>& tokens);
    void cmdGo(const std::vector<std::string>& tokens);
    void cmdStop();
    void cmdPonderHit();
    void cmdQuit();
    void cmdNewGame();
    void cmdDebug(const std::vector<std::string>& tokens);
    void cmdBench(const std::vector<std::string>& tokens);
    void ensureIdle();
    void sendLine(const std::string& line);
    void runSearch(Board root, SearchLimits limits);

    static std::vector<std::string> split(const std::string& line);
    static std::string lower(std::string s);

    TranspositionTable tt_;
    Evaluator evaluator_;
    SearchManager manager_;
    Board board_;
    std::mutex outputMutex_;
    std::thread searchThread_;
    std::atomic<bool> quitting_{false};
    std::atomic<bool> searchActive_{false};

    // Options.
    int hashMB_ = 32;
    int threads_ = 1;
    int multiPV_ = 1;
    int moveOverhead_ = 30;
    bool ponderEnabled_ = false;
    bool debug_ = false;
    std::string evalFile_;
};

} // namespace rainbow
