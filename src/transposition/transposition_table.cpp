#include "transposition/transposition_table.h"

#include <algorithm>
#include <cstdint>

namespace rainbow {

namespace {

// data layout: move (16) | score (16) | depth (8) | bound (2) | generation (6)
std::uint64_t packData(Move move, int depth, int score, Bound bound, std::uint8_t generation) {
    const std::uint64_t m = move.raw16();
    const std::uint64_t s = static_cast<std::uint16_t>(static_cast<std::int16_t>(
        std::clamp(score, -32767, 32767)));
    const std::uint64_t d = static_cast<std::uint64_t>(std::clamp(depth, 0, 255));
    const std::uint64_t b = static_cast<std::uint64_t>(bound & 3U);
    const std::uint64_t g = static_cast<std::uint64_t>(generation & 0x3FU);
    return m | (s << 16) | (d << 32) | (b << 40) | (g << 42);
}

Move unpackMove(std::uint64_t data) {
    return moveFromRaw16(static_cast<std::uint16_t>(data & 0xFFFFU));
}
int unpackScore(std::uint64_t data) {
    return static_cast<int>(static_cast<std::int16_t>((data >> 16) & 0xFFFFU));
}
int unpackDepth(std::uint64_t data) { return static_cast<int>((data >> 32) & 0xFFU); }
Bound unpackBound(std::uint64_t data) { return static_cast<Bound>((data >> 40) & 3U); }
std::uint8_t unpackGeneration(std::uint64_t data) {
    return static_cast<std::uint8_t>((data >> 42) & 0x3FU);
}

} // namespace

TranspositionTable::TranspositionTable() {
    resize(32);
}

TranspositionTable::~TranspositionTable() = default;

void TranspositionTable::resize(std::size_t megabytes) {
    sizeMB_ = std::clamp<std::size_t>(megabytes, 1, 65536);
    const std::size_t bytes = sizeMB_ * 1024ULL * 1024ULL;
    const std::size_t wanted = bytes / sizeof(Entry);
    // Largest power of two that fits in the requested memory budget.
    std::size_t count = 1;
    while(count <= wanted / 2) count <<= 1;
    entryCount_ = count;
    mask_ = count - 1;
    entries_ = std::make_unique<Entry[]>(count);
    generation_ = 0;
}

void TranspositionTable::clear() {
    if(!entries_) return;
    for(std::size_t i = 0; i < entryCount_; ++i) {
        entries_[i].key.store(0, std::memory_order_relaxed);
        entries_[i].data.store(0, std::memory_order_relaxed);
    }
    generation_ = 0;
}

void TranspositionTable::newSearch() {
    generation_ = static_cast<std::uint8_t>((generation_ + 1) & 0x3F);
    if(generation_ == 0) generation_ = 1;
}

int TranspositionTable::hashfull() const {
    if(!entries_ || entryCount_ == 0) return 0;
    constexpr std::size_t samples = 1000;
    const std::size_t step = std::max<std::size_t>(1, entryCount_ / samples);
    int used = 0;
    int seen = 0;
    for(std::size_t i = 0; i < entryCount_ && seen < static_cast<int>(samples); i += step) {
        if(entries_[i].data.load(std::memory_order_relaxed) != 0) ++used;
        ++seen;
    }
    return seen == 0 ? 0 : (used * 1000) / seen;
}

TTProbe TranspositionTable::probe(Bitboard key) const {
    TTProbe result;
    if(!entries_ || key == 0) return result;
    const Entry& e = entries_[key & mask_];
    const std::uint64_t data = e.data.load(std::memory_order_relaxed);
    if(data == 0) return result;
    const std::uint64_t storedKey = e.key.load(std::memory_order_relaxed);
    if(storedKey != key) return result;

    result.hit = true;
    result.move = unpackMove(data);
    result.score = unpackScore(data);
    result.depth = unpackDepth(data);
    result.bound = unpackBound(data);
    return result;
}

void TranspositionTable::store(Bitboard key, int depth, int score, Bound bound, Move bestMove) {
    if(!entries_ || key == 0) return;
    Entry& e = entries_[key & mask_];
    const std::uint64_t oldData = e.data.load(std::memory_order_relaxed);
    const std::uint64_t oldKey = e.key.load(std::memory_order_relaxed);

    if(oldData != 0 && oldKey == key) {
        const int oldDepth = unpackDepth(oldData);
        const Bound oldBound = unpackBound(oldData);
        // Keep an exact deeper entry unless the new search is at least as deep.
        if(bound != BOUND_EXACT && oldBound == BOUND_EXACT && oldDepth > depth + 2) return;
        if(oldDepth > depth + 3) return;
    } else if(oldData != 0) {
        // Different position: replace if the slot is old or the new entry is
        // at least as deep as the old one (minus a small aging bonus).
        const std::uint8_t oldGen = unpackGeneration(oldData);
        if(oldGen == generation_ && unpackDepth(oldData) > depth + 3) return;
    }

    e.key.store(key, std::memory_order_relaxed);
    e.data.store(packData(bestMove, depth, score, bound, generation_), std::memory_order_relaxed);
}

} // namespace rainbow
