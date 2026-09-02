/* A main() around lumilang_theme.c, so lumilang/test_theme.py can ask the panel's
 * own deriver what it thinks and compare that with lumilang/theme.py.
 *
 * It is here rather than in the test because the thing under test is C: a
 * probe written in the test's language would be testing a third
 * implementation. It links nothing but libm and lumilang_theme.c, so it runs
 * anywhere a compiler does, which is the point - the agreement between the
 * two derivations is checked in a tinylab, on every branch, in under a second.
 *
 *   probe <direction> <seed|-> <mode> <display> <palette>
 *
 * prints one "name #rrggbb" line per token, plus the theme id.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "theme/lumilang_theme.h"

int main(int argc, char **argv)
{
    if (argc < 6) {
        fprintf(stderr, "usage: %s <direction> <seed|-> <mode> <display> <palette>\n", argv[0]);
        return 2;
    }
    uint32_t seed = LUMILANG_SEED_DEFAULT;
    if (strcmp(argv[2], "-") != 0)
        seed = (uint32_t) strtoul(argv[2][0] == '#' ? argv[2] + 1 : argv[2], NULL, 16);
    lumilang_mode_t mode;
    lumilang_display_t disp;
    if (!lumilang_theme_mode_from(argv[3], &mode)) { fprintf(stderr, "bad mode\n"); return 2; }
    if (!lumilang_theme_display_from(argv[4], &disp)) { fprintf(stderr, "bad display\n"); return 2; }
    if (!lumilang_theme_set(argv[1], seed, mode, disp, argv[5])) {
        /* The refusal carries the token, the constraint, the floor and the
         * display class. Printing the closest miss instead would be the exact
         * failure this probe exists to make visible. */
        const char *why = lumilang_theme_error();
        fprintf(stderr, "refused: %s\n", why && *why ? why : "unknown direction or palette");
        return 1;
    }
    printf("id %s\n", lumilang_theme_id());
    for (int i = 0; i < lumilang_theme_count(); i++)
        printf("%s #%06x\n", lumilang_theme_name_at(i), lumilang_theme_rgb_at(i));
    return 0;
}
