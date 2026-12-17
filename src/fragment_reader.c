#include <stdlib.h>
#include <string.h>

#include "fragment_reader.h"
#include "file_reader.h"
#include "palrup/vg.h"
#include "utils/palrup_utils.h"

#define TYPE int
#define TYPED(THING) int_##THING
#include "vec.h"
#undef TYPED
#undef TYPE

#define TYPE u64
#define TYPED(THING) u64_##THING
#include "vec.h"
#undef TYPED
#undef TYPE

struct fragment_reader {
    bool drup;
    bool skip_hints;
    struct file_reader* file;   // plain fragment
    vg_reader* compressed;      // compressed fragment
    struct int_vec* lits;
    struct u64_vec* ids;
    struct fragment_record record;
    bool record_loaded;     // the next record is loaded already (by fragment_reader_at_end)
    bool end_reached;
};

static bool has_suffix(const char* str, const char* suffix) {
    size_t str_len = strlen(str);
    size_t suffix_len = strlen(suffix);
    return str_len >= suffix_len && !strcmp(str + str_len - suffix_len, suffix);
}

fragment_reader* fragment_reader_open(const char* path, bool drup, bool skip_hints, u64 buffer_size_bytes) {
    bool compressed = has_suffix(path, COMPRESSED_FRAGMENT_SUFFIX);
    COND_ERR(compressed && drup, "Compressed DRUP fragments are not supported: %s", path);
    FILE* file = fopen(path, "rb");
    if (!file) return NULL;
    fragment_reader* reader = palrup_utils_calloc(1, sizeof(fragment_reader));
    reader->drup = drup;
    reader->skip_hints = skip_hints;
    if (compressed) {
        reader->compressed = vg_reader_init(file, skip_hints);
    } else {
        reader->file = file_reader_init(buffer_size_bytes, file, 0);
        reader->lits = int_vec_init(1);
        reader->ids = u64_vec_init(1);
    }
    return reader;
}

fragment_reader* fragment_reader_open_plain_or_compressed(const char* path, bool drup, bool skip_hints,
                                                          u64 buffer_size_bytes) {
    fragment_reader* reader = fragment_reader_open(path, drup, skip_hints, buffer_size_bytes);
    if (reader) return reader;

    char compressed_path[strlen(path) + strlen(COMPRESSED_FRAGMENT_SUFFIX) + 1];
    snprintf(compressed_path, sizeof(compressed_path), "%s%s", path, COMPRESSED_FRAGMENT_SUFFIX);
    reader = fragment_reader_open(compressed_path, drup, skip_hints, buffer_size_bytes);
    if (reader) LOG("Read compressed proof fragment %s", compressed_path);
    return reader;
}

void fragment_reader_end(fragment_reader* reader) {
    if (reader->compressed) {
        vg_reader_end(reader->compressed);
    } else {
        file_reader_end(reader->file);
        int_vec_free(reader->lits);
        u64_vec_free(reader->ids);
    }
    free(reader);
}

/// vector fields in locals: a store into data may alias size and capacity, which would reload them per number
static void read_lits(fragment_reader* reader) {
    file_reader* file = reader->file;
    struct int_vec* lits = reader->lits;
    int* data = lits->data;
    u64 size = lits->size, capacity = lits->capacity;
    while (true) {
        int lit = file_reader_read_vbl_int(file);
        if (!lit) break;
        if (UNLIKELY(size == capacity)) {
            int_vec_reserve(lits, 2 * capacity);
            data = lits->data;
            capacity = lits->capacity;
        }
        data[size++] = lit;
    }
    lits->size = size;
}

static void read_ids(fragment_reader* reader) {
    file_reader* file = reader->file;
    struct u64_vec* ids = reader->ids;
    u64* data = ids->data;
    u64 size = ids->size, capacity = ids->capacity;
    while (true) {
        u64 id = file_reader_read_vbl_sl(file);
        if (!id) break;
        if (UNLIKELY(size == capacity)) {
            u64_vec_reserve(ids, 2 * capacity);
            data = ids->data;
            capacity = ids->capacity;
        }
        data[size++] = id;
    }
    ids->size = size;
}

static void skip_ids(fragment_reader* reader) {
    while (file_reader_read_vbl_sl(reader->file)) {}
}

static void load_compressed_record(fragment_reader* reader) {
    vg_record compressed;
    if (!vg_reader_next(reader->compressed, &compressed)) {
        reader->end_reached = true;
        return;
    }
    // int32_t and uint64_t arrays are int and u64 arrays on the 64-bit Linux the checker runs on
    reader->record = (struct fragment_record){
        .kind = (char)compressed.kind,
        .id = compressed.clause_id,
        .lits = (int*)compressed.literals,
        .nb_lits = compressed.nb_literals,
        .hints = (u64*)compressed.hints,
        .nb_hints = compressed.nb_hints,
        .deleted_ids = (u64*)compressed.deleted_ids,
        .nb_deleted_ids = compressed.nb_deleted_ids,
    };
}

static void load_plain_record(fragment_reader* reader) {
    char kind = file_reader_read_vbl_char(reader->file);
    if (file_reader_eof_reached(reader->file)) {
        reader->end_reached = true;
        return;
    }

    int_vec_resize(reader->lits, 0);
    u64_vec_resize(reader->ids, 0);
    struct fragment_record* record = &reader->record;
    *record = (struct fragment_record){.kind = kind};
    if (kind == TRUSTED_CHK_CLS_PRODUCE) {
        record->id = file_reader_read_vbl_sl(reader->file);
        read_lits(reader);
        if (!reader->drup) {
            if (reader->skip_hints) {
                skip_ids(reader);
            } else {
                read_ids(reader);
                record->hints = reader->ids->data;
                record->nb_hints = reader->ids->size;
            }
        }
    } else if (kind == TRUSTED_CHK_CLS_IMPORT) {
        record->id = file_reader_read_vbl_sl(reader->file);
        read_lits(reader);
    } else if (kind == TRUSTED_CHK_CLS_DELETE) {
        if (reader->drup) {
            read_lits(reader);
        } else {
            read_ids(reader);
            record->deleted_ids = reader->ids->data;
            record->nb_deleted_ids = reader->ids->size;
        }
    } else {
        LOG_ERR("Invalid directive! c: %d", kind);
        exit(1);
    }
    record->lits = reader->lits->data;
    record->nb_lits = reader->lits->size;
}

static void load_record(fragment_reader* reader) {
    if (reader->end_reached) return;
    if (reader->compressed)
        load_compressed_record(reader);
    else
        load_plain_record(reader);
}

struct fragment_record* fragment_reader_next(fragment_reader* reader) {
    if (!reader->record_loaded) load_record(reader);
    reader->record_loaded = false;
    return reader->end_reached ? NULL : &reader->record;
}

bool fragment_reader_at_end(fragment_reader* reader) {
    if (!reader->record_loaded) {
        load_record(reader);
        reader->record_loaded = true;
    }
    return reader->end_reached;
}
