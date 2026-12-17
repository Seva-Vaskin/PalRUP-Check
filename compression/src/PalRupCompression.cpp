#include "PalRupCompression.hpp"

#include <cerrno>
#include <cstring>
#include <string>
#include <variant>

#include "CnfHeader.hpp"
#include "PalRupReader.hpp"
#include "PalRupWriter.hpp"

namespace {
    [[nodiscard]] std::FILE *open_file(const char *path, const char *mode) {
        std::FILE *file = std::fopen(path, mode);
        if (file == nullptr) {
            throw OperationError(std::string("cannot open ") + path + ": " + std::strerror(errno));
        }
        return file;
    }

    [[nodiscard]] Params make_params(const PalRupCompressor::CompressOptions &options) {
        Params params;
        params.variable_count = options.variable_count;
        params.clause_count = options.clause_count;
        params.thread_count = options.thread_count;
        params.validate();
        return params;
    }
}

PalRupCompressor::PalRupCompressor(const char *path, const CompressOptions &options)
    : PalRupCompressor(open_file(path, "wb"), options) {
}

PalRupCompressor::PalRupCompressor(std::FILE *file, const CompressOptions &options)
    : bytes_(file),
      params_(make_params(options)),
      blocks_(bytes_),
      encoder_(params_, blocks_) {
    params_.write(bytes_);
}

void PalRupCompressor::write(const Record &record) {
    if (const auto *add = std::get_if<AddRecord>(&record)) {
        write_add(add->id, add->literals, add->hints);
    } else if (const auto *imp = std::get_if<ImportRecord>(&record)) {
        write_import(imp->id, imp->literals);
    } else {
        write_delete(std::get<DeleteRecord>(record).ids);
    }
}

void PalRupCompressor::write_add(const ClauseId id, const std::span<const Literal> literals,
                                 const std::span<const ClauseId> hints) {
    encoder_.encode_add(id, literals, hints);
    flush_if_full();
}

void PalRupCompressor::write_import(const ClauseId id, const std::span<const Literal> literals) {
    encoder_.encode_import(id, literals);
    flush_if_full();
}

void PalRupCompressor::write_delete(const std::span<const ClauseId> ids) {
    encoder_.encode_delete(ids);
    flush_if_full();
}

void PalRupCompressor::flush_if_full() {
    if (blocks_.is_full()) {
        blocks_.flush();
    }
}

void PalRupCompressor::close() {
    if (closed_) {
        return;
    }
    closed_ = true;
    encoder_.finish();
    blocks_.flush();
    bytes_.close();
    if (bytes_.has_error()) {
        throw OperationError("compressor: write error");
    }
}

void PalRupCompressor::compress_file(const char *proof_path, const char *cnf_path, const char *output_path,
                                     const uint32_t thread_count) {
    CompressOptions options{.thread_count = thread_count};
    {
        ByteReader cnf(open_file(cnf_path, "rb"));
        const CnfHeader header = CnfHeader::read(cnf);
        options.variable_count = header.variable_count;
        options.clause_count = header.clause_count;
    }

    ByteReader proof(open_file(proof_path, "rb"));
    PalRupCompressor compressor(output_path, options);
    PalRupReader reader(proof);
    while (const Record *record = reader.read()) {
        compressor.write(*record);
    }
    if (proof.has_error()) {
        throw OperationError(std::string("read error: ") + proof_path);
    }
    compressor.close();
}

PalRupDecompressor::PalRupDecompressor(const char *path, const HintMode hints)
    : PalRupDecompressor(open_file(path, "rb"), hints) {
}

PalRupDecompressor::PalRupDecompressor(std::FILE *file, const HintMode hints)
    : bytes_(file),
      blocks_(bytes_, hints),
      decoder_(Params::read(bytes_), blocks_, hints) {
}

const Record *PalRupDecompressor::read() {
    return decoder_.decode();
}

void PalRupDecompressor::decompress_file(const char *input_path, const char *output_path) {
    PalRupDecompressor decompressor(input_path, HintMode::Read);
    ByteWriter bytes(open_file(output_path, "wb"));
    const PalRupWriter writer(bytes);
    while (const Record *record = decompressor.read()) {
        writer.write(*record);
    }
    bytes.close();
    if (bytes.has_error()) {
        throw OperationError(std::string("write error: ") + output_path);
    }
}
