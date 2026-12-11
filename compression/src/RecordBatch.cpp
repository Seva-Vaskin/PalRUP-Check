#include "RecordBatch.hpp"

namespace {
    void copy_literals(const int32_t *from, const uint32_t count, std::vector<Literal> &to) {
        to.resize(count);
        for (uint32_t position = 0; position < count; ++position) {
            to[position] = Literal{from[position]};
        }
    }

    void copy_clause_ids(const uint64_t *from, const uint32_t count, std::vector<ClauseId> &to) {
        to.resize(count);
        for (uint32_t position = 0; position < count; ++position) {
            to[position] = ClauseId{from[position]};
        }
    }
}

void RecordBatch::append_add(const ClauseId id, const std::span<const int32_t> literals,
                             const std::span<const uint64_t> hints) {
    entries_.push_back({.kind = Kind::Add, .literal_count = static_cast<uint32_t>(literals.size()),
                        .id_count = static_cast<uint32_t>(hints.size()), .id = id});
    literals_.insert(literals_.end(), literals.begin(), literals.end());
    ids_.insert(ids_.end(), hints.begin(), hints.end());
}

void RecordBatch::append_import(const ClauseId id, const std::span<const int32_t> literals) {
    entries_.push_back({.kind = Kind::Import, .literal_count = static_cast<uint32_t>(literals.size()),
                        .id_count = 0, .id = id});
    literals_.insert(literals_.end(), literals.begin(), literals.end());
}

void RecordBatch::append_delete(const std::span<const uint64_t> ids) {
    entries_.push_back({.kind = Kind::Delete, .literal_count = 0, .id_count = static_cast<uint32_t>(ids.size()),
                        .id = ClauseId{0}});
    ids_.insert(ids_.end(), ids.begin(), ids.end());
}

bool RecordBatch::is_full() const noexcept {
    const size_t bytes = entries_.size() * sizeof(Entry) + literals_.size() * sizeof(int32_t)
                         + ids_.size() * sizeof(uint64_t);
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
    const int32_t *literals = literals_.data();
    const uint64_t *ids = ids_.data();
    for (const Entry &entry: entries_) {
        switch (entry.kind) {
            case Kind::Add: {
                auto &add = std::get<AddRecord>(add_slot_);
                add.id = entry.id;
                copy_literals(literals, entry.literal_count, add.literals);
                copy_clause_ids(ids, entry.id_count, add.hints);
                compressor.write(add_slot_);
                break;
            }
            case Kind::Import: {
                auto &import = std::get<ImportRecord>(import_slot_);
                import.id = entry.id;
                copy_literals(literals, entry.literal_count, import.literals);
                compressor.write(import_slot_);
                break;
            }
            case Kind::Delete:
                copy_clause_ids(ids, entry.id_count, std::get<DeleteRecord>(delete_slot_).ids);
                compressor.write(delete_slot_);
                break;
        }
        literals += entry.literal_count;
        ids += entry.id_count;
    }
}
