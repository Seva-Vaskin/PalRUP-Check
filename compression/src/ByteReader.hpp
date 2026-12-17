#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>

class ByteReader {
public:
    explicit ByteReader(std::FILE *file) noexcept;

    ~ByteReader();

    ByteReader(const ByteReader &) = delete;

    ByteReader &operator=(const ByteReader &) = delete;

    [[nodiscard]] int get() noexcept;

    [[nodiscard]] std::span<const uint8_t> buffer() const noexcept;

    void consume(size_t count) noexcept;

    void read_bytes(std::span<uint8_t> bytes);

    void skip_bytes(uint64_t count);

    void close() noexcept;

    [[nodiscard]] bool has_error() const noexcept;

private:
    static constexpr size_t kSize = size_t{1} << 16;

    uint8_t buf_[kSize]{};
    std::FILE *file_;
    size_t pos_ = 0;
    size_t size_ = 0;
    bool closed_with_error_ = false;

    [[nodiscard]] bool seek_forward_in_regular_file(uint64_t count);

    void discard_bytes(uint64_t count);
};
