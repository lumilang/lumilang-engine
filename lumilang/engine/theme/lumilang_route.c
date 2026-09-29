/* The connector router, twinned with lumilang/route.py; lumilang_route.h says what it does. */
#include "theme/lumilang_route.h"

#include <string.h>

/* Python's floor division, for the few places a value can be negative. */
static int32_t fdiv(int32_t a, int32_t b)
{
    int32_t q = a / b, r = a % b;
    return (r != 0 && ((r < 0) != (b < 0))) ? q - 1 : q;
}

static int32_t isqrt32(int64_t n)
{
    if (n <= 0) return 0;
    int64_t x = n, y = (x + 1) / 2;
    while (y < x) { x = y; y = (x + n / x) / 2; }
    return (int32_t) x;
}

static lumilang_pt_t side_center(lumilang_rect_t r, lumilang_side_t s)
{
    lumilang_pt_t p = {r.x + r.w / 2, r.y};
    switch (s) {
    case LUMILANG_SIDE_S: p.y = r.y + r.h; break;
    case LUMILANG_SIDE_W: p.x = r.x; p.y = r.y + r.h / 2; break;
    case LUMILANG_SIDE_E: p.x = r.x + r.w; p.y = r.y + r.h / 2; break;
    default: break;
    }
    return p;
}

/* (start, length) of a side along its own axis; axis 0 is x. */
static void side_span(lumilang_rect_t r, lumilang_side_t s, int32_t *start, int32_t *len, int *axis)
{
    if (s == LUMILANG_SIDE_N || s == LUMILANG_SIDE_S) { *start = r.x; *len = r.w; *axis = 0; }
    else { *start = r.y; *len = r.h; *axis = 1; }
}

static lumilang_pt_t normal_of(lumilang_side_t s)
{
    lumilang_pt_t n = {0, 0};
    switch (s) {
    case LUMILANG_SIDE_N: n.y = -1; break;
    case LUMILANG_SIDE_S: n.y = 1; break;
    case LUMILANG_SIDE_W: n.x = -1; break;
    default: n.x = 1; break;
    }
    return n;
}

static int64_t dist2(lumilang_pt_t a, lumilang_pt_t b)
{
    int64_t dx = a.x - b.x, dy = a.y - b.y;
    return dx * dx + dy * dy;
}

static void shortest_sides(lumilang_rect_t a, lumilang_rect_t b, lumilang_side_t *sa, lumilang_side_t *sb)
{
    int64_t best = -1;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            int64_t d = dist2(side_center(a, (lumilang_side_t) i), side_center(b, (lumilang_side_t) j));
            if (best < 0 || d < best) { best = d; *sa = (lumilang_side_t) i; *sb = (lumilang_side_t) j; }
        }
    }
}

static lumilang_pt_t on_side(lumilang_rect_t r, lumilang_side_t s, int32_t along)
{
    lumilang_pt_t p = {along, r.y};
    switch (s) {
    case LUMILANG_SIDE_S: p.y = r.y + r.h; break;
    case LUMILANG_SIDE_W: p.x = r.x; p.y = along; break;
    case LUMILANG_SIDE_E: p.x = r.x + r.w; p.y = along; break;
    default: break;
    }
    return p;
}

/* What the router carries per route while it works. */
typedef struct {
    const lumilang_route_in_t *in;
    lumilang_side_t s0, s1;
    int32_t far_pos;            /* the far endpoint along this end's side axis */
} work_t;

/* One (anchor, side) group's members, sorted by (far_pos, id, index, end). */
typedef struct { int32_t far; const char *id; int route; int end; } member_t;

static int member_before(const member_t *a, const member_t *b)
{
    if (a->far != b->far) return a->far < b->far;
    int c = strcmp(a->id, b->id);
    if (c != 0) return c < 0;
    if (a->route != b->route) return a->route < b->route;
    return a->end < b->end;
}

static int32_t far_along(const lumilang_rect_t *anchors, const work_t *w, int end)
{
    /* The far endpoint, measured along the axis of THIS end's side. */
    lumilang_side_t here = end == 0 ? w->s0 : w->s1;
    lumilang_side_t there = end == 0 ? w->s1 : w->s0;
    lumilang_rect_t far = anchors[end == 0 ? w->in->to : w->in->from];
    lumilang_pt_t c = side_center(far, there);
    return (here == LUMILANG_SIDE_N || here == LUMILANG_SIDE_S) ? c.x : c.y;
}

static void spread_ports(const lumilang_rect_t *anchors, int n_anchors, const work_t *w, int n,
                         int32_t gap, lumilang_route_result_t *out)
{
    for (int a = 0; a < n_anchors; a++) {
        for (int s = 0; s < 4; s++) {
            member_t m[LUMILANG_ROUTE_MAX_ROUTES * 2];
            int k = 0;
            for (int i = 0; i < n; i++) {
                for (int end = 0; end < 2; end++) {
                    int el = end == 0 ? w[i].in->from : w[i].in->to;
                    lumilang_side_t side = end == 0 ? w[i].s0 : w[i].s1;
                    if (el != a || side != (lumilang_side_t) s) continue;
                    member_t nm = {far_along(anchors, &w[i], end), w[i].in->id, i, end};
                    int j = k++;
                    while (j > 0 && member_before(&nm, &m[j - 1])) { m[j] = m[j - 1]; j--; }
                    m[j] = nm;
                }
            }
            if (!k) continue;
            int32_t start, len; int axis;
            side_span(anchors[a], (lumilang_side_t) s, &start, &len, &axis);
            int32_t needed = gap * (k - 1);
            for (int j = 0; j < k; j++) needed += w[m[j].route].in->thickness;
            if (needed <= len) {
                int32_t pos = start + (len - needed) / 2;
                for (int j = 0; j < k; j++) {
                    int32_t t = w[m[j].route].in->thickness;
                    out->route[m[j].route].port[m[j].end] = on_side(anchors[a], (lumilang_side_t) s, pos + t / 2);
                    pos += t + gap;
                }
            } else {
                if (out->n_findings < LUMILANG_ROUTE_MAX_ROUTES * 2) {
                    lumilang_route_finding_t *f = &out->finding[out->n_findings++];
                    f->anchor = (uint8_t) a; f->side = (lumilang_side_t) s;
                    f->routes = (uint8_t) k; f->shortfall = needed - len;
                }
                for (int j = 0; j < k; j++) {
                    int32_t along = start + (len * (j + 1)) / (k + 1);
                    out->route[m[j].route].port[m[j].end] = on_side(anchors[a], (lumilang_side_t) s, along);
                }
            }
        }
    }
}

/* (perpendicular distance from p to the chord0-chord1 line, times 16)
 * squared - panel/main/lumilang_style.inc's route_simplify() Douglas-Peucker
 * distance test, reused as-is so both it and this adaptive builder read
 * one convention. Matches lumilang/route.py's _flatness_d_sq() bit for bit. */
static int64_t flatness_d_sq(lumilang_pt_t chord0, lumilang_pt_t chord1, lumilang_pt_t p)
{
    int64_t dx = chord1.x - chord0.x, dy = chord1.y - chord0.y;
    int64_t len_sq = dx * dx + dy * dy;
    int64_t ex = p.x - chord0.x, ey = p.y - chord0.y;
    if (len_sq == 0) return (ex * ex + ey * ey) * 256;
    int64_t cross = dx * ey - dy * ex;
    return (cross * cross * 256) / len_sq;
}

static lumilang_pt_t mid_pt(lumilang_pt_t a, lumilang_pt_t b)
{
    return (lumilang_pt_t) { fdiv(a.x + b.x, 2), fdiv(a.y + b.y, 2) };
}

/* The fixed-point unit emit_recursive() carries its points in while it
 * subdivides: 1 unit = 1/SUBDIV_SCALE true pixel. mid_pt()'s plain
 * floor-average, applied directly to whole-pixel coordinates, discards up
 * to half a pixel per chop; four chained chops can misplace a point
 * enough to flip which way two neighbouring segments turn, even on a
 * curve that never reverses (@req UI-37, PR description has the measured
 * case). Scaling up first means each chop rounds off only a sub-pixel
 * fraction; descale_pt() is the one place true-pixel precision is spent.
 * lumilang/route.py's constant matches. */
#define SUBDIV_SCALE 64

static lumilang_pt_t scale_pt(lumilang_pt_t p)
{
    return (lumilang_pt_t) { p.x * SUBDIV_SCALE, p.y * SUBDIV_SCALE };
}

/* Round p (in SUBDIV_SCALE units) to the nearest whole pixel, ties away
 * from zero - C's truncating integer division does the rest once the
 * remainder is pre-biased by half a unit in p's own sign. */
static lumilang_pt_t descale_pt(lumilang_pt_t p)
{
    int32_t bx = p.x >= 0 ? SUBDIV_SCALE / 2 : -(SUBDIV_SCALE / 2);
    int32_t by = p.y >= 0 ? SUBDIV_SCALE / 2 : -(SUBDIV_SCALE / 2);
    return (lumilang_pt_t) { (p.x + bx) / SUBDIV_SCALE, (p.y + by) / SUBDIV_SCALE };
}

/* Plain recursive de Casteljau subdivision, depth-capped: test this
 * segment's own flatness once - within tolerance, or the depth budget is
 * spent - emit its endpoint into *out and return 1; otherwise split at the
 * midpoint and recurse left then right, in order, returning how many
 * points were written. No segment list, no per-iteration "which one is
 * worst" scan - the depth limit alone is the point budget (max_depth=4
 * -> at most 2**4 + 1 = 17 points, CURVE_SEGMENTS + 1 exactly, matching
 * lumilang_route_out_t.pt[]'s real capacity - a route line's ld->n_alloc is
 * sized to that, so overrunning it would silently truncate the tail of
 * the path in route_take()). p0/c0/c1/p3 arrive already in SUBDIV_SCALE
 * units (shape_points() scales them once on the way in) but flatness_d_sq()
 * is tested on a *descaled* copy of each, against the plain unscaled
 * tol_sq - not on the fixed-point values directly, which would push its
 * internal cross-product through SUBDIV_SCALE^4 and overflow int64_t on a
 * large panel (800x480, a real shipped size). Same integer de Casteljau
 * midpoint chop and floor-division as every other midpoint in this file,
 * so lumilang/route.py's _adaptive_flatten() matches bit for bit
 * (lumilang/test_route.py). A worst-deviation-first variant (an explicit
 * segment/score array, rescanned each split to pick which segment to
 * refine next) was tried and measured first - real gains on a
 * sharply-bending curve, but real compiled-code growth (+2,274 B / +2.8%,
 * one lvglcmp CAP-3 section) for a benefit invisible on most real routes.
 * This version still regresses that same CAP-3 section, but by less
 * (+1,896 B / +2.3%, measured identically) - the real esp32c3 firmware
 * build is 256 B smaller than before this change, but the host-build
 * CAP-3 gate and the embedded target disagree on direction here, and the
 * gate is the one that is named. @req UI-37 */
static int emit_recursive(lumilang_pt_t p0, lumilang_pt_t c0, lumilang_pt_t c1, lumilang_pt_t p3,
                          int64_t tol_sq, int max_depth, lumilang_pt_t *out)
{
    lumilang_pt_t p0d = descale_pt(p0), c0d = descale_pt(c0),
              c1d = descale_pt(c1), p3d = descale_pt(p3);
    if (max_depth <= 0 ||
        (flatness_d_sq(p0d, p3d, c0d) <= tol_sq && flatness_d_sq(p0d, p3d, c1d) <= tol_sq)) {
        out[0] = p3d;
        return 1;
    }
    lumilang_pt_t q0 = mid_pt(p0, c0), q1 = mid_pt(c0, c1), q2 = mid_pt(c1, p3);
    lumilang_pt_t r0 = mid_pt(q0, q1), r1 = mid_pt(q1, q2);
    lumilang_pt_t m = mid_pt(r0, r1);
    int n = emit_recursive(p0, q0, r0, m, tol_sq, max_depth - 1, out);
    n += emit_recursive(m, r1, q2, p3, tol_sq, max_depth - 1, out + n);
    return n;
}

static void shape_points(const work_t *w, lumilang_route_out_t *r)
{
    lumilang_pt_t p0 = r->port[0], p1 = r->port[1];
    if (w->in->shape == LUMILANG_ROUTE_STRAIGHT) {
        r->pt[0] = p0; r->pt[1] = p1; r->n = 2;
        return;
    }
    if (w->in->shape == LUMILANG_ROUTE_ORTHO) {
        if (w->s0 == LUMILANG_SIDE_N || w->s0 == LUMILANG_SIDE_S) {
            int32_t mid = fdiv(p0.y + p1.y, 2);
            r->pt[0] = p0; r->pt[1] = (lumilang_pt_t) {p0.x, mid};
            r->pt[2] = (lumilang_pt_t) {p1.x, mid}; r->pt[3] = p1;
        } else {
            int32_t mid = fdiv(p0.x + p1.x, 2);
            r->pt[0] = p0; r->pt[1] = (lumilang_pt_t) {mid, p0.y};
            r->pt[2] = (lumilang_pt_t) {mid, p1.y}; r->pt[3] = p1;
        }
        r->n = 4;
        return;
    }
    lumilang_pt_t n0 = normal_of(w->s0), n1 = normal_of(w->s1);
    int32_t d = isqrt32(dist2(p0, p1)) / 3;
    if (d < LUMILANG_ROUTE_REACH_PX) d = LUMILANG_ROUTE_REACH_PX;
    lumilang_pt_t c0 = {p0.x + n0.x * d, p0.y + n0.y * d};
    lumilang_pt_t c1 = {p1.x + n1.x * d, p1.y + n1.y * d};
    int32_t thickness = w->in->thickness > 1 ? w->in->thickness : 1;
    int32_t eps16 = thickness * 16 * LUMILANG_ROUTE_SIMPLIFY_PCT / 100;
    int64_t tol_sq = (int64_t) eps16 * eps16;
    r->pt[0] = p0;
    r->n = (uint8_t) (1 + emit_recursive(scale_pt(p0), scale_pt(c0), scale_pt(c1), scale_pt(p1),
                                         tol_sq, 4, &r->pt[1]));
}

/* Ortho routes whose middle segment shares a channel get parallel lanes with
 * edge-to-edge clearance of `gap`, ordered like their ports so lanes never
 * swap. */
static void assign_lanes(const work_t *w, int n, int32_t gap, lumilang_route_result_t *out)
{
    int32_t g = gap > 1 ? gap : 1;
    bool done[LUMILANG_ROUTE_MAX_ROUTES] = {0};
    for (int i = 0; i < n; i++) {
        if (done[i] || w[i].in->shape != LUMILANG_ROUTE_ORTHO) continue;
        int horiz = w[i].s0 == LUMILANG_SIDE_N || w[i].s0 == LUMILANG_SIDE_S;
        int32_t bucket = fdiv(horiz ? out->route[i].pt[1].y : out->route[i].pt[1].x, g);
        member_t m[LUMILANG_ROUTE_MAX_ROUTES];
        int k = 0;
        for (int j = 0; j < n; j++) {
            if (w[j].in->shape != LUMILANG_ROUTE_ORTHO) continue;
            int hj = w[j].s0 == LUMILANG_SIDE_N || w[j].s0 == LUMILANG_SIDE_S;
            if (hj != horiz) continue;
            if (fdiv(horiz ? out->route[j].pt[1].y : out->route[j].pt[1].x, g) != bucket) continue;
            member_t nm = {w[j].far_pos, w[j].in->id, j, 0};
            int q = k++;
            while (q > 0 && member_before(&nm, &m[q - 1])) { m[q] = m[q - 1]; q--; }
            m[q] = nm;
            done[j] = true;
        }
        int32_t total = gap * (k - 1);
        for (int j = 0; j < k; j++) total += w[m[j].route].in->thickness;
        int32_t pos = fdiv(-total, 2);
        for (int lane = 0; lane < k; lane++) {
            int r = m[lane].route;
            int32_t t = w[r].in->thickness;
            int32_t off = pos + t / 2;
            lumilang_route_out_t *ro = &out->route[r];
            if (horiz) { ro->pt[1].y += off; ro->pt[2].y += off; }
            else       { ro->pt[1].x += off; ro->pt[2].x += off; }
            ro->lane = (uint8_t) lane;
            pos += t + gap;
        }
    }
}

uint32_t lumilang_route_fingerprint(const lumilang_rect_t *anchors, int n_anchors,
                                 lumilang_rect_t bounds, int32_t gap)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < n_anchors; i++) {
        int32_t v[4] = {anchors[i].x, anchors[i].y, anchors[i].w, anchors[i].h};
        for (int k = 0; k < 4; k++) h = (h ^ (uint32_t) v[k]) * 16777619u;
    }
    int32_t b[5] = {bounds.x, bounds.y, bounds.w, bounds.h, gap};
    for (int k = 0; k < 5; k++) h = (h ^ (uint32_t) b[k]) * 16777619u;
    return h;
}

void lumilang_route(const lumilang_rect_t *anchors, int n_anchors,
                 const lumilang_route_in_t *routes, int n_routes,
                 int32_t gap, lumilang_rect_t bounds, lumilang_route_result_t *out)
{
    memset(out, 0, sizeof *out);
    if (n_routes > LUMILANG_ROUTE_MAX_ROUTES) n_routes = LUMILANG_ROUTE_MAX_ROUTES;
    work_t w[LUMILANG_ROUTE_MAX_ROUTES];
    for (int i = 0; i < n_routes; i++) {
        w[i].in = &routes[i];
        lumilang_side_t sa = LUMILANG_SIDE_N, sb = LUMILANG_SIDE_N;
        shortest_sides(anchors[routes[i].from], anchors[routes[i].to], &sa, &sb);
        w[i].s0 = routes[i].from_port == LUMILANG_SIDE_ANY ? sa : routes[i].from_port;
        w[i].s1 = routes[i].to_port == LUMILANG_SIDE_ANY ? sb : routes[i].to_port;
        out->route[i].from_side = w[i].s0;
        out->route[i].to_side = w[i].s1;
    }
    for (int i = 0; i < n_routes; i++) w[i].far_pos = far_along(anchors, &w[i], 0);
    spread_ports(anchors, n_anchors, w, n_routes, gap, out);
    for (int i = 0; i < n_routes; i++) shape_points(&w[i], &out->route[i]);
    assign_lanes(w, n_routes, gap, out);
    for (int i = 0; i < n_routes; i++) {
        lumilang_route_out_t *r = &out->route[i];
        for (int k = 0; k < r->n; k++) {
            if (r->pt[k].x < bounds.x) r->pt[k].x = bounds.x;
            if (r->pt[k].x > bounds.x + bounds.w) r->pt[k].x = bounds.x + bounds.w;
            if (r->pt[k].y < bounds.y) r->pt[k].y = bounds.y;
            if (r->pt[k].y > bounds.y + bounds.h) r->pt[k].y = bounds.y + bounds.h;
        }
    }
    out->fingerprint = lumilang_route_fingerprint(anchors, n_anchors, bounds, gap);
}

static const char *const SIDE_NAMES[] = {"n", "e", "s", "w"};
static const char *const SHAPE_NAMES[] = {"curve", "ortho", "straight"};

bool lumilang_side_from(const char *s, lumilang_side_t *out)
{
    for (int i = 0; i < 4; i++) {
        if (strcmp(SIDE_NAMES[i], s) == 0) { *out = (lumilang_side_t) i; return true; }
    }
    return false;
}

const char *lumilang_side_name(lumilang_side_t s)
{
    return (unsigned) s < 4 ? SIDE_NAMES[s] : "?";
}

bool lumilang_route_shape_from(const char *s, lumilang_route_shape_t *out)
{
    for (int i = 0; i < 3; i++) {
        if (strcmp(SHAPE_NAMES[i], s) == 0) { *out = (lumilang_route_shape_t) i; return true; }
    }
    return false;
}
