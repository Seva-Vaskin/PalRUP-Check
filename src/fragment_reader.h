#pragma once

#include <stdbool.h>

#include "utils/define.h"

#define COMPRESSED_FRAGMENT_SUFFIX ".vg"

// One record of a proof fragment.
//   kind                     format  id   lits             hints  deleted_ids
//   TRUSTED_CHK_CLS_PRODUCE  LRUP    yes  clause           yes    -
//   TRUSTED_CHK_CLS_PRODUCE  DRUP    yes  clause           -      -
//   TRUSTED_CHK_CLS_IMPORT   both    yes  clause           -      -
//   TRUSTED_CHK_CLS_DELETE   LRUP    -    -                -      yes
//   TRUSTED_CHK_CLS_DELETE   DRUP    -    deleted clause   -      -
struct fragment_record {
    char kind;
    u64 id;
    int* lits;
    u64 nb_lits;
    u64* hints;
    u64 nb_hints;
    u64* deleted_ids;
    u64 nb_deleted_ids;
};

typedef struct fragment_reader fragment_reader;

fragment_reader* fragment_reader_open(const char* path, bool drup, bool skip_hints, u64 buffer_size_bytes);
fragment_reader* fragment_reader_open_plain_or_compressed(const char* path, bool drup, bool skip_hints,
                                                          u64 buffer_size_bytes);

struct fragment_record* fragment_reader_next(fragment_reader* reader);
bool fragment_reader_at_end(fragment_reader* reader);

void fragment_reader_end(fragment_reader* reader);
