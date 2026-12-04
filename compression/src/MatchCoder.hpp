#pragma once

#include <optional>
#include <span>
#include <vector>

#include "DistanceTable.hpp"
#include "error.hpp"
#include "LZ.hpp"
#include "Params.hpp"

template<typename VitterModel>
struct MatchState {
    DistanceTable length_table;
    DistanceTable distance_table;
    VitterModel distance_model;

    explicit MatchState(const LZParams &params)
        : length_table({params.length_table, LZWindow::MIN_MATCH, params.window.max_match}),
          distance_table({params.distance_table, 1, uint64_t{1} << params.window.window_log}),
          distance_model(distance_table.bucket_count()) {
    }

    [[nodiscard]] uint32_t zone_size() const noexcept { return length_table.bucket_count(); }
};

class MatchEncoder {
public:
    explicit MatchEncoder(const LZParams &params);

    [[nodiscard]] uint32_t zone_size() const noexcept { return state_.zone_size(); }

    void begin_list(std::span<const uint64_t> tokens);

    [[nodiscard]] std::optional<LZWindow::Match> longest_match_at(size_t position) const;

    void encode(LZWindow::Match match, VitterEncoder &model, BitWriter &out);

    void end_list();

private:
    MatchState<VitterEncoder> state_;
    LZWindow window_;
    mutable std::vector<LZWindow::Match> scratch_candidates_;

    bool list_open_ = false;
    std::span<const uint64_t> tokens_;
};

class MatchDecoder {
public:
    explicit MatchDecoder(const LZParams &params);

    [[nodiscard]] uint32_t zone_size() const noexcept { return state_.zone_size(); }

    void decode(uint32_t length_bucket, BitReader &in, std::vector<uint64_t> &out);

    void end_list(std::span<const uint64_t> tokens);

private:
    MatchState<VitterDecoder> state_;
    LZHistory history_;
};