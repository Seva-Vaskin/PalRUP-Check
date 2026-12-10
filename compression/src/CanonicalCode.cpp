#include "CanonicalCode.hpp"

#include <algorithm>
#include <functional>

#include "error.hpp"

namespace {
    constexpr uint32_t kMaxCountedTreeDepth = 63;

    /// insertion sort, as the order changes little between blocks; std::sort once it has moved too many keys
    void sort_descending(const std::span<uint64_t> keys) {
        const size_t move_budget = 8 * keys.size() + 64;
        size_t moves = 0;
        for (size_t sorted_count = 1; sorted_count < keys.size(); ++sorted_count) {
            const uint64_t key = keys[sorted_count];
            size_t position = sorted_count;
            while (position > 0 && keys[position - 1] < key) {
                keys[position] = keys[position - 1];
                --position;
            }
            keys[position] = key;
            moves += sorted_count - position;
            if (moves > move_budget) {
                std::ranges::sort(keys, std::ranges::greater());
                return;
            }
        }
    }

    // Moffat and Katajainen, "In-Place Calculation of Minimum-Redundancy Codes" (1995): three passes over one array

    /// tree[0, n) = ascending leaf weights -> tree[k] = parent of internal node k < n - 1
    void link_internal_nodes(const std::span<uint64_t> tree, const size_t leaf_count) noexcept {
        tree[0] += tree[1];
        /// the next internal node and the next leaf without a parent
        size_t next_internal = 0;
        size_t next_leaf = 2;
        for (size_t node = 1; node < leaf_count - 1; ++node) {
            uint64_t weight = 0;
            for (int child = 0; child < 2; ++child) {
                const bool internal_is_lighter =
                        next_leaf == leaf_count || (next_internal < node && tree[next_internal] < tree[next_leaf]);
                if (internal_is_lighter) {
                    weight += tree[next_internal];
                    tree[next_internal++] = node;
                } else {
                    weight += tree[next_leaf++];
                }
            }
            tree[node] = weight;
        }
    }

    /// tree[k] = parent of internal node k -> tree[k] = depth of internal node k; the last one is the root
    void parents_to_depths(const std::span<uint64_t> tree, const size_t internal_count) noexcept {
        tree[internal_count - 1] = 0;
        for (size_t node = internal_count - 1; node-- > 0;) {
            tree[node] = tree[tree[node]] + 1;
        }
    }

    /// leaf_count_by_depth[d] += leaves at depth d, the deeper ones at the last d; returns the deepest leaf depth
    [[nodiscard]] uint32_t count_leaves_by_depth(const std::span<const uint64_t> tree, const size_t internal_count,
                                                 const std::span<uint32_t> leaf_count_by_depth) noexcept {
        size_t unvisited_internal_count = internal_count;
        uint64_t nodes_at_depth = 1;
        uint32_t depth = 0;
        while (nodes_at_depth > 0) {
            uint64_t internal_at_depth = 0;
            while (unvisited_internal_count > 0 && tree[unvisited_internal_count - 1] == depth) {
                ++internal_at_depth;
                --unvisited_internal_count;
            }
            const size_t counted_depth = std::min<size_t>(depth, leaf_count_by_depth.size() - 1);
            leaf_count_by_depth[counted_depth] += static_cast<uint32_t>(nodes_at_depth - internal_at_depth);
            nodes_at_depth = 2 * internal_at_depth;
            ++depth;
        }
        return depth - 1;
    }

    /// codewords longer than max_length are cut to it, then shorter ones lengthened until the Kraft sum is 1 again
    void limit_code_lengths(const std::span<uint32_t> codeword_count_by_length, const uint32_t max_length) noexcept {
        for (size_t length = max_length + 1; length < codeword_count_by_length.size(); ++length) {
            codeword_count_by_length[max_length] += codeword_count_by_length[length];
            codeword_count_by_length[length] = 0;
        }
        /// kraft_sum = sum of codeword_count_by_length[l] * 2^(max_length - l)
        uint64_t kraft_sum = 0;
        for (uint32_t length = 1; length <= max_length; ++length) {
            kraft_sum += uint64_t{codeword_count_by_length[length]} << (max_length - length);
        }
        /// a step drops a codeword of max_length and splits the longest shorter one in two: kraft_sum - 1
        while (kraft_sum != uint64_t{1} << max_length) {
            --codeword_count_by_length[max_length];
            for (uint32_t length = max_length - 1; length > 0; --length) {
                if (codeword_count_by_length[length] != 0) {
                    --codeword_count_by_length[length];
                    codeword_count_by_length[length + 1] += 2;
                    break;
                }
            }
            --kraft_sum;
        }
    }
}

CanonicalCode::CanonicalCode(const uint32_t max_length) noexcept : max_length_(max_length) {
}

void CanonicalCode::build(const std::span<uint32_t> symbols, const std::span<const uint32_t> counts) {
    /// (count << 32) | symbol: the keys order the symbols by count, then by symbol
    scratch_sort_keys_.resize(symbols.size());
    std::ranges::transform(symbols, scratch_sort_keys_.begin(), [counts](const uint32_t symbol) {
        return (uint64_t{counts[symbol]} << 32) | symbol;
    });
    sort_descending(scratch_sort_keys_);
    std::ranges::transform(scratch_sort_keys_, symbols.begin(), [](const uint64_t key) {
        return static_cast<uint32_t>(key);
    });

    const size_t symbol_count = symbols.size();
    std::array<uint32_t, kMaxCountedTreeDepth + 1> codeword_count_by_length = {};
    if (symbol_count == 1) {
        codeword_count_by_length[0] = 1;
    } else {
        scratch_tree_.resize(symbol_count);
        for (size_t leaf = 0; leaf < symbol_count; ++leaf) {
            scratch_tree_[leaf] = counts[symbols[symbol_count - 1 - leaf]];
        }
        link_internal_nodes(scratch_tree_, symbol_count);
        parents_to_depths(scratch_tree_, symbol_count - 1);
        const uint32_t deepest = count_leaves_by_depth(scratch_tree_, symbol_count - 1, codeword_count_by_length);
        if (deepest > max_length_) {
            limit_code_lengths(codeword_count_by_length, max_length_);
        }
    }

    /// canonical: each length starts one bit longer right after the last codeword of the previous length
    coded_symbols_.resize(symbol_count);
    uint32_t first_bits = 0;
    uint32_t first_index = 0;
    for (uint32_t length = 0; length <= max_length_; ++length) {
        const uint32_t count = codeword_count_by_length[length];
        codewords_of_length_[length] = {.first_bits = first_bits, .count = count, .first_index = first_index};
        for (uint32_t rank_in_length = 0; rank_in_length < count; ++rank_in_length) {
            const uint32_t index = first_index + rank_in_length;
            coded_symbols_[index] = {
                .symbol = symbols[index], .codeword = {.bits = first_bits + rank_in_length, .length = length}
            };
        }
        first_bits = (first_bits + count) << 1;
        first_index += count;
    }
}

CanonicalCode::CodedSymbol CanonicalCode::decode_longer_than(const uint64_t next_bits,
                                                             const uint32_t length) const noexcept {
    if (coded_symbols_.size() == 1) {
        return coded_symbols_[0];
    }
    for (uint32_t codeword_length = length + 1; codeword_length <= max_length_; ++codeword_length) {
        const CodewordsOfLength &of_length = codewords_of_length_[codeword_length];
        const auto prefix = static_cast<uint32_t>(next_bits >> (64 - codeword_length));
        /// wraps around below the first codeword
        const uint32_t rank_in_length = prefix - of_length.first_bits;
        if (rank_in_length < of_length.count) {
            return coded_symbols_[of_length.first_index + rank_in_length];
        }
    }
    invariant_violation("a complete code has a codeword at the start of any bits");
}
