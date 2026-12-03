#include "CountingBitset.hpp"

#include <algorithm>
#include <array>
#include <bit>

#include "error.hpp"

namespace {
    constexpr uint64_t kLowBitOfEveryPair = 0x5555555555555555;
    constexpr uint64_t kLowPairOfEveryNibble = 0x3333333333333333;
    constexpr uint64_t kLowNibbleOfEveryByte = 0x0F0F0F0F0F0F0F0F;
    constexpr uint64_t kLowBitOfEveryByte = 0x0101010101010101;
    constexpr uint64_t kHighBitOfEveryByte = 0x8080808080808080;

    /// [b][j] = position of j-th set bit of byte b
    constexpr auto kPositionsOfSetBits = [] {
        std::array<std::array<uint8_t, 8>, 256> positions{};
        for (uint32_t byte = 0; byte < 256; ++byte) {
            uint32_t index = 0;
            for (uint8_t bit = 0; bit < 8; ++bit) {
                if ((byte >> bit) & 1) {
                    positions[byte][index++] = bit;
                }
            }
        }
        return positions;
    }();

    [[nodiscard]] uint32_t word_of(const uint32_t x) noexcept {
        return x / CountingBitset::kWordBits;
    }

    [[nodiscard]] uint32_t bit_index_of(const uint32_t x) noexcept {
        return x % CountingBitset::kWordBits;
    }

    [[nodiscard]] uint64_t bit_of(const uint32_t x) noexcept {
        return uint64_t{1} << bit_index_of(x);
    }

    [[nodiscard]] uint64_t bits_from(const uint32_t bit_index) noexcept {
        return ~uint64_t{0} << bit_index;
    }

    [[nodiscard]] uint64_t bits_up_to(const uint32_t bit_index) noexcept {
        return ~uint64_t{0} >> (CountingBitset::kWordBits - 1 - bit_index);
    }

    [[nodiscard]] uint32_t byte_at(const uint64_t x, const uint32_t byte) noexcept {
        return static_cast<uint32_t>((x >> (8 * byte)) & 0xFF);
    }

    /// byte i = popcount(byte i of word)
    [[nodiscard]] uint64_t set_bits_per_byte(const uint64_t word) noexcept {
        const uint64_t per_pair = word - ((word >> 1) & kLowBitOfEveryPair);
        const uint64_t per_nibble = (per_pair & kLowPairOfEveryNibble) + ((per_pair >> 2) & kLowPairOfEveryNibble);
        return (per_nibble + (per_nibble >> 4)) & kLowNibbleOfEveryByte;
    }

    /// number of bytes i with running_counts[i] <= index
    [[nodiscard]] uint32_t byte_holding_set_bit(const uint64_t running_counts, const uint32_t index) noexcept {
        const uint64_t index_in_each_byte = index * kLowBitOfEveryByte;
        const uint64_t index_minus_running_count = (index_in_each_byte | kHighBitOfEveryByte) - running_counts;
        const uint64_t bytes_before = index_minus_running_count & kHighBitOfEveryByte;
        return static_cast<uint32_t>(std::popcount(bytes_before));
    }

    /// position of index-th set bit of word
    [[nodiscard]] uint32_t position_of_set_bit(const uint64_t word, const uint32_t index) noexcept {
        const uint64_t running_counts = set_bits_per_byte(word) * kLowBitOfEveryByte;
        const uint64_t counts_before_each_byte = running_counts << 8;
        const uint32_t byte = byte_holding_set_bit(running_counts, index);
        const uint32_t index_in_byte = index - byte_at(counts_before_each_byte, byte);
        return 8 * byte + kPositionsOfSetBits[byte_at(word, byte)][index_in_byte];
    }
}

CountingBitset::CountingBitset(const uint32_t limit)
    : words_(word_of(limit) + 1, 0),
      word_counts_(static_cast<uint32_t>(words_.size())) {
}

void CountingBitset::insert(const uint32_t x) {
    uint64_t &word = words_[word_of(x)];
    CHECK((word & bit_of(x)) == 0);
    word |= bit_of(x);
    word_counts_.add(word_of(x), +1);
}

void CountingBitset::erase(const uint32_t x) {
    uint64_t &word = words_[word_of(x)];
    CHECK((word & bit_of(x)) != 0);
    word &= ~bit_of(x);
    word_counts_.add(word_of(x), -1);
}

void CountingBitset::move(const uint32_t from, const uint32_t to) {
    CHECK(contains(from) && !contains(to));
    words_[word_of(from)] &= ~bit_of(from);
    words_[word_of(to)] |= bit_of(to);
    word_counts_.move_one(word_of(from), word_of(to));
}

void CountingBitset::clear() {
    std::ranges::fill(words_, 0);
    word_counts_.clear();
}

void CountingBitset::insert_interval(const uint32_t first, const uint32_t last) {
    for (uint32_t w = word_of(first); w <= word_of(last); ++w) {
        const uint32_t low = bit_index_of(std::max(first, w * kWordBits));
        const uint32_t high = bit_index_of(std::min(last, w * kWordBits + kWordBits - 1));
        const uint64_t bits = bits_from(low) & bits_up_to(high);
        CHECK((words_[w] & bits) == 0);
        words_[w] |= bits;
        word_counts_.add(w, std::popcount(bits));
    }
}

bool CountingBitset::contains(const uint32_t x) const {
    return ((words_[word_of(x)] >> bit_index_of(x)) & 1) != 0;
}

uint32_t CountingBitset::count_up_to(const uint32_t x) const {
    const uint64_t members_in_word_up_to_x = words_[word_of(x)] & bits_up_to(bit_index_of(x));
    return word_counts_.sum_of_first(word_of(x)) + static_cast<uint32_t>(std::popcount(members_in_word_up_to_x));
}

uint32_t CountingBitset::element_at(const uint32_t index) const {
    const FenwickTree::IndexWithSumBefore word = word_counts_.first_index_reaching_sum(index + 1);
    CHECK(word.index < words_.size());
    return word.index * kWordBits + position_of_set_bit(words_[word.index], index - word.sum_before);
}

const std::vector<uint64_t> &CountingBitset::words() const {
    return words_;
}
