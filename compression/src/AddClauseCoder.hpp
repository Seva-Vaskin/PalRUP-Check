#pragma once

#include <span>

#include "LiteralCoder.hpp"
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"

template<typename HuffmanCoder, typename LiteralCoder>
struct AddClauseState {
    uint64_t thread_count;
    uint64_t next_id = 0;

    DistanceTable jump_table;
    HuffmanCoder jump_coder;

    LiteralCoder literal_coder;

    explicit AddClauseState(const Params &params)
        : thread_count(params.thread_count),
          jump_table({params.add_record.jump_table, 0, Params::kMaxIdDelta}),
          jump_coder(jump_table.bucket_count(), params.huffman),
          literal_coder(params.literals, params.variable_count, params.huffman) {
    }
};

class AddClauseEncoder {
public:
    explicit AddClauseEncoder(const Params &params);

    [[nodiscard]] bool needs_update(ClauseId id) const noexcept;

    void encode_update(ClauseId id, BitWriter &out);

    void encode(ClauseId id, std::span<const Literal> literals, RecencyCache &literal_cache, BitWriter &out);

private:
    AddClauseState<HuffmanEncoder, LiteralEncoder> state_;
};

class AddClauseDecoder {
public:
    explicit AddClauseDecoder(const Params &params);

    void decode_update(BitReader &in);

    void decode(BitReader &in, RecencyCache &literal_cache, AddRecord &out);

private:
    AddClauseState<HuffmanDecoder, LiteralDecoder> state_;
};
