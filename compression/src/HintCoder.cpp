#include "HintCoder.hpp"

#include "utils.hpp"

namespace {
    [[nodiscard]] uint64_t zigzag_delta(const uint64_t previous, const uint64_t hint) noexcept {
        return zigzag_encode(static_cast<int64_t>(previous - hint));
    }

    [[nodiscard]] uint64_t hint_from_zigzag_delta(const uint64_t previous, const uint64_t delta) noexcept {
        return previous - static_cast<uint64_t>(zigzag_decode(delta));
    }
}

HintEncoder::HintEncoder(const HintParams &params, const CacheParams &cache) : coding_(params, cache) {
}

void HintEncoder::encode(const std::span<const ClauseId> hints, const uint64_t clause_id,
                         RecencyCache &clause_id_cache, BitWriter &out) {
    load_hints(hints);
    coding_.match_coder.begin_list(scratch_hints_);
    price_single_hints(clause_id, clause_id_cache);

    scratch_hints_to_cache_.clear();
    const size_t n = scratch_hints_.size();
    for (size_t position = 0; position < n;) {
        if (const auto match = coding_.match_cheaper_than_singles(position)) {
            coding_.encode_match(position, *match, out);
            position += match->length;
        } else {
            encode_single_hint(position, clause_id, clause_id_cache, out);
            ++position;
        }
    }
    coding_.encode_end(n, out);

    coding_.match_coder.end_list();
    for (const uint64_t hint: scratch_hints_to_cache_) {
        clause_id_cache.insert(hint);
    }
}

void HintEncoder::load_hints(const std::span<const ClauseId> hints) {
    if (hints.size() > Params::kMaxListLength) {
        throw OperationError("hint encoder: Add has more than kMaxListLength hints");
    }
    scratch_hints_.resize(hints.size());
    for (size_t position = 0; position < hints.size(); ++position) {
        scratch_hints_[position] = hints[position].value;
    }
}

void HintEncoder::price_single_hints(const uint64_t clause_id, const RecencyCache &clause_id_cache) {
    const size_t n = scratch_hints_.size();
    const size_t first_matchable_position = coding_.match_coder.first_matchable_position();
    scratch_hint_in_cache_.resize(n);
    for (size_t position = 0; position < n; ++position) {
        const uint64_t hint = scratch_hints_[position];
        if (position < first_matchable_position) {
            scratch_hint_in_cache_[position] = clause_id_cache.contains(hint);
            continue;
        }
        const auto cache_rank = clause_id_cache.rank_of(hint);
        scratch_hint_in_cache_[position] = cache_rank.has_value();
        const uint32_t cost = coding_.cheapest_single_coding(position, delta_at(position, clause_id), cache_rank).cost;
        coding_.match_coder.set_single_cost(position, cost);
    }
}

void HintEncoder::encode_single_hint(const size_t position, const uint64_t clause_id, RecencyCache &clause_id_cache,
                                     BitWriter &out) {
    const uint64_t hint = scratch_hints_[position];
    const uint64_t delta = delta_at(position, clause_id);
    if (!scratch_hint_in_cache_[position]) {
        coding_.encode_value(position, delta, out);
        scratch_hints_to_cache_.push_back(hint);
        return;
    }
    const uint32_t cache_rank = clause_id_cache.make_most_recent(hint);
    if (coding_.cheapest_single_coding(position, delta, cache_rank).uses_hit) {
        coding_.encode_hit(position, cache_rank, out);
    } else {
        coding_.encode_value(position, delta, out);
    }
}

uint64_t HintEncoder::delta_at(const size_t position, const uint64_t clause_id) const noexcept {
    const uint64_t previous = position == 0 ? clause_id : scratch_hints_[position - 1];
    return zigzag_delta(previous, scratch_hints_[position]);
}

HintDecoder::HintDecoder(const HintParams &params, const CacheParams &cache) : coding_(params, cache) {
}

void HintDecoder::decode(const uint64_t clause_id, RecencyCache &clause_id_cache, BitReader &in,
                         std::vector<ClauseId> &out) {
    scratch_hints_.clear();
    scratch_hints_to_cache_.clear();
    for (;;) {
        const Coding::Symbol symbol = coding_.decode_symbol(scratch_hints_.size(), in);
        if (symbol.kind == Coding::Symbol::Kind::End) {
            break;
        }
        if (symbol.kind == Coding::Symbol::Kind::Match) {
            coding_.match_coder.decode(symbol.bucket, in, scratch_hints_);
        } else if (symbol.kind == Coding::Symbol::Kind::Hit) {
            scratch_hints_.push_back(decode_hint_by_rank(symbol.bucket, clause_id_cache, in));
        } else {
            scratch_hints_.push_back(decode_hint_by_delta(symbol.bucket, clause_id, clause_id_cache, in));
        }
        if (scratch_hints_.size() > Params::kMaxListLength) {
            throw OperationError("hint decoder: corrupt stream (too many hints)");
        }
    }

    coding_.match_coder.end_list(scratch_hints_);
    for (const uint64_t hint: scratch_hints_to_cache_) {
        clause_id_cache.insert(hint);
    }

    out.clear();
    for (const uint64_t hint: scratch_hints_) {
        out.push_back(ClauseId{hint});
    }
}

uint64_t HintDecoder::decode_hint_by_rank(const uint32_t bucket, RecencyCache &clause_id_cache, BitReader &in) {
    const uint64_t cache_rank = coding_.read_cache_rank_in_bucket(bucket, in);
    if (cache_rank >= clause_id_cache.size()) {
        throw OperationError("hint decoder: corrupt stream (cache rank out of range)");
    }
    return clause_id_cache.make_most_recent_at_rank(static_cast<uint32_t>(cache_rank));
}

uint64_t HintDecoder::decode_hint_by_delta(const uint32_t bucket, const uint64_t clause_id,
                                           RecencyCache &clause_id_cache, BitReader &in) {
    const size_t position = scratch_hints_.size();
    const uint64_t previous = position == 0 ? clause_id : scratch_hints_.back();
    const uint64_t hint = hint_from_zigzag_delta(previous, coding_.read_value_in_bucket(position, bucket, in));
    if (!clause_id_cache.make_most_recent_if_cached(hint)) {
        scratch_hints_to_cache_.push_back(hint);
    }
    return hint;
}
