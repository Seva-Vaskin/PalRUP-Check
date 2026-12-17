#pragma once

#include <array>
#include <cstdint>

#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "DistanceTable.hpp"
#include "HuffmanCoder.hpp"
#include "LZ.hpp"

struct DeleteRecordParams {
    DistanceTable::Config gaps_table = {.exact_until = 256, .groups_per_level = 32};
    DistanceTable::Config first_table = {.exact_until = 256, .groups_per_level = 32};

    void fields(this auto &self, auto &&f) {
        f(self.gaps_table);
        f(self.first_table);
    }
};

struct ImportRecordParams {
    DistanceTable::Config id_table = {.exact_until = 256, .groups_per_level = 32};

    void fields(this auto &self, auto &&f) {
        f(self.id_table);
    }
};

struct LZParams {
    LZWindow::Config window = {
        .window_log = 17, .hash_bits = 18, .max_match = 1u << 16,
        .nice_match = 256, .max_search_depth = 16
    };
    DistanceTable::Config length_table = {.exact_until = 64, .groups_per_level = 8};
    DistanceTable::Config distance_table = {.exact_until = 64, .groups_per_level = 16};

    void fields(this auto &self, auto &&f) {
        f(self.window);
        f(self.length_table);
        f(self.distance_table);
    }
};

struct LiteralParams {
    DistanceTable::Config first_table = {.exact_until = 256, .groups_per_level = 64};
    DistanceTable::Config gap_table = {.exact_until = 256, .groups_per_level = 64};

    uint8_t cache_bits = 16;
    DistanceTable::Config rank_table = {.exact_until = 16, .groups_per_level = 8};

    LZParams lz;

    void fields(this auto &self, auto &&f) {
        f(self.first_table);
        f(self.gap_table);
        f(self.cache_bits);
        f(self.rank_table);
        f(self.lz);
    }
};

struct HintParams {
    DistanceTable::Config first_table = {.exact_until = 256, .groups_per_level = 32};
    DistanceTable::Config rest_table = {.exact_until = 256, .groups_per_level = 32};

    LZParams lz;

    void fields(this auto &self, auto &&f) {
        f(self.first_table);
        f(self.rest_table);
        f(self.lz);
    }
};

struct CacheParams {
    uint8_t cache_bits = 16;
    DistanceTable::Config rank_table = {.exact_until = 16, .groups_per_level = 8};

    void fields(this auto &self, auto &&f) {
        f(self.cache_bits);
        f(self.rank_table);
    }
};

struct AddRecordParams {
    DistanceTable::Config jump_table = {.exact_until = 256, .groups_per_level = 32};

    void fields(this auto &self, auto &&f) {
        f(self.jump_table);
    }
};

struct Params {
    static constexpr std::array<uint8_t, 4> kMagic = {'P', 'R', 'P', 'H'};
    static constexpr uint8_t kVersion = 1;

    static constexpr uint64_t kMaxIdDelta = uint64_t{1} << 62;
    static constexpr uint64_t kMaxListLength = UINT32_MAX;
    static constexpr uint64_t kMaxThreadCount = uint64_t{1} << 16;
    static constexpr uint32_t kRecordTagCount = 5;
    static constexpr uint64_t kMinLiteralCode = 2;
    static constexpr uint64_t kMaxLiteralCode = UINT32_MAX;

    uint32_t variable_count = 0;
    uint64_t clause_count = 0;
    uint32_t thread_count = 1;

    HuffmanModel::Config huffman = {
        .first_block_length = 32, .max_block_length = 1024, .max_escapes_per_block = 64,
        .max_total_before_halving = 8192, .max_code_length = 20
    };
    CacheParams cache;
    DeleteRecordParams delete_record;
    LiteralParams literals;
    ImportRecordParams import_record;
    HintParams hints;
    AddRecordParams add_record;

    void validate() const;

    void write(ByteWriter &out) const noexcept;

    [[nodiscard]] static Params read(ByteReader &in);

    void fields(this auto &self, auto &&f) {
        f(self.variable_count);
        f(self.clause_count);
        f(self.thread_count);

        f(self.huffman);
        f(self.cache);
        f(self.delete_record);
        f(self.literals);
        f(self.import_record);
        f(self.hints);
        f(self.add_record);
    }
};
