#pragma once
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"

template<typename HuffmanCoder>
struct DeleteState {
    uint32_t thread_count;

    DistanceTable gaps_table;
    uint32_t end;
    HuffmanCoder gaps_and_threads_coder;


    DistanceTable first_table;
    HuffmanCoder first_coder;

    explicit DeleteState(const DeleteRecordParams &params, const uint32_t thread_count,
                         const HuffmanModel::Config &huffman)
        : thread_count(thread_count),

          gaps_table({params.gaps_table, 0, Params::kMaxIdDelta}),
          end(thread_count + gaps_table.bucket_count()),
          gaps_and_threads_coder(end + 1, huffman),

          first_table({params.first_table, 0, Params::kMaxIdDelta}),
          first_coder(first_table.bucket_count(), huffman) {
    }
};


class DeleteRecordEncoder {
public:
    explicit DeleteRecordEncoder(const Params &params);

    void encode(const DeleteRecord &record, RecencyCache &cache, BitWriter &out);

private:
    struct Entry {
        uint32_t thread;
        uint64_t local_id;
    };

    struct Group {
        uint32_t thread;
        uint64_t begin;
        uint64_t end;
    };

    DeleteState<HuffmanEncoder> state_;
    std::vector<Entry> scratch_entries_;
    std::vector<Group> scratch_groups_;
};

class DeleteRecordDecoder {
public:
    explicit DeleteRecordDecoder(const Params &params);

    void decode(BitReader &in, RecencyCache &cache, DeleteRecord &out);

private:
    DeleteState<HuffmanDecoder> state_;
};
