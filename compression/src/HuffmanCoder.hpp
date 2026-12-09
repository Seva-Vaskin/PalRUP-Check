#pragma once

#include <cstdint>
#include <vector>

#include "BitReader.hpp"
#include "BitWriter.hpp"
#include "CanonicalCode.hpp"
#include "utils.hpp"

class HuffmanModel {
public:
    static constexpr uint32_t kMinAlphabetSize = 2;
    static constexpr uint32_t kMaxAlphabetSize = uint32_t{1} << 22;

    struct Config {
        uint32_t first_block_length;
        uint32_t max_block_length;
        uint32_t max_escapes_per_block;
        uint32_t max_total_before_halving;
        uint8_t max_code_length;

        static constexpr uint32_t kMaxBlockLength = uint32_t{1} << 30;
        static constexpr uint32_t kMaxTotalBeforeHalving = uint32_t{1} << 30;
        static constexpr uint8_t kMaxCodeLength = CanonicalCode::kMaxLength;

        [[nodiscard]] bool valid() const noexcept;

        void fields(this auto &self, auto &&f) {
            f(self.first_block_length);
            f(self.max_block_length);
            f(self.max_escapes_per_block);
            f(self.max_total_before_halving);
            f(self.max_code_length);
        }
    };

    class TruncatedBinaryCode {
    public:
        explicit TruncatedBinaryCode(uint32_t value_count) noexcept;

        [[nodiscard]] uint32_t bit_count(const uint32_t value) const noexcept {
            return value < short_value_count_ ? short_bit_count_ : short_bit_count_ + 1;
        }

        void write(uint32_t value, BitWriter &out) const noexcept;

        [[nodiscard]] uint32_t read(BitReader &in) const;

    private:
        uint32_t short_bit_count_;
        uint32_t short_value_count_;
    };

    HuffmanModel(uint32_t alphabet_size, const Config &config);

    HuffmanModel(const HuffmanModel &) = delete;

    HuffmanModel &operator=(const HuffmanModel &) = delete;

    [[nodiscard]] uint32_t escape_symbol() const noexcept { return alphabet_size_; }

    void count_symbol(const uint32_t symbol) noexcept {
        const uint32_t count = counts_[symbol];
        if (count == 0) [[unlikely]] {
            counted_symbols_.push_back(symbol);
        }
        counts_[symbol] = count + 1;
        ++total_count_;
        --symbols_left_in_block_;
    }

    void count_escape() noexcept {
        ++counts_[escape_symbol()];
        ++total_count_;
        if (++escapes_in_block_ == config_.max_escapes_per_block) {
            symbols_left_in_block_ = 1;
        }
    }

    [[nodiscard]] bool block_is_over() const noexcept { return symbols_left_in_block_ == 0; }

    void start_next_block();

    [[nodiscard]] const CanonicalCode &code() const noexcept { return code_; }

private:
    std::vector<uint32_t> counts_;
    uint64_t total_count_ = 1;
    uint32_t symbols_left_in_block_;
    uint32_t escapes_in_block_ = 0;
    uint32_t block_length_;
    uint32_t alphabet_size_;
    Config config_;

    std::vector<uint32_t> counted_symbols_;
    CanonicalCode code_;

    void halve_counts();
};

class HuffmanEncoder {
public:
    HuffmanEncoder(uint32_t alphabet_size, const HuffmanModel::Config &config);

    ALWAYS_INLINE void encode(const uint32_t symbol, BitWriter &out) noexcept {
        const Codeword codeword = codewords_[symbol];
        if (codeword.length != 0) [[likely]] {
            out.put_bits(codeword.bits, codeword.length);
        } else {
            encode_escaped(symbol, out);
        }
        model_.count_symbol(symbol);
        if (model_.block_is_over()) [[unlikely]] {
            start_next_block();
        }
    }

    /// bits that encode(symbol) would write now
    [[nodiscard]] uint32_t code_length(const uint32_t symbol) const noexcept {
        const uint32_t length = codewords_[symbol].length;
        if (length != 0) {
            return length;
        }
        return codewords_[model_.escape_symbol()].length + escaped_symbol_code_.bit_count(symbol);
    }

private:
    using Codeword = CanonicalCode::Codeword;

    std::vector<Codeword> codewords_;
    HuffmanModel::TruncatedBinaryCode escaped_symbol_code_;
    HuffmanModel model_;

    void start_next_block();

    void assign_codewords();

    [[gnu::noinline]] void encode_escaped(uint32_t symbol, BitWriter &out) noexcept;
};

class HuffmanDecoder {
public:
    HuffmanDecoder(uint32_t alphabet_size, const HuffmanModel::Config &config);

    [[nodiscard]] ALWAYS_INLINE uint32_t decode(BitReader &in) {
        const uint64_t next_bits = in.peek_bits();
        const uint32_t entry = decode_table_[next_bits >> table_index_shift_];
        uint32_t symbol;
        if (entry == kLongCodewordEntry) [[unlikely]] {
            symbol = decode_long_codeword(next_bits, in);
        } else {
            in.skip_bits(codeword_length_in_entry(entry));
            symbol = symbol_in_entry(entry);
        }
        if (symbol == model_.escape_symbol()) [[unlikely]] {
            symbol = read_escaped_symbol(in);
        }
        model_.count_symbol(symbol);
        if (model_.block_is_over()) [[unlikely]] {
            start_next_block();
        }
        return symbol;
    }

private:
    static constexpr uint32_t kMaxTableBits = 11;
    /// decode table entry: symbol << kLengthBits | codeword length
    static constexpr uint32_t kLengthBits = 8;
    /// decode table entry for the prefixes of codewords longer than table_bits_
    static constexpr uint32_t kLongCodewordEntry = UINT32_MAX;
    static_assert(HuffmanModel::kMaxAlphabetSize <= UINT32_MAX >> kLengthBits);
    static_assert(CanonicalCode::kMaxLength <= BitReader::kMinPeekBits);

    [[nodiscard]] static constexpr uint32_t table_entry(const uint32_t symbol,
                                                        const uint32_t codeword_length) noexcept {
        return (symbol << kLengthBits) | codeword_length;
    }

    [[nodiscard]] static constexpr uint32_t symbol_in_entry(const uint32_t entry) noexcept {
        return entry >> kLengthBits;
    }

    [[nodiscard]] static constexpr uint32_t codeword_length_in_entry(const uint32_t entry) noexcept {
        return entry & ((uint32_t{1} << kLengthBits) - 1);
    }

    uint32_t table_bits_;
    /// the table index is the top table_bits_ of the 64 peeked bits
    uint32_t table_index_shift_;
    std::vector<uint32_t> decode_table_;
    HuffmanModel::TruncatedBinaryCode escaped_symbol_code_;
    HuffmanModel model_;

    /// model_.start_next_block(), then the decode table of the new code
    void start_next_block();

    void fill_decode_table();

    [[gnu::noinline]] uint32_t decode_long_codeword(uint64_t next_bits, BitReader &in);

    [[gnu::noinline]] uint32_t read_escaped_symbol(BitReader &in);
};
