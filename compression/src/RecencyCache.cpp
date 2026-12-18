#include "RecencyCache.hpp"

#include <algorithm>
#include <bit>

#include "error.hpp"

RecencyRanking::StampOrder::StampOrder(const uint32_t slot_count)
    : stamp_limit_(2 * std::max<uint32_t>(slot_count, 1)),
      stamp_of_slot_(slot_count, kNoStamp),
      slot_of_stamp_(stamp_limit_ + 1, 0),
      used_stamps_(stamp_limit_) {
}

void RecencyRanking::StampOrder::make_most_recent(const uint32_t slot) {
    if (next_stamp_ > stamp_limit_) {
        renumber_stamps();
    }
    const uint32_t old_stamp = stamp_of_slot_[slot];
    const uint32_t new_stamp = next_stamp_++;
    stamp_of_slot_[slot] = new_stamp;
    slot_of_stamp_[new_stamp] = slot;
    if (old_stamp == kNoStamp) {
        used_stamps_.insert(new_stamp);
        ++size_;
    } else {
        used_stamps_.move(old_stamp, new_stamp);
    }
}

void RecencyRanking::StampOrder::remove(const uint32_t slot) {
    const uint32_t stamp = stamp_of_slot_[slot];
    if (stamp == kNoStamp) {
        return;
    }
    used_stamps_.erase(stamp);
    stamp_of_slot_[slot] = kNoStamp;
    --size_;
}

uint32_t RecencyRanking::StampOrder::rank_of(const uint32_t slot) const {
    const uint32_t stamp = stamp_of_slot_[slot];
    CHECK(stamp != kNoStamp);
    const uint32_t this_and_older = used_stamps_.count_up_to(stamp);
    return size_ - this_and_older;
}

uint32_t RecencyRanking::StampOrder::slot_at_rank(const uint32_t rank) const {
    CHECK(rank < size_);
    const uint32_t older = size_ - 1 - rank;
    return slot_of_stamp_[used_stamps_.element_at(older)];
}

uint32_t RecencyRanking::StampOrder::least_recent_slot() {
    CHECK(size_ > 0);
    while (!used_stamps_.contains(oldest_stamp_)) {
        ++oldest_stamp_;
    }
    return slot_of_stamp_[oldest_stamp_];
}

void RecencyRanking::StampOrder::renumber_stamps() {
    uint32_t new_stamp = 0;
    const std::vector<uint64_t> &words = used_stamps_.words();
    for (uint32_t w = 0; w < words.size(); ++w) {
        for (uint64_t word = words[w]; word != 0; word &= word - 1) {
            const uint32_t old_stamp = w * CountingBitset::kWordBits + static_cast<uint32_t>(std::countr_zero(word));
            const uint32_t slot = slot_of_stamp_[old_stamp];
            ++new_stamp;
            slot_of_stamp_[new_stamp] = slot;
            stamp_of_slot_[slot] = new_stamp;
        }
    }
    CHECK(new_stamp == size_);
    used_stamps_.clear();
    used_stamps_.insert_interval(1, size_);
    next_stamp_ = size_ + 1;
    oldest_stamp_ = 1;
}

RecencyRanking::RecencyRanking(const uint32_t slot_count) : stamp_order_(slot_count) {
}

void RecencyRanking::make_most_recent(const uint32_t slot) {
    apply_deferred_moves();
    stamp_order_.make_most_recent(slot);
}

uint32_t RecencyRanking::make_most_recent_at_rank(const uint32_t rank) {
    const uint32_t slot = slot_at_rank(rank);
    deferred_slots_[deferred_move_count_] = slot;
    deferred_ranks_[deferred_move_count_] = rank;
    ++deferred_move_count_;
    if (deferred_move_count_ == kMaxDeferredMoves) {
        apply_deferred_moves();
    }
    return slot;
}

void RecencyRanking::remove(const uint32_t slot) {
    apply_deferred_moves();
    stamp_order_.remove(slot);
}

uint32_t RecencyRanking::rank_of(const uint32_t slot) const {
    const uint32_t first_move = first_move_after_last_move_of(slot);
    uint32_t rank = first_move == 0 ? stamp_order_.rank_of(slot) : 0;
    /// a move adds 1 to the ranks below the rank it took its slot from
    for (uint32_t move = first_move; move < deferred_move_count_; ++move) {
        rank += rank < deferred_ranks_[move] ? 1 : 0;
    }
    return rank;
}

uint32_t RecencyRanking::slot_at_rank(uint32_t rank) const {
    CHECK(rank < size());
    /// undoing a move takes 1 from the ranks up to the rank it took its slot from
    for (uint32_t move = deferred_move_count_; move-- > 0;) {
        if (rank == 0) {
            return deferred_slots_[move];
        }
        rank -= rank <= deferred_ranks_[move] ? 1 : 0;
    }
    return stamp_order_.slot_at_rank(rank);
}

uint32_t RecencyRanking::least_recent_slot() {
    apply_deferred_moves();
    return stamp_order_.least_recent_slot();
}

void RecencyRanking::apply_deferred_moves() {
    if (deferred_move_count_ != 0) [[unlikely]] {
        move_deferred_slots_to_front();
    }
}

void RecencyRanking::move_deferred_slots_to_front() {
    for (uint32_t move = 0; move < deferred_move_count_; ++move) {
        stamp_order_.make_most_recent(deferred_slots_[move]);
    }
    deferred_move_count_ = 0;
}

uint32_t RecencyRanking::first_move_after_last_move_of(const uint32_t slot) const {
    uint32_t first_move = deferred_move_count_;
    while (first_move > 0 && deferred_slots_[first_move - 1] != slot) {
        --first_move;
    }
    return first_move;
}

KeySlotMap::KeySlotMap(const uint32_t capacity)
    : key_of_slot_(capacity, 0),
      entries_(std::bit_ceil(kSizePerCapacity * std::max<uint32_t>(capacity, 1))),
      mask_(entries_.size() - 1),
      shift_(64 - static_cast<uint32_t>(std::countr_zero(entries_.size()))) {
    CHECK(shift_ >= 32);
}

uint64_t KeySlotMap::home_of(const Entry &entry) const noexcept {
    return entry.hash_high >> (shift_ - 32);
}

uint64_t KeySlotMap::next(uint64_t position) const noexcept { return (position + 1) & mask_; }

uint64_t KeySlotMap::distance(uint64_t from, uint64_t to) const noexcept { return (to - from) & mask_; }

uint64_t KeySlotMap::probe(const uint64_t key) const {
    const uint64_t hash = hash_of(key);
    const auto hash_high = static_cast<uint32_t>(hash >> 32);
    for (uint64_t position = hash >> shift_;; position = next(position)) {
        const Entry &entry = entries_[position];
        if (entry.slot == kEmpty || (entry.hash_high == hash_high && key_of_slot_[entry.slot] == key)) {
            return position;
        }
    }
}

std::optional<uint32_t> KeySlotMap::find(const uint64_t key) const {
    const Entry &entry = entries_[probe(key)];
    if (entry.slot == kEmpty) {
        return std::nullopt;
    }
    return entry.slot;
}

uint64_t KeySlotMap::key_of(const uint32_t slot) const noexcept { return key_of_slot_[slot]; }

void KeySlotMap::insert(const uint64_t key, const uint32_t slot) {
    const uint64_t position = probe(key);
    CHECK(entries_[position].slot == kEmpty);
    key_of_slot_[slot] = key;
    entries_[position] = Entry{.hash_high = static_cast<uint32_t>(hash_of(key) >> 32), .slot = slot};
}

void KeySlotMap::erase(const uint64_t key) {
    uint64_t hole = probe(key);
    CHECK(entries_[hole].slot != kEmpty);
    for (uint64_t position = next(hole); entries_[position].slot != kEmpty; position = next(position)) {
        const uint64_t home = home_of(entries_[position]);
        if (distance(home, position) >= distance(hole, position)) {
            entries_[hole] = entries_[position];
            hole = position;
        }
    }
    entries_[hole].slot = kEmpty;
}

uint32_t RecencyCache::capacity_for(const uint8_t cache_bits) {
    CHECK(MIN_CACHE_BITS <= cache_bits && cache_bits <= MAX_CACHE_BITS);
    return uint32_t{1} << cache_bits;
}

RecencyCache::RecencyCache(const uint8_t cache_bits)
    : capacity_(capacity_for(cache_bits)),
      ranking_(capacity_),
      key_slot_map_(capacity_) {
    free_slots_.reserve(capacity_);
    for (uint32_t slot = capacity_; slot-- > 0;) {
        free_slots_.push_back(slot);
    }
}

bool RecencyCache::contains(const uint64_t key) const {
    return key_slot_map_.find(key).has_value();
}

std::optional<uint32_t> RecencyCache::rank_of(const uint64_t key) const {
    const auto slot = key_slot_map_.find(key);
    if (!slot) {
        return std::nullopt;
    }
    return ranking_.rank_of(*slot);
}

uint64_t RecencyCache::key_at_rank(const uint32_t rank) const {
    return key_slot_map_.key_of(ranking_.slot_at_rank(rank));
}

void RecencyCache::find_slots(const std::span<const uint64_t> keys, std::vector<uint32_t> &slots) const {
    slots.resize(keys.size());
    for (size_t index = 0; index < keys.size(); ++index) {
        slots[index] = key_slot_map_.find(keys[index]).value_or(kNotCached);
    }
}

uint32_t RecencyCache::rank_then_make_most_recent_at_slot(const uint32_t slot) {
    const uint32_t rank = ranking_.rank_of(slot);
    ranking_.make_most_recent(slot);
    return rank;
}

uint64_t RecencyCache::make_most_recent_at_rank(const uint32_t rank) {
    return key_slot_map_.key_of(ranking_.make_most_recent_at_rank(rank));
}

bool RecencyCache::make_most_recent_if_cached(const uint64_t key) {
    const auto slot = key_slot_map_.find(key);
    if (!slot) {
        return false;
    }
    ranking_.make_most_recent(*slot);
    return true;
}

void RecencyCache::insert(const uint64_t key) {
    if (contains(key)) {
        return;
    }
    if (free_slots_.empty()) {
        evict_least_recent();
    }
    const uint32_t slot = free_slots_.back();
    free_slots_.pop_back();
    key_slot_map_.insert(key, slot);
    ranking_.make_most_recent(slot);
}

void RecencyCache::remove(const uint64_t key) {
    const auto slot = key_slot_map_.find(key);
    if (!slot) {
        return;
    }
    ranking_.remove(*slot);
    free_slots_.push_back(*slot);
    key_slot_map_.erase(key);
}

void RecencyCache::evict_least_recent() {
    const uint32_t slot = ranking_.least_recent_slot();
    key_slot_map_.erase(key_slot_map_.key_of(slot));
    ranking_.remove(slot);
    free_slots_.push_back(slot);
}
