#pragma once

#include <optional>

#include "DistanceTable.hpp"
#include "LZ.hpp"
#include "Params.hpp"

// One list of tokens, coded symbol by symbol:
//
//   [0, hit_zone_start)                  MATCH  copy of an earlier token run
//   [hit_zone_start, value_zone_start)   HIT    recency rank of the token in its cache
//   [value_zone_start, end_symbol)       VALUE  first token: its value; later tokens: relative to the previous one
//   end_symbol                           END    in place of the first token: empty list; later: list is over
template<typename VitterModel, typename MatchCoder>
struct ListCoding {
    struct PositionContext {
        DistanceTable value_table;
        uint32_t end_symbol;
        VitterModel model;

        PositionContext(const DistanceTable::Spec &value_spec, const uint32_t value_zone_start)
            : value_table(value_spec),
              end_symbol(value_zone_start + value_table.bucket_count()),
              model(end_symbol + 1) {
        }
    };

    struct SingleCoding {
        bool uses_hit;
        uint32_t cost;
    };

    struct Symbol {
        enum class Kind { Match, Hit, Value, End };

        Kind kind;
        uint32_t bucket;
    };

    MatchCoder match_coder;
    uint32_t hit_zone_start;

    DistanceTable rank_table;
    uint32_t value_zone_start;

    PositionContext first_token_context;
    PositionContext later_token_context;

    ListCoding(const LZParams &lz, const DistanceTable::Config &rank_table_config, const uint8_t cache_bits,
              const DistanceTable::Spec &first_value_spec, const DistanceTable::Spec &later_value_spec)
        : match_coder(lz),
          hit_zone_start(match_coder.zone_size()),
          rank_table({.config = rank_table_config, .min_value = 0, .max_value = (uint64_t{1} << cache_bits) - 1}),
          value_zone_start(hit_zone_start + rank_table.bucket_count()),
          first_token_context(first_value_spec, value_zone_start),
          later_token_context(later_value_spec, value_zone_start) {
    }

    [[nodiscard]] auto &context_at(this auto &self, const size_t position) noexcept {
        return position == 0 ? self.first_token_context : self.later_token_context;
    }

    [[nodiscard]] std::optional<LZWindow::Match> match_cheaper_than_singles(const size_t position) const {
        return match_coder.match_cheaper_than_singles(position, context_at(position).model);
    }

    [[nodiscard]] SingleCoding cheapest_single_coding(const size_t position, const uint64_t value,
                                                      const std::optional<uint32_t> cache_rank) const {
        const auto &context = context_at(position);
        if (!cache_rank) {
            return {.uses_hit = false, .cost = context.value_table.cost(value, context.model, value_zone_start)};
        }
        const uint32_t hit_cost = rank_table.cost(*cache_rank, context.model, hit_zone_start);
        const auto value_cost = context.value_table.cost_if_below(value, context.model, value_zone_start, hit_cost);
        if (value_cost) {
            return {.uses_hit = false, .cost = *value_cost};
        }
        return {.uses_hit = true, .cost = hit_cost};
    }

    void encode_match(const size_t position, const LZWindow::Match match, BitWriter &out) {
        match_coder.encode(match, context_at(position).model, out);
    }

    void encode_hit(const size_t position, const uint32_t cache_rank, BitWriter &out) {
        rank_table.encode(cache_rank, context_at(position).model, out, hit_zone_start);
    }

    void encode_value(const size_t position, const uint64_t value, BitWriter &out) {
        auto &context = context_at(position);
        context.value_table.encode(value, context.model, out, value_zone_start);
    }

    void encode_end(const size_t position, BitWriter &out) {
        auto &context = context_at(position);
        context.model.encode(context.end_symbol, out);
    }

    [[nodiscard]] Symbol decode_symbol(const size_t position, BitReader &in) {
        auto &context = context_at(position);
        const uint32_t symbol = context.model.decode(in);
        if (symbol == context.end_symbol) {
            return {.kind = Symbol::Kind::End, .bucket = 0};
        }
        if (symbol < hit_zone_start) {
            return {.kind = Symbol::Kind::Match, .bucket = symbol};
        }
        if (symbol < value_zone_start) {
            return {.kind = Symbol::Kind::Hit, .bucket = symbol - hit_zone_start};
        }
        return {.kind = Symbol::Kind::Value, .bucket = symbol - value_zone_start};
    }

    [[nodiscard]] uint64_t read_cache_rank_in_bucket(const uint32_t bucket, BitReader &in) const {
        return rank_table.read_value_in_bucket(bucket, in);
    }

    [[nodiscard]] uint64_t read_value_in_bucket(const size_t position, const uint32_t bucket, BitReader &in) const {
        return context_at(position).value_table.read_value_in_bucket(bucket, in);
    }
};
