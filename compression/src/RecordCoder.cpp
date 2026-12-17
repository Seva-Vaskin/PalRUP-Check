#include "RecordCoder.hpp"

RecordEncoder::RecordEncoder(const Params &params, BlockWriter &out) : out_(out), state_(params), hint_coder_(params) {
}

void RecordEncoder::encode(const Record &record) {
    CHECK(!state_.finished);
    if (const auto *add = std::get_if<AddRecord>(&record)) {
        if (state_.add_clause_coder.needs_update(add->id)) {
            put_tag(RecordTag::UpdateId);
            state_.add_clause_coder.encode_update(add->id, out_.records());
        }
        put_tag(RecordTag::Add);
        state_.add_clause_coder.encode(*add, state_.literal_cache, out_.records());
        hint_coder_.encode(add->hints, add->id.value, out_.hints());
        return;
    }
    if (const auto *imp = std::get_if<ImportRecord>(&record)) {
        put_tag(RecordTag::Import);
        state_.import_coder.encode(*imp, state_.literal_cache, out_.records());
        hint_coder_.note_import(imp->id);
        return;
    }
    const auto &deletion = std::get<DeleteRecord>(record);
    put_tag(RecordTag::Delete);
    state_.delete_coder.encode(deletion, out_.records());
    hint_coder_.note_delete(deletion.ids);
}

void RecordEncoder::put_tag(const RecordTag tag) noexcept {
    out_.count_tag();
    state_.tag_coder.encode(static_cast<uint32_t>(tag), out_.records());
}

void RecordEncoder::finish() noexcept {
    CHECK(!state_.finished);
    put_tag(RecordTag::Eof);
    state_.finished = true;
}

RecordDecoder::RecordDecoder(const Params &params, BlockReader &in, const HintMode hints)
    : in_(in), state_(params) {
    if (hints == HintMode::Read) {
        hint_coder_.emplace(params);
    }
}

const Record *RecordDecoder::decode() {
    while (!state_.finished) {
        in_.begin_tag();
        switch (static_cast<RecordTag>(state_.tag_coder.decode(in_.records()))) {
            case RecordTag::Add: {
                auto &add = std::get<AddRecord>(add_slot_);
                state_.add_clause_coder.decode(in_.records(), state_.literal_cache, add);
                if (hint_coder_) {
                    hint_coder_->decode(add.id.value, in_.hints(), add.hints);
                } else {
                    add.hints.clear();
                }
                return &add_slot_;
            }
            case RecordTag::Import: {
                auto &import = std::get<ImportRecord>(import_slot_);
                state_.import_coder.decode(in_.records(), state_.literal_cache, import);
                if (hint_coder_) {
                    hint_coder_->note_import(import.id);
                }
                return &import_slot_;
            }
            case RecordTag::Delete: {
                auto &deletion = std::get<DeleteRecord>(delete_slot_);
                state_.delete_coder.decode(in_.records(), deletion);
                if (hint_coder_) {
                    hint_coder_->note_delete(deletion.ids);
                }
                return &delete_slot_;
            }
            case RecordTag::UpdateId:
                state_.add_clause_coder.decode_update(in_.records());
                break;
            case RecordTag::Eof:
                state_.finished = true;
                break;
            default:
                throw OperationError("record decoder: corrupt stream (unknown tag)");
        }
    }
    return nullptr;
}
