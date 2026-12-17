
#include <stdlib.h>
#include <string.h>

#include "../src/utils/palrup_utils.h"
#include "../src/clause_flat.h"
#include "../src/siphash.h"
#include "../src/fragment_reader.h"

// TODO: make runtime option
bool drup = false;

char* PATH_IN;
char* PATH_OUT;

fragment_reader* reader;

int main(int argc, char *argv[]) {
    if (argc == 2) {
        // INIT
        PATH_IN = argv[1];
        PATH_OUT = palrup_utils_malloc(1024 * sizeof(char));
        snprintf(PATH_OUT, 1024, "%s.txt", PATH_IN);
        printf("* Set outpath to %s\n", PATH_OUT);
    } else if (argc == 3) {
        PATH_IN = argv[1];
        PATH_OUT = argv[2];
    } else {
        printf("* [ERROR] Need arguments <path_in> and <path_out>. ABORT.\n");
        abort();
    }
    
    // open files
    FILE* output = fopen(PATH_OUT, "w");
    
    // check for format drup
    size_t in_length = strlen(PATH_IN);
    size_t suffix_len = strlen(DRUP_FRAGMENT_NAME);
    drup = !memcmp(PATH_IN + in_length - suffix_len, DRUP_FRAGMENT_NAME, strlen(DRUP_FRAGMENT_NAME));
    printf("* recognized %s format\n", drup ? DRUP_FORMAT : LRUP_FORMAT);

    reader = fragment_reader_open(PATH_IN, drup, false, 1048576);
    if (!reader) {
        printf("* [ERROR] Could not open input file at %s. ABORT.\n", PATH_IN);
        abort();
    }

    if (!output) {
        printf("* [ERROR] Could not open output file at %s. ABORT.\n", PATH_OUT);
    }

    siphash_init(SECRET_KEY);
    size_t nb_produced = 0, nb_imported = 0, nb_deleted = 0;

    while (true) {
        struct fragment_record* record = fragment_reader_next(reader);
        if (!record) {
            u8* sig = siphash_digest();
            
            printf("* Meta information on %s:\n", PATH_IN);
            printf("   - %lu clauses produced\n", nb_produced);
            printf("   - %lu clauses imported\n", nb_imported);
            printf("   - %lu clauses deleted\n", nb_deleted);
            printf("   - signature: %i, %i, %i, %i\n",
                   (unsigned int)sig[0], (unsigned int)sig[4], (unsigned int)sig[8], (unsigned int)sig[12]);

            break;

        } else if (record->kind == TRUSTED_CHK_CLS_PRODUCE) {
            u64 id = record->id;
            siphash_update((u8*)&id, sizeof(u64));
            fprintf(output, "%c %lu", record->kind, id);
            for (u64 i = 0; i < record->nb_lits; i++)
                fprintf(output, " %i", record->lits[i]);
            fprintf(output, " 0");
            siphash_update((u8*)record->lits, record->nb_lits * sizeof(int));

            if (!drup) {
                for (u64 i = 0; i < record->nb_hints; i++)
                    fprintf(output, " %lu", record->hints[i]);
                fprintf(output, " 0");
            }

            fprintf(output, "\n");
            nb_produced++;

        } else if (record->kind == TRUSTED_CHK_CLS_IMPORT) {
            fprintf(output, "%c %lu", record->kind, record->id);
            for (u64 i = 0; i < record->nb_lits; i++)
                fprintf(output, " %i", record->lits[i]);
            fprintf(output, " 0\n");
            nb_imported++;

        } else {    // TRUSTED_CHK_CLS_DELETE
            fprintf(output, "%c", record->kind);

            if (!drup) {
                for (u64 i = 0; i < record->nb_deleted_ids; i++)
                    fprintf(output, " %lu", record->deleted_ids[i]);
                nb_deleted += record->nb_deleted_ids;
            } else {
                for (u64 i = 0; i < record->nb_lits; i++)
                    fprintf(output, " %i", record->lits[i]);
                nb_deleted++;
            }

            fprintf(output, " 0\n");
        }
    }

    fragment_reader_end(reader);
    siphash_free();
    fclose(output);
    exit(0);
}
