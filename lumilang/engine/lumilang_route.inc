#pragma once
/* `route`: the glue between routed lines and theme/lumilang_route.c's router. A
 * part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ---- route: a line whose points come from the layout (UI-37) ------------
 * theme/lumilang_route.c is the router (a pure function, twinned with
 * lumilang/route.py); this is its glue. The routed lines are a table of
 * pointers, their anchors are read live before every refresh, and the router
 * runs only when the fingerprint of those rectangles changed. Ids point into
 * the document's retained string pool and the elements are found lazily - a
 * connector is listed before its targets exist. */
/* The router's input, gathered from the registered lines: one anchor per
 * distinct element, one route each, and the widest `route-gap` any carries. */
typedef struct {
    lv_obj_t *objs[LUMILANG_ROUTE_MAX_ANCHORS];
    lumilang_rect_t boxes[LUMILANG_ROUTE_MAX_ROUTES];
    lumilang_route_in_t in[LUMILANG_ROUTE_MAX_ROUTES];
    int n_anchors, n;
    int32_t gap;
} route_input_t;

/* Input and output together, on the heap, allocated by the first route on a
 * screen and freed with it: a document without connectors pays nothing but
 * this pointer, and nothing here nests on the LVGL task's stack. @req CAP-1 */
typedef struct {
    lumilang_route_result_t out;
    route_input_t g;
    uint32_t fp;        /* the anchor rects this answer was routed from */
    uint8_t n;          /* how many lines are in the list */
} route_state_t;

static line_draw_t *s_route_head;   /* ascending id; each line holds r_next */
static route_state_t *s_rt;

#if LUMILANG_RECORDS
/* What a routed line with no object (a record's, lumilang_tree_route.inc) asks of the tree parts above this one; lumilang.c
 * fills the table. Such a line's anchor is no object but its tree's handle of a record, kept where an object's is. @req CI-31 */
typedef struct {
    lv_obj_t *(*find)(const line_draw_t *line, const char *id, unsigned length);   /* tree_route_find() */
    void (*box)(const line_draw_t *line, lv_obj_t *anchor, lv_area_t *box);         /* tree_route_box(); NULL: the line's own */
    const char *(*id)(const line_draw_t *line, lv_obj_t *anchor);                   /* tree_route_id() */
    lv_obj_t *(*screen)(const line_draw_t *line);                                   /* tree_route_screen() */
    void (*repaint)(const line_draw_t *line);                                       /* tree_route_repaint() */
} route_hooks_t;
static const route_hooks_t s_route_hooks;
#endif

/* @cost O(routes) per delete; routes = registered connector lines, a sorted linked list */
static void route_unregister(line_draw_t *ld)
{
    for (line_draw_t **at = &s_route_head; *at; at = &(*at)->x->r_next) {
        if (*at != ld) continue;
        *at = ld->x->r_next;
        ld->routed = false;
        s_rt->n--;
        s_rt->fp = 0;
        if (!s_route_head) {   /* the state lives while a connector does: a gate reads it as "a route is up" */
            free(s_rt);
            s_rt = NULL;
        }
        return;
    }
}

static const char *route_id(const line_draw_t *ld)
{
#if LUMILANG_RECORDS
    const char *id = ld->self ? lumilang_obj_id(ld->self) : ld->x->r_own;
#else
    const char *id = lumilang_obj_id(ld->self);
#endif
    return id ? id : "";
}

/* Insertion by id keeps the table in the order the router wants its input
 * (ascending id, ties by arrival), so its answer is a pure function of the
 * document and the layout. */
/* @cost O(routes) per build; routes = registered connector lines, a sorted linked list */
static bool route_register(line_draw_t *ld)
{
    if (!s_rt && !(s_rt = lumilang_calloc(1, sizeof *s_rt))) return false;
    if (s_rt->n >= LUMILANG_ROUTE_MAX_ROUTES) return false;
    line_draw_t **at = &s_route_head;
    while (*at && strcmp(route_id(*at), route_id(ld)) <= 0) at = &(*at)->x->r_next;
    ld->x->r_next = *at;
    *at = ld;
    s_rt->n++;
    s_rt->fp = 0;
    return true;
}

/* @cost O(widgets) per call; widgets on the screen (kusama 2301 nodes), a recursive search */
static lv_obj_t *find_by_id(lv_obj_t *o, const char *id, unsigned len)
{
    const char *mine = lumilang_obj_id(o);
    if (mine && strlen(mine) == len && !memcmp(mine, id, len)) return o;
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t *hit = find_by_id(lv_obj_get_child(o, i), id, len);
        if (hit) return hit;
    }
    return NULL;
}

/* An end that names nothing drops the whole route, once and loudly - the
 * checker refuses the document before it is sent, so this is the device's
 * own last word. */
/* @cost O(widgets) per call; bounded: find_by_id runs once per end, then r_obj caches it */
static lv_obj_t *route_anchor(line_draw_t *ld, int k)
{
    if (!ld->x->r_obj[k]) {
#if LUMILANG_RECORDS
        ld->x->r_obj[k] = ld->self ? find_by_id(lv_obj_get_screen(ld->self), ld->x->r_id[k], ld->x->r_len[k])
                                   : s_route_hooks.find(ld, ld->x->r_id[k], ld->x->r_len[k]);
#else
        ld->x->r_obj[k] = find_by_id(lv_obj_get_screen(ld->self), ld->x->r_id[k], ld->x->r_len[k]);
#endif
        if (!ld->x->r_obj[k]) {
            LUMILOG(W, 53, "route '%s': no element with id '%.*s'; not drawn",
                     route_id(ld), (int) ld->x->r_len[k], ld->x->r_id[k]);
            ld->n = 0;
            route_unregister(ld);
        }
    }
    return ld->x->r_obj[k];
}

static lumilang_rect_t rect_of(lv_obj_t *o)
{
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    return (lumilang_rect_t) { a.x1, a.y1, a.x2 - a.x1 + 1, a.y2 - a.y1 + 1 };
}

#if LUMILANG_RECORDS
/* rect_of() where a line may have no object: `anchor`, an object or the line's tree's handle of a record; NULL: the line itself. */
/* @cost O(trees x hosts) per call; as s_route_hooks.box; O(1) with an object */
static lumilang_rect_t route_rect_of(const line_draw_t *ld, lv_obj_t *anchor)
{
    if (ld->self) return rect_of(anchor ? anchor : ld->self);
    lv_area_t a;
    s_route_hooks.box(ld, anchor, &a);
    return (lumilang_rect_t) { a.x1, a.y1, a.x2 - a.x1 + 1, a.y2 - a.y1 + 1 };
}

/* The screen the line is drawn on: its object's, or the object its tree draws on. */
static lv_obj_t *route_screen_of(const line_draw_t *ld) { return ld->self ? lv_obj_get_screen(ld->self) : s_route_hooks.screen(ld); }
#endif

/* The widest thing painted along the line: its stroke, or a flow's dots. */
static int32_t route_thickness(const line_draw_t *ld)
{
    int32_t t = ld->width;
    if (ld->flow_active && 2 * line_flow_dot_r(ld) > t) t = 2 * line_flow_dot_r(ld);
    return t;
}

/* One anchor per distinct element, so a node three routes meet at is one
 * rectangle with three ports spread along its side. */
/* @cost O(anchors) per call; anchors <= LUMILANG_ROUTE_MAX_ANCHORS */
static int anchor_index(lv_obj_t **objs, int *n, lv_obj_t *o)
{
    for (int i = 0; i < *n; i++)
        if (objs[i] == o) return i;
    if (*n >= LUMILANG_ROUTE_MAX_ANCHORS) return -1;
    objs[*n] = o;
    return (*n)++;
}

/* LUMILANG_ROUTE_SIMPLIFY_PCT is theme/lumilang_route.h's - shared with
 * lumilang_route.c's adaptive flattening, one definition. */

/* THINS ld->pt[] AND ld->n TOGETHER, never one without the other:
 * line_flow_point() walks this array by arc length, so a rewritten prefix
 * under a stale count draws a plausible picture of a path nothing else
 * agrees with - the defect this hit first, and what
 * a_route_is_simplified_to_its_own_stroke() watches for. Douglas-Peucker,
 * once per route refresh rather than per frame; the ranges left to split
 * live in an explicit stack because recursion's worst case is
 * LUMILANG_LINE_MAX_POINTS frames on the drawing task. @req UI-37 */
/* Whether the farthest point lies past the tolerance: floor(256 x `worst`^2 / `length_sq`) > `eps_sq`, `worst` its |cross|
 * with the chord, or with no chord 256 x `worst` > `eps_sq`, `worst` its distance squared; exact in 32 bits, as
 * route_simplify() bounds them. */
static bool route_beyond(int32_t worst, int32_t chord_squared, int32_t tolerance_squared)
{
    if (!chord_squared || !worst) return worst > tolerance_squared / 256;
    uint32_t sixteen = 16u * (uint32_t) worst, whole = sixteen / (uint32_t) chord_squared;   /* (16 worst)^2 / len^2 = whole x 16 worst + the rest's share */
    if (whole > (uint32_t) tolerance_squared / sixteen) return true;
    return whole * sixteen + (uint32_t) lumim_scale_truncated((int32_t) sixteen, (int32_t) (sixteen % (uint32_t) chord_squared), chord_squared) > (uint32_t) tolerance_squared;
}

/* @cost O(pts^2) per route; pts <= 32, Douglas-Peucker over a stack */
static void route_simplify(line_draw_t *ld)
{
    const uint8_t n = ld->n;
    if (n < 3) return;
    const int32_t tolerance16 = ld->width * 16 * LUMILANG_ROUTE_SIMPLIFY_PCT / 100;
    if (tolerance16 > 46340) return;   /* a stroke past ~29,000 px: its tolerance squared would not fit 32 bits; drawn unthinned */
    for (uint8_t point_index = 0; point_index < n; point_index++)
        if (LV_ABS(ld->pt[point_index].x) >= 4096 || LV_ABS(ld->pt[point_index].y) >= 4096) return;   /* past 4096 px of its box: drawn unthinned */
    const int32_t tolerance_squared = tolerance16 * tolerance16;
    bool keep[LUMILANG_LINE_MAX_POINTS] = { false };
    uint8_t lo_s[LUMILANG_LINE_MAX_POINTS], hi_s[LUMILANG_LINE_MAX_POINTS], top = 0;
    keep[0] = keep[n - 1] = true;
    lo_s[top] = 0;
    hi_s[top++] = (uint8_t) (n - 1);
    while (top) {
        const uint8_t lo = lo_s[--top], hi = hi_s[top];
        if (hi <= lo + 1) continue;
        const int32_t dx = (int32_t) (ld->pt[hi].x - ld->pt[lo].x);
        const int32_t dy = (int32_t) (ld->pt[hi].y - ld->pt[lo].y);
        const int32_t chord_squared = dx * dx + dy * dy;
        int32_t worst = -1;
        uint8_t at = lo;
        for (uint8_t i = (uint8_t) (lo + 1); i < hi; i++) {
            const int32_t offset_x = (int32_t) (ld->pt[i].x - ld->pt[lo].x);
            const int32_t offset_y = (int32_t) (ld->pt[i].y - ld->pt[lo].y);
            /* The offset from the chord as |cross| (len times it), or from the point itself where the chord has no length. */
            const int32_t far = chord_squared ? LV_ABS(dx * offset_y - dy * offset_x) : offset_x * offset_x + offset_y * offset_y;
            if (far > worst) { worst = far; at = i; }
        }
        if (!route_beyond(worst, chord_squared, tolerance_squared)) continue;
        keep[at] = true;
        lo_s[top] = lo;
        hi_s[top++] = at;
        lo_s[top] = at;
        hi_s[top++] = hi;
    }
    uint8_t w = 0;
    for (uint8_t i = 0; i < n; i++)
        if (keep[i]) ld->pt[w++] = ld->pt[i];
    ld->n = w;
}

/* @cost O(pts^2) per route; pts <= 32 */
static void route_take(line_draw_t *ld)
{
    if (ld->x->r_slot < 0) { ld->n = 0; return; }
    const lumilang_route_out_t *r = &s_rt->out.route[ld->x->r_slot];
    lv_area_t a;
#if LUMILANG_RECORDS
    if (ld->self) lv_obj_get_coords(ld->self, &a);
    else s_route_hooks.box(ld, NULL, &a);
#else
    lv_obj_get_coords(ld->self, &a);
#endif
    /* Against ld->n_alloc, the real capacity line_draw_init() gave this
     * node - not LUMILANG_LINE_MAX_POINTS, which `pt[]` no longer carries in
     * full for a route line. @req UI-32 */
    uint8_t n = r->n > ld->n_alloc ? ld->n_alloc : r->n;
    for (uint8_t k = 0; k < n; k++) {
        ld->pt[k].x = (lv_value_precise_t) (r->pt[k].x - a.x1);
        ld->pt[k].y = (lv_value_precise_t) (r->pt[k].y - a.y1);
    }
    ld->n = n;
    route_simplify(ld);
#if LUMILANG_RECORDS
    if (ld->self) lv_obj_invalidate(ld->self);
    else s_route_hooks.repaint(ld);
#else
    lv_obj_invalidate(ld->self);
#endif
}

/* A line whose end names nothing drops out here: route_anchor() unregisters
 * it, so the table shifts down under the cursor and `i` does not advance. */
/* @cost O(routes) per frame; routes = connector lines; bounded: each end resolves once (route_anchor) */
static void route_gather(route_input_t *g)
{
    line_draw_t *next = NULL;
    for (line_draw_t *ld = s_route_head; ld; ld = next) {
        next = ld->x->r_next;
        lv_obj_t *a = route_anchor(ld, 0), *b = a ? route_anchor(ld, 1) : NULL;
        if (!a || !b) continue;              /* route_anchor() unlinked it */
        int ia = anchor_index(g->objs, &g->n_anchors, a);
        int ib = anchor_index(g->objs, &g->n_anchors, b);
        ld->x->r_slot = (int8_t) ((ia < 0 || ib < 0) ? -1 : g->n);
        if (ld->x->r_slot < 0) continue;
        g->in[g->n] = (lumilang_route_in_t) {
            .id = route_id(ld), .from = (uint8_t) ia, .to = (uint8_t) ib,
            .from_port = ld->x->r_port[0], .to_port = ld->x->r_port[1],
            .shape = ld->x->r_shape, .thickness = route_thickness(ld) };
#if LUMILANG_RECORDS
        g->boxes[g->n++] = route_rect_of(ld, NULL);
#else
        g->boxes[g->n++] = rect_of(ld->self);
#endif
        if (ld->x->r_gap > g->gap) g->gap = ld->x->r_gap;
    }
}

/* Every side the router found too short, named for the log and for
 * lumilang_route_short() - the element's own id, which the result carries only
 * as an index into the anchors this run gathered. */
static const char *route_short_id(int i)
{
#if LUMILANG_RECORDS
    lv_obj_t *anchor = s_rt->g.objs[s_rt->out.finding[i].anchor];
    const char *id = !s_route_head || s_route_head->self ? lumilang_obj_id(anchor) : s_route_hooks.id(s_route_head, anchor);
#else
    const char *id = lumilang_obj_id(s_rt->g.objs[s_rt->out.finding[i].anchor]);
#endif
    return id ? id : "?";
}

/* @cost O(findings) per refresh; findings = the router's findings */
static void route_report(void)
{
    for (int i = 0; i < s_rt->out.n_findings; i++) {
        const lumilang_route_finding_t *f = &s_rt->out.finding[i];
        LUMILOG(W, 54, "route: side %s of '%s' is %d px short for its %d connectors; "
                      "spread evenly, touching", lumilang_side_name(f->side),
                 route_short_id(i), (int) f->shortfall, (int) f->routes);
    }
}

/* @cost O(routes x pts^2) per frame; routes = connector lines, pts <= 32; bounded: a fingerprint skips an unchanged layout */
int lumilang_route_refresh(void)
{
    if (!s_route_head) return 0;   /* s_rt lives while a line is registered */
    route_input_t *g = &s_rt->g;
    memset(g, 0, sizeof *g);
#if LUMILANG_RECORDS
    lv_obj_update_layout(route_screen_of(s_route_head));
#else
    lv_obj_update_layout(lv_obj_get_screen(s_route_head->self));
#endif
    route_gather(g);
    if (!s_route_head) return 0;
    lumilang_rect_t anchors[LUMILANG_ROUTE_MAX_ANCHORS];
#if LUMILANG_RECORDS   /* the routes of one screen: a record's handle is read in the tree of the first line */
    for (int i = 0; i < g->n_anchors; i++) anchors[i] = route_rect_of(s_route_head, g->objs[i]);
    lumilang_rect_t bounds = rect_of(route_screen_of(s_route_head));
#else
    for (int i = 0; i < g->n_anchors; i++) anchors[i] = rect_of(g->objs[i]);
    lumilang_rect_t bounds = rect_of(lv_obj_get_screen(s_route_head->self));
#endif
    if (bounds.w < 2 || bounds.h < 2)            /* a screen nothing sized: clamp to nothing */
        bounds = (lumilang_rect_t) { -(1 << 20), -(1 << 20), 1 << 21, 1 << 21 };
    /* The connectors' own boxes are part of the fingerprint: a polyline is
     * stored in its line's coordinates, so a line that moved under still
     * anchors needs re-taking too. */
    uint32_t fp = lumilang_route_fingerprint(anchors, g->n_anchors, bounds, g->gap)
                ^ (lumilang_route_fingerprint(g->boxes, g->n, bounds, g->gap) * 16777619u);
    if (fp == s_rt->fp) return s_rt->n;
    s_rt->fp = fp;
    lumilang_route(anchors, g->n_anchors, g->in, g->n, g->gap, bounds, &s_rt->out);
    route_report();
    for (line_draw_t *ld = s_route_head; ld; ld = ld->x->r_next) route_take(ld);
    return s_rt->n;
}

/* @cost O(n) per call; n <= cap, the caller's buffer */
int lumilang_route_short(lumilang_route_short_t *out, int cap)
{
    if (!s_rt) return 0;
    int n = s_rt->out.n_findings;
    for (int i = 0; i < n && i < cap; i++) {
        const lumilang_route_finding_t *f = &s_rt->out.finding[i];
        out[i] = (lumilang_route_short_t) { .id = route_short_id(i), .side = lumilang_side_name(f->side),
                                         .routes = f->routes, .shortfall_px = f->shortfall };
    }
    return n;
}
