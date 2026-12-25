/* A main() around lumilang_route.c, so lumilang/test_route.py can ask the panel's
 * own router what it thinks and compare with lumilang/route.py. Links only it.
 *
 * stdin, one item per line, anchors and routes in ascending id order:
 *   anchor <id> <x> <y> <w> <h>
 *   route  <id> <from-index> <to-index> <from-port|-> <to-port|-> <shape> <thickness>
 *   gap <px>
 *   bounds <x> <y> <w> <h>
 * stdout:
 *   R <id> <from-side> <to-side> <px0> <py0> <px1> <py1> <lane> <n> <x y>...
 *   F <anchor-index> <side> <routes> <shortfall>
 *   H <fingerprint>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_imath.h"   /* LUMILANG_NAME_INDEX() */
#include "theme/lumilang_route.h"

/* The probe's own names: the engine reads none of them. */
static const char *const SHAPE_NAMES[] = {"curve", "ortho", "straight"};

static bool lumilang_route_shape_from(const char *s, lumilang_route_shape_t *out)
{
    int index = LUMILANG_NAME_INDEX(SHAPE_NAMES, s);
    if (index >= 0) *out = (lumilang_route_shape_t) index;
    return index >= 0;
}

int main(void)
{
    static lumilang_rect_t anchors[LUMILANG_ROUTE_MAX_ANCHORS];
    static lumilang_route_in_t routes[LUMILANG_ROUTE_MAX_ROUTES];
    static char ids[LUMILANG_ROUTE_MAX_ROUTES][32];
    static lumilang_route_result_t out;
    int na = 0, nr = 0;
    int32_t gap = 0;
    lumilang_rect_t bounds = {0, 0, 0, 0};
    char line[256], kind[16], id[32], fp[8], tp[8], shape[16];
    while (fgets(line, sizeof line, stdin)) {
        if (sscanf(line, "%15s", kind) != 1) continue;
        if (!strcmp(kind, "anchor") && na < LUMILANG_ROUTE_MAX_ANCHORS) {
            lumilang_rect_t *r = &anchors[na];
            if (sscanf(line, "%*s %31s %d %d %d %d", id, &r->x, &r->y, &r->w, &r->h) == 5) na++;
        } else if (!strcmp(kind, "route") && nr < LUMILANG_ROUTE_MAX_ROUTES) {
            lumilang_route_in_t *r = &routes[nr];
            int from, to, t;
            if (sscanf(line, "%*s %31s %d %d %7s %7s %15s %d", ids[nr], &from, &to, fp, tp, shape, &t) == 7) {
                r->id = ids[nr]; r->from = (uint8_t) from; r->to = (uint8_t) to;
                r->from_port = LUMILANG_SIDE_ANY; r->to_port = LUMILANG_SIDE_ANY;
                if (strcmp(fp, "-")) lumilang_side_from(fp, &r->from_port);
                if (strcmp(tp, "-")) lumilang_side_from(tp, &r->to_port);
                r->shape = LUMILANG_ROUTE_CURVE;
                lumilang_route_shape_from(shape, &r->shape);
                r->thickness = t;
                nr++;
            }
        } else if (!strcmp(kind, "gap")) {
            sscanf(line, "%*s %d", &gap);
        } else if (!strcmp(kind, "bounds")) {
            sscanf(line, "%*s %d %d %d %d", &bounds.x, &bounds.y, &bounds.w, &bounds.h);
        }
    }
    lumilang_route(anchors, na, routes, nr, gap, bounds, &out);
    for (int i = 0; i < nr; i++) {
        const lumilang_route_out_t *r = &out.route[i];
        printf("R %s %s %s %d %d %d %d %d %d", routes[i].id, lumilang_side_name(r->from_side),
               lumilang_side_name(r->to_side), r->port[0].x, r->port[0].y, r->port[1].x, r->port[1].y,
               r->lane, r->n);
        for (int k = 0; k < r->n; k++) printf(" %d %d", r->pt[k].x, r->pt[k].y);
        printf("\n");
    }
    for (int i = 0; i < out.n_findings; i++) {
        const lumilang_route_finding_t *f = &out.finding[i];
        printf("F %d %s %d %d\n", f->anchor, lumilang_side_name(f->side), f->routes, f->shortfall);
    }
    printf("H %u\n", (unsigned) out.fingerprint);
    return 0;
}
