#pragma once

#include "HintCoder.hpp"
#include "LiteralCoder.hpp"
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"

template<typename HuffmanCoder, typename LiteralCoder, typename HintCoder>
struct AddState {
    uint64_t thread_count;
    uint64_t next_id = 0;

    DistanceTable jump_table;
    HuffmanCoder jump_coder;

    LiteralCoder literal_coder;
    HintCoder hint_coder;

    explicit AddState(const Params &params)
        : thread_count(params.thread_count),
          jump_table({params.add_record.jump_table, 0, Params::kMaxIdDelta}),
          jump_coder(jump_table.bucket_count(), params.huffman),
          literal_coder(params.literals, params.variable_count, params.huffman),
          hint_coder(params.hints, params.cache, params.huffman) {
    }
};

class AddRecordEncoder {
public:
    explicit AddRecordEncoder(const Params &params);

    [[nodiscard]] bool needs_update(ClauseId id) const noexcept;

    void encode_update(ClauseId id, BitWriter &out);

    void encode(const AddRecord &record, RecencyCache &clause_id_cache, RecencyCache &literal_cache, BitWriter &out);

private:
    AddState<HuffmanEncoder, LiteralEncoder, HintEncoder> state_;
};

class AddRecordDecoder {
public:
    explicit AddRecordDecoder(const Params &params);

    void decode_update(BitReader &in);

    void decode(BitReader &in, RecencyCache &clause_id_cache, RecencyCache &literal_cache, AddRecord &out);

private:
    AddState<HuffmanDecoder, LiteralDecoder, HintDecoder> state_;
};
