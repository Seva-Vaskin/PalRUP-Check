
#include <stdio.h>
#include <stdlib.h>
#include "utils/define.h"
#include "utils/palrup_utils.h"
#include "file_reader.h"

file_reader* file_reader_init(u64 buffer_size_bytes, FILE* file, int pal_id) {
    (void)pal_id;
    struct file_reader* reader = (struct file_reader*)palrup_utils_malloc(sizeof(struct file_reader));
    reader->file = file;
    reader->buffer = (char*)palrup_utils_malloc(buffer_size_bytes);
    setvbuf(reader->file, reader->buffer, _IOFBF, buffer_size_bytes);
    return reader;
}
void file_reader_end(file_reader* reader) {
    fclose(reader->file);
    free(reader->buffer);
    free(reader);
}

bool file_reader_eof_reached(file_reader* reader) {
    return feof(reader->file);
}
bool file_reader_peek_eof(file_reader* reader) {
    char c = fgetc(reader->file);
    ungetc(c, reader->file);
    return file_reader_eof_reached(reader);
}
