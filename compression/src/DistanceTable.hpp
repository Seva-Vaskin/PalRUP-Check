#pragma once
#include <optional>
#include <vector>

#include "HuffmanCoder.hpp"

class DistanceTable {
public:
    struct Config {
        uint64_t exact_until;
        uint32_t groups_per_level;

        static constexpr uint64_t kMaxExactUntil = uint64_t{1} << 21;
        static constexpr uint32_t kMaxGroupsPerLevel = 4096;

        [[nodiscard]] bool valid() const noexcept;

        void fields(this auto &self, auto &&f) {
            f(self.exact_until);
            f(self.groups_per_level);
        }
    };

    struct Spec {
        Config config;
        uint64_t min_value;
        uint64_t max_value;
    };

    struct Bucket {
        uint64_t start;
        uint32_t extra_bits;
    };

    explicit DistanceTable(const Spec &spec);

    [[nodiscard]] uint64_t min_value() const noexcept;

    [[nodiscard]] uint64_t max_value() const noexcept;

    [[nodiscard]] uint32_t bucket_count() const noexcept;

    [[nodiscard]] uint32_t escape_bucket() const noexcept;

    [[nodiscard]] uint32_t bucket_of(uint64_t value) const noexcept;

    void encode(uint64_t value, HuffmanEncoder& coder, BitWriter &out, uint32_t offset = 0) const;

    [[nodiscard]] uint32_t cost(uint64_t value, const HuffmanEncoder &coder, uint32_t offset = 0) const noexcept;

    [[nodiscard]] std::optional<uint32_t> cost_if_below(uint64_t value, const HuffmanEncoder &coder, uint32_t offset,
                                                        uint32_t limit) const noexcept;

    uint64_t decode(HuffmanDecoder& coder, BitReader &in) const;

    [[nodiscard]] uint64_t read_value_in_bucket(uint32_t bucket, BitReader &in) const;

private:
    [[nodiscard]] uint32_t extra_bits(uint32_t bucket, uint64_t value) const noexcept;

    void write_value_in_bucket(uint32_t bucket, uint64_t value, BitWriter &out) const;

    std::vector<Bucket> buckets_;
    uint64_t log_start_;
    uint32_t exact_count_;
    uint32_t group_shift_;
    uint64_t min_value_;
    uint64_t max_value_;
};
