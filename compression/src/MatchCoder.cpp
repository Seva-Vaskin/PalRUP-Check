#include "MatchCoder.hpp"

#include <algorithm>

#include "error.hpp"

MatchEncoder::MatchEncoder(const LZParams &params)
    : state_(params),
      window_(params.window),
      scratch_candidates_(params.window.max_search_depth) {
}

void MatchEncoder::begin_list(const std::span<const uint64_t> tokens) {
    DEBUG_CHECK(!list_open_);
    size_t position = 0;
    while (position < tokens.size() && !window_.has_match(tokens.subspan(position))) {
        ++position;
    }
    list_open_ = true;
    tokens_ = tokens;
    first_matchable_position_ = position;
    single_cost_before_.resize(tokens.size() + 1);
    std::fill_n(single_cost_before_.begin(), first_matchable_position_ + 1, 0);
    if constexpr (kDebugChecks) {
        std::fill(single_cost_before_.begin() + first_matchable_position_ + 1, single_cost_before_.end(), kCostNotSet);
    }
}

std::optional<LZWindow::Match> MatchEncoder::most_saving_match_at(const size_t position,
                                                                  const VitterEncoder &model) const {
    std::optional<LZWindow::Match> best;
    int64_t best_saving = 0;
    for (const LZWindow::Match &candidate: window_.find_matches(tokens_.subspan(position), scratch_candidates_)) {
        const auto singles_cost = static_cast<int64_t>(single_cost_before_[position + candidate.length]
                                                       - single_cost_before_[position]);
        const int64_t match_cost = state_.length_table.cost(candidate.length, model)
                                   + state_.distance_table.cost(candidate.distance, state_.distance_model);
        if (singles_cost - match_cost > best_saving) {
            best_saving = singles_cost - match_cost;
            best = candidate;
        }
    }
    return best;
}

void MatchEncoder::encode(const LZWindow::Match match, VitterEncoder &model, BitWriter &out) {
    state_.length_table.encode(match.length, model, out);
    state_.distance_table.encode(match.distance, state_.distance_model, out);
}

void MatchEncoder::end_list() {
    DEBUG_CHECK(list_open_ && cost_before_is_set(tokens_.size()));
    window_.insert(tokens_);
    list_open_ = false;
}

MatchDecoder::MatchDecoder(const LZParams &params)
    : state_(params),
      history_(params.window.window_log) {
}

void MatchDecoder::decode(const uint32_t length_bucket, BitReader &in, std::vector<uint64_t> &out) {
    const uint64_t length = state_.length_table.read_value_in_bucket(length_bucket, in);
    const uint64_t distance = state_.distance_table.decode(state_.distance_model, in);

    const uint64_t reach = std::min(history_.total(), history_.capacity());
    if (length > state_.length_table.max_value() || distance > reach || length > distance) {
        throw OperationError("match decoder: corrupt stream (match out of range)");
    }

    const uint64_t start = history_.total() - distance;
    for (uint64_t k = 0; k < length; ++k) {
        out.push_back(history_.token(start + k));
    }
}

void MatchDecoder::end_list(const std::span<const uint64_t> tokens) {
    history_.insert(tokens);
}