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
 *   probe --sweep <n>
 *   probe --apca          (built with -DLUMILANG_THEME_PROBE)
 *
 * prints one "name #rrggbb" line per token, plus the theme id; given colours
 * (UI-61) add a "walked name #given #shown" line for each the floors moved.
 * --sweep derives n LCG seeds in every direction, mode and display class, each
 * colour one again with three given colours from the next look, one line each: test_theme.py's
 * sweep() is the same lines from theme.py. --apca reads "rrggbb rrggbb" pairs (text, ground) on stdin and
 * prints each Lc as its Q30 integer, which test_theme.py holds to theme.py's apca_fixed().
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_theme.h"

static void dump(void)
{
    for (int i = 0; i < lumilang_theme_count(); i++) printf(" %06x", (unsigned) lumilang_theme_rgb_at(i));
}

static int sweep(int n)
{
    static const char *const DIRS[] = {"hearth", "instrument", "lumen", "enamel", "signal", "lantern"};
    static const uint32_t GIV[] = {0x000000, 0xffffff, 0x808080, 0x111111, 0xfafafa, 0x03a9f4, 0xff0000, 0x1c1c1c, 0xf0f0f0};
    uint32_t x = 12345;
    for (int k = 0; k < n; k++) {
        x = x * 1103515245u + 12345u;
        uint32_t seed = (x >> 4) & 0xffffff;
        for (int d = 0; d < 6; d++)
            for (int m = 0; m < 3; m++)
                for (int disp = 0; disp < 4; disp++) {
                    const char *pal = disp == 3 ? (k & 1 ? "bwr" : "bwry") : NULL;
                    bool ok = lumilang_theme_set(DIRS[d], seed, (lumilang_mode_t) m, (lumilang_display_t) disp, pal);
                    printf("T %s %06x %d %d %d", DIRS[d], (unsigned) seed, m, disp, ok);
                    if (ok) dump(); else printf(" %s", lumilang_theme_error());
                    printf("\n");
                    if (!ok || disp != 0) continue;
                    lumilang_theme_given_t g[3] = {
                        {0, GIV[k % 9]}, {1, GIV[(k / 9) % 9]},
                        {(uint8_t) (k % lumilang_theme_count()), (x >> 3) & 0xffffff}};
                    lumilang_theme_walk_t w[32];
                    /* From another look, so the pinned G lines hold give_look() to set() then give(). */
                    lumilang_theme_set(DIRS[(d + 1) % 6], seed, (lumilang_mode_t) m, LUMILANG_DISPLAY_COLOUR, NULL);
                    int nw = lumilang_theme_give_look(DIRS[d], seed, (lumilang_mode_t) m, g, 3, w);
                    printf("G %d", nw);
                    if (nw >= 0) {
                        dump();
                        for (int i = 0; i < nw; i++)
                            printf(" w%d:%06x>%06x", w[i].tok, (unsigned) w[i].given, (unsigned) w[i].shown);
                    } else {
                        printf(" %s", lumilang_theme_error());
                    }
                    printf("\n");
                }
    }
    return 0;
}

#ifdef LUMILANG_THEME_PROBE
int64_t lumilang_theme_probe_apca(uint32_t txt, uint32_t bg);

static int contrast_lines(void)
{
    unsigned text, ground;
    while (scanf("%6x %6x", &text, &ground) == 2)
        printf("%lld\n", (long long) lumilang_theme_probe_apca(text, ground));
    return 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--sweep")) return sweep(atoi(argv[2]));
#ifdef LUMILANG_THEME_PROBE
    if (argc == 2 && !strcmp(argv[1], "--apca")) return contrast_lines();
#endif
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
