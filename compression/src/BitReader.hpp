#pragma once

#include <cstdint>
#include <span>

#include "error.hpp"

/// Bits, most significant first, read from memory.
class BitReader {
public:
    static constexpr unsigned kMinPeekBits = 32;

    BitReader() = default;

    BitReader(const BitReader &) = delete;

    BitReader &operator=(const BitReader &) = delete;

    void reset(std::span<const uint8_t> bytes) noexcept;

    uint32_t get_bit();

    uint64_t get_bits(unsigned count);

    /// the next bits, most significant first: at least kMinPeekBits unless the stream ends, zeros past its end
    [[nodiscard]] uint64_t peek_bits() noexcept {
        if (cnt_ < kMinPeekBits) [[unlikely]] {
            refill();
        }
        return buf_;
    }

    /// count <= kMinPeekBits, after peek_bits()
    void skip_bits(const unsigned count) {
        if (count > cnt_) [[unlikely]] {
            throw_end_of_stream();
        }
        buf_ <<= count;
        cnt_ -= count;
    }

private:
    static constexpr unsigned kBufferBits = 64;
    static constexpr unsigned kRefillLimit = kBufferBits - 8;

    const uint8_t *next_byte_ = nullptr;
    const uint8_t *end_ = nullptr;
    uint64_t buf_ = 0;
    unsigned cnt_ = 0;

    void refill() noexcept;

    [[noreturn]] static void throw_end_of_stream();
};
