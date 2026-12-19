#include "search/time_manager.h"

#include <algorithm>
#include <cmath>

namespace rainbow {

namespace {

constexpr std::uint64_t Ms = 1'000'000ULL;

} // namespace

void TimeManager::configure(const SearchLimits& effectiveLimits, int moveOverheadMs) {
    limits_ = effectiveLimits;
    overheadMs_ = std::clamp(moveOverheadMs, 0, 5000);
}

TimeDeadlines TimeManager::calculate(std::uint64_t startNs, bool pondering) const {
    TimeDeadlines result;
    if(pondering || limits_.infinite) return result;

    if(limits_.movetime > 0) {
        const std::uint64_t budget = static_cast<std::uint64_t>(limits_.movetime) * Ms;
        const std::uint64_t requestedOverhead = static_cast<std::uint64_t>(overheadMs_) * Ms;
        // For a very short movetime, never take more than a quarter as overhead.
        const std::uint64_t overhead = std::min(requestedOverhead, budget / 4);
        const std::uint64_t effective = std::max<std::uint64_t>(budget - overhead, Ms);
        result.allocationNs = effective;
        result.hardNs = startNs + effective;
        result.softNs = result.hardNs;
        return result;
    }

    if(limits_.wtime > 0) {
        const std::int64_t timeLeftMs =
            static_cast<std::int64_t>(limits_.wtime) - static_cast<std::int64_t>(overheadMs_);
        if(timeLeftMs <= 0) {
            result.hardNs = startNs;
            result.softNs = startNs;
            return result;
        }

        const int moves = limits_.movestogo > 0 ? std::max(1, limits_.movestogo) : 28;
        double allocationMs = static_cast<double>(timeLeftMs) / static_cast<double>(moves) +
                              static_cast<double>(std::max(0, limits_.winc)) * 0.75;
        // Do not spend most of the remaining clock on one move unless it is the
        // last move of the time control. The 95% hard fraction below stays below
        // the remaining clock after subtracting the move overhead.
        const double cap = static_cast<double>(timeLeftMs) *
                           (limits_.movestogo == 1 ? 0.90 : 0.72);
        allocationMs = std::clamp(allocationMs, 1.0, std::max(1.0, cap));
        const std::uint64_t allocationNs =
            static_cast<std::uint64_t>(allocationMs * 1'000'000.0);
        result.allocationNs = allocationNs;
        result.hardNs = startNs + allocationNs * 95 / 100;
        result.softNs = startNs + allocationNs * 58 / 100;
        return result;
    }

    return result;
}

std::uint64_t TimeManager::dynamicSoft(std::uint64_t startNs, std::uint64_t baseSoftNs,
                                       std::uint64_t hardNs, std::uint64_t allocationNs,
                                       int completedDepth, bool bestMoveStable,
                                       bool scoreStable) const {
    if(hardNs == 0) return baseSoftNs;
    if(limits_.movetime > 0 || limits_.infinite || allocationNs == 0) return hardNs;

    double scale = 0.58;
    if(completedDepth >= 5) {
        if(bestMoveStable && scoreStable) scale = 0.82;
        else if(bestMoveStable) scale = 0.70;
        else scale = 0.58;
    }
    const std::uint64_t soft =
        startNs + static_cast<std::uint64_t>(static_cast<double>(allocationNs) * scale);
    std::uint64_t result = std::min(soft, hardNs);
    // Keep a chance to finish the next iteration within the base allocation.
    if(baseSoftNs != 0 && result < baseSoftNs && completedDepth < 5) result = baseSoftNs;
    return result;
}

bool TimeManager::shouldStartNextIteration(std::uint64_t nowNs, std::uint64_t hardNs,
                                           std::uint64_t lastIterationNs) const {
    if(hardNs == 0 || nowNs >= hardNs) return hardNs == 0;
    if(lastIterationNs == 0) return true;
    const std::uint64_t remaining = hardNs - nowNs;
    const std::uint64_t minimumUseful = std::max<std::uint64_t>(lastIterationNs / 2, 2 * Ms);
    return remaining > minimumUseful;
}

} // namespace rainbow
