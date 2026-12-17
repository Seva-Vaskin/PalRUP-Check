#include "ByteReader.hpp"

#include <algorithm>
#include <cstring>

#include <sys/stat.h>

#include "error.hpp"

ByteReader::ByteReader(std::FILE *file) noexcept : file_(file) {
}

ByteReader::~ByteReader() { close(); }

int ByteReader::get() noexcept {
    if (pos_ == size_) [[unlikely]] {
        if (file_ == nullptr) {
            return EOF;
        }
        size_ = std::fread(buf_, 1, kSize, file_);
        pos_ = 0;
        if (size_ == 0) {
            return EOF;
        }
    }
    return buf_[pos_++];
}

std::span<const uint8_t> ByteReader::buffer() const noexcept {
    return {buf_ + pos_, size_ - pos_};
}

void ByteReader::consume(const size_t count) noexcept {
    CHECK(count <= size_ - pos_);
    pos_ += count;
}

void ByteReader::read_bytes(std::span<uint8_t> bytes) {
    const size_t buffered = std::min(bytes.size(), size_ - pos_);
    std::memcpy(bytes.data(), buf_ + pos_, buffered);
    pos_ += buffered;
    bytes = bytes.subspan(buffered);
    if (bytes.empty()) {
        return;
    }
    if (file_ == nullptr || std::fread(bytes.data(), 1, bytes.size(), file_) != bytes.size()) {
        throw OperationError("byte stream: unexpected end of stream");
    }
}

void ByteReader::skip_bytes(uint64_t count) {
    const size_t buffered = std::min<uint64_t>(count, size_ - pos_);
    pos_ += buffered;
    count -= buffered;
    if (count == 0) {
        return;
    }
    if (!seek_forward_in_regular_file(count)) {
        discard_bytes(count);
    }
}

bool ByteReader::seek_forward_in_regular_file(const uint64_t count) {
    struct stat status{};
    if (file_ == nullptr || fstat(fileno(file_), &status) != 0 || !S_ISREG(status.st_mode)) {
        return false;
    }
    const off_t position = ftello(file_);
    if (position < 0) {
        return false;
    }
    if (count > static_cast<uint64_t>(status.st_size - position)) {
        throw OperationError("byte stream: unexpected end of stream");
    }
    if (fseeko(file_, static_cast<off_t>(count), SEEK_CUR) != 0) {
        throw OperationError("byte stream: seek failed");
    }
    return true;
}

void ByteReader::discard_bytes(uint64_t count) {
    while (count != 0) {
        if (get() == EOF) {
            throw OperationError("byte stream: unexpected end of stream");
        }
        --count;
        const size_t buffered = std::min<uint64_t>(count, size_ - pos_);
        pos_ += buffered;
        count -= buffered;
    }
}

void ByteReader::close() noexcept {
    if (file_ == nullptr) {
        return;
    }
    const bool read_error = std::ferror(file_) != 0;
    const bool close_error = std::fclose(file_) != 0;
    closed_with_error_ = read_error || close_error;
    file_ = nullptr;
    pos_ = size_ = 0;
}

bool ByteReader::has_error() const noexcept {
    return file_ != nullptr ? std::ferror(file_) != 0 : closed_with_error_;
}
