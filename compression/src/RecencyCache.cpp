#include "RecencyCache.hpp"

#include <algorithm>
#include <bit>

#include "error.hpp"

RecencyRanking::RecencyRanking(const uint32_t slot_count)
    : stamp_limit_(2 * std::max<uint32_t>(slot_count, 1)),
      stamp_of_slot_(slot_count, kNoStamp),
      slot_of_stamp_(stamp_limit_ + 1, 0),
      used_stamps_(stamp_limit_) {
}

void RecencyRanking::make_most_recent(const uint32_t slot) {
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

void RecencyRanking::remove(const uint32_t slot) {
    const uint32_t stamp = stamp_of_slot_[slot];
    if (stamp == kNoStamp) {
        return;
    }
    used_stamps_.erase(stamp);
    stamp_of_slot_[slot] = kNoStamp;
    --size_;
}

uint32_t RecencyRanking::rank_of(const uint32_t slot) const {
    const uint32_t stamp = stamp_of_slot_[slot];
    CHECK(stamp != kNoStamp);
    const uint32_t this_and_older = used_stamps_.count_up_to(stamp);
    return size_ - this_and_older;
}

uint32_t RecencyRanking::slot_at_rank(const uint32_t rank) const {
    CHECK(rank < size_);
    const uint32_t older = size_ - 1 - rank;
    return slot_of_stamp_[used_stamps_.element_at(older)];
}

uint32_t RecencyRanking::least_recent_slot() {
    CHECK(size_ > 0);
    while (!used_stamps_.contains(oldest_stamp_)) {
        ++oldest_stamp_;
    }
    return slot_of_stamp_[oldest_stamp_];
}

void RecencyRanking::renumber_stamps() {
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

KeySlotMap::KeySlotMap(const uint32_t capacity)
    : entries_(std::bit_ceil(kSizePerCapacity * std::max<uint32_t>(capacity, 1))),
      mask_(entries_.size() - 1),
      shift_(64 - static_cast<uint32_t>(std::countr_zero(entries_.size()))) {
}

uint64_t KeySlotMap::home_of(const uint64_t key) const noexcept {
    return (key * kFibonacciHashMultiplier) >> shift_;
}

uint64_t KeySlotMap::next(uint64_t position) const noexcept { return (position + 1) & mask_; }

uint64_t KeySlotMap::distance(uint64_t from, uint64_t to) const noexcept { return (to - from) & mask_; }

uint64_t KeySlotMap::probe(const uint64_t key) const {
    uint64_t position = home_of(key);
    while (entries_[position].slot != kEmpty && entries_[position].key != key) {
        position = next(position);
    }
    return position;
}

std::optional<uint32_t> KeySlotMap::find(const uint64_t key) const {
    const Entry &entry = entries_[probe(key)];
    if (entry.slot == kEmpty) {
        return std::nullopt;
    }
    return entry.slot;
}

void KeySlotMap::insert(const uint64_t key, const uint32_t slot) {
    const uint64_t position = probe(key);
    CHECK(entries_[position].slot == kEmpty);
    entries_[position] = Entry{.key = key, .slot = slot};
}

void KeySlotMap::erase(const uint64_t key) {
    uint64_t hole = probe(key);
    CHECK(entries_[hole].slot != kEmpty);
    for (uint64_t position = next(hole); entries_[position].slot != kEmpty; position = next(position)) {
        const uint64_t home = home_of(entries_[position].key);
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
      key_of_slot_(capacity_, 0),
      slot_of_key_(capacity_) {
    free_slots_.reserve(capacity_);
    for (uint32_t slot = capacity_; slot-- > 0;) {
        free_slots_.push_back(slot);
    }
}

bool RecencyCache::contains(const uint64_t key) const {
    return slot_of_key_.find(key).has_value();
}

std::optional<uint32_t> RecencyCache::rank_of(const uint64_t key) const {
    const auto slot = slot_of_key_.find(key);
    if (!slot) {
        return std::nullopt;
    }
    return ranking_.rank_of(*slot);
}

uint64_t RecencyCache::key_at_rank(const uint32_t rank) const {
    return key_of_slot_[ranking_.slot_at_rank(rank)];
}

std::optional<uint32_t> RecencyCache::rank_then_make_most_recent(const uint64_t key) {
    const auto slot = slot_of_key_.find(key);
    if (!slot) {
        return std::nullopt;
    }
    const uint32_t rank = ranking_.rank_of(*slot);
    ranking_.make_most_recent(*slot);
    return rank;
}

uint64_t RecencyCache::make_most_recent_at_rank(const uint32_t rank) {
    const uint32_t slot = ranking_.slot_at_rank(rank);
    ranking_.make_most_recent(slot);
    return key_of_slot_[slot];
}

bool RecencyCache::make_most_recent_if_cached(const uint64_t key) {
    const auto slot = slot_of_key_.find(key);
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
    key_of_slot_[slot] = key;
    slot_of_key_.insert(key, slot);
    ranking_.make_most_recent(slot);
}

void RecencyCache::remove(const uint64_t key) {
    const auto slot = slot_of_key_.find(key);
    if (!slot) {
        return;
    }
    ranking_.remove(*slot);
    free_slots_.push_back(*slot);
    slot_of_key_.erase(key);
}

void RecencyCache::evict_least_recent() {
    const uint32_t slot = ranking_.least_recent_slot();
    slot_of_key_.erase(key_of_slot_[slot]);
    ranking_.remove(slot);
    free_slots_.push_back(slot);
}
