#pragma once

#include "core/types.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace rainbow {

enum Bound : std::uint8_t {
    BOUND_NONE = 0,
    BOUND_UPPER = 1, // score is an upper bound (fail-low)
    BOUND_LOWER = 2, // score is a lower bound (fail-high)
    BOUND_EXACT = 3
};

struct TTProbe {
    Move move;
    int score = 0;
    int depth = 0;
    Bound bound = BOUND_NONE;
    bool hit = false;
};

// Fixed-size, power-of-two transposition table. Entries are accessed with
// atomics so Lazy SMP threads can share the table without locks. A key check
// after reading the data word protects against torn updates and collisions.
class TranspositionTable {
public:
    TranspositionTable();
    ~TranspositionTable();

    TranspositionTable(const TranspositionTable&) = delete;
    TranspositionTable& operator=(const TranspositionTable&) = delete;

    // Sets the table size in mebibytes. Clamps to [1, 65536] MiB. Must not be
    // called while a search is running.
    void resize(std::size_t megabytes);
    void clear();
    void newSearch();

    TTProbe probe(Bitboard key) const;
    void store(Bitboard key, int depth, int score, Bound bound, Move bestMove);

    std::size_t sizeEntries() const { return entryCount_; }
    std::size_t sizeMB() const { return sizeMB_; }
    std::uint8_t generation() const { return generation_; }

    // Permille of sampled slots that currently hold a non-empty entry.
    // Sampling keeps this O(1) for UCI info output during search.
    int hashfull() const;

private:
    struct Entry {
        std::atomic<std::uint64_t> key{0};
        std::atomic<std::uint64_t> data{0};
    };

    std::unique_ptr<Entry[]> entries_;
    std::size_t entryCount_ = 0;
    std::size_t mask_ = 0;
    std::size_t sizeMB_ = 0;
    std::uint8_t generation_ = 0;
};

} // namespace rainbow
