#include "BitWriter.hpp"

#include <algorithm>

void BitWriter::align_to_byte() noexcept {
    while (cnt_ >= 8) {
        cnt_ -= 8;
        put_byte(static_cast<uint8_t>(acc_ >> cnt_));
    }
    if (cnt_ != 0) {
        put_byte(static_cast<uint8_t>(acc_ << (8 - cnt_)));
        cnt_ = 0;
    }
}

void BitWriter::clear() noexcept {
    byte_count_ = 0;
    acc_ = 0;
    cnt_ = 0;
}

void BitWriter::put_byte(const uint8_t byte) noexcept {
    if (bytes_.size() == byte_count_) {
        grow();
    }
    bytes_[byte_count_++] = byte;
}

void BitWriter::grow() noexcept {
    bytes_.resize(std::max(2 * bytes_.size(), kMinBufferBytes));
}
