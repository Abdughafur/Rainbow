#include "search/search.h"

#include "movegen/movegen.h"
#include "search/searcher.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace rainbow {

struct SearchManager::Impl {
    TranspositionTable& tt;
    const Evaluator& evaluator;
    int threadCount = 1;
    std::atomic<bool> searching{false};
    // A stop can arrive after the UCI go command but before the search thread
    // has installed its shared state. prepareSearch() clears old requests and
    // search() consumes any request that arrived during thread startup.
    std::atomic<bool> stopRequested{false};
    std::atomic<std::uint32_t> bestRaw{0};
    std::mutex sharedMutex; // guards the shared pointer during startup/stop
    std::unique_ptr<SearchShared> shared;

    Impl(TranspositionTable& t, const Evaluator& e) : tt(t), evaluator(e) {}
};

SearchManager::SearchManager(TranspositionTable& tt, const Evaluator& evaluator)
    : impl_(std::make_unique<Impl>(tt, evaluator)) {}

SearchManager::~SearchManager() {
    stop();
}

void SearchManager::setThreads(int threads) {
    impl_->threadCount = std::clamp(threads, 1, 256);
}

int SearchManager::threads() const { return impl_->threadCount; }

void SearchManager::prepareSearch() {
    impl_->stopRequested.store(false, std::memory_order_relaxed);
}

void SearchManager::stop() {
    impl_->stopRequested.store(true, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(impl_->sharedMutex);
    if(impl_->shared) impl_->shared->stop.store(true, std::memory_order_relaxed);
}

void SearchManager::ponderhit() {
    if(!impl_) return;
    std::lock_guard<std::mutex> lock(impl_->sharedMutex);
    if(!impl_->shared) return;
    SearchShared& shared = *impl_->shared;
    if(shared.pondering.exchange(false, std::memory_order_relaxed)) {
        const std::uint64_t now = nowNs();
        shared.startNs.store(now, std::memory_order_relaxed);
        const TimeDeadlines deadlines = shared.timeManager.calculate(now, false);
        shared.hardDeadlineNs.store(deadlines.hardNs, std::memory_order_relaxed);
        shared.softDeadlineNs.store(deadlines.softNs, std::memory_order_relaxed);
        shared.allocationNs.store(deadlines.allocationNs, std::memory_order_relaxed);
    }
}

Move SearchManager::bestMove() const {
    return Move::fromData(impl_->bestRaw.load(std::memory_order_acquire));
}

bool SearchManager::isSearching() const {
    return impl_->searching.load(std::memory_order_acquire);
}

void SearchManager::search(const Board& root, const SearchLimits& limits, int multiPV,
                           const std::function<void(const std::string&)>& info) {
    bool expected = false;
    if(!impl_->searching.compare_exchange_strong(expected, true)) return;

    auto shared = std::make_unique<SearchShared>();
    shared->tt = &impl_->tt;
    shared->evaluator = &impl_->evaluator;
    shared->info = info;

    // Convert the side-to-move clock into the canonical wtime/winc fields used
    // by the deadline calculation and by ponderhit().
    SearchLimits effective = limits;
    if(effective.movetime == 0 && !effective.infinite && !effective.ponder) {
        if(root.sideToMove() == WHITE) {
            effective.wtime = limits.wtime;
            effective.winc = limits.winc;
        } else {
            effective.wtime = limits.btime;
            effective.winc = limits.binc;
        }
    }
    shared->limits = effective;
    shared->timeManager.configure(effective, effective.moveOverhead);
    shared->pondering.store(effective.ponder, std::memory_order_relaxed);
    shared->stop.store(false, std::memory_order_relaxed);
    shared->nodes.store(0, std::memory_order_relaxed);
    const std::uint64_t start = nowNs();
    shared->startNs.store(start, std::memory_order_relaxed);
    const TimeDeadlines deadlines = shared->timeManager.calculate(start, effective.ponder);
    shared->hardDeadlineNs.store(deadlines.hardNs, std::memory_order_relaxed);
    shared->softDeadlineNs.store(deadlines.softNs, std::memory_order_relaxed);
    shared->allocationNs.store(deadlines.allocationNs, std::memory_order_relaxed);

    impl_->tt.newSearch();
    impl_->bestRaw.store(0, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(impl_->sharedMutex);
        impl_->shared = std::move(shared);
    }
    SearchShared& sh = *impl_->shared;
    if(impl_->stopRequested.exchange(false, std::memory_order_relaxed)) {
        sh.stop.store(true, std::memory_order_relaxed);
    }

    const MoveList rootMoves = generateLegal(root);
    const Move fallback = rootMoves.empty() ? Move::none() : rootMoves[0];

    int maxDepth = 64;
    if(effective.depth > 0) maxDepth = std::min(effective.depth, 64);
    const int kLines = std::clamp(multiPV, 1, 8);

    // Start Lazy SMP helpers. They share the TT and stop flag, but each has its
    // own board, move orderer, killers, history and PV storage.
    std::vector<std::thread> helpers;
    helpers.reserve(static_cast<std::size_t>(std::max(0, impl_->threadCount - 1)));
    for(int i = 1; i < impl_->threadCount; ++i) {
        helpers.emplace_back([&sh, root, i, maxDepth, kLines]() {
            Board localRoot = root;
            Searcher searcher(sh, i, false);
            static_cast<void>(searcher.iterativeDeepening(localRoot, maxDepth, kLines));
        });
    }

    Board mainRoot = root;
    Searcher mainSearcher(sh, 0, true);
    const Move mainBest = mainSearcher.iterativeDeepening(mainRoot, maxDepth, kLines);

    sh.stop.store(true, std::memory_order_relaxed);
    for(std::thread& t : helpers) t.join();

    Move best = mainBest;
    if(!best) {
        std::lock_guard<std::mutex> lock(sh.bestMutex);
        best = sh.sharedBest;
    }
    if(!best) best = fallback;
    // Final safety check: never return a move that is not legal in the root
    // position (guards the UCI contract against any TT/race anomaly).
    if(best) {
        const Move verified = findLegalMove(root, best);
        best = verified ? verified : fallback;
    }
    impl_->bestRaw.store(best.raw(), std::memory_order_release);
    impl_->searching.store(false, std::memory_order_release);
    impl_->stopRequested.store(false, std::memory_order_relaxed);
}

} // namespace rainbow
