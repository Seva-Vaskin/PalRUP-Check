#include "HintCoder.hpp"

#include <algorithm>

#include "utils.hpp"

namespace {
    /// the last ids of the formula, so that the first hints to them are cache hits
    void prefill_with_formula_ids(RecencyCache &cache, const uint64_t clause_count) {
        const uint64_t count = std::min<uint64_t>(clause_count, cache.capacity());
        const uint64_t first = clause_count - count + 1;
        for (uint64_t k = 0; k < count; ++k) {
            cache.insert(first + k);
        }
    }

    [[nodiscard]] uint64_t zigzag_delta(const uint64_t previous, const uint64_t hint) noexcept {
        return zigzag_encode(static_cast<int64_t>(previous - hint));
    }

    [[nodiscard]] uint64_t hint_from_zigzag_delta(const uint64_t previous, const uint64_t delta) noexcept {
        return previous - static_cast<uint64_t>(zigzag_decode(delta));
    }
}

HintEncoder::HintEncoder(const Params &params)
    : coding_(params.hints, params.cache, params.huffman),
      clause_id_cache_(params.cache.cache_bits) {
    prefill_with_formula_ids(clause_id_cache_, params.clause_count);
}

void HintEncoder::encode(const std::span<const ClauseId> hints, const uint64_t clause_id, BitWriter &out) {
    load_hints(hints);
    clause_id_cache_.find_slots(scratch_hints_, scratch_hint_slots_);
    coding_.match_coder.begin_list(scratch_hints_);

    scratch_hints_to_cache_.clear();
    const size_t n = scratch_hints_.size();
    for (size_t position = 0; position < n;) {
        if (const auto match = coding_.match_coder.longest_match_at(position)) {
            coding_.encode_match(position, *match, out);
            position += match->length;
        } else {
            encode_single_hint(position, clause_id, out);
            ++position;
        }
    }
    coding_.encode_end(n, out);

    coding_.match_coder.end_list();
    for (const uint64_t hint: scratch_hints_to_cache_) {
        clause_id_cache_.insert(hint);
    }
    clause_id_cache_.insert(clause_id);
}

void HintEncoder::note_import(const ClauseId id) {
    clause_id_cache_.insert(id.value);
}

void HintEncoder::note_delete(const std::span<const ClauseId> ids) {
    for (const ClauseId id: ids) {
        clause_id_cache_.remove(id.value);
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

void HintEncoder::encode_single_hint(const size_t position, const uint64_t clause_id, BitWriter &out) {
    const uint64_t hint = scratch_hints_[position];
    const uint64_t delta = delta_at(position, clause_id);
    const uint32_t slot = scratch_hint_slots_[position];
    if (slot == RecencyCache::kNotCached) {
        coding_.encode_value(position, delta, out);
        scratch_hints_to_cache_.push_back(hint);
        return;
    }
    const uint32_t cache_rank = clause_id_cache_.rank_then_make_most_recent_at_slot(slot);
    if (coding_.should_use_hit(position, delta, cache_rank)) {
        coding_.encode_hit(position, cache_rank, out);
    } else {
        coding_.encode_value(position, delta, out);
    }
}

uint64_t HintEncoder::delta_at(const size_t position, const uint64_t clause_id) const noexcept {
    const uint64_t previous = position == 0 ? clause_id : scratch_hints_[position - 1];
    return zigzag_delta(previous, scratch_hints_[position]);
}

HintDecoder::HintDecoder(const Params &params)
    : coding_(params.hints, params.cache, params.huffman),
      clause_id_cache_(params.cache.cache_bits) {
    prefill_with_formula_ids(clause_id_cache_, params.clause_count);
}

void HintDecoder::decode(const uint64_t clause_id, BitReader &in, std::vector<ClauseId> &out) {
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
            scratch_hints_.push_back(decode_hint_by_rank(symbol.bucket, in));
        } else {
            scratch_hints_.push_back(decode_hint_by_delta(symbol.bucket, clause_id, in));
        }
        if (scratch_hints_.size() > Params::kMaxListLength) {
            throw OperationError("hint decoder: corrupt stream (too many hints)");
        }
    }

    coding_.match_coder.end_list(scratch_hints_);
    for (const uint64_t hint: scratch_hints_to_cache_) {
        clause_id_cache_.insert(hint);
    }
    clause_id_cache_.insert(clause_id);

    out.clear();
    for (const uint64_t hint: scratch_hints_) {
        out.push_back(ClauseId{hint});
    }
}

void HintDecoder::note_import(const ClauseId id) {
    clause_id_cache_.insert(id.value);
}

void HintDecoder::note_delete(const std::span<const ClauseId> ids) {
    for (const ClauseId id: ids) {
        clause_id_cache_.remove(id.value);
    }
}

uint64_t HintDecoder::decode_hint_by_rank(const uint32_t bucket, BitReader &in) {
    const uint64_t cache_rank = coding_.read_cache_rank_in_bucket(bucket, in);
    if (cache_rank >= clause_id_cache_.size()) {
        throw OperationError("hint decoder: corrupt stream (cache rank out of range)");
    }
    return clause_id_cache_.make_most_recent_at_rank(static_cast<uint32_t>(cache_rank));
}

uint64_t HintDecoder::decode_hint_by_delta(const uint32_t bucket, const uint64_t clause_id, BitReader &in) {
    const size_t position = scratch_hints_.size();
    const uint64_t previous = position == 0 ? clause_id : scratch_hints_.back();
    const uint64_t hint = hint_from_zigzag_delta(previous, coding_.read_value_in_bucket(position, bucket, in));
    if (!clause_id_cache_.make_most_recent_if_cached(hint)) {
        scratch_hints_to_cache_.push_back(hint);
    }
    return hint;
}
