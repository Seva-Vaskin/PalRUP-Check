#include "LiteralCoder.hpp"

#include <algorithm>
#include <ranges>

#include "utils.hpp"

namespace {
    void move_clause_to_front(RecencyCache &literal_cache, const std::span<const uint64_t> sorted_codes) {
        for (const uint64_t code: sorted_codes | std::views::reverse) {
            if (!literal_cache.make_most_recent_if_cached(code)) {
                literal_cache.insert(code);
            }
        }
    }
}

LiteralEncoder::LiteralEncoder(const LiteralParams &params, uint32_t variable_count) : coding_(params, variable_count) {
}

void LiteralEncoder::encode(const std::span<const Literal> literals, RecencyCache &literal_cache, BitWriter &out) {
    load_codes(literals);
    coding_.match_coder.begin_list(scratch_codes_);
    price_single_codes(literal_cache);

    const size_t n = scratch_codes_.size();
    for (size_t position = 0; position < n;) {
        if (const auto match = coding_.match_cheaper_than_singles(position)) {
            coding_.encode_match(position, *match, out);
            position += match->length;
        } else {
            encode_single_code(position, literal_cache, out);
            ++position;
        }
    }
    coding_.encode_end(n, out);

    coding_.match_coder.end_list();
    move_clause_to_front(literal_cache, scratch_codes_);
}

void LiteralEncoder::load_codes(const std::span<const Literal> literals) {
    scratch_codes_.resize(literals.size());
    for (size_t position = 0; position < literals.size(); ++position) {
        scratch_codes_[position] = zigzag_encode(literals[position].value);
    }
    std::ranges::sort(scratch_codes_);

    if (!scratch_codes_.empty() && scratch_codes_.front() == 0) {
        throw OperationError("literal encoder: literal 0");
    }
    for (size_t position = 1; position < scratch_codes_.size(); ++position) {
        if (scratch_codes_[position] == scratch_codes_[position - 1]) {
            throw OperationError("literal encoder: duplicate literal in clause");
        }
    }
}

void LiteralEncoder::price_single_codes(const RecencyCache &literal_cache) {
    const size_t n = scratch_codes_.size();
    const size_t first_matchable_position = coding_.match_coder.first_matchable_position();
    for (size_t position = 0; position < n; ++position) {
        if (position < first_matchable_position) {
            continue;
        }
        const auto cache_rank = literal_cache.rank_of(scratch_codes_[position]);
        const uint32_t cost = coding_.cheapest_single_coding(position, gap_at(position), cache_rank).cost;
        coding_.match_coder.set_single_cost(position, cost);
    }
}

void LiteralEncoder::encode_single_code(const size_t position, const RecencyCache &literal_cache, BitWriter &out) {
    const uint64_t gap = gap_at(position);
    const auto cache_rank = literal_cache.rank_of(scratch_codes_[position]);
    if (cache_rank && coding_.cheapest_single_coding(position, gap, cache_rank).uses_hit) {
        coding_.encode_hit(position, *cache_rank, out);
    } else {
        coding_.encode_value(position, gap, out);
    }
}

uint64_t LiteralEncoder::gap_at(const size_t position) const noexcept {
    return position == 0 ? scratch_codes_[0] : scratch_codes_[position] - scratch_codes_[position - 1];
}

LiteralDecoder::LiteralDecoder(const LiteralParams &params, const uint32_t variable_count)
    : coding_(params, variable_count) {
}

void LiteralDecoder::decode(BitReader &in, RecencyCache &literal_cache, std::vector<Literal> &out) {
    scratch_codes_.clear();
    for (;;) {
        const Coding::Symbol symbol = coding_.decode_symbol(scratch_codes_.size(), in);
        if (symbol.kind == Coding::Symbol::Kind::End) {
            break;
        }
        if (symbol.kind == Coding::Symbol::Kind::Match) {
            coding_.match_coder.decode(symbol.bucket, in, scratch_codes_);
        } else if (symbol.kind == Coding::Symbol::Kind::Hit) {
            scratch_codes_.push_back(decode_code_by_rank(symbol.bucket, literal_cache, in));
        } else {
            scratch_codes_.push_back(decode_code_by_gap(symbol.bucket, in));
        }
        if (scratch_codes_.size() > Params::kMaxListLength) {
            throw OperationError("literal decoder: corrupt stream (clause too long)");
        }
    }

    coding_.match_coder.end_list(scratch_codes_);
    move_clause_to_front(literal_cache, scratch_codes_);

    out.clear();
    for (const uint64_t code: scratch_codes_) {
        out.push_back(Literal{static_cast<int32_t>(zigzag_decode(code))});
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
    return previous + gap;
}
