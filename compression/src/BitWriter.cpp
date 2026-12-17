#include "BitWriter.hpp"

#include "error.hpp"

void BitWriter::put_bits(const uint64_t value, const uint32_t count) noexcept {
    CHECK(count <= 64);
    if (count > 32) [[unlikely]] {
        put_chunk(value >> 32, count - 32);
        put_chunk(value, 32);
        return;
    }
    put_chunk(value, count);
}

void BitWriter::put_chunk(const uint64_t value, const uint32_t count) noexcept {
    acc_ = (acc_ << count) | (value & ((uint64_t{1} << count) - 1));
    cnt_ += count;
    if (cnt_ >= 32) {
        cnt_ -= 32;
        put_u32_be(static_cast<uint32_t>(acc_ >> cnt_));
    }
}

void BitWriter::put_u32_be(const uint32_t word) noexcept {
    const uint8_t word_bytes[4] = {
        static_cast<uint8_t>(word >> 24), static_cast<uint8_t>(word >> 16),
        static_cast<uint8_t>(word >> 8), static_cast<uint8_t>(word),
    };
    bytes_.insert(bytes_.end(), word_bytes, word_bytes + 4);
}

void BitWriter::align_to_byte() noexcept {
    while (cnt_ >= 8) {
        cnt_ -= 8;
        bytes_.push_back(static_cast<uint8_t>(acc_ >> cnt_));
    }
    if (cnt_ != 0) {
        bytes_.push_back(static_cast<uint8_t>(acc_ << (8 - cnt_)));
        cnt_ = 0;
    }
}

void BitWriter::clear() noexcept {
    bytes_.clear();
    acc_ = 0;
    cnt_ = 0;
}
