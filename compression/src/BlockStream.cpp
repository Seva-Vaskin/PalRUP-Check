#include "BlockStream.hpp"

#include "vbl.hpp"

bool BlockWriter::is_full() const noexcept {
    return records_.byte_count() + hints_.byte_count() >= kTargetBlockBytes;
}

void BlockWriter::flush() noexcept {
    if (tag_count_ == 0) {
        return;
    }
    records_.align_to_byte();
    hints_.align_to_byte();
    out_.put_vbl(tag_count_);
    out_.put_vbl(records_.bytes().size());
    out_.put_vbl(hints_.bytes().size());
    out_.put_bytes(records_.bytes());
    out_.put_bytes(hints_.bytes());

    tag_count_ = 0;
    records_.clear();
    hints_.clear();
}

void BlockReader::read_next_block() {
    const uint64_t tag_count = read_vbl(in_);
    const uint64_t record_byte_count = read_vbl(in_);
    const uint64_t hint_byte_count = read_vbl(in_);
    if (tag_count == 0) {
        throw OperationError("block reader: corrupt stream (block without tags)");
    }
    if (record_byte_count > kMaxSectionBytes || hint_byte_count > kMaxSectionBytes) {
        throw OperationError("block reader: corrupt stream (section too large)");
    }

    record_bytes_.resize(record_byte_count);
    in_.read_bytes(record_bytes_);
    records_.reset(record_bytes_);

    if (hints_mode_ == HintMode::Skip) {
        in_.skip_bytes(hint_byte_count);
        hints_.reset({});
    } else {
        hint_bytes_.resize(hint_byte_count);
        in_.read_bytes(hint_bytes_);
        hints_.reset(hint_bytes_);
    }
    tags_left_ = tag_count;
}
