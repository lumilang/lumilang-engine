/* A main() around lumilang_theme.c, so lumilang/test_theme.py can ask the panel's
 * own deriver what it thinks and compare that with lumilang/theme.py.
 *
 * It is here rather than in the test because the thing under test is C: a
 * probe written in the test's language would be testing a third
 * implementation. It links nothing but libm and lumilang_theme.c, so it runs
 * anywhere a compiler does, which is the point - the agreement between the
 * two derivations is checked in a tinylab, on every branch, in under a second.
 *
 *   probe <direction> <seed|-> <mode> <display> <palette> [<token>=<#rrggbb>...]
 *
 * prints one "name #rrggbb" line per token, plus the theme id; given colours
 * (UI-61) add a "walked name #given #shown" line for each the floors moved.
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
    lumilang_theme_given_t given[32];
    lumilang_theme_walk_t walked[32];
    int n = 0;
    for (int i = 6; i < argc && n < 32; i++) {
        const char *eq = strchr(argv[i], '=');
        for (int t = 0; eq && t < lumilang_theme_count(); t++) {
            if (strlen(lumilang_theme_name_at(t)) == (size_t) (eq - argv[i]) &&
                !strncmp(lumilang_theme_name_at(t), argv[i], (size_t) (eq - argv[i]))) {
                lumilang_theme_given_t g = {(uint8_t) t, (uint32_t) strtoul(eq + 2, NULL, 16)};
                given[n++] = g;
            }
        }
    }
    int nw = n ? lumilang_theme_give(seed, mode, given, n, walked) : 0;
    if (nw < 0) {
        fprintf(stderr, "refused: %s\n", lumilang_theme_error());
        return 1;
    }
    printf("id %s\n", lumilang_theme_id());
    for (int i = 0; i < lumilang_theme_count(); i++)
        printf("%s #%06x\n", lumilang_theme_name_at(i), lumilang_theme_rgb_at(i));
    for (int i = 0; i < nw; i++)
        printf("walked %s #%06x #%06x\n", lumilang_theme_name_at(walked[i].tok),
               (unsigned) walked[i].given, (unsigned) walked[i].shown);
    return 0;
}
