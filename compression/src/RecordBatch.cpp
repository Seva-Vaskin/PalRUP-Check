#include "RecordBatch.hpp"

#include <algorithm>

void RecordBatch::append_add(const ClauseId id, const std::span<const int32_t> literals,
                             const std::span<const uint64_t> hints) {
    entries_.push_back({.kind = Kind::Add, .literal_count = static_cast<uint32_t>(literals.size()),
                        .id_count = static_cast<uint32_t>(hints.size()), .id = id});
    append_literals(literals);
    append_ids(hints);
}

void RecordBatch::append_import(const ClauseId id, const std::span<const int32_t> literals) {
    entries_.push_back({.kind = Kind::Import, .literal_count = static_cast<uint32_t>(literals.size()),
                        .id_count = 0, .id = id});
    append_literals(literals);
}

void RecordBatch::append_delete(const std::span<const uint64_t> ids) {
    entries_.push_back({.kind = Kind::Delete, .literal_count = 0, .id_count = static_cast<uint32_t>(ids.size()),
                        .id = ClauseId{0}});
    append_ids(ids);
}

bool RecordBatch::is_full() const noexcept {
    const size_t bytes = entries_.size() * sizeof(Entry) + literals_.size() * sizeof(Literal)
                         + ids_.size() * sizeof(ClauseId);
    return bytes >= kCapacityBytes;
}

bool RecordBatch::is_empty() const noexcept {
    return entries_.empty();
}

void RecordBatch::clear() noexcept {
    entries_.clear();
    literals_.clear();
    ids_.clear();
}

void RecordBatch::encode_into(PalRupCompressor &compressor) {
    const std::span<const Literal> all_literals = literals_;
    const std::span<const ClauseId> all_ids = ids_;
    size_t literal_start = 0;
    size_t id_start = 0;
    for (const Entry &entry: entries_) {
        const auto literals = all_literals.subspan(literal_start, entry.literal_count);
        const auto ids = all_ids.subspan(id_start, entry.id_count);
        switch (entry.kind) {
            case Kind::Add:
                compressor.write_add(entry.id, literals, ids);
                break;
            case Kind::Import:
                compressor.write_import(entry.id, literals);
                break;
            case Kind::Delete:
                compressor.write_delete(ids);
                break;
        }
        literal_start += entry.literal_count;
        id_start += entry.id_count;
    }
}

void RecordBatch::append_literals(const std::span<const int32_t> literals) {
    const size_t start = literals_.size();
    literals_.resize(start + literals.size());
    std::ranges::transform(literals, literals_.begin() + static_cast<std::ptrdiff_t>(start),
                           [](const int32_t value) { return Literal{value}; });
}

void RecordBatch::append_ids(const std::span<const uint64_t> ids) {
    const size_t start = ids_.size();
    ids_.resize(start + ids.size());
    std::ranges::transform(ids, ids_.begin() + static_cast<std::ptrdiff_t>(start),
                           [](const uint64_t value) { return ClauseId{value}; });
}
