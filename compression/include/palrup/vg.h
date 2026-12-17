#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum vg_record_kind { VG_ADD = 'a', VG_IMPORT = 'i', VG_DELETE = 'd' } vg_record_kind;

typedef struct vg_record {
    vg_record_kind kind;
    uint64_t clause_id;
    int32_t *literals;
    uint32_t nb_literals;
    uint64_t *hints;
    uint32_t nb_hints;
    uint64_t *deleted_ids;
    uint32_t nb_deleted_ids;
} vg_record;

typedef struct vg_reader vg_reader;

vg_reader *vg_reader_init(FILE *file, bool skip_hints);

bool vg_reader_next(vg_reader *reader, vg_record *record);

void vg_reader_end(vg_reader *reader);

typedef struct vg_writer vg_writer;

vg_writer *vg_writer_create(const char *path, uint32_t nb_variables, uint64_t nb_original_clauses,
                            uint32_t nb_solvers);

bool vg_writer_add(vg_writer *writer, uint64_t clause_id, const int32_t *literals, uint32_t nb_literals,
                   const uint64_t *hints, uint32_t nb_hints);

bool vg_writer_import(vg_writer *writer, uint64_t clause_id, const int32_t *literals, uint32_t nb_literals);

bool vg_writer_delete(vg_writer *writer, const uint64_t *deleted_ids, uint32_t nb_deleted_ids);

bool vg_writer_close(vg_writer *writer);

#ifdef __cplusplus
}
#endif
