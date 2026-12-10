#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

class CanonicalCode {
public:
    static constexpr uint32_t kMaxLength = 32;

    struct Codeword {
        uint32_t bits;
        uint32_t length;
    };

    struct CodedSymbol {
        uint32_t symbol;
        Codeword codeword;
    };

    explicit CanonicalCode(uint32_t max_length) noexcept;

    void build(std::span<uint32_t> symbols, std::span<const uint32_t> counts);

    /// in canonical order: by codeword length, then by codeword bits
    [[nodiscard]] std::span<const CodedSymbol> coded_symbols() const noexcept { return coded_symbols_; }

    /// the coded symbol whose codeword starts next_bits (most significant bit first) and is longer than length bits
    [[nodiscard]] CodedSymbol decode_longer_than(uint64_t next_bits, uint32_t length) const noexcept;

private:
    struct CodewordsOfLength {
        uint32_t first_bits;
        uint32_t count;
        uint32_t first_index;
    };

    uint32_t max_length_;
    std::vector<CodedSymbol> coded_symbols_;
    std::array<CodewordsOfLength, kMaxLength + 1> codewords_of_length_ = {};
    std::vector<uint64_t> scratch_sort_keys_;
    std::vector<uint64_t> scratch_tree_;
};
