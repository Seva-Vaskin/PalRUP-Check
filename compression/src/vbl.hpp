#pragma once

#include "BitReader.hpp"
#include "BitWriter.hpp"
#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "error.hpp"

inline constexpr size_t kMaxVblBytes = 10;

static void write_vbl(uint64_t value, auto &&put) {
    while (value >= 0x80) {
        put(value | 0x80);
        value >>= 7;
    }
    put(value);
}

inline void write_vbl(BitWriter &out, uint64_t value) noexcept {
    write_vbl(value, [&out](uint64_t v) {
        out.put_bits(v, 8);
    });
}

static uint64_t read_vbl(auto &&get) {
    uint64_t value = 0;
    for (unsigned shift = 0;; shift += 7) {
        const int c = get();
        if (c == EOF) {
            throw OperationError("vbl: unexpected end of stream");
        }
        const uint64_t payload = static_cast<uint64_t>(c) & 0x7F;
        if (shift == 63 && payload > 1) {
            throw OperationError("vbl: overflows 64 bits");
        }
        value |= payload << shift;
        if ((c & 0x80) == 0) {
            return value;
        }
        if (shift == 63) {
            throw OperationError("vbl: longer than 10 bytes");
        }
    }
}

[[nodiscard]] inline uint64_t read_vbl(BitReader &in) {
    return read_vbl([&in] {
        return in.get_bits(8);
    });
}

[[nodiscard]] inline uint64_t read_vbl(ByteReader &in) {
    const std::span<const uint8_t> buffered = in.buffer();
    if (buffered.size() >= kMaxVblBytes) [[likely]] {
        size_t read = 0;
        const uint64_t value = read_vbl([&buffered, &read] {
            return buffered[read++];
        });
        in.consume(read);
        return value;
    }
    return read_vbl([&in] {
        return in.get();
    });
}
