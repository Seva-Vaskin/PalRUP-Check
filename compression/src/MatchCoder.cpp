#include "MatchCoder.hpp"

#include <algorithm>

#include "error.hpp"

MatchEncoder::MatchEncoder(const LZParams &params, const HuffmanModel::Config &huffman)
    : state_(params, huffman),
      window_(params.window) {
}

void MatchEncoder::begin_list(const std::span<const uint64_t> tokens) {
    DEBUG_CHECK(!list_open_);
    list_open_ = true;
    tokens_ = tokens;
    window_.find_chain_heads(tokens, chain_heads_);
}

std::optional<LZWindow::Match> MatchEncoder::longest_match_at(const size_t position) const {
    DEBUG_CHECK(list_open_);
    if (position >= chain_heads_.size()) {
        return std::nullopt;
    }
    return window_.longest_match_in_chain(tokens_.subspan(position), chain_heads_[position]);
}

void MatchEncoder::encode(const LZWindow::Match match, HuffmanEncoder &coder, BitWriter &out) {
    state_.length_table.encode(match.length, coder, out);
    state_.distance_table.encode(match.distance, state_.distance_coder, out);
}

void MatchEncoder::end_list() {
    DEBUG_CHECK(list_open_);
    window_.insert(tokens_);
    list_open_ = false;
}

MatchDecoder::MatchDecoder(const LZParams &params, const HuffmanModel::Config &huffman)
    : state_(params, huffman),
      history_(params.window.window_log) {
}

void MatchDecoder::decode(const uint32_t length_bucket, BitReader &in, std::vector<uint64_t> &out) {
    const uint64_t length = state_.length_table.read_value_in_bucket(length_bucket, in);
    const uint64_t distance = state_.distance_table.decode(state_.distance_coder, in);

    const uint64_t reach = std::min(history_.total(), history_.capacity());
    if (length > state_.length_table.max_value() || distance > reach || length > distance) {
        throw OperationError("match decoder: corrupt stream (match out of range)");
    }

    history_.append_tokens(history_.total() - distance, length, out);
}

void MatchDecoder::end_list(const std::span<const uint64_t> tokens) {
    history_.insert(tokens);
}