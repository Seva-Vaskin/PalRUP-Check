#pragma once

#include "BlockStream.hpp"
#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "Params.hpp"
#include "RecordCoder.hpp"
#include "types.hpp"

class PalRupCompressor {
public:
    struct CompressOptions {
        uint32_t variable_count;
        uint64_t clause_count;
        uint32_t thread_count;
    };

    PalRupCompressor(const char *path, const CompressOptions &options);

    PalRupCompressor(std::FILE *file, const CompressOptions &options);

    ~PalRupCompressor() = default;

    PalRupCompressor(const PalRupCompressor &) = delete;

    PalRupCompressor &operator=(const PalRupCompressor &) = delete;

    void write(const Record &record);

    void close();

    static void compress_file(const char *proof_path, const char *cnf_path, const char *output_path,
                              uint32_t thread_count);

private:
    ByteWriter bytes_;
    Params params_;
    BlockWriter blocks_;
    RecordEncoder encoder_;
    bool closed_ = false;
};

class PalRupDecompressor {
public:
    PalRupDecompressor(const char *path, HintMode hints);

    PalRupDecompressor(std::FILE *file, HintMode hints);

    PalRupDecompressor(const PalRupDecompressor &) = delete;

    PalRupDecompressor &operator=(const PalRupDecompressor &) = delete;

    [[nodiscard]] const Record *read();

    static void decompress_file(const char *input_path, const char *output_path);

private:
    ByteReader bytes_;
    BlockReader blocks_;
    RecordDecoder decoder_;
};
