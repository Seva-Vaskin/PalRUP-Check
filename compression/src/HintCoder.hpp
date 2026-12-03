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
template<typename VitterModel, typename MatchCoder>
struct HintCoding : ListCoding<VitterModel, MatchCoder> {
    HintCoding(const HintParams &params, const CacheParams &cache)
        : ListCoding<VitterModel, MatchCoder>(params.lz, cache.rank_table, cache.cache_bits,
                                              {params.first_table, 0, Params::kMaxIdDelta},
                                              {params.rest_table, 0, Params::kMaxIdDelta}) {
    }
};

class HintEncoder {
public:
    HintEncoder(const HintParams &params, const CacheParams &cache);

    void encode(std::span<const ClauseId> hints, uint64_t clause_id, RecencyCache &clause_id_cache, BitWriter &out);

private:
    using Coding = HintCoding<VitterEncoder, MatchEncoder>;

    Coding coding_;
    std::vector<uint64_t> scratch_hints_;
    std::vector<bool> scratch_hint_in_cache_;
    std::vector<uint64_t> scratch_hints_to_cache_;

    void load_hints(std::span<const ClauseId> hints);

    void price_single_hints(uint64_t clause_id, const RecencyCache &clause_id_cache);

    ALWAYS_INLINE void encode_single_hint(size_t position, uint64_t clause_id, RecencyCache &clause_id_cache,
                                          BitWriter &out);

    [[nodiscard]] uint64_t delta_at(size_t position, uint64_t clause_id) const noexcept;
};

class HintDecoder {
public:
    HintDecoder(const HintParams &params, const CacheParams &cache);

    void decode(uint64_t clause_id, RecencyCache &clause_id_cache, BitReader &in, std::vector<ClauseId> &out);

private:
    using Coding = HintCoding<VitterDecoder, MatchDecoder>;

    Coding coding_;
    std::vector<uint64_t> scratch_hints_;
    std::vector<uint64_t> scratch_hints_to_cache_;

    [[nodiscard]] uint64_t decode_hint_by_rank(uint32_t bucket, RecencyCache &clause_id_cache, BitReader &in);

    [[nodiscard]] uint64_t decode_hint_by_delta(uint32_t bucket, uint64_t clause_id, RecencyCache &clause_id_cache,
                                                BitReader &in);
};
