#pragma once

#include "LiteralCoder.hpp"
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"

template<typename HuffmanCoder, typename LiteralCoder>
struct ImportState {
    uint64_t prev_id = 0;

    DistanceTable id_table;
    HuffmanCoder id_coder;

    LiteralCoder literal_coder;

    explicit ImportState(const ImportRecordParams &params, const LiteralParams &literal_params, uint32_t variable_count,
                         const HuffmanModel::Config &huffman)
        : id_table({params.id_table, 0, Params::kMaxIdDelta}),
          id_coder(id_table.bucket_count(), huffman),
          literal_coder(literal_params, variable_count, huffman) {
    }
};

class ImportRecordEncoder {
public:
    explicit ImportRecordEncoder(const Params& params);;

    void encode(const ImportRecord &record, RecencyCache &clause_id_cache, RecencyCache &literal_cache, BitWriter &out);

private:
    ImportState<HuffmanEncoder, LiteralEncoder> state_;
};

class ImportRecordDecoder {
public:
    explicit ImportRecordDecoder(const Params& params);

    void decode(BitReader &in, RecencyCache &clause_id_cache, RecencyCache &literal_cache, ImportRecord &out);

private:
    ImportState<HuffmanDecoder, LiteralDecoder> state_;
};
