#pragma once

#include "search/search.h"

#include <cstdint>

namespace rainbow {

// Soft and hard time deadlines in steady-clock nanoseconds. A zero deadline
// means "no limit". allocationNs is the base move budget used for dynamic soft
// scaling.
struct TimeDeadlines {
    std::uint64_t softNs = 0;
    std::uint64_t hardNs = 0;
    std::uint64_t allocationNs = 0;
};

// Dedicated time management policy. It converts UCI limits and the side-to-move
// clock into deadlines, keeps a safety overhead for GUI/process latency, and
// scales the soft deadline with search stability. It does no I/O and is cheap
// to copy into the shared search state before threads start.
class TimeManager {
public:
    TimeManager() = default;

    // effectiveLimits must already have the side-to-move clock copied into
    // wtime/winc by SearchManager.
    void configure(const SearchLimits& effectiveLimits, int moveOverheadMs);

    TimeDeadlines calculate(std::uint64_t startNs, bool pondering) const;

    // Soft deadline after a completed iteration. Stable best move and stable
    // score let Rainbow use more of the allocated budget; it never shortens
    // below the base soft deadline for clock games.
    std::uint64_t dynamicSoft(std::uint64_t startNs, std::uint64_t baseSoftNs,
                              std::uint64_t hardNs, std::uint64_t allocationNs,
                              int completedDepth, bool bestMoveStable,
                              bool scoreStable) const;

    // True when it is reasonable to begin another iteration. It avoids starting
    // when less than half of the previous iteration time remains before the
    // hard deadline, which would almost certainly waste nodes without
    // completing a new depth.
    bool shouldStartNextIteration(std::uint64_t nowNs, std::uint64_t hardNs,
                                  std::uint64_t lastIterationNs) const;

    bool hasClockLimit() const { return limits_.movetime > 0 || limits_.wtime > 0; }
    bool hasUnboundedLimit() const { return limits_.infinite; }
    const SearchLimits& limits() const { return limits_; }
    int moveOverheadMs() const { return overheadMs_; }

private:
    SearchLimits limits_{};
    int overheadMs_ = 30;
};

} // namespace rainbow
