#pragma once

#include <cstdint>
#include <vector>

#include "FenwickTree.hpp"

class CountingBitset {
public:
    static constexpr uint32_t kWordBits = 64;

    /// a[0..limit] = 0
    explicit CountingBitset(uint32_t limit);

    /// a[x]: 0 -> 1
    void insert(uint32_t x);

    /// a[x]: 1 -> 0
    void erase(uint32_t x);

    /// from < to; a[from]: 1 -> 0, a[to]: 0 -> 1
    void move(uint32_t from, uint32_t to);

    /// a = 0
    void clear();

    /// a[first..last]: 0 -> 1
    void insert_interval(uint32_t first, uint32_t last);

    /// a[x] == 1
    [[nodiscard]] bool contains(uint32_t x) const;

    /// a[0] + ... + a[x]
    [[nodiscard]] uint32_t count_up_to(uint32_t x) const;

    /// index-th x with a[x] == 1
    [[nodiscard]] uint32_t element_at(uint32_t index) const;

    [[nodiscard]] const std::vector<uint64_t> &words() const;

private:
    std::vector<uint64_t> words_;
    FenwickTree word_counts_;
};
