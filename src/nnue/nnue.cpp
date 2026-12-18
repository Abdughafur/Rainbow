#include "nnue/nnue.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>

namespace rainbow::nnue {

namespace {

constexpr char MAGIC[8] = {'R', 'N', 'B', 'W', 'N', 'N', '0', '1'};
constexpr std::uint32_t VERSION = 1;
constexpr int HEADER_SIZE = 8 + 4 * 4;

std::uint32_t readU32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int32_t readI32(const unsigned char* p) { return static_cast<std::int32_t>(readU32(p)); }

std::int16_t readI16(const unsigned char* p) {
    const std::uint16_t v = static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
    return static_cast<std::int16_t>(v);
}

int featureIndex(Color perspective, Square sq, Piece p) {
    const int relColor = pieceColor(p) == perspective ? 0 : 1;
    const int relSq = perspective == WHITE ? (sq ^ 56) : sq;
    return relColor * 384 + (static_cast<int>(pieceType(p)) - 1) * 64 + relSq;
}

} // namespace

void Network::clear() {
    loaded_ = false;
    weights1_.clear();
    std::fill(std::begin(bias1_), std::end(bias1_), 0);
    std::fill(std::begin(weights2_), std::end(weights2_), 0);
    bias2_ = 0;
}

bool Network::load(const std::string& path, std::string* error) {
    auto fail = [&](const char* msg) {
        if(error) *error = msg;
        return false;
    };

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if(!file) return fail("cannot open network file");
    const std::streamoff fileSize = file.tellg();
    const std::size_t expected = static_cast<std::size_t>(HEADER_SIZE) +
                                 HIDDEN * sizeof(std::int32_t) +
                                 static_cast<std::size_t>(INPUTS) * HIDDEN * sizeof(std::int16_t) +
                                 HIDDEN * sizeof(std::int32_t) + sizeof(std::int32_t);
    if(fileSize != static_cast<std::streamoff>(expected)) return fail("network file has wrong size");

    file.seekg(0);
    std::vector<unsigned char> bytes(expected);
    if(!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(expected))) {
        return fail("cannot read network file");
    }

    const unsigned char* p = bytes.data();
    if(std::memcmp(p, MAGIC, 8) != 0) return fail("network file has wrong magic");
    p += 8;
    const std::uint32_t version = readU32(p);
    p += 4;
    const std::uint32_t inputs = readU32(p);
    p += 4;
    const std::uint32_t hidden = readU32(p);
    p += 4;
    const std::uint32_t outputs = readU32(p);
    p += 4;
    if(version != VERSION) return fail("unsupported network version");
    if(inputs != INPUTS || hidden != HIDDEN || outputs != 1) return fail("unsupported network shape");

    Network next;
    for(int h = 0; h < HIDDEN; ++h) {
        next.bias1_[h] = readI32(p);
        p += 4;
    }
    next.weights1_.resize(static_cast<std::size_t>(INPUTS) * HIDDEN);
    for(int i = 0; i < INPUTS; ++i) {
        for(int h = 0; h < HIDDEN; ++h) {
            next.weights1_[static_cast<std::size_t>(i) * HIDDEN + h] = readI16(p);
            p += 2;
        }
    }
    for(int h = 0; h < HIDDEN; ++h) {
        next.weights2_[h] = readI32(p);
        p += 4;
    }
    next.bias2_ = readI32(p);
    next.loaded_ = true;
    *this = std::move(next);
    return true;
}

int Network::evaluateWhite(const Board& board) const {
    if(!loaded_) return 0;
    std::array<std::int32_t, HIDDEN> acc{};
    for(int h = 0; h < HIDDEN; ++h) acc[h] = bias1_[h];

    const Color perspective = board.sideToMove();
    const auto& mailbox = board.mailbox();
    for(int sq = 0; sq < 64; ++sq) {
        const Piece p = mailbox[static_cast<std::size_t>(sq)];
        if(p == NO_PIECE) continue;
        const int f = featureIndex(perspective, sq, p);
        const std::int16_t* w = &weights1_[static_cast<std::size_t>(f) * HIDDEN];
        for(int h = 0; h < HIDDEN; ++h) acc[h] += w[h];
    }

    std::int64_t sum = bias2_;
    for(int h = 0; h < HIDDEN; ++h) {
        const std::int64_t act = std::clamp<std::int32_t>(acc[h], 0, 255);
        sum += act * weights2_[h];
    }
    // Fixed-point output scale: one centipawn is 2^16 output units.
    const int scorePerspective = static_cast<int>(sum / 65536);
    return perspective == WHITE ? scorePerspective : -scorePerspective;
}

} // namespace rainbow::nnue
