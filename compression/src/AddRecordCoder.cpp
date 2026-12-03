#include "AddRecordCoder.hpp"

#include "utils.hpp"

AddRecordEncoder::AddRecordEncoder(const Params &params) : state_(params) {
}

bool AddRecordEncoder::needs_update(const ClauseId id) const noexcept {
    return id.value != state_.next_id;
}

void AddRecordEncoder::encode_update(const ClauseId id, BitWriter &out) {
    const uint64_t jump = zigzag_encode(static_cast<int64_t>(id.value - state_.next_id));
    state_.jump_table.encode(jump, state_.jump_model, out);
    state_.next_id = id.value;
}

void AddRecordEncoder::encode(const AddRecord &record, RecencyCache &clause_id_cache, RecencyCache &literal_cache,
                              BitWriter &out) {
    CHECK(!needs_update(record.id));
    state_.literal_coder.encode(record.literals, literal_cache, out);
    state_.hint_coder.encode(record.hints, record.id.value, clause_id_cache, out);
    clause_id_cache.insert(record.id.value);
    state_.next_id = record.id.value + state_.thread_count;
}

AddRecordDecoder::AddRecordDecoder(const Params &params) : state_(params) {
}

void AddRecordDecoder::decode_update(BitReader &in) {
    const uint64_t jump = state_.jump_table.decode(state_.jump_model, in);
    state_.next_id += static_cast<uint64_t>(zigzag_decode(jump));
}

void AddRecordDecoder::decode(BitReader &in, RecencyCache &clause_id_cache, RecencyCache &literal_cache,
                              AddRecord &out) {
    out.id = ClauseId{state_.next_id};
    state_.literal_coder.decode(in, literal_cache, out.literals);
    state_.hint_coder.decode(out.id.value, clause_id_cache, in, out.hints);
    clause_id_cache.insert(out.id.value);
    state_.next_id = out.id.value + state_.thread_count;
}
