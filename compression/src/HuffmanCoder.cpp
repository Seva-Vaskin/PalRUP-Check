#include "HuffmanCoder.hpp"

#include <algorithm>
#include <bit>

#include "error.hpp"

bool HuffmanModel::Config::valid() const noexcept {
    bool ok = true;
    ok &= 1 <= first_block_length && first_block_length <= max_block_length && max_block_length <= kMaxBlockLength;
    ok &= max_escapes_per_block >= 1;
    ok &= 1 <= max_total_before_halving && max_total_before_halving <= kMaxTotalBeforeHalving;
    ok &= 1 <= max_code_length && max_code_length <= kMaxCodeLength;
    return ok;
}

HuffmanModel::TruncatedBinaryCode::TruncatedBinaryCode(const uint32_t value_count) noexcept
    : short_bit_count_(static_cast<uint32_t>(std::bit_width(value_count)) - 1),
      short_value_count_((uint32_t{2} << short_bit_count_) - value_count) {
}

void HuffmanModel::TruncatedBinaryCode::write(const uint32_t value, BitWriter &out) const noexcept {
    if (value < short_value_count_) {
        out.put_bits(value, short_bit_count_);
    } else {
        out.put_bits(value + short_value_count_, short_bit_count_ + 1);
    }
}

uint32_t HuffmanModel::TruncatedBinaryCode::read(BitReader &in) const {
    const auto short_bits = static_cast<uint32_t>(in.get_bits(short_bit_count_));
    if (short_bits < short_value_count_) {
        return short_bits;
    }
    return ((short_bits << 1) | in.get_bit()) - short_value_count_;
}

HuffmanModel::HuffmanModel(const uint32_t alphabet_size, const Config &config)
    : counts_(size_t{alphabet_size} + 1, 0),
      symbols_left_in_block_(config.first_block_length),
      block_length_(config.first_block_length),
      alphabet_size_(alphabet_size),
      config_(config),
      code_(std::max(uint32_t{config.max_code_length}, static_cast<uint32_t>(std::bit_width(alphabet_size)))) {
    CHECK(kMinAlphabetSize <= alphabet_size && alphabet_size <= kMaxAlphabetSize);
    CHECK(config.valid());
    counted_symbols_.reserve(size_t{alphabet_size} + 1);
    counts_[escape_symbol()] = 1;
    counted_symbols_.push_back(escape_symbol());
    code_.build(counted_symbols_, counts_);
}

void HuffmanModel::start_next_block() {
    const bool cut_short_by_escapes = escapes_in_block_ >= config_.max_escapes_per_block;
    if (!cut_short_by_escapes) {
        block_length_ = std::min(block_length_ * 2, config_.max_block_length);
    }
    symbols_left_in_block_ = block_length_;
    escapes_in_block_ = 0;

    if (total_count_ > config_.max_total_before_halving) {
        halve_counts();
    }
    code_.build(counted_symbols_, counts_);
}

void HuffmanModel::halve_counts() {
    total_count_ = 0;
    size_t kept_count = 0;
    for (const uint32_t symbol: counted_symbols_) {
        const uint32_t halved = counts_[symbol] / 2;
        const uint32_t count = symbol == escape_symbol() ? std::max(halved, uint32_t{1}) : halved;
        counts_[symbol] = count;
        total_count_ += count;
        if (count != 0) {
            counted_symbols_[kept_count++] = symbol;
        }
    }
    counted_symbols_.resize(kept_count);
}

HuffmanEncoder::HuffmanEncoder(const uint32_t alphabet_size, const HuffmanModel::Config &config)
    : codewords_(size_t{alphabet_size} + 1, Codeword{.bits = 0, .length = 0}),
      escaped_symbol_code_(alphabet_size),
      model_(alphabet_size, config) {
    assign_codewords();
}

void HuffmanEncoder::start_next_block() {
    for (const CanonicalCode::CodedSymbol &coded: model_.code().coded_symbols()) {
        codewords_[coded.symbol].length = 0;
    }
    model_.start_next_block();
    assign_codewords();
}

void HuffmanEncoder::assign_codewords() {
    for (const auto &[symbol, codeword]: model_.code().coded_symbols()) {
        codewords_[symbol] = codeword;
    }
}

void HuffmanEncoder::encode_escaped(const uint32_t symbol, BitWriter &out) noexcept {
    const Codeword escape = codewords_[model_.escape_symbol()];
    out.put_bits(escape.bits, escape.length);
    escaped_symbol_code_.write(symbol, out);
    model_.count_escape();
}

HuffmanDecoder::HuffmanDecoder(const uint32_t alphabet_size, const HuffmanModel::Config &config)
    : table_bits_(std::min(kMaxTableBits, static_cast<uint32_t>(std::bit_width(alphabet_size)) + 1)),
      table_index_shift_(64 - table_bits_),
      decode_table_(size_t{1} << table_bits_, 0),
      escaped_symbol_code_(alphabet_size),
      model_(alphabet_size, config) {
    fill_decode_table();
}

void HuffmanDecoder::start_next_block() {
    model_.start_next_block();
    fill_decode_table();
}

void HuffmanDecoder::fill_decode_table() {
    for (const auto &[symbol, codeword]: model_.code().coded_symbols()) {
        if (codeword.length <= table_bits_) {
            const uint32_t free_bits = table_bits_ - codeword.length;
            std::fill_n(decode_table_.data() + (size_t{codeword.bits} << free_bits), size_t{1} << free_bits,
                        table_entry(symbol, codeword.length));
        } else {
            decode_table_[codeword.bits >> (codeword.length - table_bits_)] = kLongCodewordEntry;
        }
    }
}

uint32_t HuffmanDecoder::decode_long_codeword(const uint64_t next_bits, BitReader &in) {
    const CanonicalCode::CodedSymbol coded = model_.code().decode_longer_than(next_bits, table_bits_);
    in.skip_bits(coded.codeword.length);
    return coded.symbol;
}

uint32_t HuffmanDecoder::read_escaped_symbol(BitReader &in) {
    model_.count_escape();
    return escaped_symbol_code_.read(in);
}
