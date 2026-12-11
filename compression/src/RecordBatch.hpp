#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "PalRupCompression.hpp"
#include "types.hpp"

/// Records stored flat in memory, so that the encoder later runs over many of them at once.
class RecordBatch {
public:
    void append_add(ClauseId id, std::span<const int32_t> literals, std::span<const uint64_t> hints);

    void append_import(ClauseId id, std::span<const int32_t> literals);

    void append_delete(std::span<const uint64_t> ids);

    [[nodiscard]] bool is_full() const noexcept;

    [[nodiscard]] bool is_empty() const noexcept;

    void clear() noexcept;

    void encode_into(PalRupCompressor &compressor);

private:
    static constexpr size_t kCapacityBytes = size_t{1} << 20;

    enum class Kind : uint8_t { Add, Import, Delete };

    struct Entry {
        Kind kind;
        uint32_t literal_count;
        uint32_t id_count;
        ClauseId id;
    };

    std::vector<Entry> entries_;
    std::vector<int32_t> literals_;
    std::vector<uint64_t> ids_;

    Record add_slot_ = AddRecord{};
    Record import_slot_ = ImportRecord{};
    Record delete_slot_ = DeleteRecord{};
};
