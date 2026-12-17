#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "BitReader.hpp"
#include "BitWriter.hpp"
#include "ByteReader.hpp"
#include "ByteWriter.hpp"

// After the Params header, a .vg file is a sequence of blocks:
//
//   tag_count       vbl   record tags in the block, the Eof tag included
//   record_bytes    vbl   size of the record section
//   hint_bytes      vbl   size of the hint section
//   record section        bit stream: tags, Add id jumps, literals, Import ids, Delete ids
//   hint section          bit stream: the hints of the block's Adds
//
// Each section is padded with zero bits to a whole byte. A block ends after a whole record,
// and the last block ends with the Eof tag. Hints are coded with state that only the hint
// section reads, so a reader that does not need hints skips the hint sections without decoding them.

/// Collects one block in memory, then writes it.
class BlockWriter {
public:
    explicit BlockWriter(ByteWriter &out) noexcept : out_(out) {
    }

    [[nodiscard]] BitWriter &records() noexcept { return records_; }

    [[nodiscard]] BitWriter &hints() noexcept { return hints_; }

    void count_tag() noexcept { ++tag_count_; }

    [[nodiscard]] bool is_full() const noexcept;

    void flush() noexcept;

private:
    static constexpr size_t kTargetBlockBytes = size_t{1} << 20;

    ByteWriter &out_;
    uint64_t tag_count_ = 0;
    BitWriter records_;
    BitWriter hints_;
};

enum class HintMode { Read, Skip };

/// Reads one block at a time into memory.
class BlockReader {
public:
    BlockReader(ByteReader &in, const HintMode hints) noexcept : in_(in), hints_mode_(hints) {
    }

    [[nodiscard]] BitReader &records() noexcept { return records_; }

    [[nodiscard]] BitReader &hints() noexcept { return hints_; }

    void begin_tag() {
        if (tags_left_ == 0) [[unlikely]] {
            read_next_block();
        }
        --tags_left_;
    }

private:
    static constexpr uint64_t kMaxSectionBytes = uint64_t{1} << 32;

    ByteReader &in_;
    HintMode hints_mode_;
    uint64_t tags_left_ = 0;
    std::vector<uint8_t> record_bytes_;
    std::vector<uint8_t> hint_bytes_;
    BitReader records_;
    BitReader hints_;

    void read_next_block();
};
