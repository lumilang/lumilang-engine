/* POC, not for merge. Records: a `repeat` outside a shapes group as one TK_REPEAT record over its template subtree,
 * built once, its instances drawn, measured, pressed and focused by index (route/repeat/design/plan.md, lane C). Until
 * C1 no record is one: every hook answers false for every record and changes no pixel, event or figure. Included
 * twice: the seams (TREE_REPEAT_SEAMS) ahead of the layout, the code after the paint. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_REPEAT_SEAMS
/* What the layout, the paint, the hit test and the focus stops ask of a TK_REPEAT, set below with the code; the flow
 * is the layout's tree_flow_t, which this part sees only after it. */
typedef struct {
    bool (*measure)(uint16_t at, const void *flow);                 /* its template measured once, its instances by index */
    bool (*place_flow)(tree_node_t *r, const void *flow);           /* a flow holding a TK_REPEAT: instances placed by pitch */
    bool (*draw)(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc);   /* the band's index window */
    bool (*consider)(uint16_t at, lv_point_t p, int32_t floor);     /* candidates (record, k) near p */
    bool (*stops)(ctx_t *c, uint16_t at);                           /* stops (record, k), k-major */
} tree_repeat_hooks_t;
static const tree_repeat_hooks_t s_tree_repeat;

static bool tree_is_repeat(uint16_t at) { return s_tree.n[at].kind == TK_REPEAT; }

/* The five calls the record tree makes; each is false for a record that is no TK_REPEAT, and for a flow on a tree that
 * holds none. */
static bool tree_repeat_measure(uint16_t at, const void *flow) { return tree_is_repeat(at) && s_tree_repeat.measure(at, flow); }
static bool tree_repeat_place_flow(tree_node_t *r, const void *flow) { return s_tree.shapes.repeats && s_tree_repeat.place_flow(r, flow); }
static bool tree_repeat_draw(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc)
{
    return tree_is_repeat(at) && s_tree_repeat.draw(layer, c, at, clip, rc);
}
static bool tree_repeat_consider(uint16_t at, lv_point_t p, int32_t floor) { return tree_is_repeat(at) && s_tree_repeat.consider(at, p, floor); }
static bool tree_repeat_stops(ctx_t *c, uint16_t at) { return tree_is_repeat(at) && s_tree_repeat.stops(c, at); }
#else

/* Stubs until C1: no record is a TK_REPEAT, so none of these is reached. */
static bool tree_repeat_measure_at(uint16_t at, const void *flow) { return (void) at, (void) flow, false; }
static bool tree_repeat_flow(tree_node_t *r, const void *flow) { return (void) r, (void) flow, false; }
static bool tree_repeat_window(lv_layer_t *layer, ctx_t *c, uint16_t at, const lv_area_t *clip, tree_recolor_t rc)
{
    return (void) layer, (void) c, (void) at, (void) clip, (void) rc, false;
}
static bool tree_repeat_near(uint16_t at, lv_point_t p, int32_t floor) { return (void) at, (void) p, (void) floor, false; }
static bool tree_repeat_stop(ctx_t *c, uint16_t at) { return (void) c, (void) at, false; }

static const tree_repeat_hooks_t s_tree_repeat = { .measure = tree_repeat_measure_at, .place_flow = tree_repeat_flow,
                                                   .draw = tree_repeat_window, .consider = tree_repeat_near, .stops = tree_repeat_stop };
#endif
