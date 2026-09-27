/* A main() around luminode's stream, so lumilang/test_lumilang.py can ask the panel's
 * own JSON depth counter what it thinks of a document and compare that with
 * lumilangcheck's json_depth()/luminode_max_depth() - the same shape
 * lumilang_theme_probe.c already uses to hold lumilang/theme.py to
 * panel/main/theme/'s own derivation. It links nothing but luminode.c and the
 * generated key/value tables (no cJSON), so it builds and runs in a tinylab
 * in a fraction of a second. @req CAP-4
 *
 *   luminode_depth_probe < doc.json
 *
 * Feeds stdin to the parser as it reads it and prints luminode_strerror() of
 * the outcome - "ok" on success, "nested deeper than LUMINODE_MAX_DEPTH" past
 * the boundary, or one of its other strings otherwise.
 */
#include <stdio.h>

#include "luminode.h"

int main(void)
{
    char buf[1024];
    size_t n;
    luminode_stream_t *s = luminode_stream_new();
    while (s && (n = fread(buf, 1, sizeof buf, stdin)) > 0) luminode_stream_feed(s, buf, n);
    luminode_err_t err = LUMINODE_OK;
    luminode_free(luminode_stream_finish(s, &err));
    printf("%s\n", luminode_strerror(err));
    return 0;
}
