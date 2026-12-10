#include <stdlib.h>

#include "fragment_reader.h"
#include "file_reader.h"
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
    struct file_reader* file;
    struct int_vec* lits;
    struct u64_vec* ids;
    struct fragment_record record;
    bool record_loaded;     // the next record is loaded already (by fragment_reader_at_end)
    bool end_reached;
};

fragment_reader* fragment_reader_open(const char* path, bool drup, u64 buffer_size_bytes) {
    FILE* file = fopen(path, "rb");
    if (!file) return NULL;
    fragment_reader* reader = palrup_utils_calloc(1, sizeof(fragment_reader));
    reader->drup = drup;
    reader->file = file_reader_init(buffer_size_bytes, file, 0);
    reader->lits = int_vec_init(1);
    reader->ids = u64_vec_init(1);
    return reader;
}

void fragment_reader_end(fragment_reader* reader) {
    file_reader_end(reader->file);
    int_vec_free(reader->lits);
    u64_vec_free(reader->ids);
    free(reader);
}

static void read_lits(fragment_reader* reader) {
    struct int_vec* lits = reader->lits;
    while (true) {
        int lit = file_reader_read_vbl_int(reader->file);
        if (!lit) break;
        if (UNLIKELY(lits->size == lits->capacity)) int_vec_reserve(lits, 2 * lits->capacity);
        lits->data[lits->size++] = lit;
    }
}

static void read_ids(fragment_reader* reader) {
    struct u64_vec* ids = reader->ids;
    while (true) {
        u64 id = file_reader_read_vbl_sl(reader->file);
        if (!id) break;
        if (UNLIKELY(ids->size == ids->capacity)) u64_vec_reserve(ids, 2 * ids->capacity);
        ids->data[ids->size++] = id;
    }
}

// Reads the next record into reader->record, or sets reader->end_reached.
static void load_record(fragment_reader* reader) {
    if (reader->end_reached) return;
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
            read_ids(reader);
            record->hints = reader->ids->data;
            record->nb_hints = reader->ids->size;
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
