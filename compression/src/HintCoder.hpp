#pragma once

#include <span>
#include <vector>

#include "ListCoding.hpp"
#include "MatchCoder.hpp"
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"
#include "utils.hpp"

// Each hint is coded as one of the ListCoding symbols:
//
//   MATCH  run of hints copied from earlier hint lists
//   HIT    rank of the hint in the clause-id cache
//   VALUE  first hint: zigzag(clause_id - hint); later hints: zigzag(previous hint - hint)
//   END    after the last hint
template<typename HuffmanCoder, typename MatchCoder>
struct HintCoding : ListCoding<HuffmanCoder, MatchCoder> {
    HintCoding(const HintParams &params, const CacheParams &cache, const HuffmanModel::Config &huffman)
        : ListCoding<HuffmanCoder, MatchCoder>(params.lz, cache.rank_table, cache.cache_bits,
                                               {params.first_table, 0, Params::kMaxIdDelta},
                                               {params.rest_table, 0, Params::kMaxIdDelta}, huffman) {
    }
};

class HintEncoder {
public:
    explicit HintEncoder(const Params &params);

    void encode(std::span<const ClauseId> hints, uint64_t clause_id, BitWriter &out);

    void note_import(ClauseId id);

    void note_delete(std::span<const ClauseId> ids);

private:
    using Coding = HintCoding<HuffmanEncoder, MatchEncoder>;

    Coding coding_;
    RecencyCache clause_id_cache_;
    std::vector<uint64_t> scratch_hints_;
    std::vector<uint32_t> scratch_hint_slots_;
    std::vector<uint64_t> scratch_hints_to_cache_;

    void load_hints(std::span<const ClauseId> hints);

    ALWAYS_INLINE void encode_single_hint(size_t position, uint64_t clause_id, BitWriter &out);

    [[nodiscard]] uint64_t delta_at(size_t position, uint64_t clause_id) const noexcept;
};

class HintDecoder {
public:
    explicit HintDecoder(const Params &params);

    void decode(uint64_t clause_id, BitReader &in, std::vector<ClauseId> &out);

    void note_import(ClauseId id);

    void note_delete(std::span<const ClauseId> ids);

private:
    using Coding = HintCoding<HuffmanDecoder, MatchDecoder>;

    Coding coding_;
    RecencyCache clause_id_cache_;
    std::vector<uint64_t> scratch_hints_;
    std::vector<uint64_t> scratch_hints_to_cache_;

    [[nodiscard]] uint64_t decode_hint_by_rank(uint32_t bucket, BitReader &in);

    [[nodiscard]] uint64_t decode_hint_by_delta(uint32_t bucket, uint64_t clause_id, BitReader &in);
};
