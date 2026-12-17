#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/// Bits, most significant first, collected in memory.
class BitWriter {
public:
    BitWriter() = default;

    BitWriter(const BitWriter &) = delete;

    BitWriter &operator=(const BitWriter &) = delete;

    void put_bits(uint64_t value, uint32_t count) noexcept;

    void align_to_byte() noexcept;

    [[nodiscard]] std::span<const uint8_t> bytes() const noexcept { return bytes_; }

    [[nodiscard]] size_t byte_count() const noexcept { return bytes_.size(); }

    void clear() noexcept;

private:
    std::vector<uint8_t> bytes_;
    uint64_t acc_ = 0;
    unsigned cnt_ = 0;

    void put_chunk(uint64_t value, uint32_t count) noexcept;

    void put_u32_be(uint32_t word) noexcept;
};
