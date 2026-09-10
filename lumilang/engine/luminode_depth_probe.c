/* A main() around luminode_parse(), so lumilang/test_lumilang.py can ask the panel's
 * own JSON depth counter what it thinks of a document and compare that with
 * lumilangcheck's json_depth()/luminode_max_depth() - the same shape
 * lumilang_theme_probe.c already uses to hold lumilang/theme.py to
 * panel/main/theme/'s own derivation. It links nothing but luminode.c and the
 * generated key/value tables (no cJSON), so it builds and runs in a tinylab
 * in a fraction of a second. @req CAP-4
 *
 *   luminode_depth_probe < doc.json
 *
 * Reads one JSON document from stdin and prints luminode_strerror() of what
 * luminode_parse() returned - "ok" on success, "nested deeper than
 * LUMINODE_MAX_DEPTH" past the boundary, or one of its other strings
 * otherwise. luminode_parse() already refuses anything over LUMINODE_MAX_TEXT, so
 * this does not duplicate that bound - it reads one byte past it and lets
 * luminode_parse() say so.
 */
#include <stdio.h>
#include <stdlib.h>

#include "luminode.h"

int main(void)
{
    size_t cap = (size_t) LUMINODE_MAX_TEXT + 2;
    char *buf = malloc(cap);
    if (!buf) { fprintf(stderr, "out of memory\n"); return 2; }

    size_t len = fread(buf, 1, cap, stdin);

    luminode_err_t err = LUMINODE_OK;
    luminode_doc_t *d = luminode_parse(buf, len, &err);
    if (d) luminode_free(d);
    free(buf);

    printf("%s\n", luminode_strerror(err));
    return 0;
}
