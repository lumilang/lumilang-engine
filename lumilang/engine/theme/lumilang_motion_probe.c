/* A main() around lumilang_motion.c, so lumilang/test_motion.py can ask the panel's
 * own deriver what it thinks and compare with lumilang/motion.py. Links it and lumilang_theme.c.
 *
 *   probe role   <role> <display> <period_ms>   -> "<ms> <curve>"
 *   probe kinds  <display>                       -> one advertised kind per line
 *   probe flow   <display> <magnitude_x1000>     -> "<loop_ms>"
 *   probe follow <a_ms> <b_ms>                   -> "<period_ms>"
 *   probe eased  <display> <curve> <ms>          -> "<ms> <curve>"
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_imath.h"   /* lumilang_name_index() */
#include "theme/lumilang_motion.h"

static uint32_t num(const char *s)
{
    return (uint32_t) strtoul(s, NULL, 10);
}

/* The probe's own names: the engine reads none of them. */
static bool lumilang_motion_role_from(const char *s, lumilang_motion_role_t *out)
{
    int index = lumilang_name_index(LUMILANG_MOTION_ROLES, sizeof *LUMILANG_MOTION_ROLES, LUMILANG_MOTION_ROLE_COUNT, s);
    if (index >= 0) *out = (lumilang_motion_role_t) index;
    return index >= 0;
}

static const char *lumilang_curve_name(lumilang_curve_t curve)
{
    unsigned c = (unsigned) curve;
    return c < sizeof LUMILANG_CURVES / sizeof LUMILANG_CURVES[0] ? LUMILANG_CURVES[c] : "?";
}

int main(int argc, char **argv)
{
    lumilang_display_t d;
    lumilang_motion_role_t r;
    if (argc >= 4 && !strcmp(argv[1], "follow")) {
        printf("%u\n", (unsigned) lumilang_motion_follow_period(num(argv[2]), num(argv[3])));
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "kinds") && lumilang_theme_display_from(argv[2], &d)) {
        const char *const *kinds;
        int n = lumilang_motion_kinds(d, &kinds);
        for (int i = 0; i < n; i++) {
            printf("%s\n", kinds[i]);
        }
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "flow") && lumilang_theme_display_from(argv[2], &d)) {
        printf("%u\n", (unsigned) lumilang_motion_flow_loop_ms(d, num(argv[3])));
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "reveal") && lumilang_theme_display_from(argv[2], &d)) {
        printf("%u\n", (unsigned) lumilang_motion_reveal_delay_ms(d, num(argv[3])));
        return 0;
    }
    lumilang_curve_t c;
    if (argc >= 5 && !strcmp(argv[1], "eased") && lumilang_theme_display_from(argv[2], &d)
        && lumilang_curve_from(argv[3], &c)) {
        lumilang_motion_t m = lumilang_motion_eased(d, c, num(argv[4]));
        printf("%u %s\n", (unsigned) m.ms, lumilang_curve_name(m.curve));
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "role") && lumilang_motion_role_from(argv[2], &r)
        && lumilang_theme_display_from(argv[3], &d)) {
        lumilang_motion_t m = lumilang_motion_for(r, d, num(argv[4]));
        printf("%u %s\n", (unsigned) m.ms, lumilang_curve_name(m.curve));
        return 0;
    }
    fprintf(stderr, "usage: %s role <role> <display> <period> | kinds <display> | "
                    "flow <display> <x1000> | follow <a> <b> | eased <display> <curve> <ms>\n", argv[0]);
    return 2;
}
