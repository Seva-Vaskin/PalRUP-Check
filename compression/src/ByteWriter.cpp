#include "ByteWriter.hpp"

#include <cstring>

#include "vbl.hpp"

ByteWriter::ByteWriter(std::FILE *file) noexcept : file_(file) {
}

ByteWriter::~ByteWriter() { close(); }

void ByteWriter::put(const uint8_t byte) noexcept {
    if (pos_ == kSize) [[unlikely]] {
        flush();
    }
    buf_[pos_++] = byte;
}

void ByteWriter::put_u32_be(const uint32_t word) noexcept {
    if (kSize - pos_ < 4) [[unlikely]] {
        flush();
    }
    buf_[pos_] = static_cast<uint8_t>(word >> 24);
    buf_[pos_ + 1] = static_cast<uint8_t>(word >> 16);
    buf_[pos_ + 2] = static_cast<uint8_t>(word >> 8);
    buf_[pos_ + 3] = static_cast<uint8_t>(word);
    pos_ += 4;
}

void ByteWriter::put_vbl(const uint64_t value) noexcept {
    if (kSize - pos_ < kMaxVblBytes) [[unlikely]] {
        flush();
    }
    write_vbl(value, [this](const uint64_t byte) {
        buf_[pos_++] = static_cast<uint8_t>(byte);
    });
}

void ByteWriter::put_bytes(const std::span<const uint8_t> bytes) noexcept {
    if (bytes.size() > kSize - pos_) {
        flush();
        CHECK(file_ != nullptr);
        std::fwrite(bytes.data(), 1, bytes.size(), file_);
        return;
    }
    std::memcpy(buf_ + pos_, bytes.data(), bytes.size());
    pos_ += bytes.size();
}

void ByteWriter::flush() noexcept {
    if (pos_ == 0) return;
    CHECK(file_ != nullptr);
    std::fwrite(buf_, 1, pos_, file_);
    pos_ = 0;
}

void ByteWriter::close() noexcept {
    if (file_ == nullptr) {
        return;
    }
    flush();
    const bool write_error = std::ferror(file_) != 0;
    const bool close_error = std::fclose(file_) != 0;
    closed_with_error_ = write_error || close_error;
    file_ = nullptr;
}

bool ByteWriter::has_error() const noexcept {
    return file_ != nullptr ? std::ferror(file_) != 0 : closed_with_error_;
}
