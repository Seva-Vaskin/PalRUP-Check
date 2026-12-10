#include "LiteralCoder.hpp"

#include <algorithm>
#include <ranges>

#include "utils.hpp"

namespace {
    /// sorted_codes ascending: afterwards the smallest code is the most recent
    void move_codes_to_front(RecencyCache &literal_cache, const std::span<const uint64_t> sorted_codes) {
        for (const uint64_t code: sorted_codes | std::views::reverse) {
            if (!literal_cache.make_most_recent_if_cached(code)) {
                literal_cache.insert(code);
            }
        }
    }
}

LiteralEncoder::LiteralEncoder(const LiteralParams &params, const uint32_t variable_count,
                               const HuffmanModel::Config &huffman)
    : coding_(params, variable_count, huffman) {
}

void LiteralEncoder::encode(const std::span<const Literal> literals, RecencyCache &literal_cache, BitWriter &out) {
    load_codes(literals);
    coding_.match_coder.begin_list(scratch_codes_);

    scratch_single_codes_.clear();
    const size_t n = scratch_codes_.size();
    for (size_t position = 0; position < n;) {
        if (const auto match = coding_.match_coder.longest_match_at(position)) {
            coding_.encode_match(position, *match, out);
            position += match->length;
        } else {
            encode_single_code(position, literal_cache, out);
            ++position;
        }
    }
    coding_.encode_end(n, out);

    coding_.match_coder.end_list();
    move_codes_to_front(literal_cache, scratch_single_codes_);
}

void LiteralEncoder::load_codes(const std::span<const Literal> literals) {
    scratch_codes_.resize(literals.size());
    for (size_t position = 0; position < literals.size(); ++position) {
        scratch_codes_[position] = palrup_code(literals[position].value);
    }
    std::ranges::sort(scratch_codes_);

    if (!scratch_codes_.empty() && scratch_codes_.front() < Params::kMinLiteralCode) {
        throw OperationError("literal encoder: literal 0");
    }
    if (!scratch_codes_.empty() && scratch_codes_.back() > Params::kMaxLiteralCode) {
        throw OperationError("literal encoder: literal out of range");
    }
    for (size_t position = 1; position < scratch_codes_.size(); ++position) {
        if (scratch_codes_[position] == scratch_codes_[position - 1]) {
            throw OperationError("literal encoder: duplicate literal in clause");
        }
    }
}

void LiteralEncoder::encode_single_code(const size_t position, const RecencyCache &literal_cache, BitWriter &out) {
    const uint64_t gap = gap_at(position);
    const auto cache_rank = literal_cache.rank_of(scratch_codes_[position]);
    if (cache_rank && coding_.should_use_hit(position, gap, *cache_rank)) {
        coding_.encode_hit(position, *cache_rank, out);
    } else {
        coding_.encode_value(position, gap, out);
    }
    scratch_single_codes_.push_back(scratch_codes_[position]);
}

uint64_t LiteralEncoder::gap_at(const size_t position) const noexcept {
    return position == 0 ? scratch_codes_[0] : scratch_codes_[position] - scratch_codes_[position - 1];
}

LiteralDecoder::LiteralDecoder(const LiteralParams &params, const uint32_t variable_count,
                               const HuffmanModel::Config &huffman)
    : coding_(params, variable_count, huffman) {
}

void LiteralDecoder::decode(BitReader &in, RecencyCache &literal_cache, std::vector<Literal> &out) {
    scratch_codes_.clear();
    scratch_single_codes_.clear();
    for (;;) {
        const Coding::Symbol symbol = coding_.decode_symbol(scratch_codes_.size(), in);
        if (symbol.kind == Coding::Symbol::Kind::End) {
            break;
        }
        if (symbol.kind == Coding::Symbol::Kind::Match) {
            coding_.match_coder.decode(symbol.bucket, in, scratch_codes_);
        } else {
            const uint64_t code = symbol.kind == Coding::Symbol::Kind::Hit
                                      ? decode_code_by_rank(symbol.bucket, literal_cache, in)
                                      : decode_code_by_gap(symbol.bucket, in);
            scratch_codes_.push_back(code);
            scratch_single_codes_.push_back(code);
        }
        if (scratch_codes_.size() > Params::kMaxListLength) {
            throw OperationError("literal decoder: corrupt stream (clause too long)");
        }
    }

    coding_.match_coder.end_list(scratch_codes_);
    move_codes_to_front(literal_cache, scratch_single_codes_);

    out.clear();
    for (const uint64_t code: scratch_codes_) {
        out.push_back(Literal{literal_from_palrup_code(code)});
    }
}

uint64_t LiteralDecoder::decode_code_by_rank(const uint32_t bucket, const RecencyCache &literal_cache,
                                             BitReader &in) const {
    const uint64_t cache_rank = coding_.read_cache_rank_in_bucket(bucket, in);
    if (cache_rank >= literal_cache.size()) {
        throw OperationError("literal decoder: corrupt stream (cache rank out of range)");
    }
    return literal_cache.key_at_rank(static_cast<uint32_t>(cache_rank));
}

uint64_t LiteralDecoder::decode_code_by_gap(const uint32_t bucket, BitReader &in) const {
    const size_t position = scratch_codes_.size();
    const uint64_t gap = coding_.read_value_in_bucket(position, bucket, in);
    const uint64_t previous = position == 0 ? 0 : scratch_codes_.back();
    if (gap > Params::kMaxLiteralCode - previous) {
        throw OperationError("literal decoder: corrupt stream (literal out of range)");
    }
    const uint64_t code = previous + gap;
    if (code < Params::kMinLiteralCode) {
        throw OperationError("literal decoder: corrupt stream (literal 0)");
    }
    return code;
}
