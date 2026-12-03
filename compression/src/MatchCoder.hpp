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

    /// no match starts before this position, so single costs are needed only from here on
    [[nodiscard]] size_t first_matchable_position() const noexcept { return first_matchable_position_; }

    /// positions are set in list order from first_matchable_position on, each once
    void set_single_cost(const size_t position, const uint32_t cost) noexcept {
        DEBUG_CHECK(list_open_ && cost_before_is_set(position) && !cost_before_is_set(position + 1));
        single_cost_before_[position + 1] = single_cost_before_[position] + cost;
    }

    [[nodiscard]] std::optional<LZWindow::Match> match_cheaper_than_singles(const size_t position,
                                                                            const VitterEncoder &model) const {
        if (position < first_matchable_position_) {
            return std::nullopt;
        }
        DEBUG_CHECK(list_open_ && cost_before_is_set(tokens_.size()));
        return most_saving_match_at(position, model);
    }

    void encode(LZWindow::Match match, VitterEncoder &model, BitWriter &out);

    void end_list();

private:
    MatchState<VitterEncoder> state_;
    LZWindow window_;
    mutable std::vector<LZWindow::Match> scratch_candidates_;
    static constexpr uint64_t kCostNotSet = UINT64_MAX;

    bool list_open_ = false;
    std::span<const uint64_t> tokens_;
    size_t first_matchable_position_ = 0;
    /// single_cost_before_[k] = cost of tokens [0, k) coded as singles
    std::vector<uint64_t> single_cost_before_;

    [[nodiscard]] bool cost_before_is_set(const size_t position) const noexcept {
        return single_cost_before_[position] != kCostNotSet;
    }

    [[nodiscard]] std::optional<LZWindow::Match> most_saving_match_at(size_t position,
                                                                      const VitterEncoder &model) const;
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