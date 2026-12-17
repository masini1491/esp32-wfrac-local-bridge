#ifndef GATEA_D2_RECEIPT_FORMAT_H
#define GATEA_D2_RECEIPT_FORMAT_H

#include <stdbool.h>
#include <stdio.h>

typedef struct {
    unsigned first_close_ordinal; /* Zero means the callback was not observed. */
    int first_close_return;
    int explicit_close_return;
    int cleanup_return;
} receipt_oracle_t;

static inline void receipt_case(FILE *out, unsigned scheme, unsigned witness,
                                bool passed, const receipt_oracle_t *oracle)
{
    bool first_close_seen = oracle && oracle->first_close_ordinal != 0;
    fprintf(out, "{\"scheme\":%u,\"witness\":%u,\"result\":\"%s\",",
            scheme, witness, passed && first_close_seen ? "PASS" : "FAIL");
    if (first_close_seen) {
        fprintf(out, "\"first_close_ordinal\":%u,\"first_close_return\":%d,",
                oracle->first_close_ordinal, oracle->first_close_return);
    } else {
        fputs("\"first_close_ordinal\":null,\"first_close_return\":null,", out);
    }
    if (oracle) {
        fprintf(out, "\"explicit_close_return\":%d,\"cleanup_return\":%d,",
                oracle->explicit_close_return, oracle->cleanup_return);
    } else {
        fputs("\"explicit_close_return\":null,\"cleanup_return\":null,", out);
    }
    fputs("\"quiescence\":\"UNPROVEN\"}\n", out);
}

static inline void receipt_summary(FILE *out, unsigned passed)
{
    fprintf(out, "{\"total\":6,\"passed\":%u,\"failed\":%u}\n", passed, 6 - passed);
}

#endif
