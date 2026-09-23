/* The connector router: a `line`'s points computed from the layout.
 *
 * Pure over its inputs - rectangles in, polylines out, integer pixels, no
 * LVGL - so lumilang/test_route.py holds it to lumilang/route.py's output
 * exactly. SPEC.md 7 names the model and the prior art it follows. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "theme/lumilang_route_data.h"

typedef enum { LUMILANG_SIDE_N = 0, LUMILANG_SIDE_E, LUMILANG_SIDE_S, LUMILANG_SIDE_W, LUMILANG_SIDE_ANY } lumilang_side_t;
typedef enum { LUMILANG_ROUTE_CURVE = 0, LUMILANG_ROUTE_ORTHO, LUMILANG_ROUTE_STRAIGHT } lumilang_route_shape_t;

typedef struct { int32_t x, y, w, h; } lumilang_rect_t;
typedef struct { int32_t x, y; } lumilang_pt_t;

typedef struct {
    const char *id;
    uint8_t from, to;           /* indexes into the anchors */
    lumilang_side_t from_port, to_port;   /* LUMILANG_SIDE_ANY: pick the shortest */
    lumilang_route_shape_t shape;
    int32_t thickness;          /* px: the widest thing painted along it */
} lumilang_route_in_t;

typedef struct {
    lumilang_side_t from_side, to_side;
    lumilang_pt_t port[2];
    uint8_t lane;
    uint8_t n;
    lumilang_pt_t pt[LUMILANG_ROUTE_CURVE_SEGMENTS + 1];
} lumilang_route_out_t;

typedef struct {
    uint8_t anchor;
    lumilang_side_t side;
    uint8_t routes;
    int32_t shortfall;
} lumilang_route_finding_t;

typedef struct {
    lumilang_route_out_t route[LUMILANG_ROUTE_MAX_ROUTES];
    lumilang_route_finding_t finding[LUMILANG_ROUTE_MAX_ROUTES * 2];
    uint8_t n_findings;
    uint32_t fingerprint;
} lumilang_route_result_t;

/* Route every connector at once: ports and lanes depend on all of them.
 * `anchors` are the elements by index (in id order, ascending); routes
 * are processed in ascending id order, which the caller guarantees. */
void lumilang_route(const lumilang_rect_t *anchors, int n_anchors,
                 const lumilang_route_in_t *routes, int n_routes,
                 int32_t gap, lumilang_rect_t bounds, lumilang_route_result_t *out);

/* The same hash lumilang/route.py computes over the anchor rectangles, the
 * bounds and the gap: identical means the last polylines still hold. */
uint32_t lumilang_route_fingerprint(const lumilang_rect_t *anchors, int n_anchors,
                                 lumilang_rect_t bounds, int32_t gap);

bool lumilang_side_from(const char *s, lumilang_side_t *out);
const char *lumilang_side_name(lumilang_side_t s);
bool lumilang_route_shape_from(const char *s, lumilang_route_shape_t *out);

/* HOW FAR A CURVE'S OWN FLATTENING (and, downstream, a simplify pass) MAY
 * MISS THE TRUE BEZIER, as a percentage of the resolved stroke/flow width -
 * never a pixel constant. Shared by lumilang_route.c's adaptive flattening and
 * panel/main/lumilang_style.inc's route_simplify(), one definition so the two
 * cannot drift apart. 10%, not the 25% a flow particle would tolerate: the
 * particle is at its quantisation floor from 5% up, so the binding
 * consumer is the eye at full opacity, where 10% holds the worst corner
 * cut sub-pixel (0.50 px against 25%'s 1.70) for nine tenths of the
 * saving. research/lvgl-polyline.md */
#define LUMILANG_ROUTE_SIMPLIFY_PCT 10
