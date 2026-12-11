// The TH14 archive LZSS decoder (game/Lzss.cpp, Lzss::decode) with a faster
// bit reader. Same stream format and results: MSB-first bits, zero bits past
// the end of the input, 1 flag bit, then an 8-bit literal or a 13-bit
// dictionary offset (0 ends the stream) and a 4-bit length minus 3; every
// output byte is also written to the 8 KiB dictionary from position 1, and
// the dictionary keeps its contents between calls. Checked byte for byte
// against the original on every entry of th14.dat (tests/lzss_test.cpp).
#pragma once
#include <cstdint>

namespace th14n {
// MSB-first bit reader over a 64-bit window; bytes past the end are zero.
struct LzssReader {
    const std::uint8_t* in;
    std::uint32_t size, next = 0;
    std::uint64_t window = 0;   // unread bits, left-aligned
    std::uint32_t count = 0;    // number of valid bits in window
    void refill() {
        while (count <= 56) {
            const std::uint64_t byte = next < size ? in[next] : 0;
            ++next;
            window |= byte << (56 - count);
            count += 8;
        }
    }
    std::uint32_t take(std::uint32_t n) {
        if (count < n) refill();
        const std::uint32_t v = std::uint32_t(window >> (64 - n));
        window <<= n; count -= n;
        return v;
    }
};

inline bool lzss_decode(std::uint8_t* dictionary, const std::uint8_t* input, std::uint32_t size,
                        std::uint8_t* output, std::uint32_t capacity, std::uint32_t& written) noexcept {
    LzssReader r{input, size};
    std::uint32_t head = 1, out = 0;
    bool result;
    for (;;) {
        if (r.count < 18) r.refill();
        if (r.take(1)) {
            if (out == capacity) { result = false; break; }
            const std::uint8_t v = std::uint8_t(r.take(8));
            output[out++] = v; dictionary[head] = v; head = (head + 1) & 8191;
            continue;
        }
        const std::uint32_t offset = r.take(13);
        if (!offset) { result = true; break; }
        const std::uint32_t length = r.take(4) + 3;
        if (length > capacity - out) { result = false; break; }
        for (std::uint32_t i = 0; i < length; ++i) {
            const std::uint8_t v = dictionary[(offset + i) & 8191];
            output[out++] = v; dictionary[head] = v; head = (head + 1) & 8191;
        }
    }
    written = out;
    return result;
}
}
