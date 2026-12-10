#pragma once

#include <stdio.h>
#include <stdlib.h>
#include "utils/define.h"
#include "utils/palrup_utils.h"

struct file_reader {
    FILE* file;
    char* buffer;
};
typedef struct file_reader file_reader;

file_reader* file_reader_init(u64 buffer_size_bytes, FILE* file, int pal_id);
void file_reader_end(file_reader* reader);

bool file_reader_eof_reached(file_reader* reader);
bool file_reader_peek_eof(file_reader* reader);

static inline char file_reader_read_vbl_char(file_reader* reader) {
    return UNLOCKED_IO(fgetc)(reader->file);
}
static inline u64 file_reader_read_vbl_sl(file_reader* reader) {
    u64 coefficient = 1;
    unsigned long tmp = 0;
    char c = UNLOCKED_IO(fgetc)(reader->file);

    while (c & 128) {
        tmp += coefficient * (c & 127);
        coefficient *= 128;
        c = UNLOCKED_IO(fgetc)(reader->file);
    }
    tmp += coefficient * c;

    // calculate sign. odds map to negatives, even to positive
    if (tmp % 2)
        return -(long)((tmp - 1) / 2);
    return (long)(tmp / 2);
}
static inline int file_reader_read_vbl_int(file_reader* reader) {
    u64 coefficient = 1;
    unsigned int tmp = 0;
    char c = UNLOCKED_IO(fgetc)(reader->file);

    while (c & 128) {
        tmp += coefficient * (c & 127);
        coefficient *= 128;

        c = UNLOCKED_IO(fgetc)(reader->file);
    }
    tmp += coefficient * c;

    // calculate sign. odds map to negatives, even to positive
    if (tmp % 2)
        return -(int)((tmp - 1) / 2);
    return (int)(tmp / 2);
}
