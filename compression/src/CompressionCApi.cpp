#include "palrup/vg.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <type_traits>
#include <variant>
#include <vector>

#include "PalRupCompression.hpp"
#include "RecordBatch.hpp"
#include "types.hpp"

struct vg_reader {
    vg_reader(std::FILE *file, const HintMode hints) : decompressor(file, hints) {
    }

    PalRupDecompressor decompressor;
};

namespace {
    [[noreturn]] void exit_with_error(const char *message) {
        std::fprintf(stderr, "vg_reader: %s\n", message);
        std::exit(EXIT_FAILURE);
    }

    static_assert(std::is_standard_layout_v<Literal> && sizeof(Literal) == sizeof(int32_t));
    static_assert(std::is_standard_layout_v<ClauseId> && sizeof(ClauseId) == sizeof(uint64_t));

    [[nodiscard]] int32_t *values(const std::vector<Literal> &literals) {
        return const_cast<int32_t *>(reinterpret_cast<const int32_t *>(literals.data()));
    }

    [[nodiscard]] uint64_t *values(const std::vector<ClauseId> &ids) {
        return const_cast<uint64_t *>(reinterpret_cast<const uint64_t *>(ids.data()));
    }

    [[nodiscard]] uint32_t length(const auto &list) {
        return static_cast<uint32_t>(list.size());
    }

    void fill(const AddRecord &add, vg_record &out) {
        out = {.kind = VG_ADD, .clause_id = add.id.value,
               .literals = values(add.literals), .nb_literals = length(add.literals),
               .hints = values(add.hints), .nb_hints = length(add.hints),
               .deleted_ids = nullptr, .nb_deleted_ids = 0};
    }

    void fill(const ImportRecord &import, vg_record &out) {
        out = {.kind = VG_IMPORT, .clause_id = import.id.value,
               .literals = values(import.literals), .nb_literals = length(import.literals),
               .hints = nullptr, .nb_hints = 0, .deleted_ids = nullptr, .nb_deleted_ids = 0};
    }

    void fill(const DeleteRecord &deletion, vg_record &out) {
        out = {.kind = VG_DELETE, .clause_id = 0,
               .literals = nullptr, .nb_literals = 0, .hints = nullptr, .nb_hints = 0,
               .deleted_ids = values(deletion.ids), .nb_deleted_ids = length(deletion.ids)};
    }
}

extern "C" vg_reader *vg_reader_init(std::FILE *file, const bool skip_hints) {
    try {
        return new vg_reader(file, skip_hints ? HintMode::Skip : HintMode::Read);
    } catch (const std::exception &e) {
        exit_with_error(e.what());
    } catch (...) {
        exit_with_error("unknown error");
    }
}

extern "C" bool vg_reader_next(vg_reader *reader, vg_record *record) {
    try {
        const Record *decoded = reader->decompressor.read();
        if (decoded == nullptr) {
            return false;
        }
        std::visit([record](const auto &r) { fill(r, *record); }, *decoded);
        return true;
    } catch (const std::exception &e) {
        exit_with_error(e.what());
    } catch (...) {
        exit_with_error("unknown error");
    }
}

extern "C" void vg_reader_end(vg_reader *reader) {
    delete reader;
}

struct vg_writer {
    vg_writer(const char *path, const PalRupCompressor::CompressOptions &options) : compressor(path, options) {
    }

    PalRupCompressor compressor;
    RecordBatch batch;
};

namespace {
    template<typename Action>
    [[nodiscard]] bool report_errors(Action action) {
        try {
            action();
            return true;
        } catch (const std::exception &e) {
            std::fprintf(stderr, "vg_writer: %s\n", e.what());
        } catch (...) {
            std::fprintf(stderr, "vg_writer: unknown error\n");
        }
        return false;
    }

    void encode_batch(vg_writer &writer) {
        writer.batch.encode_into(writer.compressor);
        writer.batch.clear();
    }

    void encode_batch_if_full(vg_writer &writer) {
        if (writer.batch.is_full()) {
            encode_batch(writer);
        }
    }
}

extern "C" vg_writer *vg_writer_create(const char *path, const uint32_t nb_variables,
                                       const uint64_t nb_original_clauses, const uint32_t nb_solvers) {
    try {
        return new vg_writer(path, {.variable_count = nb_variables, .clause_count = nb_original_clauses,
                                    .thread_count = nb_solvers});
    } catch (const std::exception &e) {
        std::fprintf(stderr, "vg_writer: %s: %s\n", path, e.what());
    } catch (...) {
        std::fprintf(stderr, "vg_writer: %s: unknown error\n", path);
    }
    return nullptr;
}

extern "C" bool vg_writer_add(vg_writer *writer, const uint64_t clause_id, const int32_t *literals,
                              const uint32_t nb_literals, const uint64_t *hints, const uint32_t nb_hints) {
    return report_errors([&] {
        writer->batch.append_add(ClauseId{clause_id}, {literals, nb_literals}, {hints, nb_hints});
        encode_batch_if_full(*writer);
    });
}

extern "C" bool vg_writer_import(vg_writer *writer, const uint64_t clause_id, const int32_t *literals,
                                 const uint32_t nb_literals) {
    return report_errors([&] {
        writer->batch.append_import(ClauseId{clause_id}, {literals, nb_literals});
        encode_batch_if_full(*writer);
    });
}

extern "C" bool vg_writer_delete(vg_writer *writer, const uint64_t *deleted_ids, const uint32_t nb_deleted_ids) {
    return report_errors([&] {
        writer->batch.append_delete({deleted_ids, nb_deleted_ids});
        encode_batch_if_full(*writer);
    });
}

extern "C" bool vg_writer_close(vg_writer *writer) {
    const bool closed = report_errors([writer] {
        encode_batch(*writer);
        writer->compressor.close();
    });
    delete writer;
    return closed;
}
