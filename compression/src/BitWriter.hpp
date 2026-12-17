#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "error.hpp"
#include "utils.hpp"

/// Bits, most significant first, collected in memory.
class BitWriter {
public:
    BitWriter() = default;

    BitWriter(const BitWriter &) = delete;

    BitWriter &operator=(const BitWriter &) = delete;

    ALWAYS_INLINE void put_bits(const uint64_t value, const uint32_t count) noexcept {
        CHECK(count <= 64);
        if (count > 32) [[unlikely]] {
            put_chunk(value >> 32, count - 32);
            put_chunk(value, 32);
            return;
        }
        put_chunk(value, count);
    }

    void align_to_byte() noexcept;

    [[nodiscard]] std::span<const uint8_t> bytes() const noexcept { return std::span(bytes_).first(byte_count_); }

    [[nodiscard]] size_t byte_count() const noexcept { return byte_count_; }

    void clear() noexcept;

private:
    static constexpr size_t kMinBufferBytes = 4096;

    /// bytes_[0, byte_count_) are written; the rest is room for the next ones
    std::vector<uint8_t> bytes_;
    size_t byte_count_ = 0;
    uint64_t acc_ = 0;
    unsigned cnt_ = 0;

    ALWAYS_INLINE void put_chunk(const uint64_t value, const uint32_t count) noexcept {
        acc_ = (acc_ << count) | (value & ((uint64_t{1} << count) - 1));
        cnt_ += count;
        if (cnt_ >= 32) {
            cnt_ -= 32;
            put_u32_be(static_cast<uint32_t>(acc_ >> cnt_));
        }
    }

    ALWAYS_INLINE void put_u32_be(const uint32_t word) noexcept {
        if (bytes_.size() - byte_count_ < 4) [[unlikely]] {
            grow();
        }
        uint8_t *at = bytes_.data() + byte_count_;
        at[0] = static_cast<uint8_t>(word >> 24);
        at[1] = static_cast<uint8_t>(word >> 16);
        at[2] = static_cast<uint8_t>(word >> 8);
        at[3] = static_cast<uint8_t>(word);
        byte_count_ += 4;
    }

    void put_byte(uint8_t byte) noexcept;

    void grow() noexcept;
};
