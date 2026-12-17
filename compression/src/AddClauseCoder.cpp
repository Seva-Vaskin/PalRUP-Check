#include "AddClauseCoder.hpp"

#include "utils.hpp"

AddClauseEncoder::AddClauseEncoder(const Params &params) : state_(params) {
}

bool AddClauseEncoder::needs_update(const ClauseId id) const noexcept {
    return id.value != state_.next_id;
}

void AddClauseEncoder::encode_update(const ClauseId id, BitWriter &out) {
    const uint64_t jump = zigzag_encode(static_cast<int64_t>(id.value - state_.next_id));
    state_.jump_table.encode(jump, state_.jump_coder, out);
    state_.next_id = id.value;
}

void AddClauseEncoder::encode(const ClauseId id, const std::span<const Literal> literals, RecencyCache &literal_cache,
                              BitWriter &out) {
    CHECK(!needs_update(id));
    state_.literal_coder.encode(literals, literal_cache, out);
    state_.next_id = id.value + state_.thread_count;
}

AddClauseDecoder::AddClauseDecoder(const Params &params) : state_(params) {
}

void AddClauseDecoder::decode_update(BitReader &in) {
    const uint64_t jump = state_.jump_table.decode(state_.jump_coder, in);
    state_.next_id += static_cast<uint64_t>(zigzag_decode(jump));
}

void AddClauseDecoder::decode(BitReader &in, RecencyCache &literal_cache, AddRecord &out) {
    out.id = ClauseId{state_.next_id};
    state_.literal_coder.decode(in, literal_cache, out.literals);
    state_.next_id = out.id.value + state_.thread_count;
}
