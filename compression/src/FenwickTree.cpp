#include "FenwickTree.hpp"

#include <algorithm>
#include <bit>

#include "error.hpp"

namespace {
    [[nodiscard]] uint32_t lowest_set_bit(const uint32_t x) noexcept {
        return x & (0u - x);
    }

    [[nodiscard]] uint32_t node_of(const uint32_t index) noexcept {
        return index + 1;
    }

    [[nodiscard]] uint32_t enclosing_node(const uint32_t node) noexcept {
        return node + lowest_set_bit(node);
    }

    [[nodiscard]] uint32_t preceding_node(const uint32_t node) noexcept {
        return node - lowest_set_bit(node);
    }
}

FenwickTree::FenwickTree(const uint32_t size)
    : size_(size),
      tree_(std::max<size_t>(size_t{size} + 1, size_t{2} * std::bit_floor(std::max<uint32_t>(size, 1))),
            kPastTheEnd) {
    std::fill_n(tree_.begin(), size_t{size} + 1, 0);
}

void FenwickTree::add(const uint32_t index, const int32_t delta) {
    const uint32_t size = size_;
    for (uint32_t node = node_of(index); node <= size; node = enclosing_node(node)) {
        tree_[node] += delta;
    }
}

void FenwickTree::move_one(const uint32_t from, const uint32_t to) {
    CHECK(from <= to);
    const uint32_t size = size_;
    for (uint32_t node = node_of(from); node < node_of(to); node = enclosing_node(node)) {
        --tree_[node];
    }
    for (uint32_t node = node_of(to); node <= size && preceding_node(node) >= node_of(from);
         node = enclosing_node(node)) {
        ++tree_[node];
    }
}

void FenwickTree::clear() {
    std::fill_n(tree_.begin(), size_t{size_} + 1, 0);
}

uint32_t FenwickTree::sum_of_first(const uint32_t count) const {
    int32_t sum = 0;
    for (uint32_t node = count; node > 0; node = preceding_node(node)) {
        sum += tree_[node];
    }
    return static_cast<uint32_t>(sum);
}

FenwickTree::IndexWithSumBefore FenwickTree::first_index_reaching_sum(const uint32_t sum) const {
    uint32_t index = 0;
    uint32_t remaining = sum;
    for (uint32_t step = std::bit_floor(size_); step > 0; step >>= 1) {
        const uint32_t node = index + step;
        const auto node_sum = static_cast<uint32_t>(tree_[node]);
        const bool descend_right = node_sum < remaining;
        index = descend_right ? node : index;
        remaining -= descend_right ? node_sum : 0;
    }
    return IndexWithSumBefore{.index = index, .sum_before = sum - remaining};
}
