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
    std::vector<int32_t> tree_;
};
