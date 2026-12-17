#pragma once

#include <optional>
#include <span>

#include "AddClauseCoder.hpp"
#include "BlockStream.hpp"
#include "DeleteRecordCoder.hpp"
#include "HintCoder.hpp"
#include "ImportRecordCoder.hpp"
#include "Params.hpp"
#include "RecencyCache.hpp"
#include "types.hpp"
#include "HuffmanCoder.hpp"

enum class RecordTag : uint32_t {
    Add,
    Delete,
    Import,
    UpdateId,
    Eof,
};

static_assert(static_cast<uint32_t>(RecordTag::Eof) + 1 == Params::kRecordTagCount);

template<typename HuffmanCoder, typename AddClauseCoder, typename ImportCoder, typename DeleteCoder>
struct RecordState {
    bool finished = false;

    RecencyCache literal_cache;

    HuffmanCoder tag_coder;
    AddClauseCoder add_clause_coder;
    ImportCoder import_coder;
    DeleteCoder delete_coder;

    explicit RecordState(const Params &params)
        : literal_cache(params.literals.cache_bits),
          tag_coder(Params::kRecordTagCount, params.huffman),
          add_clause_coder(params),
          import_coder(params),
          delete_coder(params) {
    }
};

class RecordEncoder {
public:
    RecordEncoder(const Params &params, BlockWriter &out);

    void encode_add(ClauseId id, std::span<const Literal> literals, std::span<const ClauseId> hints);

    void encode_import(ClauseId id, std::span<const Literal> literals);

    void encode_delete(std::span<const ClauseId> ids);

    void finish() noexcept;

private:
    BlockWriter &out_;
    RecordState<HuffmanEncoder, AddClauseEncoder, ImportRecordEncoder, DeleteRecordEncoder> state_;
    HintEncoder hint_coder_;

    void put_tag(RecordTag tag) noexcept;
};

class RecordDecoder {
public:
    RecordDecoder(const Params &params, BlockReader &in, HintMode hints);

    [[nodiscard]] const Record *decode();

private:
    BlockReader &in_;
    RecordState<HuffmanDecoder, AddClauseDecoder, ImportRecordDecoder, DeleteRecordDecoder> state_;
    std::optional<HintDecoder> hint_coder_;

    Record add_slot_ = AddRecord{};
    Record import_slot_ = ImportRecord{};
    Record delete_slot_ = DeleteRecord{};
};
