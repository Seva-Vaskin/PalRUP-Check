#pragma once

#include <span>
#include <vector>

#include "ListCoding.hpp"
#include "MatchCoder.hpp"
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"
#include "utils.hpp"

// Literals of one clause as 2 * |literal| + (literal < 0), sorted ascending.
// Each code is coded as one of the ListCoding symbols:
//
//   MATCH  run of codes copied from earlier clauses
//   HIT    rank of the code in the literal cache
//   VALUE  gap: code - previous code, with 0 before the first code
//   END    after the last code
//
template<typename HuffmanCoder, typename MatchCoder>
struct LiteralCoding : ListCoding<HuffmanCoder, MatchCoder> {
    LiteralCoding(const LiteralParams &params, const uint32_t variable_count, const HuffmanModel::Config &huffman)
        : ListCoding<HuffmanCoder, MatchCoder>(params.lz, params.rank_table, params.cache_bits,
                                               {params.first_table, 1, 2 * uint64_t{variable_count}},
                                               {params.gap_table, 1, 2 * uint64_t{variable_count} - 1}, huffman) {
    }
};

class LiteralEncoder {
public:
    explicit LiteralEncoder(const LiteralParams &params, uint32_t variable_count, const HuffmanModel::Config &huffman);

    void encode(std::span<const Literal> literals, RecencyCache &literal_cache, BitWriter &out);

private:
    using Coding = LiteralCoding<HuffmanEncoder, MatchEncoder>;

    Coding coding_;
    std::vector<uint64_t> scratch_codes_;
    std::vector<uint64_t> scratch_single_codes_;

    void load_codes(std::span<const Literal> literals);

    ALWAYS_INLINE void encode_single_code(size_t position, const RecencyCache &literal_cache, BitWriter &out);

    [[nodiscard]] uint64_t gap_at(size_t position) const noexcept;
};

class LiteralDecoder {
public:
    explicit LiteralDecoder(const LiteralParams &params, uint32_t variable_count, const HuffmanModel::Config &huffman);

    void decode(BitReader &in, RecencyCache &literal_cache, std::vector<Literal> &out);

private:
    using Coding = LiteralCoding<HuffmanDecoder, MatchDecoder>;

    Coding coding_;
    std::vector<uint64_t> scratch_codes_;
    std::vector<uint64_t> scratch_single_codes_;

    [[nodiscard]] uint64_t decode_code_by_rank(uint32_t bucket, const RecencyCache &literal_cache, BitReader &in) const;

    [[nodiscard]] uint64_t decode_code_by_gap(uint32_t bucket, BitReader &in) const;
};
