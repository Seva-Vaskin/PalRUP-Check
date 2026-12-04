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
    list_open_ = true;
    tokens_ = tokens;
}

std::optional<LZWindow::Match> MatchEncoder::longest_match_at(const size_t position) const {
    DEBUG_CHECK(list_open_);
    const auto candidates = window_.find_matches(tokens_.subspan(position), scratch_candidates_);
    if (candidates.empty()) {
        return std::nullopt;
    }
    return candidates.back();
}

void MatchEncoder::encode(const LZWindow::Match match, VitterEncoder &model, BitWriter &out) {
    state_.length_table.encode(match.length, model, out);
    state_.distance_table.encode(match.distance, state_.distance_model, out);
}

void MatchEncoder::end_list() {
    DEBUG_CHECK(list_open_);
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

    history_.append_tokens(history_.total() - distance, length, out);
}

void MatchDecoder::end_list(const std::span<const uint64_t> tokens) {
    history_.insert(tokens);
}