#include "compression.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <variant>
#include <vector>

#include "PalRupCompression.hpp"
#include "types.hpp"

struct vg_reader {
    explicit vg_reader(std::FILE *file) : decompressor(file) {
    }

    PalRupDecompressor decompressor;
    std::vector<int32_t> literals;
    std::vector<uint64_t> clause_ids;
};

namespace {
    [[noreturn]] void exit_with_error(const char *message) {
        std::fprintf(stderr, "vg_reader: %s\n", message);
        std::exit(EXIT_FAILURE);
    }

    void copy_literals(const std::vector<Literal> &from, std::vector<int32_t> &to) {
        to.resize(from.size());
        for (size_t position = 0; position < from.size(); ++position) {
            to[position] = from[position].value;
        }
    }

    void copy_clause_ids(const std::vector<ClauseId> &from, std::vector<uint64_t> &to) {
        to.resize(from.size());
        for (size_t position = 0; position < from.size(); ++position) {
            to[position] = from[position].value;
        }
    }

    void fill(const AddRecord &add, vg_reader &reader, vg_record &out) {
        copy_literals(add.literals, reader.literals);
        copy_clause_ids(add.hints, reader.clause_ids);
        out = {.kind = VG_ADD, .clause_id = add.id.value,
               .literals = reader.literals.data(), .nb_literals = static_cast<uint32_t>(reader.literals.size()),
               .hints = reader.clause_ids.data(), .nb_hints = static_cast<uint32_t>(reader.clause_ids.size()),
               .deleted_ids = nullptr, .nb_deleted_ids = 0};
    }

    void fill(const ImportRecord &import, vg_reader &reader, vg_record &out) {
        copy_literals(import.literals, reader.literals);
        out = {.kind = VG_IMPORT, .clause_id = import.id.value,
               .literals = reader.literals.data(), .nb_literals = static_cast<uint32_t>(reader.literals.size()),
               .hints = nullptr, .nb_hints = 0, .deleted_ids = nullptr, .nb_deleted_ids = 0};
    }

    void fill(const DeleteRecord &deletion, vg_reader &reader, vg_record &out) {
        copy_clause_ids(deletion.ids, reader.clause_ids);
        out = {.kind = VG_DELETE, .clause_id = 0,
               .literals = nullptr, .nb_literals = 0, .hints = nullptr, .nb_hints = 0,
               .deleted_ids = reader.clause_ids.data(),
               .nb_deleted_ids = static_cast<uint32_t>(reader.clause_ids.size())};
    }
}

extern "C" vg_reader *vg_reader_init(std::FILE *file) {
    try {
        return new vg_reader(file);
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
        std::visit([reader, record](const auto &r) { fill(r, *reader, *record); }, *decoded);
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
    Record add = AddRecord{};
    Record import = ImportRecord{};
    Record deletion = DeleteRecord{};
};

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

    [[nodiscard]] bool write(vg_writer *writer, const Record &record) {
        try {
            writer->compressor.write(record);
            return true;
        } catch (const std::exception &e) {
            std::fprintf(stderr, "vg_writer: %s\n", e.what());
        } catch (...) {
            std::fprintf(stderr, "vg_writer: unknown error\n");
        }
        return false;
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
    auto &add = std::get<AddRecord>(writer->add);
    add.id = ClauseId{clause_id};
    copy_literals(literals, nb_literals, add.literals);
    copy_clause_ids(hints, nb_hints, add.hints);
    return write(writer, writer->add);
}

extern "C" bool vg_writer_import(vg_writer *writer, const uint64_t clause_id, const int32_t *literals,
                                 const uint32_t nb_literals) {
    auto &import = std::get<ImportRecord>(writer->import);
    import.id = ClauseId{clause_id};
    copy_literals(literals, nb_literals, import.literals);
    return write(writer, writer->import);
}

extern "C" bool vg_writer_delete(vg_writer *writer, const uint64_t *deleted_ids, const uint32_t nb_deleted_ids) {
    copy_clause_ids(deleted_ids, nb_deleted_ids, std::get<DeleteRecord>(writer->deletion).ids);
    return write(writer, writer->deletion);
}

extern "C" bool vg_writer_close(vg_writer *writer) {
    bool closed = true;
    try {
        writer->compressor.close();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "vg_writer: %s\n", e.what());
        closed = false;
    } catch (...) {
        std::fprintf(stderr, "vg_writer: unknown error\n");
        closed = false;
    }
    delete writer;
    return closed;
}
