#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "CountingBitset.hpp"

class RecencyRanking {
public:
    explicit RecencyRanking(uint32_t slot_count);

    void make_most_recent(uint32_t slot);

    /// the slot at rank becomes the most recent; returns that slot
    [[nodiscard]] uint32_t make_most_recent_at_rank(uint32_t rank);

    void remove(uint32_t slot);

    [[nodiscard]] uint32_t rank_of(uint32_t slot) const;

    [[nodiscard]] uint32_t slot_at_rank(uint32_t rank) const;

    [[nodiscard]] uint32_t least_recent_slot();

    [[nodiscard]] uint32_t size() const noexcept { return stamp_order_.size(); }

private:
    /// The order kept as stamps: a slot made most recent gets the next stamp, rank = number of newer stamps.
    class StampOrder {
    public:
        explicit StampOrder(uint32_t slot_count);

        void make_most_recent(uint32_t slot);

        void remove(uint32_t slot);

        [[nodiscard]] uint32_t rank_of(uint32_t slot) const;

        [[nodiscard]] uint32_t slot_at_rank(uint32_t rank) const;

        [[nodiscard]] uint32_t least_recent_slot();

        [[nodiscard]] uint32_t size() const noexcept { return size_; }

    private:
        static constexpr uint32_t kNoStamp = 0;

        uint32_t stamp_limit_;
        std::vector<uint32_t> stamp_of_slot_;
        std::vector<uint32_t> slot_of_stamp_;
        CountingBitset used_stamps_;
        uint32_t next_stamp_ = 1;
        uint32_t oldest_stamp_ = 1;
        uint32_t size_ = 0;

        void renumber_stamps();
    };

    static constexpr uint32_t kMaxDeferredMoves = 8;

    StampOrder stamp_order_;
    /// deferred move m took the slot deferred_slots_[m] from rank deferred_ranks_[m] to rank 0; oldest first
    std::array<uint32_t, kMaxDeferredMoves> deferred_slots_ = {};
    std::array<uint32_t, kMaxDeferredMoves> deferred_ranks_ = {};
    uint32_t deferred_move_count_ = 0;

    void apply_deferred_moves();

    void move_deferred_slots_to_front();

    /// the deferred moves after the newest one of slot; all of them if slot has none
    [[nodiscard]] uint32_t first_move_after_last_move_of(uint32_t slot) const;
};

class KeySlotMap {
public:
    explicit KeySlotMap(uint32_t capacity);

    [[nodiscard]] std::optional<uint32_t> find(uint64_t key) const;

    [[nodiscard]] uint64_t key_of(uint32_t slot) const noexcept;

    void insert(uint64_t key, uint32_t slot);

    void erase(uint64_t key);

private:
    static constexpr uint32_t kEmpty = UINT32_MAX;
    static constexpr uint64_t kSizePerCapacity = 4;
    static constexpr uint64_t kFibonacciHashMultiplier = 0x9E3779B97F4A7C15;

    /// the key itself is in key_of_slot_, so that the table stays small
    struct Entry {
        uint32_t hash_high = 0;
        uint32_t slot = kEmpty;
    };

    std::vector<uint64_t> key_of_slot_;
    std::vector<Entry> entries_;
    uint64_t mask_;
    uint32_t shift_;

    [[nodiscard]] static uint64_t hash_of(const uint64_t key) noexcept { return key * kFibonacciHashMultiplier; }

    [[nodiscard]] uint64_t home_of(const Entry &entry) const noexcept;

    [[nodiscard]] uint64_t next(uint64_t position) const noexcept;

    [[nodiscard]] uint64_t distance(uint64_t from, uint64_t to) const noexcept;

    [[nodiscard]] uint64_t probe(uint64_t key) const;
};

class RecencyCache {
public:
    static constexpr uint8_t MIN_CACHE_BITS = 1;
    static constexpr uint8_t MAX_CACHE_BITS = 24;

    explicit RecencyCache(uint8_t cache_bits);

    [[nodiscard]] bool contains(uint64_t key) const;

    [[nodiscard]] std::optional<uint32_t> rank_of(uint64_t key) const;

    [[nodiscard]] uint64_t key_at_rank(uint32_t rank) const;

    static constexpr uint32_t kNotCached = UINT32_MAX;

    /// slots[i] = slot of keys[i], kNotCached if it is not cached
    void find_slots(std::span<const uint64_t> keys, std::vector<uint32_t> &slots) const;

    /// the rank of the key in slot; then it is the most recent
    [[nodiscard]] uint32_t rank_then_make_most_recent_at_slot(uint32_t slot);

    [[nodiscard]] uint64_t make_most_recent_at_rank(uint32_t rank);

    [[nodiscard]] bool make_most_recent_if_cached(uint64_t key);

    void insert(uint64_t key);

    void remove(uint64_t key);

    [[nodiscard]] uint32_t size() const noexcept { return ranking_.size(); }

    [[nodiscard]] uint32_t capacity() const noexcept { return capacity_; }

private:
    uint32_t capacity_;
    RecencyRanking ranking_;
    KeySlotMap key_slot_map_;
    std::vector<uint32_t> free_slots_;

    [[nodiscard]] static uint32_t capacity_for(uint8_t cache_bits);

    void evict_least_recent();
};
