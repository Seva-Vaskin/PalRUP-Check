#pragma once

#include <cstdint>
#include <vector>

class FenwickTree {
public:
    struct IndexWithSumBefore {
        uint32_t index;
        uint32_t sum_before;
    };

    explicit FenwickTree(uint32_t size);

    void add(uint32_t index, int32_t delta);

    void move_one(uint32_t from, uint32_t to);

    void clear();

    [[nodiscard]] uint32_t sum_of_first(uint32_t count) const;

    [[nodiscard]] IndexWithSumBefore first_index_reaching_sum(uint32_t sum) const;

private:
    /// the value of the nodes past size_, larger than any sum, so first_index_reaching_sum never goes into them
    static constexpr int32_t kPastTheEnd = INT32_MAX;

    uint32_t size_;
    /// nodes 1..size_, then kPastTheEnd up to the largest node first_index_reaching_sum may read
    std::vector<int32_t> tree_;
};
