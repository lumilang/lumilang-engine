/* A `shapes` group with a `camera`: a 3D scene the panel projects, culls, shades and depth-sorts itself. A part of
 * lumilang.c. Every per-update step is integer: world in 1/256 unit, trig and normals Q15/Q14. @req UI-104
 * @lumilang-cap scene3d */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef __XTENSA__
#define S3_ONCE __attribute__((noinline))   /* once an update: -O2 inlined copies cost an s3 2 KB, the call nothing */
#else
#define S3_ONCE
#endif
#define SCENE_INLINE static inline __attribute__((always_inline))   /* a helper for code written out at each use: no call */
#define S3_FX 8                  /* world units and screen pixels in 1/256 */
#define S3_ONE (1 << S3_FX)
#define S3_NONE 0xFFFFu
#define S3_TOUCH 4               /* 1/256 unit: boxes this far into each other touch (centres kept to 1/100) */
#define SCENE_NORMAL_ONE 16384   /* a unit normal or light direction: Q14 */
#define SCENE_SHADE_ONE (1 << 28) /* normal·light of 1, as `levels` and a ramp's knots hold it */
#define SCENE_NUMBER_MAX 1e6     /* a number read past this either way is no scene's: 0 */
#define SCENE_PITCH_DEFAULT 30   /* degrees */
#define SCENE_LEAD_STEPS 100     /* a lead end's steps per percent of the group */

/* The limits a scene is held to, all here; lumilangcheck's checkScene3d() refuses a document past them. A world
 * coordinate is an int16 in 1/256 unit, so a scene spans +-127 units. */
#define S3_RAMPS 16              /* distinct shade ramps a scene names; past it an item draws flat (F118) */
#define S3_STEPS 8               /* colours a ramp holds, `name0`..`name7`; `levels` holds one fewer */
#define S3_PTS 16                /* a face's, a line's or a profile's points */
#define SCENE_CORNERS_MAX (2 * S3_PTS) /* a solid's corners, so a shadow hull's or a cut face's */
#define S3_RUN 32                /* solids, faces and boxes ordered by separating planes at once; a longer run in overlapping windows */
#define S3_STRIDE (S3_RUN / 2)   /* a long run's windows start this far apart, so each pair near in depth shares one */
#define S3_DEEP 32               /* a long run's items deeper than a stride of it, placed against all of it after the windows */
#define S3_APART 2               /* s3_sep: two planes between a pair disagree, so it cannot overlap on screen */
/* Items, corners and faces a scene holds, past one it is not drawn (F117): corners and faces follow the group's own cap on
 * children (LUMILANG_SHAPES_MAX), an extrusion being at most 2 x S3_PTS corners and S3_PTS + 2 faces. */
#define S3_ITEMS_MAX 4096
#define S3_VERTS_MAX (LUMILANG_SHAPES_MAX * 2 * S3_PTS)
#define S3_FACES_MAX (LUMILANG_SHAPES_MAX * (S3_PTS + 2))
#define S3_IDX_MAX 65535         /* face corner indices */

enum { S3_SOLID, S3_FACE, S3_LINE, S3_BILL, S3_CAST };
enum { S3T_NONE, S3T_BOX, S3T_PRISM, S3T_EXTRUDE, S3T_FACE, S3T_LINE, S3T_BILL };

enum { S3F_OPEN = 1, S3F_VIS = 2, S3F_UNDER = 4 };   /* UNDER: a decal covers all of it, so it is not filled */

typedef struct { int16_t x, y; } s3_pt_t;
typedef struct { int16_t x1, y1, x2, y2; } s3_box_t;   /* content px, x2 < x1: nothing */

/* One face of a solid, or a decal's only face: its vertices in g->idx, its outward normal in the item's frame. */
typedef struct {
    uint16_t i0;
    uint8_t n, flags;
    lv_color_t col;            /* a ramp's face: its shade now */
    uint8_t tee;               /* a box face's edges other solids' faces in its plane cover in a T (s3_tee_edges) */
    int16_t nx, ny, nz;        /* Q14 */
    uint32_t snap;             /* edges a later polygon of this update shares (UI-93's seam rule) */
    int16_t show0, show1;      /* the rows of it no later face covers (s3_occlude); show1 < show0: none */
} s3_face_t;

/* A face this update fills: seen, and not wholly under a decal. */
static inline bool s3_filled(const s3_face_t *f) { return (f->flags & (S3F_VIS | S3F_UNDER)) == S3F_VIS; }

/* A coordinate of a decal's point that reads state: re-read on every update that moves a key. */
typedef struct { uint16_t v, node; uint8_t axis; } s3_dyn_t;

/* One drawn thing: a solid, a decal (after its parent), a ground face or line, a box at a world point, a shadow. */
typedef struct {
    uint16_t node, v0, f0, kids;   /* kids: decals stored right after it */
    uint16_t parent;               /* a decal's item, S3_NONE at the top */
    uint8_t nv, nf, kind, ramp;    /* ramp: 1 + its shade ramp, 0 a flat colour */
    int8_t on;                     /* a decal's face of its parent, -1 none */
    bool hidden : 1, dyn_hidden : 1, dyn_class : 1, dyn_size : 1;   /* dyn_size: a box's width or height reads state */
    bool dyn_pts : 1;              /* a point reads state: its bounds, centre and normal follow it */
    bool lead : 1, left : 1, pub : 1, pub_ok : 1;   /* a lead; its anchor projects left of the camera; that side published */
    bool flow : 1;                 /* dots ride it (`motion: {kind: flow}`) */
    bool decals_inside : 1;        /* its decals are fixed faces within its world box: they draw nowhere it does not */
    uint8_t km;                    /* the keys its hidden, class and points read (SHAPES_KEY_*), 0xFF unknown */
    lv_color_t col;                /* flat fill or stroke */
    int16_t width;                 /* a line's stroke, px */
    int16_t cx, cy, cz;            /* centroid, for the sort */
    int16_t lo[3], hi[3];          /* its corners' world box, for the sort's separating planes */
    int32_t depth;
    s3_pt_t screen_lo, screen_hi;  /* the pixels it and its decals may cover this update, a top-level item's, for the sort */
    uint32_t sig;                  /* what it painted last: faces drawn, steps, colour */
    lv_area_t drawn;               /* x2 < x1: nothing */
    uint16_t bill;                 /* a box's entry in g->bill, S3_NONE otherwise */
    const char *name;              /* its id (what `hit_items` names), or a lead's side key as the scope writes it */
} s3_item_t;

typedef struct { shape_paint_t paint; int16_t w, h; } s3_bill_t;

/* A line's flow: lumilang_flow.inc's over its projected points, so its dots look and time as a `line`'s. */
typedef struct { uint16_t item; line_draw_t *ld; } s3_flow_t;

typedef struct {
    const char *name;
    uint8_t len, n;
    lv_color_t col[S3_STEPS];
    int32_t kn[S3_STEPS];       /* where each colour is reached, normal·light Q28: the middle of its level's span */
} s3_ramp_t;

/* A run of solids, faces and boxes ordered by a binary space partition built once: each node a plane, what lies behind
 * it drawn before what lies in it, and that before what lies in front, as the camera stands. A cuttable item a plane
 * crosses is cut in two at the build; then any view's order is one walk, with no sort and no window. */
#define S3_BSP_SLACK 13          /* 1/256 unit a solid may reach across a plane and count as one side (walls overlap at corners) */
#define S3_BSP_TRY 8             /* parts whose planes a node tries */
#define S3_BSP_DEPTH 48          /* past it a node is a leaf, its parts ordered by depth */
#define S3_BSP_CUT 128           /* a cut costs this many parts of imbalance (NeonPlan: 183 cuts at 128, 200 at 32, 273 at 8) */
#define S3_BSP_WHOLE 1000        /* an item drawn whole across a plane (it cannot be cut) costs this many */

typedef struct { int16_t n[3], o[3]; uint16_t front, back, on0, on_n; } s3_node_t;   /* n Q14 (0: a leaf), o a point on it */

typedef struct s3_cut_s { uint16_t v, a, b, t; } s3_cut_t;   /* corner `v` lies `t` (Q16) of the way from `a` to `b` */

typedef struct s3_bsp_s {
    s3_node_t *node;
    uint16_t *on;                  /* the parts in a node's plane in document order, or a leaf's */
    int32_t *seg;                  /* the top level: >= 0 an item drawn where it stands, < 0 -(root + 1) */
    s3_cut_t *cut;                 /* the cut corners, in order: each projected from two before it */
    int32_t (*sub)[2];             /* a cut corner's pixel, 1/256 px: on its edge exactly, where sv rounds */
    uint32_t *is_cut;              /* a bit a corner: a cut */
    uint16_t n_node, n_on, n_seg, cap_node, cap_on, n_cut;
} s3_bsp_t;

typedef struct s3_s {
    lv_obj_t *obj;
    const luminode_doc_t *doc, *state;
    uint16_t node, scope;
    shapes_t *host;                /* a group of no shapes: expression compiles and the outline colour */
    uint16_t n_item, n_vert, n_face, n_idx, n_dyn, n_bill, n_ord;
    s3_item_t *item;
    int16_t (*wv)[3];              /* world vertices, 1/256 unit */
    s3_pt_t *sv;                   /* their pixels in the content box */
    s3_face_t *face;
    uint16_t *idx, *ord;           /* ord: top-level items in draw order */
    uint16_t *sort_tmp;            /* the depth sort's merge buffer, as long as ord */
    s3_box_t *reach;               /* beside ord: what ord[o] and its decals paint, so a band skips them whole */
    s3_dyn_t *dyn;
    s3_bill_t *bill;
    s3_flow_t *flow;
    uint16_t n_flow;
    s3_ramp_t ramp[S3_RAMPS];
    uint8_t n_ramp, n_flat, cam_km, view_km;   /* the keys the angle, and pitch, scale and at, read */
    struct { const char *name; uint8_t len; } flat[S3_RAMPS * 2];   /* names known to be no ramp */
    /* the camera */
    lumiv_t cam, angle;               /* the camera node; its angle, a binding or a number */
    int32_t turn;                  /* last angle, 1/4096 degree; INT32_MIN before the first */
    int32_t pitch, sp, cp;         /* last pitch, 1/4096 degree, and its sin/cos, Q15 */
    int32_t shift[3];              /* `position`: every item moved by it, 1/256 unit (a floor raised) */
    int32_t lu, ld, lz;            /* toward the light, Q14 */
    int32_t su, sd;                /* a shadow's offset per unit of height, 1/256 */
    int32_t lv[S3_STEPS - 1];
    uint8_t nl;
    float scale[2], at[2];
    int32_t kx, kd, kz, ox, oy;    /* px per unit and origin, 1/256 px */
    int32_t lay_w, lay_h;
    lv_timer_t *hold;              /* lets the copy of what lies under the scene go once the scene rests */
    lv_timer_t *settle;            /* S3_MOVING_WHOLE: the full-quality repaint S3_SETTLE_MS after the last turn */
    uint32_t turned_at, turn_drawn_at;   /* the last turn's tick; when the frame after a turn was drawn */
    bool turn_pending;             /* a turn not drawn yet */
    bool turned_once, moving;      /* a turn seen; turns under S3_SETTLE_MS apart: faces drawn whole */
    struct s3_s *next;             /* every scene shown, for a press to ask */
    struct s3_bsp_s *bsp;          /* S3_BSP: the scene's trees, NULL sorted as ever */
    bool pub_due;                  /* a lead's side changed: published after the update */
    bool ramp_full;                /* F118 said once */
} s3_t;
static s3_t *s_s3;

uint32_t lumilang_s3_faces_drawn;     /* test and bench: faces filled */
enum { S3_BSP = 1, S3_OCCLUDE = 2, S3_SMALL = 8 };   /* 4 was band skip, which `reach` does always */
#define S3_BSP_STATS 7
#if LUMILANG_S3_SPIKE   /* the 3D structures spike, compiled in only for the host and an experiment image */
int lumilang_s3_structures;           /* spike: S3_BSP orders by a tree built once, S3_OCCLUDE skips covered rows,
                                    * S3_SMALL fills no face under S3_SMALL_PX2; 0 as ever */
uint32_t lumilang_s3_bsp_stats[S3_BSP_STATS];
#define S3_TREE(g) ((g)->bsp)
#else
#define lumilang_s3_structures 0      /* every spike test folds away, and with it the code only they reach */
static uint32_t lumilang_s3_bsp_stats[S3_BSP_STATS];
#define S3_TREE(g) ((void) (g), (s3_bsp_t *) NULL)   /* no trees without the spike */
#endif
#define S3_SMALL_PX2 12              /* S3_SMALL: a face smaller than this many px^2 on the glass is not filled */
#if LUMILANG_TEST_HOOKS
uint32_t lumilang_s3_settles, lumilang_s3_moving_fills;   /* test: settle repaints; faces filled at less than full quality */
int lumilang_s3_moving = -1;          /* test: -1 as its turns come, else the edge quality always: 0 full, 1 whole, 2 cheap */
void (*lumilang_s3_shade_hook)(unsigned face, uint16_t rgb565);   /* test: each shaded face's colour */
#endif

/* ------------------------------------------------------------ fixed point --- */

/* sin of `u` 1/4096 degree, Q15, between FX_SIN90's whole degrees. */
LUMILANG_HOT static int32_t s3_sin(int32_t u)
{
    u %= FX_TURN;
    if (u < 0) u += FX_TURN;
    int32_t d = u / FX_STEPS, f = u % FX_STEPS, s0 = fx_sin_deg(d), s1 = fx_sin_deg(d + 1);
    return s0 + (int32_t) (((int64_t) (s1 - s0) * f) >> 12);
}

SCENE_INLINE int32_t scene_cosine(int32_t turn) { return s3_sin(turn + 90 * FX_STEPS); }

/* Build-time geometry is single precision: an esp32s3's FPU is, and an esp32c3 links float's soft routines already. */
static int16_t s3_q8(float v)
{
    float x = v * S3_ONE;
    return (int16_t) (x > 32767.0f ? 32767 : x < -32767.0f ? -32767 : lroundf(x));
}

static int32_t s3_fix(float v, float one) { return (int32_t) lroundf(v * one); }

/* A `levels` or `ramps` entry as normal·light. */
static int32_t scene_level(lumiv_t level) { return s3_fix((float) lumiv_dbl(level), (float) SCENE_SHADE_ONE); }

/* ------------------------------------------------------------- the ramps --- */

/* Where each of `r`'s colours is reached: the middle of its span of the camera's `levels` or its own `ramps` entry. */
/* @cost O(steps) per ramp; steps <= 8 */
static void s3_knots(const s3_t *g, s3_ramp_t *r)
{
    int32_t lv[S3_STEPS - 1];
    uint8_t nl = g->nl;
    memcpy(lv, g->lv, sizeof lv);
    lumiv_t over = lumiv_get_name(lumiv_get(lumiv_get(lumiv_of(g->doc, g->node), LUMIK_CAMERA), LUMIK_RAMPS), r->name, r->len);
    if (lumiv_is_arr(over)) {
        nl = 0;
        LUMIV_FOREACH(t, over) if (nl < S3_STEPS - 1) lv[nl++] = scene_level(t);
    }
    r->n = (uint8_t) LV_MIN(r->n, nl + 1);
    for (int k = 0; k < r->n; k++)
        r->kn[k] = k == 0 ? lv[0] : k == r->n - 1 ? lv[k - 1] : lv[k - 1] / 2 + lv[k] / 2;
    if (r->n == 2) {   /* one level blends over 0.1 either side of it */
        r->kn[0] -= SCENE_SHADE_ONE / 10;
        r->kn[1] += SCENE_SHADE_ONE / 10;
    }
}

/* The ramp named `name`, made on first use when `name0` is a class; -1 when it is no ramp. */
/* @cost O(ramps + steps x keys) per call; ramps <= 16, steps <= 8 */
static int s3_ramp_of(s3_t *g, const ctx_t *c, const char *name, unsigned len)
{
    for (int k = 0; k < g->n_ramp; k++)
        if (g->ramp[k].len == len && !memcmp(g->ramp[k].name, name, len)) return k;
    for (int k = 0; k < g->n_flat; k++)
        if (g->flat[k].len == len && !memcmp(g->flat[k].name, name, len)) return -1;
    char step_name[32];
    if (len >= sizeof step_name - 1 || g->n_ramp == S3_RAMPS) {
        if (!g->ramp_full) LUMILOG(W, 118, "a 3D scene names more than %d shade ramps; the rest draw flat", S3_RAMPS);
        g->ramp_full = true;
        return -1;
    }
    memcpy(step_name, name, len);
    s3_ramp_t r = { .name = name, .len = (uint8_t) len };
    for (int s = 0; s < S3_STEPS; s++) {
        step_name[len] = (char) ('0' + s);
        lumiv_t style = lumiv_get_name(c->styles, step_name, len + 1);
        if (!lumiv_ok(style)) break;
        r.col[r.n++] = token_of(lumiv_get(style, LUMIK_FILL_COLOR));
    }
    if (!r.n) {
        if (g->n_flat < S3_RAMPS * 2) g->flat[g->n_flat++] = (typeof(g->flat[0])) { name, (uint8_t) len };
        return -1;
    }
    s3_knots(g, &r);
    g->ramp[g->n_ramp] = r;
    return g->n_ramp++;
}

/* The last class name `ref` resolves to, conditions taken, as a span; NULL for none. */
/* @cost O(cls) per call; cls <= 8 a node's classes */
static const char *s3_last_name(ctx_t *c, lumiv_t ref, unsigned *len, int depth)
{
    if (depth > LUMILANG_NODE_CLASSES) return NULL;
    ref = lumiv_val(ref);
    if (lumiv_is_str(ref)) return lumiv_span(ref, len);
    const char *out = NULL;
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) {
            unsigned l = 0;
            const char *n = s3_last_name(c, r, &l, depth + 1);
            if (n) { out = n; *len = l; }
        }
    } else if (is_cond_ref(ref)) {
        lumiv_t branch = lumiv_get(ref, truthy(c, ref) ? LUMIK_THEN : LUMIK_ELSE);
        if (lumiv_ok(branch)) out = s3_last_name(c, branch, len, depth + 1);
    }
    return out;
}

/* An item's paint: the ramp its last class names, else its classes' fill (a face) or stroke (a line); a box's as a 2D box. */
/* @cost O(cls x keys) per item; cls <= 8, keys <= 48 */
static void s3_paint(s3_t *g, ctx_t *c, s3_item_t *it)
{
    lumiv_t node = lumiv_of(g->doc, it->node);
    node.s = g->scope;
    if (it->kind == S3_BILL) {
        shape_t sh = { .node = it->node };
        c->cls_valid = false;
        shape_paint(c, node, &sh);
        s3_bill_t *b = &g->bill[it->bill];
        b->paint = sh.paint;
        b->w = (int16_t) shape_side(c, shape_size(c, node, LUMIK_WIDTH), g->lay_w, 0, 0);
        b->h = (int16_t) shape_side(c, shape_size(c, node, LUMIK_HEIGHT), g->lay_h, 0, 0);
        return;
    }
    unsigned len = 0;
    const char *name = s3_last_name(c, lumiv_get(node, LUMIK_CLASS), &len, 0);
    int r = name && it->kind != S3_LINE ? s3_ramp_of(g, c, name, len) : -1;
    it->ramp = (uint8_t) (r + 1);
    if (r >= 0) return;
    union { line_draw_t ld; char room[sizeof(line_draw_t) + 2 * sizeof(lv_point_precise_t)]; } b;
    memset(&b, 0, sizeof b);
    b.ld.color = b.ld.fill_color = g->host->outline;
    b.ld.width = LUMILANG_PX(2);
    c->cls_valid = false;
    resolve_node_classes(c, node);
    for (int k = 0; k < c->n_cls; k++) {
        lumiv_t st = cls_node(c, k);
        apply_line_style_ld(c, &b.ld, st, lumiv_get(st, LUMIK_WHEN));
    }
    it->col = it->kind == S3_LINE ? b.ld.color : b.ld.fill_color;
    it->width = (int16_t) b.ld.width;
}

/* ------------------------------------------------------------ the build --- */

static bool s3_is_solid(int t) { return t == S3T_BOX || t == S3T_PRISM || t == S3T_EXTRUDE; }

/* A child's kind, by its `type`. */
static int s3_type(lumiv_t k)
{
    switch (lumiv_vocab(lumiv_get(k, LUMIK_TYPE))) {
    case LUMIVV_CUBOID: return S3T_BOX;
    case LUMIVV_PRISM: return S3T_PRISM;
    case LUMIVV_EXTRUSION: return S3T_EXTRUDE;
    case LUMIVV_FACE: return S3T_FACE;
    case LUMIVV_POLYLINE: return S3T_LINE;
    case LUMIVV_BOX: return S3T_BILL;
    default: return S3T_NONE;
    }
}

/* Of a point's three coordinates, those that are no number (a binding, or missing): each a g->dyn entry. */
/* @cost O(1) per point; bounded: its first three members */
static unsigned s3_count_dyn(lumiv_t q)
{
    unsigned m = 0, d = 0;
    LUMIV_FOREACH(x, q) if (m++ < 3) d += !lumiv_is_num(x);
    return d + (m < 3 ? 3 - m : 0);
}

/* A profile's pair count: the parser packs a `points` list of small (y, z) pairs (luminode_pack_points). */
static unsigned s3_profile_len(lumiv_t pr) { return lumiv_packed_len(pr) ? lumiv_packed_len(pr) : (unsigned) lumiv_len(pr); }

/* @cost O(i) per pair; bounded: lumiv_at walks at most S3_PTS pairs */
static void s3_profile_at(lumiv_t pr, unsigned i, float *y, float *z)
{
    if (lumiv_packed_len(pr)) {
        uint16_t u, v;
        luminode_packed_pair(pr.d, pr.h, i, &u, &v);
        *y = u / 100.0f;
        *z = v / 100.0f;
        return;
    }
    lumiv_t q = lumiv_at(pr, i);
    *y = (float) lumiv_dbl(lumiv_at(q, 0));
    *z = (float) lumiv_dbl(lumiv_at(q, 1));
}

enum { S3N_ITEMS, S3N_VERTS, S3N_FACES, S3N_IDX, S3N_BILLS, S3N_TOPS, S3N_DYN, S3N_FLOWS, S3N_ALL };

/* Whether line `k` states `motion: {kind: flow}`. */
static bool s3_is_flow(lumiv_t k)
{
    unsigned len = 0;
    const char *kind = lumiv_span(lumiv_get(lumiv_get(k, LUMIK_MOTION), LUMIK_KIND), &len);
    return kind && len == 4 && !memcmp(kind, "flow", 4);
}

/* What child `k` of kind `t` (not its decals) holds: corners, faces and face corner indices. */
static void s3_count_own(lumiv_t k, int t, unsigned *v, unsigned *f, unsigned *i)
{
    lumiv_t pts = lumiv_get(k, LUMIK_POINTS);
    unsigned p = t == S3T_EXTRUDE ? s3_profile_len(pts) : (unsigned) lumiv_len(pts);
    *v = p; *f = 0; *i = 0;
    if (t == S3T_BOX) { *v = 8; *f = 5; *i = 20; }
    else if (t == S3T_PRISM) { *v = 6; *f = 2; *i = 8; }
    else if (t == S3T_EXTRUDE) { *v = 2 * p; *f = p + 2; *i = 6 * p; }
    else if (t == S3T_FACE) { *f = 1; *i = p; }
    else if (t == S3T_BILL) *v = 1;
    if (s3_is_solid(t) && lumiv_is_true(lumiv_get(k, LUMIK_CAST))) { *f = 1; *i = SCENE_CORNERS_MAX; }   /* the hull, every corner */
}

/* What one child (and its decals) adds to each of the scene's arrays (S3N_*): what s3_new() sizes them by. */
/* @cost O(kids x pts) per child; kids <= 64, pts <= 16 */
static void s3_count(lumiv_t k, unsigned n[S3N_ALL])
{
    int t = s3_type(k);
    lumiv_t pts = lumiv_get(k, LUMIK_POINTS);
    unsigned v, f, i;
    s3_count_own(k, t, &v, &f, &i);
    n[S3N_BILLS] += t == S3T_BILL;
    if (t == S3T_LINE && lumiv_ok(lumiv_get(k, LUMIK_LEAD))) v += 2;   /* a lead's two screen ends */
    n[S3N_FLOWS] += t == S3T_LINE && s3_is_flow(k);
    if (t == S3T_FACE || t == S3T_LINE) {
        unsigned j = 0;
        LUMIV_FOREACH(q, pts) {   /* the coordinates s3_points() reads that are no number: the first 16 points' three */
            if (j++ == S3_PTS) break;
            n[S3N_DYN] += s3_count_dyn(q);
        }
    } else if (t == S3T_BILL) {
        n[S3N_DYN] += s3_count_dyn(lumiv_get(k, LUMIK_POSITION));
    }
    n[S3N_ITEMS]++; n[S3N_VERTS] += v; n[S3N_FACES] += f; n[S3N_IDX] += i;
    LUMIV_FOREACH(d, lumiv_get(k, LUMIK_CHILDREN)) s3_count(d, n);
}

/* A number, a binding or an expression, read now; `missing` when `v` is absent, 0 when it reads no number. */
/* @cost O(instr) per call; instr <= 64, as expr_binding_eval */
static double s3_number(ctx_t *c, lumiv_t v, double missing)
{
    double n = 0;
    if (!lumiv_ok(v)) return missing;
    if (lumiv_is_num(v)) return lumiv_dbl(v);
    if (lumiv_is_expr_binding(v)) expr_binding_eval(c, v, 0, 0, &n, NULL);
    else if (lumiv_is_num(bound(c, v))) n = lumiv_dbl(bound(c, v));
    return n > -SCENE_NUMBER_MAX && n < SCENE_NUMBER_MAX ? n : 0;   /* NaN too */
}

/* A world coordinate: a number, or a binding read now (and again each update, through g->dyn). */
/* @cost O(instr) per call; as s3_number */
static float s3_coord(ctx_t *c, lumiv_t v, bool *dyn)
{
    *dyn |= !lumiv_is_num(v);
    return (float) s3_number(c, v, 0);
}

/* @cost O(1) per call; bounded: three members */
static void s3_xyz(lumiv_t v, float out[3])
{
    for (int k = 0; k < 3; k++) out[k] = (float) lumiv_dbl(lumiv_at(v, (unsigned) k));
}

/* Newell's normal of face `f`, turned outward from `centre` when `orient`, as Q14. */
/* @cost O(pts) per face; pts <= 16 */
static void s3_normal(s3_t *g, s3_face_t *f, const float centre[3], bool orient)
{
    float n[3] = { 0, 0, 0 }, m[3] = { 0, 0, 0 };
    for (uint8_t i = 0; i < f->n; i++) {
        const int16_t *a = g->wv[g->idx[f->i0 + i]], *b = g->wv[g->idx[f->i0 + (i + 1) % f->n]];
        n[0] += (float) (a[1] - b[1]) * (float) (a[2] + b[2]);
        n[1] += (float) (a[2] - b[2]) * (float) (a[0] + b[0]);
        n[2] += (float) (a[0] - b[0]) * (float) (a[1] + b[1]);
        for (int k = 0; k < 3; k++) m[k] += (float) a[k] / f->n;
    }
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l <= 0) l = 1;
    float sign = orient && (n[0] * (m[0] - centre[0]) + n[1] * (m[1] - centre[1]) + n[2] * (m[2] - centre[2])) < 0 ? -SCENE_NORMAL_ONE : SCENE_NORMAL_ONE;
    f->nx = (int16_t) s3_fix(n[0] / l, sign);
    f->ny = (int16_t) s3_fix(n[1] / l, sign);
    f->nz = (int16_t) s3_fix(n[2] / l, sign);
}

/* @cost O(pts) per face; pts <= 16 */
static void s3_face_add(s3_t *g, s3_item_t *it, const uint16_t *v, uint8_t n)
{
    s3_face_t *f = &g->face[g->n_face++];
    *f = (s3_face_t) { .i0 = g->n_idx, .n = n };
    for (uint8_t i = 0; i < n; i++) g->idx[g->n_idx++] = (uint16_t) (it->v0 + v[i]);
    it->nf++;
}

/* A solid's corners in its own frame (x along its length, z up from `position`); how many. */
/* @cost O(pts) per solid; pts <= 16; bounded: lumiv_at walks a 2-element pair */
static unsigned s3_corners(lumiv_t k, int t, float l[2 * S3_PTS][3])
{
    float sz[5] = { 1, 1, 1, -1, -1 };
    unsigned ns = 0;
    LUMIV_FOREACH(v, lumiv_get(k, LUMIK_SIZE)) if (ns < 5) sz[ns++] = (float) lumiv_dbl(v);
    if (t == S3T_BOX) {
        float tw = sz[3] >= 0 ? sz[3] : sz[0], td = sz[4] >= 0 ? sz[4] : sz[1];
        const float c[8][3] = { { -sz[0] / 2, -sz[1] / 2, 0 }, { sz[0] / 2, -sz[1] / 2, 0 }, { sz[0] / 2, sz[1] / 2, 0 },
                                { -sz[0] / 2, sz[1] / 2, 0 }, { -tw / 2, -td / 2, sz[2] }, { tw / 2, -td / 2, sz[2] },
                                { tw / 2, td / 2, sz[2] }, { -tw / 2, td / 2, sz[2] } };
        memcpy(l, c, sizeof c);
        return 8;
    }
    if (t == S3T_PRISM) {
        float L = sz[0] / 2, hd = sz[1] / 2, ov = ns > 4 ? sz[4] : 0, ze = hd > 0 ? sz[2] - ov * (sz[3] - sz[2]) / hd : sz[2];
        const float c[6][3] = { { -L, -hd - ov, ze }, { L, -hd - ov, ze }, { L, 0, sz[3] }, { -L, 0, sz[3] },
                                { -L, hd + ov, ze }, { L, hd + ov, ze } };
        memcpy(l, c, sizeof c);
        return 6;
    }
    lumiv_t pr = lumiv_get(k, LUMIK_POINTS);
    unsigned n = LV_MIN(s3_profile_len(pr), S3_PTS);
    for (unsigned i = 0; i < n; i++) {
        l[i][0] = -sz[0] / 2;
        s3_profile_at(pr, i, &l[i][1], &l[i][2]);
        l[n + i][0] = sz[0] / 2; l[n + i][1] = l[i][1]; l[n + i][2] = l[i][2];
    }
    return 2 * n;
}

/* A solid's faces: a box's -y, +y, -x, +x and top; a roof's back and front; a profile's sides, then its ends. */
/* @cost O(pts) per solid; pts <= 16; bounded: s3_face_add copies one face's corners */
static void s3_faces(s3_t *g, s3_item_t *it, int t)
{
    static const uint16_t BOX[5][4] = { { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 }, { 1, 2, 6, 5 }, { 4, 5, 6, 7 } };
    static const uint16_t ROOF[2][4] = { { 1, 0, 3, 2 }, { 4, 5, 2, 3 } };
    if (t != S3T_EXTRUDE) {
        for (int f = 0; f < (t == S3T_BOX ? 5 : 2); f++) s3_face_add(g, it, t == S3T_BOX ? BOX[f] : ROOF[f], 4);
        return;
    }
    uint16_t n = (uint16_t) (it->nv / 2), v[S3_PTS] = { 0 };
    for (uint16_t i = 0; i < n; i++) {
        uint16_t q[4] = { i, (uint16_t) ((i + 1) % n), (uint16_t) (n + (i + 1) % n), (uint16_t) (n + i) };
        s3_face_add(g, it, q, 4);
    }
    for (int end = 0; end < 2; end++) {
        for (uint16_t i = 0; i < n; i++) v[i] = (uint16_t) (end * n + i);
        s3_face_add(g, it, v, (uint8_t) n);
    }
}

/* An item's centre from `mean`, the mean of its corners in 1/256 unit. */
SCENE_INLINE void scene_centre_at(s3_item_t *item, const float mean[3])
{
    item->cx = (int16_t) lroundf(mean[0]); item->cy = (int16_t) lroundf(mean[1]); item->cz = (int16_t) lroundf(mean[2]);
}

/* A solid's corners about its `position` (axis-aligned: no document turns one), and its faces; a shadow's one hull face. */
/* @cost O(pts) per solid; pts <= 32 */
static void s3_solid(s3_t *g, lumiv_t k, s3_item_t *it, int t)
{
    float at[3], local[SCENE_CORNERS_MAX][3], mean[3] = { 0, 0, 0 };
    s3_xyz(lumiv_get(k, LUMIK_POSITION), at);
    unsigned count = s3_corners(k, t, local);
    for (unsigned corner = 0; corner < count; corner++) {
        float world[3] = { at[0] + local[corner][0], at[1] + local[corner][1], at[2] + local[corner][2] };
        for (int axis = 0; axis < 3; axis++) {
            g->wv[it->v0 + corner][axis] = s3_q8(world[axis]);
            mean[axis] += world[axis] * S3_ONE / count;
        }
    }
    it->nv = (uint8_t) count;
    scene_centre_at(it, mean);
    if (it->kind == S3_CAST) {   /* s3_item_frame() writes the hull's corners each update */
        g->face[g->n_face++] = (s3_face_t) { .i0 = g->n_idx };
        g->n_idx = (uint16_t) (g->n_idx + SCENE_CORNERS_MAX);
        it->nf = 1;
        return;
    }
    s3_faces(g, it, t);
    LUMIV_FOREACH(o, lumiv_get(k, LUMIK_OPEN)) {
        int32_t f = lumiv_int(o, -1);
        if (f >= 0 && f < it->nf) g->face[it->f0 + f].flags |= S3F_OPEN;
    }
    for (uint8_t face = 0; face < it->nf; face++) s3_normal(g, &g->face[it->f0 + face], mean, true);
}

/* Coordinate `axis` of corner `vertex` read from `value`; one that reads state is noted for every update. */
/* @cost O(instr) per coordinate; as s3_coord */
SCENE_INLINE float scene_corner_read(s3_t *scene, ctx_t *context, s3_item_t *item, lumiv_t value, uint16_t vertex, int axis)
{
    bool bound = false;
    float coordinate = s3_coord(context, value, &bound);
    scene->wv[vertex][axis] = s3_q8(coordinate);
    if (bound) scene->dyn[scene->n_dyn++] = (s3_dyn_t) { vertex, value.h, (uint8_t) axis };
    item->dyn_pts |= bound;
    return coordinate;
}

/* A face's or line's points. */
/* @cost O(pts) per decal; pts <= 16; bounded: lumiv_at walks a 3-element point */
static void s3_points(s3_t *g, ctx_t *c, lumiv_t k, s3_item_t *it)
{
    lumiv_t pts = lumiv_get(k, LUMIK_POINTS);
    unsigned n = LV_MIN(lumiv_len(pts), S3_PTS);
    float m[3] = { 0, 0, 0 };
    for (unsigned i = 0; i < n; i++) {
        lumiv_t p = lumiv_at(pts, i);
        for (int axis = 0; axis < 3; axis++)
            m[axis] += scene_corner_read(g, c, it, lumiv_at(p, (unsigned) axis), (uint16_t) (it->v0 + i), axis) * S3_ONE / n;
    }
    it->nv = (uint8_t) n;
    scene_centre_at(it, m);
    if (it->kind != S3_FACE || n < 3) return;
    uint16_t v[S3_PTS];
    for (uint16_t i = 0; i < n; i++) v[i] = (uint16_t) i;
    s3_face_add(g, it, v, (uint8_t) n);
    s3_normal(g, &g->face[it->f0], m, false);
}

/* A lead (`lead`: its screen end left and right of the camera, in % of the group): the ends kept after its points
 * in 1/100 %, placed by s3_layout(); drawn from its last point to the end on the side that point projects to. */
/* @cost O(1) per lead; bounded: two ends of two coordinates */
static void s3_lead(s3_t *g, lumiv_t k, s3_item_t *it)
{
    lumiv_t to = lumiv_get(k, LUMIK_LEAD);
    if (!lumiv_is_arr(to) || lumiv_len(to) != 2 || !it->nv) return;
    it->lead = true;
    for (unsigned end = 0; end < 2; end++)
        for (unsigned axis = 0; axis < 2; axis++)
            g->wv[it->v0 + it->nv + end][axis] = (int16_t) lroundf((float) lumiv_dbl(lumiv_at(lumiv_at(to, end), axis)) * SCENE_LEAD_STEPS);
    g->n_vert = (uint16_t) (g->n_vert + 2);
}

/* A flow line's 2D flow state, as apply_flow() reads `motion` (count, bound value and its range); its anim starts at
 * the first update that reads the value. Off where the display draws no flow. */
static void s3_flow_new(s3_t *g, ctx_t *c, lumiv_t k, s3_item_t *it)
{
    c->rep->motion_declared++;
    if (!lumilang_motion_draws(lumilang_theme_cfg()->display, "flow") || it->nv < 2) return;
    line_draw_t *ld = calloc(1, sizeof *ld + it->nv * sizeof ld->pt[0] + sizeof(line_ext_t));
    if (!ld) return;
    lumiv_t mo = lumiv_get(k, LUMIK_MOTION);
    int32_t cnt = lumiv_int(lumiv_get(mo, LUMIK_COUNT), 3);
    ld->x = (line_ext_t *) ((char *) ld + sizeof *ld + it->nv * sizeof ld->pt[0]);
    ld->n = ld->n_alloc = it->nv;
    ld->self = g->obj;
    ld->flow_active = true;
    ld->x->flow_count = (uint8_t) (cnt < 1 ? 1 : cnt > 8 ? 8 : cnt);
    resolve_bound_range(lumiv_get(mo, LUMIK_VALUE), &ld->x->flow_min, &ld->x->flow_max);
    it->flow = true;
    g->flow[g->n_flow++] = (s3_flow_t) { (uint16_t) (it - g->item), ld };
}

/* Item `k`'s flow, NULL for none. */
/* @cost O(flows) per call; flows: a scene's flow lines, a handful */
static line_draw_t *s3_flow_of(const s3_t *g, uint16_t k)
{
    for (uint16_t f = 0; f < g->n_flow; f++)
        if (g->flow[f].item == k) return g->flow[f].ld;
    return NULL;
}

/* A flow line's speed and dots from its bound value, none while hidden; whether they changed (its box repaints). */
/* @cost O(flows + instr) per read; as s3_flow_of and bound() */
static bool s3_flow_tune(s3_t *g, ctx_t *c, uint16_t k, lumiv_t node)
{
    line_draw_t *ld = s3_flow_of(g, k);
    if (!ld) return false;
    lumiv_t val = lumiv_get(lumiv_get(node, LUMIK_MOTION), LUMIK_VALUE), n = lumiv_ok(val) ? bound(c, val) : lumiv_none();
    int32_t v = !lumiv_ok(val) ? ld->x->flow_max : lumiv_is_num(n) ? lumiv_int(n, ld->x->flow_min) : ld->x->flow_min;
    uint32_t was = ld->x->flow_loop_ms;
    uint16_t mag = ld->x->flow_mag;
    uint32_t loop = line_flow_loop_for(ld, v);
    line_flow_retime(ld, g->item[k].hidden ? 0 : loop, false);
    return was != ld->x->flow_loop_ms || mag != ld->x->flow_mag;
}

/* The flow lines' points, stroke and colour from the projection, in the scene's own box as a `line`'s are. */
/* @cost O(flows x pts) per update; flows a handful, pts <= 16 */
static void s3_flow_pts(s3_t *g)
{
    lv_area_t o, cc;
    lv_obj_get_coords(g->obj, &o);
    lv_obj_get_content_coords(g->obj, &cc);
    for (uint16_t f = 0; f < g->n_flow; f++) {
        const s3_item_t *it = &g->item[g->flow[f].item];
        line_draw_t *ld = g->flow[f].ld;
        ld->color = it->col;
        ld->width = it->width;
        for (uint8_t i = 0; i < ld->n; i++)
            ld->pt[i] = (lv_point_precise_t) { g->sv[it->v0 + i].x + cc.x1 - o.x1, g->sv[it->v0 + i].y + cc.y1 - o.y1 };
    }
}

/* A box at a world point, which may read state as a face's point does; its width or height may too. */
/* @cost O(instr) per box; as scene_corner_read */
static void s3_bill(s3_t *g, ctx_t *c, lumiv_t k, s3_item_t *it)
{
    lumiv_t at = lumiv_get(k, LUMIK_POSITION);
    it->kind = S3_BILL;
    it->bill = g->n_bill++;
    for (int axis = 0; axis < 3; axis++) scene_corner_read(g, c, it, lumiv_at(at, (unsigned) axis), it->v0, axis);
    it->dyn_size = lumiv_is_obj(lumiv_get(k, LUMIK_WIDTH)) || lumiv_is_obj(lumiv_get(k, LUMIK_HEIGHT));
    it->nv = 1;
    it->cx = g->wv[it->v0][0]; it->cy = g->wv[it->v0][1]; it->cz = g->wv[it->v0][2];
}

/* A face or a line: its points; a line's lead ends and flow. */
/* @cost O(pts) per item; pts <= 16 */
static void s3_flat(s3_t *g, ctx_t *c, lumiv_t k, s3_item_t *it, int t)
{
    it->kind = t == S3T_FACE ? S3_FACE : S3_LINE;
    s3_points(g, c, k, it);
    if (t != S3T_LINE) return;
    s3_lead(g, k, it);
    if (s3_is_flow(k)) s3_flow_new(g, c, k, it);
}

/* Item `k`'s world box (a box with boxes of its own: theirs too, its centre the middle), and with `centre` its centre
 * as the mean of its points: at the build, and again when a bound point moves. Its kids' first. */
/* @cost O(pts + kids) per item; pts <= 32 */
static void s3_bounds(s3_t *g, uint16_t k, bool centre)
{
    s3_item_t *it = &g->item[k];
    int32_t sum[3] = { 0, 0, 0 };
    for (int a = 0; a < 3; a++) {
        it->lo[a] = INT16_MAX;
        it->hi[a] = INT16_MIN;
        for (uint16_t i = it->v0; i < it->v0 + it->nv; i++) {
            it->lo[a] = LV_MIN(it->lo[a], g->wv[i][a]);
            it->hi[a] = LV_MAX(it->hi[a], g->wv[i][a]);
            sum[a] += g->wv[i][a];
        }
    }
    if (centre && it->nv) {
        it->cx = (int16_t) (sum[0] / it->nv); it->cy = (int16_t) (sum[1] / it->nv); it->cz = (int16_t) (sum[2] / it->nv);
    }
    if (it->kind != S3_BILL || !it->kids) return;
    for (uint16_t d = (uint16_t) (k + 1); d <= k + it->kids; d++)   /* a drawing of boxes: the world box of their points */
        for (int a = 0; a < 3; a++) {
            it->lo[a] = LV_MIN(it->lo[a], g->item[d].lo[a]);
            it->hi[a] = LV_MAX(it->hi[a], g->item[d].hi[a]);
        }
    it->cx = (int16_t) ((it->lo[0] + it->hi[0]) / 2);
    it->cy = (int16_t) ((it->lo[1] + it->hi[1]) / 2);
    it->cz = (int16_t) ((it->lo[2] + it->hi[2]) / 2);
}

/* Whether decal `d` is face `f`'s own outline: as many corners, each on one of the face's. */
/* @cost O(pts^2) per decal; pts <= 16 */
static bool s3_decal_is_face(const s3_t *g, const s3_item_t *d, const s3_face_t *f)
{
    if (d->kind != S3_FACE || d->dyn_pts || d->nv != f->n) return false;
    for (uint16_t corner = d->v0; corner < d->v0 + d->nv; corner++) {
        bool on = false;
        for (uint8_t i = 0; i < f->n && !on; i++) {
            const int16_t *w = g->wv[g->idx[f->i0 + i]];
            on = LV_ABS(w[0] - g->wv[corner][0]) <= S3_TOUCH && LV_ABS(w[1] - g->wv[corner][1]) <= S3_TOUCH &&
                 LV_ABS(w[2] - g->wv[corner][2]) <= S3_TOUCH;
        }
        if (!on) return false;
    }
    return true;
}

/* A solid's face a decal covers whole is not filled: it would fringe the decal's soft edge in its own colour. */
/* @cost O(kids x pts^2) per solid; kids <= 64, pts <= 16 */
static void s3_cover_faces(s3_t *g, uint16_t self)
{
    s3_item_t *it = &g->item[self];
    if (it->kind != S3_SOLID) return;
    for (uint16_t decal = (uint16_t) (self + 1); decal <= self + it->kids; decal = (uint16_t) (decal + 1 + g->item[decal].kids)) {
        const s3_item_t *d = &g->item[decal];
        if (d->on >= 0 && d->on < it->nf && s3_decal_is_face(g, d, &g->face[it->f0 + d->on])) g->face[it->f0 + d->on].flags |= S3F_UNDER;
    }
}

/* Whether item `self`'s decals are fixed faces within its world box: they draw nowhere it does not. */
/* @cost O(kids) per item; kids <= 64; bounded: three axes */
static bool scene_decals_inside(const s3_t *scene, uint16_t self)
{
    const s3_item_t *item = &scene->item[self];
    for (uint16_t decal = (uint16_t) (self + 1); decal <= self + item->kids; decal++) {
        const s3_item_t *inner = &scene->item[decal];
        if (inner->kind != S3_FACE || inner->dyn_pts) return false;
        for (int axis = 0; axis < 3; axis++)
            if (inner->lo[axis] < item->lo[axis] - S3_TOUCH || inner->hi[axis] > item->hi[axis] + S3_TOUCH) return false;
    }
    return true;
}

/* @cost O(kids x pts x pts) per child; kids <= 64, pts <= 32: a decal is matched corner by corner to the face it names */
static void s3_child(s3_t *g, ctx_t *c, lumiv_t k, uint16_t parent)
{
    int t = s3_type(k);
    s3_item_t *it = &g->item[g->n_item++];
    uint16_t self = (uint16_t) (g->n_item - 1);
    *it = (s3_item_t) { .node = k.h, .v0 = g->n_vert, .f0 = g->n_face, .on = -1, .parent = parent, .bill = S3_NONE,
                        .drawn = { 0, 0, -1, -1 } };
    lumiv_t po = lumiv_get(k, LUMIK_ON_FACE);
    if (lumiv_ok(po)) it->on = (int8_t) lumiv_int(po, -1);
    if (s3_is_solid(t)) {
        it->kind = lumiv_is_true(lumiv_get(k, LUMIK_CAST)) ? S3_CAST : S3_SOLID;
        s3_solid(g, k, it, t);
    } else if (t == S3T_FACE || t == S3T_LINE) {
        s3_flat(g, c, k, it, t);
    } else if (t == S3T_BILL) {
        s3_bill(g, c, k, it);
    } else {
        LUMILOG(W, 116, "a 3D scene draws cuboid, prism, extrusion, face, polyline and box; a child is not drawn");
        c->rep->ignored_props++;
        g->n_item--;
        return;
    }
    g->n_vert = (uint16_t) (g->n_vert + it->nv);
    lumiv_t h = lumiv_get(k, LUMIK_HIDDEN);
    it->dyn_hidden = lumiv_is_obj(h);
    it->dyn_class = class_is_conditional(lumiv_get(k, LUMIK_CLASS), 0);
    it->hidden = truthy(c, h);
    it->name = it->lead ? scoped_name(c, P(c, lumiv_get(k, LUMIK_SIDE), LUMIK_SET), LUMIS_KEY) : name_of(c, P(c, k, LUMIK_ID));
    if (it->flow) s3_flow_tune(g, c, self, k);   /* its dots start with the build, as a line's do */
    LUMIV_FOREACH(d, lumiv_get(k, LUMIK_CHILDREN)) s3_child(g, c, d, self);
    g->item[self].kids = (uint16_t) (g->n_item - self - 1);
    s3_bounds(g, self, false);
    g->item[self].decals_inside = scene_decals_inside(g, self);
    s3_cover_faces(g, self);
}

/* Whether item `it` is an untapered cuboid that always shows: every corner on its world box's, no `hidden`. */
/* @cost O(1) per item; bounded: 8 corners by 3 axes */
static bool s3_is_block(const s3_t *g, const s3_item_t *it)
{
    if (it->kind != S3_SOLID || it->nv != 8 || it->nf != 5 || it->hidden || it->dyn_hidden) return false;
    for (uint16_t corner = it->v0; corner < it->v0 + 8; corner++)
        for (int axis = 0; axis < 3; axis++)
            if (g->wv[corner][axis] != it->lo[axis] && g->wv[corner][axis] != it->hi[axis]) return false;
    return true;
}

#define S3_COVERERS 32   /* blocks one face may be found covered by; past it the face is drawn */

/* Whether rectangle `r` overlaps one of the first `count` of `rect` by more than S3_TOUCH both ways. */
/* @cost O(count) per rectangle; count < S3_COVERERS */
static bool s3_rect_overlaps(int16_t rect[][4], uint8_t count, const int16_t *r)
{
    for (uint8_t k = 0; k < count; k++)
        if (r[0] < rect[k][1] - S3_TOUCH && rect[k][0] < r[1] - S3_TOUCH && r[2] < rect[k][3] - S3_TOUCH && rect[k][2] < r[3] - S3_TOUCH)
            return true;
    return false;
}

/* Whether block `self`'s side on `axis` (`upper`: its high side) lies wholly against other blocks: inside their union,
 * where it never shows, yet its edge would show as a seam of its own colour where the solids meet. The blocks against
 * it, clipped to it, must not overlap one another (then their areas sum to its own), else it is drawn. */
/* @cost O(blocks + S3_COVERERS^2) per face; blocks <= 1024 */
static bool s3_side_covered(const s3_t *g, uint16_t self, int axis, bool upper)
{
    const s3_item_t *a = &g->item[self];
    int across = (axis + 1) % 3, along = (axis + 2) % 3;
    int16_t plane = upper ? a->hi[axis] : a->lo[axis], rect[S3_COVERERS][4];
    int64_t covered = 0, area = (int64_t) (a->hi[across] - a->lo[across]) * (a->hi[along] - a->lo[along]);
    uint8_t count = 0;
    for (uint16_t o = 0; o < g->n_ord; o++) {
        const s3_item_t *b = &g->item[g->ord[o]];
        if (b == a || LV_ABS((upper ? b->lo[axis] : b->hi[axis]) - plane) > S3_TOUCH || !s3_is_block(g, b)) continue;
        int16_t *r = rect[count];
        r[0] = LV_MAX(b->lo[across], a->lo[across]); r[1] = LV_MIN(b->hi[across], a->hi[across]);
        r[2] = LV_MAX(b->lo[along], a->lo[along]); r[3] = LV_MIN(b->hi[along], a->hi[along]);
        if (r[1] - r[0] <= S3_TOUCH || r[3] - r[2] <= S3_TOUCH) continue;   /* beside it, or touching an edge */
        if (s3_rect_overlaps(rect, count, r) || ++count == S3_COVERERS) return false;
        covered += (int64_t) (r[1] - r[0]) * (r[3] - r[2]);
    }
    /* every gap a corner's rounding leaves is under S3_TOUCH wide: allow that much along the whole perimeter */
    return count && covered + (int64_t) S3_TOUCH * 2 * ((a->hi[across] - a->lo[across]) + (a->hi[along] - a->lo[along])) >= area;
}

/* Every top-level block's sides wholly against other blocks are open: touching cuboids draw with no seam. */
/* @cost O(blocks^2) per build; blocks <= 1024; bounded: five sides each, s3_side_covered per side */
static void s3_inner_sides(s3_t *g)
{
    static const int8_t SIDE[5][2] = { { 1, 0 }, { 1, 1 }, { 0, 0 }, { 0, 1 }, { 2, 1 } };   /* a box face: axis, high side */
    for (uint16_t o = 0; o < g->n_ord; o++) {
        uint16_t k = g->ord[o];
        if (!s3_is_block(g, &g->item[k])) continue;
        for (int side = 0; side < 5; side++)
            if (s3_side_covered(g, k, SIDE[side][0], SIDE[side][1])) g->face[g->item[k].f0 + side].flags |= S3F_OPEN;
    }
}

/* A camera's scale (percent of the group one world unit spans) and where its origin lands (percent of the box), held to
 * what SPEC.md allows, as its pitch: past them the layout's fixed point overflows (A-crafted finding F6). Counted and
 * logged. @req SEC-22 */
#define S3_SCALE_MAX 1000.0
#define S3_AT_MAX    1000.0

static double s3_held(double v, double lo, double hi, const char *what)
{
    if (v >= lo && v <= hi) return v;
    double held = v > hi ? hi : lo;
    s_guard.camera_held++;
    LUMILOG(W, 131, "a camera's %s of %.0f is outside %.0f..%.0f: %.0f used", what, v, lo, hi, held);
    return held;
}

/* The camera's pitch, scale, at and position, each a number or a binding read now; whether one changed. */
/* @cost O(instr) per read; five reads, as s3_number */
static bool s3_view(s3_t *g, ctx_t *c)
{
    int32_t pitch = s3_fix((float) s3_held(s3_number(c, lumiv_get(g->cam, LUMIK_PITCH), SCENE_PITCH_DEFAULT), 0, 90, "pitch"), FX_STEPS);
    bool changed = pitch != g->pitch;
    g->pitch = pitch;
    g->sp = s3_sin(pitch);
    g->cp = scene_cosine(pitch);
    lumiv_t scale = lumiv_get(g->cam, LUMIK_SCALE), at = lumiv_get(g->cam, LUMIK_AT);
    for (unsigned axis = 0; axis < 2; axis++) {
        float s = (float) s3_held(s3_number(c, lumiv_at(scale, axis), 0), 0, S3_SCALE_MAX, "scale");
        float a = (float) s3_held(s3_number(c, lumiv_at(at, axis), 0), -S3_AT_MAX, S3_AT_MAX, "at");
        changed |= s != g->scale[axis] || a != g->at[axis];
        g->scale[axis] = s;
        g->at[axis] = a;
    }
    lumiv_t shift = lumiv_get(g->cam, LUMIK_POSITION);
    for (unsigned axis = 0; axis < 3; axis++) {
        int32_t q = s3_q8((float) s3_number(c, lumiv_at(shift, axis), 0));
        changed |= q != g->shift[axis];
        g->shift[axis] = q;
    }
    return changed;
}

/* The camera's fixed parts: light, levels, the shadow's direction; its pitch, scale and at as they read now. */
/* @cost O(levels) per build; levels <= 7 */
static void s3_camera(s3_t *g, ctx_t *c, lumiv_t cam)
{
    g->cam = cam;
    g->angle = lumiv_get(cam, LUMIK_ANGLE);
    s3_view(g, c);
    float light[3] = { -0.7f, 0.45f, 0.6f };
    if (lumiv_ok(lumiv_get(cam, LUMIK_LIGHT))) s3_xyz(lumiv_get(cam, LUMIK_LIGHT), light);
    float length = sqrtf(light[0] * light[0] + light[1] * light[1] + light[2] * light[2]);
    if (length <= 0) length = 1;
    g->lu = s3_fix(light[0] / length, SCENE_NORMAL_ONE);
    g->ld = s3_fix(light[1] / length, SCENE_NORMAL_ONE);
    g->lz = s3_fix(light[2] / length, SCENE_NORMAL_ONE);
    float shadow = lumiv_ok(lumiv_get(cam, LUMIK_SHADOW)) ? (float) lumiv_dbl(lumiv_get(cam, LUMIK_SHADOW)) : 0;
    g->su = light[2] > 0 ? s3_fix(-light[0] / light[2] * shadow, S3_ONE) : 0;
    g->sd = light[2] > 0 ? s3_fix(-light[1] / light[2] * shadow, S3_ONE) : 0;
    LUMIV_FOREACH(t, lumiv_get(cam, LUMIK_LEVELS)) if (g->nl < S3_STEPS - 1) g->lv[g->nl++] = scene_level(t);
    g->turn = INT32_MIN;
}

LUMILANG_HOT_BEGIN   /* what a drag step runs: -O2 on a LUMILANG_LEAN board, the build and the widget -Os */
static void s3_pub_arm(s3_t *g);   /* also ends the marker for tools that read declarations */
/* ------------------------------------------------------------ an update --- */

/* The camera's turn, 1/4096 degree. */
/* @cost O(instr) per update; instr <= 64, as expr_binding_eval */
static S3_ONCE int32_t s3_turn(const s3_t *g, ctx_t *c)
{
    return s3_fix(fmodf((float) s3_number(c, g->angle, 0), 360.0f), FX_STEPS);
}

/* Corner `v`'s pixel in 1/256 px: a cut's exact place on its edge, else its own whole pixel. */
static inline void s3_sub_of(const s3_t *g, uint16_t v, int32_t *x, int32_t *y)
{
    const s3_bsp_t *b = S3_TREE(g);
    if (b && b->n_cut && (b->is_cut[v >> 5] >> (v & 31) & 1u)) {
        *x = b->sub[v][0];
        *y = b->sub[v][1];
        return;
    }
    *x = g->sv[v].x * RAST_PX;
    *y = g->sv[v].y * RAST_PX;
}

/* Each cut corner's pixel from its edge's projected ends (a cut of a cut after it): a cut edge stays on the uncut line. */
/* @cost O(cuts) per update; cuts <= 4096 */
static void s3_bsp_cuts(s3_t *g)
{
    s3_bsp_t *b = g->bsp;
    for (uint16_t c = 0; c < b->n_cut; c++) {
        const s3_cut_t *cut = &b->cut[c];
        int32_t ax, ay, bx, by;
        s3_sub_of(g, cut->a, &ax, &ay);
        s3_sub_of(g, cut->b, &bx, &by);
        int32_t x = ax + (int32_t) (((int64_t) (bx - ax) * cut->t + 32768) >> 16);
        int32_t y = ay + (int32_t) (((int64_t) (by - ay) * cut->t + 32768) >> 16);
        b->sub[cut->v][0] = x;
        b->sub[cut->v][1] = y;
        g->sv[cut->v] = (s3_pt_t) { (int16_t) ((x + RAST_PX / 2) >> RAST_FX), (int16_t) ((y + RAST_PX / 2) >> RAST_FX) };
    }
}

/* Every vertex's pixel at turn (cs, sn); a shadow's moved along the light by its height. */
/* @cost O(verts) per update; verts <= 4096; bounded: the inner loop walks one item's own vertices */
static void s3_project(s3_t *g, int32_t cs, int32_t sn)
{
    const int32_t *w = g->shift;   /* the camera's `position`: one offset for the whole scene */
    /* 64-bit: a far `position` or vertex times a wide layout's scale passes int32 (A-crafted F6, fuzz #2037) */
    int64_t su = ((int64_t) w[0] * cs + (int64_t) w[1] * sn) >> 15, sd = ((int64_t) w[1] * cs - (int64_t) w[0] * sn) >> 15;
    int64_t ox = g->ox + ((su * g->kx) >> S3_FX), oy = g->oy + ((sd * g->kd - (int64_t) w[2] * g->kz) >> S3_FX);
    for (uint16_t k = 0; k < g->n_item; k++) {
        const s3_item_t *it = &g->item[k];
        bool cast = it->kind == S3_CAST;
        for (uint16_t i = it->v0; i < it->v0 + it->nv; i++) {
            int32_t x = g->wv[i][0], y = g->wv[i][1], z = g->wv[i][2];
            int32_t u = (x * cs + y * sn) >> 15, d = (y * cs - x * sn) >> 15;
            if (cast) {
                u += (z * g->su) >> S3_FX;
                d += (z * g->sd) >> S3_FX;
                z = 0;
            }
            int64_t px = ox + (((int64_t) u * g->kx) >> S3_FX), py = oy + (((int64_t) d * g->kd - (int64_t) z * g->kz) >> S3_FX);
            px = (px + S3_ONE / 2) >> S3_FX;
            py = (py + S3_ONE / 2) >> S3_FX;
            g->sv[i] = (s3_pt_t) { (int16_t) LV_MAX(INT16_MIN, LV_MIN(px, INT16_MAX)), (int16_t) LV_MAX(INT16_MIN, LV_MIN(py, INT16_MAX)) };   /* off any glass */
        }
    }
    if (S3_TREE(g) && g->bsp->n_cut) s3_bsp_cuts(g);
}

/* Indices of the convex hull of `p`, counter-clockwise; its count. */
/* @cost O(n^2) per hull; n <= 16, an insertion sort */
static S3_ONCE uint8_t s3_hull(const s3_pt_t *p, uint8_t n, uint8_t *out)
{
    uint8_t order[SCENE_CORNERS_MAX], hull[SCENE_CORNERS_MAX + 1], count = 0;
    for (uint8_t point = 0; point < n; point++) {
        uint8_t slot = point;
        while (slot > 0 && (p[order[slot - 1]].x > p[point].x || (p[order[slot - 1]].x == p[point].x && p[order[slot - 1]].y > p[point].y))) { order[slot] = order[slot - 1]; slot--; }
        order[slot] = point;
    }
#define S3_CROSS(a, b, c) ((int32_t) (p[b].x - p[a].x) * (p[c].y - p[a].y) - (int32_t) (p[b].y - p[a].y) * (p[c].x - p[a].x))
    for (uint8_t point = 0; point < n; point++) {
        while (count >= 2 && S3_CROSS(hull[count - 2], hull[count - 1], order[point]) <= 0) count--;
        hull[count++] = order[point];
    }
    for (int point = n - 2, lower = count + 1; point >= 0; point--) {
        while (count >= lower && S3_CROSS(hull[count - 2], hull[count - 1], order[point]) <= 0) count--;
        hull[count++] = order[point];
    }
#undef S3_CROSS
    if (count > 1) count--;
    memcpy(out, hull, count);
    return count;
}

static void s3_grow(lv_area_t *a, const s3_pt_t *p)
{
    if (a->x2 < a->x1) { *a = (lv_area_t) { p->x, p->y, p->x, p->y }; return; }
    a->x1 = LV_MIN(a->x1, p->x); a->y1 = LV_MIN(a->y1, p->y);
    a->x2 = LV_MAX(a->x2, p->x); a->y2 = LV_MAX(a->y2, p->y);
}

/* Screen point `point` into an item's bounds and signature. */
SCENE_INLINE void scene_take_point(const s3_pt_t *point, lv_area_t *box, uint32_t *signature)
{
    s3_grow(box, point);
    *signature = lumim_fnv_word(*signature, (uint32_t) (point->x * 31 + point->y));
}

/* A ramp's colour at normal·light `L`: between the two colours whose knots hold it, so a turning face shades smoothly. */
/* @cost O(steps) per call; steps <= 8 */
LUMILANG_HOT static lv_color_t s3_ramp_col(const s3_ramp_t *r, int32_t L)
{
    uint8_t k = 0;
    while (k + 1 < r->n && L >= r->kn[k + 1]) k++;
    if (k + 1 >= r->n || L <= r->kn[k]) return r->col[k];
    int32_t span = r->kn[k + 1] - r->kn[k];
    return lv_color_mix(r->col[k + 1], r->col[k], (uint8_t) (((int64_t) (L - r->kn[k]) * 255) / span));
}

/* Face `f`'s visibility and shade at turn (cs, sn); `parent` the face it is decal to, if any. */
/* @cost O(steps) per face; steps <= 8 */
static void s3_shade(const s3_t *g, const s3_item_t *it, s3_face_t *f, const s3_face_t *parent, int32_t cs, int32_t sn)
{
    const s3_face_t *n = parent ? parent : f;
    int32_t nu = (n->nx * cs + n->ny * sn) >> 15, nd = (n->ny * cs - n->nx * sn) >> 15, nz = n->nz;
    bool solid = it->kind == S3_SOLID;
    bool vis = !(f->flags & S3F_OPEN) && (!solid || nd * g->cp + nz * g->sp > 0);
    f->flags = (uint8_t) ((f->flags & ~S3F_VIS) | (vis ? S3F_VIS : 0));
    if (!vis || !it->ramp) return;
    f->col = s3_ramp_col(&g->ramp[it->ramp - 1], nu * g->lu + nd * g->ld + nz * g->lz);
#if LUMILANG_TEST_HOOKS
    if (lumilang_s3_shade_hook) lumilang_s3_shade_hook((unsigned) (f - g->face), lv_color_to_u16(f->col));
#endif
}

/* A shadow's hull, written into its face; its bounds and signature. */
/* @cost O(pts^2) per shadow; pts <= 32, as s3_hull */
static void s3_frame_hull(s3_t *g, const s3_item_t *it, uint32_t *sig, lv_area_t *box)
{
    uint8_t order[SCENE_CORNERS_MAX], count = s3_hull(&g->sv[it->v0], (uint8_t) LV_MIN(it->nv, SCENE_CORNERS_MAX), order);   /* the face's room */
    s3_face_t *f = &g->face[it->f0];
    f->flags = S3F_VIS;
    f->n = count;
    for (uint8_t corner = 0; corner < count; corner++) {
        const s3_pt_t *point = &g->sv[it->v0 + order[corner]];   /* taken before the idx write, which may alias it: fewer bytes */
        g->idx[f->i0 + corner] = (uint16_t) (it->v0 + order[corner]);
        scene_take_point(point, box, sig);
    }
}

/* A line's or a box's bounds and signature: a stroke's half width round its points, a box round its centre. */
/* @cost O(pts) per item; pts <= 16 */
static void s3_frame_points(const s3_t *g, const s3_item_t *it, uint32_t *sig, lv_area_t *box)
{
    for (uint16_t i = it->v0; i < it->v0 + it->nv + (it->lead ? 1 : 0); i++) {   /* a lead: and its end */
        scene_take_point(&g->sv[it->lead && i == it->v0 + it->nv ? i + !it->left : i], box, sig);
    }
    if (it->kind == S3_BILL) {
        const s3_bill_t *b = &g->bill[it->bill];
        int32_t x = g->sv[it->v0].x - b->w / 2, y = g->sv[it->v0].y - b->h / 2;
        *box = (lv_area_t) { x, y, x + b->w - 1, y + b->h - 1 };
        *sig = lumim_fnv_word(lumim_fnv_word(*sig, lv_color_to_u32(b->paint.bg)), lv_color_to_u32(b->paint.grad));
    } else if (box->x2 >= box->x1) {
        const line_draw_t *ld = it->flow ? s3_flow_of(g, (uint16_t) (it - g->item)) : NULL;
        int32_t m = LV_MAX(it->width / 2 + 2, ld ? line_flow_dot_r(ld) + 2 : 0);   /* a flow's dots reach past the stroke */
        if (ld) *sig = lumim_fnv_word(*sig, ld->x->flow_loop_ms ^ (uint32_t) ld->x->flow_mag << 20);
        *box = (lv_area_t) { box->x1 - m, box->y1 - m, box->x2 + m, box->y2 + m };
    }
}

/* A solid's or face's faces shaded (a decal by its solid's face `pf`), their bounds and signature. */
/* @cost O(faces x pts) per item; faces <= 18, pts <= 16; bounded: a solid's own faces and corners */
static void s3_frame_faces(s3_t *g, const s3_item_t *it, const s3_face_t *pf, int32_t cs, int32_t sn, uint32_t *sig,
                           lv_area_t *box)
{
    for (uint8_t fi = 0; fi < it->nf; fi++) {
        s3_face_t *f = &g->face[it->f0 + fi];
        s3_shade(g, it, f, pf, cs, sn);
        if (!(f->flags & S3F_VIS)) continue;
        for (uint8_t corner = 0; corner < f->n; corner++) scene_take_point(&g->sv[g->idx[f->i0 + corner]], box, sig);
        *sig = lumim_fnv_word(*sig, (uint32_t) fi << 16 | lv_color_to_u16(f->col));
    }
    if (box->x2 >= box->x1) *box = (lv_area_t) { box->x1 - 1, box->y1 - 1, box->x2 + 1, box->y2 + 1 };   /* a soft edge's last pixel */
}

/* An item's faces shaded and its bounds and signature taken; a decal shows only with its solid's face. */
/* @cost O(faces x pts) per item; as s3_frame_faces and s3_frame_hull */
static void s3_item_frame(s3_t *g, uint16_t k, bool parent_hidden, int32_t cs, int32_t sn, uint32_t *sig, lv_area_t *box)
{
    s3_item_t *it = &g->item[k];
    *box = (lv_area_t) { 0, 0, -1, -1 };
    *sig = LUMIM_FNV0;
    const s3_item_t *par = it->parent == S3_NONE ? NULL : &g->item[it->parent];
    const s3_face_t *pf = par && par->kind == S3_SOLID && it->on >= 0 && it->on < par->nf ? &g->face[par->f0 + it->on] : NULL;
    if (it->hidden || parent_hidden || (pf && !(pf->flags & S3F_VIS))) {
        for (uint8_t fi = 0; fi < it->nf; fi++) g->face[it->f0 + fi].flags &= (uint8_t) ~S3F_VIS;
        return;
    }
    if (it->kind == S3_CAST) s3_frame_hull(g, it, sig, box);
    else if (it->kind == S3_LINE || it->kind == S3_BILL) s3_frame_points(g, it, sig, box);
    else s3_frame_faces(g, it, pf, cs, sn, sig, box);
    *sig = lumim_fnv_word(*sig, (uint32_t) lv_color_to_u16(it->col) ^ (uint32_t) it->ramp << 16 ^ (uint32_t) it->width << 24);
}

/* 1 when item `b`'s corners all lie on the viewer's side of face `a`'s plane, -1 all behind it, 0 across it or none. */
/* @cost O(pts) per pair; pts <= 32 */
static int s3_plane_side(const s3_t *g, const s3_item_t *a, const s3_item_t *b, const int32_t v[3])
{
    if (a->kind != S3_FACE || !a->nf) return 0;
    const s3_face_t *f = &g->face[a->f0];
    const int16_t *o = g->wv[g->idx[f->i0]];
    int64_t facing = (int64_t) f->nx * v[0] + (int64_t) f->ny * v[1] + (int64_t) f->nz * v[2];
    unsigned sides = 0;
    for (uint16_t i = b->v0; facing && i < b->v0 + b->nv; i++) {
        const int16_t *w = g->wv[i];
        int64_t d = (int64_t) f->nx * (w[0] - o[0]) + (int64_t) f->ny * (w[1] - o[1]) + (int64_t) f->nz * (w[2] - o[2]);
        sides |= d > S3_TOUCH * SCENE_NORMAL_ONE ? 1u : d < -S3_TOUCH * SCENE_NORMAL_ONE ? 2u : 0u;
    }
    return sides == 1 || sides == 2 ? ((sides == 1) == (facing > 0) ? 1 : -1) : 0;
}

/* Whether faces `a` and `b` lie in one axis-aligned plane. */
/* @cost O(1) per pair; bounded: three axes */
static bool s3_coplanar(const s3_item_t *a, const s3_item_t *b)
{
    for (int k = 0; a->kind == S3_FACE && b->kind == S3_FACE && k < 3; k++)
        if (a->hi[k] - a->lo[k] <= S3_TOUCH && b->hi[k] - b->lo[k] <= S3_TOUCH && LV_ABS(a->lo[k] - b->lo[k]) <= S3_TOUCH) return true;
    return false;
}

/* s3_sep's box test: the verdict of the plane between the world boxes square to the steepest view axis, 0 if none;
 * `apart` gathers each axis's verdict where the boxes do not even touch (1u: `a` first, 2u: `b` first). */
/* @cost O(1) per pair; bounded: three axes */
static int s3_box_order(const s3_item_t *a, const s3_item_t *b, const int32_t v[3], unsigned *apart)
{
    int best = 0;
    int32_t mag = 0;
    for (int axis = 0; axis < 3; axis++) {
        int side = a->hi[axis] <= b->lo[axis] + S3_TOUCH ? 1 : b->hi[axis] <= a->lo[axis] + S3_TOUCH ? -1 : 0;   /* a below b, or above */
        if (!side || !v[axis]) continue;
        int verdict = (v[axis] > 0) == (side > 0) ? 1 : -1;
        if (a->hi[axis] <= b->lo[axis] || b->hi[axis] <= a->lo[axis]) *apart |= verdict > 0 ? 1u : 2u;
        if (LV_ABS(v[axis]) <= mag) continue;
        mag = LV_ABS(v[axis]);
        best = verdict;
    }
    return best;
}

/* Item `k`'s and its decals' screen points projected on the normal of edge (start, end): their least and greatest. */
/* @cost O(kids x pts) per call; kids <= 64, pts <= 32 */
static void s3_span(const s3_t *g, uint16_t k, s3_pt_t start, s3_pt_t end, int64_t *least, int64_t *greatest)
{
    *least = INT64_MAX;
    *greatest = INT64_MIN;
    for (uint16_t part = k; part <= k + g->item[k].kids; part++)
        for (uint16_t point = g->item[part].v0; point < g->item[part].v0 + g->item[part].nv; point++) {
            int64_t offset = (int64_t) (end.y - start.y) * (g->sv[point].x - start.x)
                           - (int64_t) (end.x - start.x) * (g->sv[point].y - start.y);
            *least = LV_MIN(*least, offset);
            *greatest = LV_MAX(*greatest, offset);
        }
}

/* Whether faces `a` and `b` cover no pixel in common though their screen boxes may: an edge of either is a line on
 * screen with all of one on its one side and all of the other beyond it. Any edge that separates is proof, so a
 * concave face or a decal does no harm. */
/* @cost O(pts x kids x pts) per pair; pts <= 16, kids <= 64 */
static bool s3_faces_apart(const s3_t *g, const s3_item_t *a, const s3_item_t *b)
{
    if (a->kind != S3_FACE || b->kind != S3_FACE || !a->nf || !b->nf) return false;
    for (int side = 0; side < 2; side++) {
        const s3_face_t *face = &g->face[(side ? b : a)->f0];
        for (uint8_t edge = 0; edge < face->n; edge++) {
            s3_pt_t start = g->sv[g->idx[face->i0 + edge]], end = g->sv[g->idx[face->i0 + (edge + 1) % face->n]];
            if (start.x == end.x && start.y == end.y) continue;
            int64_t a_least, a_greatest, b_least, b_greatest;
            s3_span(g, (uint16_t) (a - g->item), start, end, &a_least, &a_greatest);
            s3_span(g, (uint16_t) (b - g->item), start, end, &b_least, &b_greatest);
            if (a_greatest < b_least || b_greatest < a_least) return true;
        }
    }
    return false;
}

/* 1 when `a` draws before `b`, -1 after, 0 undecided: two faces in one axis-aligned plane by document order, else a
 * plane between their world boxes, square to the axis the viewer (`v`, toward the camera) looks along most steeply,
 * the one on the viewer's side drawn last; else a face's own plane with the other wholly on one side of it.
 * S3_APART when two separating planes put different ones on the viewer's side and neither has a decal outside its
 * box: no view ray meets both; an order would close a cycle. */
/* @cost O(pts) per pair; as s3_plane_side */
static int s3_sep(const s3_t *g, const s3_item_t *a, const s3_item_t *b, const int32_t v[3])
{
    if (s3_coplanar(a, b)) return a < b ? 1 : -1;   /* items are stored in document order */
    unsigned verdicts = 0;
    int best = s3_box_order(a, b, v, &verdicts);
    if (verdicts == 3u && a->decals_inside && b->decals_inside) return S3_APART;   /* a decal may reach past its item's box */
    if (!best) best = s3_plane_side(g, a, b, v);
    if (!best) best = -s3_plane_side(g, b, a, v);
    return best;
}

/* An item's centroid depth at a turn's cosine and sine, nearer the camera greater; a macro: an inline costs s3_sort 8 B. */
#define SCENE_DEPTH_AT(scene, item, cosine, sine) \
    ((((item)->cy * (cosine) - (item)->cx * (sine)) >> 15) * (scene)->cp + (item)->cz * (scene)->sp)
/* The world direction toward the camera at a turn's cosine and sine, Q15, as an initialiser. */
#define SCENE_TOWARD_CAMERA(scene, cosine, sine) { -(((sine) * (scene)->cp) >> 15), ((cosine) * (scene)->cp) >> 15, (scene)->sp }

/* Whether item `a` draws before `b` by depth: the farther first, a tie by document order (never the last update's). */
static bool s3_farther(const s3_t *g, uint16_t a, uint16_t b)
{
    int32_t da = g->item[a].depth, db = g->item[b].depth;
    return da < db || (da == db && a < b);
}

/* s3_farther() as one number: `a` is farther than `b` when its key is smaller. */
static int64_t s3_depth_key(const s3_t *scene, uint16_t item) { return (int64_t) scene->item[item].depth * 65536 + item; }

/* The pixels item `k` and its decals may cover, as a box. */
/* @cost O(kids x pts) per item; kids <= 64, pts <= 32 */
static S3_ONCE lv_area_t s3_screen_box(const s3_t *g, uint16_t k)
{
    lv_area_t a = { 0, 0, -1, -1 };
    for (uint16_t d = k; d <= k + g->item[k].kids; d++) {
        const s3_item_t *it = &g->item[d];
        if (it->kind == S3_BILL) {
            const s3_bill_t *b = &g->bill[it->bill];
            const s3_pt_t *c = &g->sv[it->v0];
            s3_grow(&a, &(s3_pt_t) { (int16_t) (c->x - b->w / 2), (int16_t) (c->y - b->h / 2) });
            s3_grow(&a, &(s3_pt_t) { (int16_t) (c->x + b->w / 2), (int16_t) (c->y + b->h / 2) });
            continue;
        }
        for (uint16_t i = it->v0; i < it->v0 + it->nv; i++) s3_grow(&a, &g->sv[i]);
    }
    return a;
}

/* Whether two boxes share a pixel. */
static inline bool s3_boxes_meet(const lv_area_t *first, const lv_area_t *second)
{
    return LV_MAX(first->x1, second->x1) <= LV_MIN(first->x2, second->x2)
           && LV_MAX(first->y1, second->y1) <= LV_MIN(first->y2, second->y2);
}

/* Top-level item `k`'s screen box, as s3_sort noted it. */
static lv_area_t s3_screen_of(const s3_t *g, uint16_t k)
{
    const s3_item_t *it = &g->item[k];
    return (lv_area_t) { it->screen_lo.x, it->screen_lo.y, it->screen_hi.x, it->screen_hi.y };
}

/* For each of run `a`'s `n` solids, faces and boxes, the ones that must draw before it, and the ones it must draw before
 * (`after`): of two whose pixels may overlap, the one a separating plane puts on the viewer's side, else the nearer
 * centroid, draws last. */
/* @cost O(run^2 x pts) per run; run <= 32 (S3_RUN), pts <= 32; bounded: s3_sep per overlapping pair */
static S3_ONCE void s3_constraints(const s3_t *g, uint16_t a, uint16_t n, const int32_t v[3], const int64_t *key,
                                   uint32_t *before, uint32_t *after)
{
    lv_area_t box[S3_RUN];
    for (uint16_t i = 0; i < n; i++) box[i] = s3_screen_of(g, g->ord[a + i]);
    for (uint16_t i = 0; i < n; i++)
        for (uint16_t j = (uint16_t) (i + 1); j < n; j++) {
            if (!s3_boxes_meet(&box[i], &box[j])) continue;
            const s3_item_t *p = &g->item[g->ord[a + i]], *q = &g->item[g->ord[a + j]];
            int r = s3_sep(g, p, q, v);
            if (r == S3_APART) continue;
            if (!r) r = key[i] < key[j] ? 1 : -1;   /* no plane between them: the farther centroid first */
            if (r > 0) {
                before[j] |= 1u << i;
                after[i] |= 1u << j;
            } else {
                before[i] |= 1u << j;
                after[j] |= 1u << i;
            }
        }
}

/* Run [a, b) of `ord` back to front, as s3_constraints() orders it: each pick the farthest (smallest `key`) whose `before`
 * are all placed, in a cycle the farthest left. Ranks by key make each pick a bit scan, not a pass over the run. */
/* @cost O(run^2) per run; run <= 32 (S3_RUN); bounded: the constraints' pairs, then one insertion sort of the keys */
static void s3_order_run(s3_t *g, uint16_t a, uint16_t b, const int32_t v[3])
{
    uint16_t n = (uint16_t) (b - a), out[S3_RUN];
    uint32_t before[S3_RUN] = { 0 }, after[S3_RUN] = { 0 }, placed = 0, ready = 0;   /* ready: by rank */
    int64_t key[S3_RUN] = { 0 };
    uint8_t by_rank[S3_RUN], rank[S3_RUN];
    for (uint16_t slot = 0; slot < n; slot++) {
        key[slot] = s3_depth_key(g, g->ord[a + slot]);
        uint16_t at = slot;   /* a window is near depth order already: the insertion moves few */
        for (; at > 0 && key[by_rank[at - 1]] > key[slot]; at--) by_rank[at] = by_rank[at - 1];
        by_rank[at] = (uint8_t) slot;
    }
    for (uint16_t at = 0; at < n; at++) rank[by_rank[at]] = (uint8_t) at;
    s3_constraints(g, a, n, v, key, before, after);
    for (uint16_t slot = 0; slot < n; slot++)
        if (!before[slot]) ready |= 1u << rank[slot];
    uint32_t left = n >= 32 ? ~0u : (1u << n) - 1;   /* unplaced, by rank */
    for (uint16_t k = 0; k < n; k++) {
        int pick = by_rank[__builtin_ctz(ready ? ready : left)];
        placed |= 1u << pick;
        left &= ~(1u << rank[pick]);
        ready &= ~(1u << rank[pick]);
        for (uint32_t later = after[pick] & ~placed; later; later &= later - 1) {
            int slot = __builtin_ctz(later);
            before[slot] &= ~(1u << pick);
            if (!before[slot]) ready |= 1u << rank[slot];
        }
        out[k] = g->ord[a + pick];
    }
    memcpy(&g->ord[a], out, n * sizeof *out);
}

/* Run [a, b) of `ord` by depth alone (s3_farther(): every pair has an order, so any sort gives this one), merged
 * bottom up: a turn reshuffles a long run far more than an insertion sort's near-sorted case allows. */
/* @cost O(run x log run) per run; run <= items <= 4096; bounded: the merge width doubles, so log run passes of one sweep each */
static void s3_depth_sort(s3_t *g, uint16_t a, uint16_t b)
{
    uint16_t n = (uint16_t) (b - a), *src = &g->ord[a], *tmp = g->sort_tmp;
    uint16_t *from = src, *to = tmp;
    for (uint32_t width = 1; width < n; width *= 2) {
        for (uint32_t lo = 0; lo < n; lo += 2 * width) {
            uint32_t mid = LV_MIN(lo + width, n), hi = LV_MIN(lo + 2 * width, n), i = lo, j = mid, k = lo;
            while (i < mid && j < hi) to[k++] = s3_farther(g, from[j], from[i]) ? from[j++] : from[i++];
            while (i < mid) to[k++] = from[i++];
            while (j < hi) to[k++] = from[j++];
        }
        uint16_t *swap = from; from = to; to = swap;
    }
    if (from != src) memcpy(src, from, n * sizeof *src);
}

/* Whether an item takes part in the sort: a solid, a face or a box; lines and shadows keep document order. */
static bool s3_sorted(const s3_item_t *it) { return it->kind == S3_SOLID || it->kind == S3_FACE || it->kind == S3_BILL; }

/* How deep item `k` reaches along the view `v` (Q15): its world box's extent toward the camera, in `depth`'s units. */
static int64_t s3_reach(const s3_t *g, uint16_t k, const int32_t v[3])
{
    const s3_item_t *it = &g->item[k];
    int64_t reach = 0;
    for (int axis = 0; axis < 3; axis++) reach += (int64_t) LV_ABS(v[axis]) * (it->hi[axis] - it->lo[axis]);
    return reach;
}

/* Of run [a, b), sorted by depth, the up to S3_DEEP items reaching deeper than a stride of the run spans, deepest
 * first, moved out of it into `deep`: a window holds only items near in centroid depth, and one of these overlaps
 * items whole windows away (an 8 m wall face and a slab beside its foot). The run left closes up; how many. */
/* @cost O(run x S3_DEEP) per long run; bounded: an insertion into a list of at most S3_DEEP */
static S3_ONCE uint16_t s3_take_deep(s3_t *g, uint16_t a, uint16_t b, const int32_t v[3], uint16_t *deep)
{
    int64_t span = ((int64_t) g->item[g->ord[b - 1]].depth - g->item[g->ord[a]].depth) * S3_STRIDE / (b - a);
    int64_t reach[S3_DEEP];
    uint16_t count = 0;
    for (uint16_t position = a; position < b; position++) {
        int64_t own = s3_reach(g, g->ord[position], v);
        if (own <= span || (count == S3_DEEP && own <= reach[S3_DEEP - 1])) continue;
        uint16_t slot = count < S3_DEEP ? count++ : S3_DEEP - 1;
        while (slot > 0 && reach[slot - 1] < own) { reach[slot] = reach[slot - 1]; deep[slot] = deep[slot - 1]; slot--; }
        reach[slot] = own;
        deep[slot] = g->ord[position];
    }
    uint16_t kept = a;
    for (uint16_t position = a; position < b; position++) {
        bool taken = false;
        for (uint16_t index = 0; index < count && !taken; index++) taken = deep[index] == g->ord[position];
        if (!taken) g->ord[kept++] = g->ord[position];
    }
    return count;
}

/* Whether `it` (screen box `here`) must follow one of `moving`'s `count` items; `meeting`: one whose pixels it may share. */
/* @cost O(S3_RUN x pts^2) per call; S3_RUN movers; bounded: s3_sep per mover, and s3_faces_apart (pts <= 16,
 * kids <= 64) only when meeting */
static bool s3_follows_one(const s3_t *g, const uint16_t *moving, uint16_t count, const s3_item_t *it, lv_area_t here,
                           const int32_t v[3], bool meeting)
{
    for (uint16_t index = 0; index < count; index++) {
        const s3_item_t *mover = &g->item[g->ord[moving[index]]];
        lv_area_t box = s3_screen_of(g, g->ord[moving[index]]);
        if (line_area_clip(&box, &here) && s3_sep(g, mover, it, v) == 1 && !(meeting && s3_faces_apart(g, mover, it))) return true;
    }
    return false;
}

/* Item `k` into run [a, b) of `ord` (which grows by one) right after the last item a plane says it must follow; the
 * items it must precede that stand earlier move after it, with every item between that must follow one of them, in
 * order: unless one of those must precede `k`, or more than S3_RUN would move. Whether it was placed. Windows order
 * near items only, so a long wall's predecessors and successors (frames far along it) can stand in either order. */
/* @cost O(run x S3_RUN x pts^2) per item; run <= 4096, pts <= 16; bounded: s3_sep where screen boxes overlap, and
 * s3_faces_apart only for an item that must precede `k` */
static S3_ONCE bool s3_lift_deep(s3_t *g, uint16_t a, uint16_t b, uint16_t k, uint16_t slot, const int32_t v[3])
{
    const lv_area_t own = s3_screen_of(g, k);
    uint16_t moving[S3_RUN], moved[S3_RUN], count = 0;
    for (uint16_t position = a; position < slot; position++) {
        const s3_item_t *it = &g->item[g->ord[position]];
        lv_area_t here = s3_screen_of(g, g->ord[position]), overlap = own;
        int toward = line_area_clip(&overlap, &here) ? s3_sep(g, it, &g->item[k], v) : 0;
        bool follows = toward == -1 || s3_follows_one(g, moving, count, it, here, v, false);   /* `k` must precede it */
        if (!follows) continue;
        /* It must also precede `k`: a cycle, unless it follows only faces no view ray meets with it (a lid on a roof
         * slope and the gable under the roof's end, ordered by a plane between their boxes). Then it stays. */
        if (toward == 1 && !s3_follows_one(g, moving, count, it, here, v, true)) continue;
        if (toward == 1 || count == S3_RUN) return false;   /* or too many move */
        moving[count++] = position;
    }
    for (uint16_t index = 0; index < count; index++) moved[index] = g->ord[moving[index]];
    memmove(&g->ord[slot + 1], &g->ord[slot], (size_t) (b - slot) * sizeof g->ord[0]);
    uint16_t write = a;
    for (uint16_t position = a, next = 0; position < slot; position++) {
        if (next < count && moving[next] == position) { next++; continue; }
        g->ord[write++] = g->ord[position];
    }
    g->ord[write++] = k;
    memcpy(&g->ord[write], moved, count * sizeof moved[0]);
    return true;
}

/* Item `k` into run [a, b) of `ord` (which grows by one): by s3_lift_deep if it can, else where it breaks the least of
 * the orders a separating plane gives it against the items its screen box overlaps, each weighed by that overlap's
 * area; the farthest such place. */
/* @cost O(run x pts) per item; run <= 4096, pts <= 32; bounded: one box test, and s3_sep where boxes overlap */
static S3_ONCE void s3_place_deep(s3_t *g, uint16_t a, uint16_t b, uint16_t k, const int32_t v[3])
{
    const lv_area_t own = s3_screen_of(g, k);
    int64_t broken = 0, fewest = 0;
    uint16_t at = a, after_last = a;   /* just after the last item it must follow */
    for (uint16_t position = a; position < b; position++) {
        lv_area_t overlap = own, other = s3_screen_of(g, g->ord[position]);
        if (!line_area_clip(&overlap, &other)) continue;
        int r = s3_sep(g, &g->item[g->ord[position]], &g->item[k], v);
        if (r != 1 && r != -1) continue;   /* no plane says: the windows' order stands */
        if (r == 1) after_last = (uint16_t) (position + 1);
        int64_t weight = (int64_t) lv_area_get_width(&overlap) * lv_area_get_height(&overlap);
        broken += r == 1 ? -weight : weight;   /* past an item it must follow, less broken; past one it must precede, more */
        if (broken < fewest) { fewest = broken; at = (uint16_t) (position + 1); }
    }
    if (s3_lift_deep(g, a, b, k, after_last, v)) return;
    memmove(&g->ord[at + 1], &g->ord[at], (size_t) (b - at) * sizeof g->ord[0]);
    g->ord[at] = k;
}

/* A run longer than S3_RUN, back to front by depth, then each window of S3_RUN solids, S3_STRIDE apart, by its
 * separating planes: two solids near in depth share a window, and a far pair rarely overlaps on screen. */
/* @cost O(run x (log run + S3_RUN + S3_DEEP)) per run; run <= 4096; bounded: at most S3_DEEP items are placed against
 * all of it */
static void s3_order_long_run(s3_t *g, uint16_t a, uint16_t b, const int32_t v[3])
{
    s3_depth_sort(g, a, b);
    uint16_t deep[S3_DEEP], deep_count = s3_take_deep(g, a, b, v, deep), end = (uint16_t) (b - deep_count);
    for (uint16_t w = a; w + 1 < end; w = (uint16_t) (w + S3_STRIDE)) {
        s3_order_run(g, w, (uint16_t) LV_MIN(end, w + S3_RUN), v);
        if (w + S3_RUN >= end) break;
    }
    for (uint16_t taken = deep_count; taken-- > 0;) {   /* the farthest centroid first, as the windows went */
        uint16_t farthest = 0;
        for (uint16_t index = 1; index <= taken; index++)
            if (s3_farther(g, deep[index], deep[farthest])) farthest = index;
        s3_place_deep(g, a, end++, deep[farthest], v);
        deep[farthest] = deep[taken];
    }
}

/* Each run of consecutive top-level solids, faces and boxes, back to front: by separating planes, then centroid depth. */
/* @cost O(items^2 + items x (run + S3_DEEP + kids x pts)) per update; items <= 4096, run <= 32 (S3_RUN); bounded: the
 * insertion sort is near-linear on the last update's order, a longer run is ordered in windows of S3_RUN, S3_STRIDE
 * apart, and at most S3_DEEP of its items are placed against all of it */
static S3_ONCE void s3_sort(s3_t *g, int32_t cs, int32_t sn)
{
    for (uint16_t o = 0; o < g->n_ord; o++) {   /* only top-level items are ordered */
        s3_item_t *it = &g->item[g->ord[o]];
        it->depth = SCENE_DEPTH_AT(g, it, cs, sn);
        lv_area_t screen = s3_screen_box(g, g->ord[o]);   /* within int16: projected points are clamped to it */
        it->screen_lo = (s3_pt_t) { (int16_t) screen.x1, (int16_t) screen.y1 };
        it->screen_hi = (s3_pt_t) { (int16_t) screen.x2, (int16_t) screen.y2 };
    }
    int32_t toward[3] = SCENE_TOWARD_CAMERA(g, cs, sn);
    for (uint16_t a = 0; a < g->n_ord;) {
        uint16_t b = a;
        while (b < g->n_ord && s3_sorted(&g->item[g->ord[b]])) b++;
        if (b - a > 1 && b - a <= S3_RUN) s3_order_run(g, a, b, toward);
        else if (b - a > S3_RUN) s3_order_long_run(g, a, b, toward);
        a = b > a ? b : (uint16_t) (a + 1);
    }
}


/* A leaf's parts, in `ord` from `at`, farther centroid first (a leaf holds more than one only where no plane parts them). */
/* @cost O(leaf^2) per leaf; leaf: the parts no plane parts, a handful */
static void s3_bsp_leaf(s3_t *g, uint16_t at, uint16_t n, int32_t cs, int32_t sn)
{
    for (uint16_t position = at; position < at + n; position++)
        g->item[g->ord[position]].depth = SCENE_DEPTH_AT(g, &g->item[g->ord[position]], cs, sn);
    for (uint16_t i = (uint16_t) (at + 1); i < at + n; i++)
        for (uint16_t j = i; j > at && s3_farther(g, g->ord[j], g->ord[j - 1]); j--) {
            uint16_t t = g->ord[j]; g->ord[j] = g->ord[j - 1]; g->ord[j - 1] = t;
        }
}

/* The tree from `root` into `ord` back to front: each node's far side, then its plane, then its near side. */
/* @cost O(nodes + parts) per walk; bounded: each node once, its stack S3_BSP_DEPTH deep */
static void s3_bsp_walk(s3_t *g, const s3_bsp_t *b, uint16_t root, const int32_t v[3], int32_t cs, int32_t sn)
{
    struct { uint16_t node; uint8_t stage; } stack[S3_BSP_DEPTH + 2];
    int top = 0;
    stack[0].node = root;
    stack[0].stage = 0;
    while (top >= 0) {
        const s3_node_t *node = &b->node[stack[top].node];
        bool near_front = (int64_t) node->n[0] * v[0] + (int64_t) node->n[1] * v[1] + (int64_t) node->n[2] * v[2] >= 0;
        uint16_t far = near_front ? node->back : node->front, near = near_front ? node->front : node->back;
        if (stack[top].stage == 0) {
            stack[top].stage = 1;
            if (far != S3_NONE) stack[++top] = (typeof(stack[0])) { far, 0 };
            continue;
        }
        if (stack[top].stage == 1) {
            stack[top].stage = 2;
            uint16_t at = g->n_ord;
            for (uint16_t i = 0; i < node->on_n; i++) g->ord[g->n_ord++] = b->on[node->on0 + i];
            if (!node->n[0] && !node->n[1] && !node->n[2] && node->on_n > 1) s3_bsp_leaf(g, at, node->on_n, cs, sn);
            if (near != S3_NONE) stack[++top] = (typeof(stack[0])) { near, 0 };
            continue;
        }
        top--;
    }
}

/* S3_BSP: `ord` from the scene's trees, back to front as the camera looks; items outside a run where they stand. */
/* @cost O(nodes + parts) per update; nodes, parts <= 4096; bounded: each tree walked once, each node once */
static S3_ONCE void s3_bsp_order(s3_t *g, int32_t cs, int32_t sn)
{
    int32_t toward[3] = SCENE_TOWARD_CAMERA(g, cs, sn);
    const s3_bsp_t *b = g->bsp;
    g->n_ord = 0;
    for (uint16_t i = 0; i < b->n_seg; i++) {
        if (b->seg[i] >= 0) g->ord[g->n_ord++] = (uint16_t) b->seg[i];
        else s3_bsp_walk(g, b, (uint16_t) (-b->seg[i] - 1), toward, cs, sn);
    }
}

/* `ord` back to front at turn (cs, sn): by the scene's trees, or sorted. */
/* @cost O(items^2) per update; as s3_sort, or O(nodes + parts) as s3_bsp_order; bounded: s3_sort's windows */
static void s3_order(s3_t *g, int32_t cs, int32_t sn)
{
    if (S3_TREE(g)) s3_bsp_order(g, cs, sn);
    else s3_sort(g, cs, sn);
}
#ifndef LUMILANG_LVGL_MOCK
/* One face's edges: noted as drawn last by sequence `seq`, or, when `read`, the ones a later polygon drew last snapped. */
/* @cost O(pts) per face; pts <= 32; bounded: edge_slot is a hash probe */
static void s3_snap_face(const s3_t *g, s3_face_t *f, shared_edges_t *t, uint16_t *slot, uint32_t *used, uint16_t seq,
                         bool read)
{
    for (uint8_t i = 0; i < f->n; i++, (*used)++) {
        if (read) {
            if (slot[*used] != EDGE_NONE && t->e[slot[*used]].last > seq) f->snap |= 1u << i;
            continue;
        }
        const s3_pt_t *a = &g->sv[g->idx[f->i0 + i]], *b = &g->sv[g->idx[f->i0 + (i + 1) % f->n]];
        uint16_t e = edge_slot_of(t, a->x, a->y, b->x, b->y);   /* a projected point is an int16 already */
        if (e != EDGE_NONE) t->e[e].last = seq;
        slot[*used] = e;
    }
}

/* Every drawn polygon in draw order (ord's items, each item's faces then its decals'), noted or read. */
/* @cost O(faces x pts) per walk; faces <= 4096, pts <= 32; bounded: each face once */
static void s3_snap_walk(s3_t *g, shared_edges_t *t, uint16_t *slot, bool read)
{
    uint16_t seq = 0;
    uint32_t used = 0;
    for (uint16_t o = 0; o < g->n_ord; o++) {
        uint16_t top = g->ord[o];
        for (uint16_t k = top; k <= top + g->item[top].kids; k++) {
            const s3_item_t *it = &g->item[k];
            if (it->kind == S3_LINE || it->kind == S3_BILL || it->hidden) continue;
            for (uint8_t fi = 0; fi < it->nf; fi++) {
                s3_face_t *f = &g->face[it->f0 + fi];
                if (s3_filled(f)) s3_snap_face(g, f, t, slot, &used, seq++, read);
            }
        }
    }
}

/* One edge of a drawn solid face along a world axis: the line it lies on (`axis`, the other two coordinates), its
 * span along it, and its face's plane (`normal` axis, `plane` there) and item. */
typedef struct { int16_t across, along, from, to, plane; uint16_t face, item; uint8_t axis, edge, normal; } s3_line_edge_t;

static int s3_line_order(const void *a, const void *b)
{
    const s3_line_edge_t *p = a, *q = b;
    if (p->axis != q->axis) return p->axis - q->axis;
    if (p->across != q->across) return p->across - q->across;
    if (p->along != q->along) return p->along - q->along;
    return p->from - q->from;
}

/* Whether other items' edges in [first, last), in `e`'s face's plane, cover all of `e`'s span. */
/* @cost O(line^2) per edge; bounded: the edges of one line, each extending the reach once */
static bool s3_line_covered(const s3_line_edge_t *list, uint32_t first, uint32_t last, const s3_line_edge_t *e)
{
    int32_t reach = e->from;
    for (bool grew = true; grew && reach < e->to - S3_TOUCH;) {
        grew = false;
        for (uint32_t i = first; i < last; i++)
            if (list[i].item != e->item && list[i].normal == e->normal && LV_ABS(list[i].plane - e->plane) <= S3_TOUCH &&
                list[i].from <= reach + S3_TOUCH && list[i].to > reach) {
                reach = list[i].to;
                grew = true;
            }
    }
    return reach >= e->to - S3_TOUCH;
}

/* The end of the line `first` starts in the sorted `list`: the same axis, its two other coordinates within a touch. */
/* @cost O(line) per line; bounded: lines are short */
static uint32_t s3_line_end(const s3_line_edge_t *list, uint32_t first, uint32_t count)
{
    uint32_t last = first + 1;
    while (last < count && list[last].axis == list[first].axis && LV_ABS(list[last].across - list[first].across) <= S3_TOUCH
           && LV_ABS(list[last].along - list[first].along) <= S3_TOUCH)
        last++;
    return last;
}

/* Face `fi` of solid `k`'s axis-aligned edges into `out` (four at most), how many; an open or covered face gives none. */
/* @cost O(1) per face; bounded: four edges */
static uint32_t s3_face_line_edges(const s3_t *g, uint16_t k, uint8_t fi, s3_line_edge_t *out)
{
    const s3_item_t *it = &g->item[k];
    const s3_face_t *f = &g->face[it->f0 + fi];
    if ((f->flags & (S3F_OPEN | S3F_UNDER)) || f->n != 4) return 0;
    const int16_t *corner = g->wv[g->idx[f->i0]], *opposite = g->wv[g->idx[f->i0 + 2]];
    uint8_t normal = corner[0] == opposite[0] ? 0 : corner[1] == opposite[1] ? 1 : 2;   /* the axis it is flat on */
    uint32_t count = 0;
    for (uint8_t i = 0; i < 4; i++) {
        const int16_t *a = g->wv[g->idx[f->i0 + i]], *b = g->wv[g->idx[f->i0 + (i + 1) % 4]];
        int axis = a[0] != b[0] ? 0 : a[1] != b[1] ? 1 : 2;
        if (a[(axis + 1) % 3] != b[(axis + 1) % 3] || a[(axis + 2) % 3] != b[(axis + 2) % 3]) continue;
        out[count++] = (s3_line_edge_t) { a[(axis + 1) % 3], a[(axis + 2) % 3], LV_MIN(a[axis], b[axis]), LV_MAX(a[axis], b[axis]),
                                          corner[normal], (uint16_t) (it->f0 + fi), k, (uint8_t) axis, i, normal };
    }
    return count;
}

/* At the build, the seam rule where solids meet in a T: an edge of a solid's face that other faces' edges on its world line cover
 * between them, faces of other solids in its face's plane (boxes in a row on a long one), is filled hard, whichever
 * draws first. Corners round to whole pixels each on its own, so without it the line between them cracks; a hard edge
 * reaches at most a pixel past its line, onto a face in the same plane. */
/* @cost O(edges log edges + edges x line^2) per build; edges <= 4 x 4096 solid faces; bounded: lines are short */
static void s3_tee_edges(s3_t *g)
{
    uint32_t n = 0, count = 0;
    for (uint16_t k = 0; k < g->n_item; k++)
        if (g->item[k].kind == S3_SOLID) n += 4u * g->item[k].nf;
    s3_line_edge_t *list = n ? malloc(n * sizeof *list) : NULL;
    if (!list) return;
    for (uint16_t k = 0; k < g->n_item; k++) {
        const s3_item_t *it = &g->item[k];
        for (uint8_t fi = 0; it->kind == S3_SOLID && !it->hidden && !it->dyn_hidden && fi < it->nf; fi++)
            count += s3_face_line_edges(g, k, fi, &list[count]);
    }
    qsort(list, count, sizeof *list, s3_line_order);
    for (uint32_t first = 0, last; first < count; first = last) {
        last = s3_line_end(list, first, count);
        for (uint32_t i = first; last - first >= 2 && i < last; i++)
            if (s3_line_covered(list, first, last, &list[i])) g->face[list[i].face].tee |= (uint8_t) (1u << list[i].edge);
    }
    free(list);
}

/* UI-93's seam rule over the scene's polygons in draw order: an edge a later polygon shares is filled hard. */
/* @cost O(faces x pts) per update; faces <= 4096, pts <= 32; bounded: two walks, edge_slot a hash probe */
static void s3_snaps(s3_t *g)
{
    uint32_t n = 0;
    for (uint16_t f = 0; f < g->n_face; f++) {
        g->face[f].snap = 0;
        if (s3_filled(&g->face[f])) n += g->face[f].n;
    }
    shared_edges_t t;
    uint16_t *slot;
    if (!shared_edges_new(&t, &slot, n)) return;
    s3_snap_walk(g, &t, slot, false);
    s3_snap_walk(g, &t, slot, true);
    free(slot);
    free(t.e);
    for (uint16_t f = 0; f < g->n_face; f++) g->face[f].snap |= g->face[f].tee;
}

/* Item `k`'s next decal after `d` on its face `fi` (-1: on none of them), 0 past the last: paint and press walk alike. */
/* @cost O(kids) per call; kids <= 64 */
static uint16_t s3_next_kid(const s3_t *g, uint16_t k, uint16_t d, int fi)
{
    const s3_item_t *it = &g->item[k];
    for (d = (uint16_t) (d == k ? k + 1 : d + 1 + g->item[d].kids); d <= k + it->kids; d += (uint16_t) (1 + g->item[d].kids)) {
        int on = g->item[d].on;
        if (on == fi || (fi < 0 && (on < 0 || on >= it->nf))) return d;
    }
    return 0;
}

/* Every face s3_draw() fills of item `k` and its decals, in draw order, appended to `out` from `n`; the new count. */
/* @cost O(kids x faces) per item; kids <= 64, faces <= 18; bounded: s3_next_kid walks this item's own decals */
static uint32_t s3_draw_faces(const s3_t *g, uint16_t k, uint32_t *out, uint32_t n)
{
    const s3_item_t *it = &g->item[k];
    if (it->hidden || it->drawn.x2 < it->drawn.x1 || it->kind == S3_LINE) return n;
    for (uint8_t fi = 0; it->kind != S3_BILL && fi < it->nf; fi++) {
        if (s3_filled(&g->face[it->f0 + fi])) out[n++] = it->f0 + fi;
        for (uint16_t d = s3_next_kid(g, k, k, fi); d; d = s3_next_kid(g, k, d, fi)) n = s3_draw_faces(g, d, out, n);
    }
    for (uint16_t d = s3_next_kid(g, k, k, -1); d; d = s3_next_kid(g, k, d, -1)) n = s3_draw_faces(g, d, out, n);
    return n;
}

/* Whether face `f` turns one way at every corner on the glass. */
/* @cost O(pts) per face; pts <= 32 */
static bool s3_convex(const s3_t *g, const s3_face_t *f)
{
    int32_t turn = 0;
    for (uint8_t i = 0; i < f->n; i++) {
        const s3_pt_t *a = &g->sv[g->idx[f->i0 + i]], *b = &g->sv[g->idx[f->i0 + (i + 1) % f->n]], *c = &g->sv[g->idx[f->i0 + (i + 2) % f->n]];
        int32_t cross = (int32_t) (b->x - a->x) * (c->y - b->y) - (int32_t) (b->y - a->y) * (c->x - b->x);
        if (cross && turn && (cross > 0) != (turn > 0)) return false;
        if (cross) turn = cross;
    }
    return true;
}

/* Whether bits [a, b] of a coverage row are all set. */
/* @cost O(w/32) per row; w <= 800 px */
static bool s3_row_full(const uint32_t *row, int32_t a, int32_t b)
{
    for (int32_t x = a; x <= b;) {
        uint32_t word = row[x >> 5], from = (uint32_t) x & 31u, to = (uint32_t) LV_MIN(31, b - (x & ~31));
        uint32_t mask = (to == 31 ? ~0u : ((1u << (to + 1)) - 1)) & ~((1u << from) - 1);
        if ((word & mask) != mask) return false;
        x = (x & ~31) + 32;
    }
    return true;
}

/* Bits [a, b) of a coverage row set. */
/* @cost O(w/32) per row; w <= 800 px */
static void s3_row_mark(uint32_t *row, int32_t a, int32_t b)
{
    for (int32_t x = a; x < b;) {
        uint32_t from = (uint32_t) x & 31u, to = (uint32_t) LV_MIN(31, b - 1 - (x & ~31));
        row[x >> 5] |= (to == 31 ? ~0u : ((1u << (to + 1)) - 1)) & ~((1u << from) - 1);
        x = (x & ~31) + 32;
    }
}

#define S3_OCCLUDE_ROWS 2   /* a face this few rows high is drawn whole and covers nothing: testing it costs what drawing does */
static uint32_t *s_s3_cover, *s_s3_order;   /* s3_occlude's scratch: a bit a pixel, the faces in draw order */
static int32_t *s_s3_span;                    /* a face's least and greatest x at each row boundary, 1/256 px */
static size_t s_s3_cover_cap, s_s3_order_cap, s_s3_span_cap;

/* `*buf` holds at least `n` items of `size`, else false. */
static bool s3_scratch(void **buf, size_t *cap, size_t n, size_t size)
{
    if (n <= *cap) return true;
    void *p = lumilang_realloc(*buf, n * size);
    if (!p) return false;
    *buf = p;
    *cap = n;
    return true;
}

/* A face's rows for s3_occlude: the cells each touches [touch_lo, touch_hi) and fills whole [full_lo, full_hi). */
typedef struct { int32_t *touch_lo, *touch_hi, *full_lo, *full_hi; int32_t ymin, ymax, area; } s3_rows_t;

/* Face `f`'s rows on the glass and its doubled signed area (y grows down: > 0 turns clockwise); false when one of its
 * corners is a cut (between whole pixels), it is flat, too few rows to be worth it or far off the glass. */
/* @cost O(pts) per face; pts <= 32 */
static bool s3_rows_span(const s3_t *g, const s3_face_t *f, int32_t h, s3_rows_t *r)
{
    r->ymin = INT32_MAX;
    r->ymax = INT32_MIN;
    r->area = 0;
    for (uint8_t i = 0; i < f->n; i++) {
        uint16_t v = g->idx[f->i0 + i], u = g->idx[f->i0 + (i + 1) % f->n];
        if (S3_TREE(g) && g->bsp->n_cut && (g->bsp->is_cut[v >> 5] >> (v & 31) & 1u)) return false;
        r->ymin = LV_MIN(r->ymin, g->sv[v].y);
        r->ymax = LV_MAX(r->ymax, g->sv[v].y);
        r->area += (int32_t) g->sv[v].x * g->sv[u].y - (int32_t) g->sv[u].x * g->sv[v].y;
    }
    int32_t rows = r->ymax - r->ymin;
    return r->area && rows > S3_OCCLUDE_ROWS && rows <= 4 * h
           && s3_scratch((void **) &s_s3_span, &s_s3_span_cap, 4u * (uint32_t) rows, sizeof *s_s3_span);
}

/* One edge's share of each row it spans: the cells it touches, and where it bounds the cells filled whole (a hard
 * edge, UI-93's seam rule, fills its own cells whole). x within a 1/256 px of the rasteriser's, so a pixel either way. */
/* @cost O(rows) per edge; rows <= h */
static void s3_rows_edge(s3_rows_t *r, const s3_pt_t *a, const s3_pt_t *c, bool hard)
{
    const s3_pt_t *top = a->y < c->y ? a : c, *bottom = a->y < c->y ? c : a;
    bool right = (c->y > a->y) == (r->area > 0);
    int32_t dy = bottom->y - top->y, dx = (bottom->x - top->x) * RAST_PX;
    int32_t step = dx >= 0 ? dx / dy : -((-dx + dy - 1) / dy), rest = dx - step * dy, err = 0, xt = top->x * RAST_PX;
    for (int32_t y = top->y; y < bottom->y; y++) {
        int32_t xb = xt + step, row = y - r->ymin;
        err += rest;
        if (err >= dy) { xb++; err -= dy; }
        int32_t lo = LV_MIN(xt, xb), hi = LV_MAX(xt, xb);
        r->touch_lo[row] = LV_MIN(r->touch_lo[row], (lo - 1) >> RAST_FX);
        r->touch_hi[row] = LV_MAX(r->touch_hi[row], (hi + RAST_PX) >> RAST_FX);
        if (right) r->full_hi[row] = LV_MIN(r->full_hi[row], hard ? (hi + RAST_PX - 2) >> RAST_FX : (lo - 1) >> RAST_FX);
        else r->full_lo[row] = LV_MAX(r->full_lo[row], hard ? (lo + 1) >> RAST_FX : (hi + RAST_PX) >> RAST_FX);
        xt = xb;
    }
}

/* Face `f`'s rows with a cell `cover` lacks, the first and last into show0/show1; none: show1 < show0. */
/* @cost O(rows x w/32) per face; rows <= h, w <= 800 */
static void s3_rows_shown(const s3_rows_t *r, s3_face_t *f, const uint32_t *cover, int32_t stride, int32_t w, int32_t h)
{
    int32_t first = INT32_MAX, last = INT32_MIN;
    for (int32_t y = r->ymin; y < r->ymax; y++) {
        int32_t lo = r->touch_lo[y - r->ymin], hi = r->touch_hi[y - r->ymin];
        if (y >= 0 && y < h && lo >= 0 && hi <= w && lo < hi && s3_row_full(&cover[y * stride], lo, hi - 1)) continue;
        first = LV_MIN(first, y);
        last = LV_MAX(last, y);
    }
    f->show0 = (int16_t) (first == INT32_MAX ? 1 : first);
    f->show1 = (int16_t) (first == INT32_MAX ? 0 : last);
}

/* The cells a convex face fills whole, marked in `cover`. */
/* @cost O(rows x w/32) per face; rows <= h, w <= 800 */
static void s3_rows_cover(const s3_rows_t *r, uint32_t *cover, int32_t stride, int32_t w, int32_t h)
{
    for (int32_t y = LV_MAX(r->ymin, 0); y < LV_MIN(r->ymax, h); y++) {
        int32_t lo = LV_MAX(r->full_lo[y - r->ymin], 0), hi = LV_MIN(r->full_hi[y - r->ymin], w);
        if (r->full_lo[y - r->ymin] != INT32_MIN && r->full_hi[y - r->ymin] != INT32_MAX && lo < hi) s3_row_mark(&cover[y * stride], lo, hi);
    }
}

/* The rows of face `f` with a pixel no later face covers whole, into show0/show1; then, a convex face, the pixels it
 * fills whole marked covered: inside its soft edges, and up to and over each hard one, so a seam between two later
 * faces covers too. A face s3_rows_span() declines is drawn whole and covers nothing. */
/* @cost O(pts x rows + rows x w/32) per face; pts <= 32, rows <= h, w <= 800 */
static void s3_occlude_face(const s3_t *g, s3_face_t *f, uint32_t *cover, int32_t stride, int32_t w, int32_t h)
{
    s3_rows_t r;
    f->show0 = INT16_MIN;
    f->show1 = INT16_MAX;
    if (!s3_rows_span(g, f, h, &r)) return;
    int32_t rows = r.ymax - r.ymin;
    r.touch_lo = s_s3_span;
    r.touch_hi = r.touch_lo + rows;
    r.full_lo = r.touch_hi + rows;
    r.full_hi = r.full_lo + rows;
    for (int32_t row = 0; row < rows; row++) {
        r.touch_lo[row] = r.full_hi[row] = INT32_MAX;
        r.touch_hi[row] = r.full_lo[row] = INT32_MIN;
    }
    for (uint8_t i = 0; i < f->n; i++) {
        const s3_pt_t *a = &g->sv[g->idx[f->i0 + i]], *c = &g->sv[g->idx[f->i0 + (i + 1) % f->n]];
        if (a->y != c->y) s3_rows_edge(&r, a, c, (f->snap >> i) & 1u);   /* a level edge lies on a row boundary */
    }
    s3_rows_shown(&r, f, cover, stride, w, h);
    if (s3_convex(g, f)) s3_rows_cover(&r, cover, stride, w, h);
}

/* Each filled face's rows a later face's interior does not cover, from the last drawn back: a face no row of which
 * shows is not filled, and one is filled only over the rows that show. Every face is opaque, so no pixel changes. */
/* @cost O(faces x (pts x rows + rows x w/32)) per update; faces <= 4096, as s3_occlude_face */
static void s3_occlude(s3_t *g)
{
    if (!(lumilang_s3_structures & S3_OCCLUDE)) return;
    int32_t w = g->lay_w, h = g->lay_h, stride = (w + 31) / 32;
    if (w <= 0 || h <= 0 || !s3_scratch((void **) &s_s3_cover, &s_s3_cover_cap, (size_t) stride * h, sizeof *s_s3_cover)
        || !s3_scratch((void **) &s_s3_order, &s_s3_order_cap, g->n_face, sizeof *s_s3_order)) {
        for (uint16_t f = 0; f < g->n_face; f++) { g->face[f].show0 = INT16_MIN; g->face[f].show1 = INT16_MAX; }
        return;
    }
    memset(s_s3_cover, 0, (size_t) stride * h * sizeof *s_s3_cover);
    uint32_t n = 0;
    for (uint16_t o = 0; o < g->n_ord; o++) n = s3_draw_faces(g, g->ord[o], s_s3_order, n);
    while (n-- > 0) s3_occlude_face(g, &g->face[s_s3_order[n]], s_s3_cover, stride, w, h);
}
#else
static void s3_snaps(s3_t *g) { (void) g; }
static void s3_occlude(s3_t *g) { (void) g; }
#endif

/* The layout's scale and origin, 1/256 px. */
/* @cost O(items) per layout; items <= 4096; bounded: a lead's two ends */
static void s3_layout(s3_t *g)
{
    g->kx = (int32_t) lroundf(g->lay_w * g->scale[0] / 100.0f * S3_ONE);
    int32_t ky = (int32_t) lroundf(g->lay_h * g->scale[1] / 100.0f * S3_ONE);
    g->kd = (int32_t) (((int64_t) ky * g->sp) >> 15);
    g->kz = (int32_t) (((int64_t) ky * g->cp) >> 15);
    g->ox = (int32_t) lroundf(g->lay_w * g->at[0] / 100.0f * S3_ONE);
    g->oy = (int32_t) lroundf(g->lay_h * g->at[1] / 100.0f * S3_ONE);
    for (uint16_t k = 0; k < g->n_item; k++) {
        const s3_item_t *it = &g->item[k];
        for (uint16_t e = it->v0 + it->nv; it->lead && e < it->v0 + it->nv + 2; e++)
            g->sv[e] = (s3_pt_t) { (int16_t) ((g->lay_w * g->wv[e][0] + 50 * SCENE_LEAD_STEPS) / (100 * SCENE_LEAD_STEPS)),
                                   (int16_t) ((g->lay_h * g->wv[e][1] + 50 * SCENE_LEAD_STEPS) / (100 * SCENE_LEAD_STEPS)) };
    }
}

static lumiv_t s3_state(const s3_t *g) { return lumilang_live_state(g->doc, g->state); }

/* The bound points read again; whether one moved, and then the bounds, centres and normals that follow them. */
/* @cost O(dyn x instr + items x pts) per update; as s3_coord and s3_bounds; bounded: items re-bound only when a point moved */
static bool s3_read_points(s3_t *g, ctx_t *c)
{
    bool points = false;
    for (uint16_t d = 0; d < g->n_dyn; d++) {
        bool dyn = false;
        int16_t q = s3_q8(s3_coord(c, lumiv_at_scope(g->doc, g->dyn[d].node, g->scope), &dyn));
        points |= q != g->wv[g->dyn[d].v][g->dyn[d].axis];
        g->wv[g->dyn[d].v][g->dyn[d].axis] = q;
    }
    for (uint16_t k = g->n_item; points && k-- > 0;) {   /* kids before the box that holds them */
        s3_item_t *it = &g->item[k];
        if (!it->dyn_pts && !(it->kind == S3_BILL && it->kids)) continue;
        s3_bounds(g, k, it->dyn_pts);
        if (it->kind == S3_FACE && it->nf) s3_normal(g, &g->face[it->f0], NULL, false);
    }
    return points;
}

/* The bindings a moved key reaches read again, with the keys each read kept: the camera, bound points, `hidden` and
 * picked classes. Whether the scene moved (`*moved`: the camera or a point) or changed at all. */
/* @cost O(items x (cls + instr)) per update; items <= 4096; bounded: an item re-reads only when a key it read moved */
static S3_ONCE bool s3_read(s3_t *g, ctx_t *c, uint8_t keys, bool all, bool *moved)
{
    if (all || (g->cam_km & keys)) {
        s_tr_bits = 0;
        int32_t turn = s3_turn(g, c);
        g->cam_km = s_tr_bits;
        *moved |= turn != g->turn;
        g->turn = turn;
    }
    if (all || (g->view_km & keys)) {   /* a new pitch, scale, at or position: laid out once, not each turn */
        s_tr_bits = 0;
        if (s3_view(g, c)) {
            s3_layout(g);
            *moved = true;
        }
        g->view_km = s_tr_bits;
    }
    *moved |= s3_read_points(g, c);
    bool changed = *moved;
    for (uint16_t k = 0; k < g->n_item; k++) {
        s3_item_t *it = &g->item[k];
        if (!all && !(it->km & keys)) continue;
        lumiv_t node = lumiv_at_scope(g->doc, it->node, g->scope);
        s_tr_bits = 0;
        bool h = (all || it->dyn_hidden) ? truthy(c, lumiv_get(node, LUMIK_HIDDEN)) : it->hidden;
        changed |= h != it->hidden;
        it->hidden = h;
        if (all || it->dyn_class || it->dyn_size) {
            s3_paint(g, c, it);
            changed = true;
        }
        if (it->flow) changed |= s3_flow_tune(g, c, k, node);
        it->km = s_tr_bits;
    }
    return changed;
}

/* A lead's side: where its anchor projects against the camera's vertical axis; a change to publish. */
static void s3_side(s3_t *g, s3_item_t *it)
{
    it->left = ((int32_t) g->sv[it->v0 + it->nv - 1].x << S3_FX) < g->ox;
    g->pub_due |= !it->pub_ok || it->pub != it->left;
}

/* `box` joined to `reach`, clamped to int16 (a point off any glass is clamped there already, a margin may pass it). */
static void s3_reach_add(s3_box_t *reach, const lv_area_t *box)
{
    int32_t x1 = LV_MAX(box->x1, INT16_MIN), y1 = LV_MAX(box->y1, INT16_MIN);
    int32_t x2 = LV_MIN(box->x2, INT16_MAX), y2 = LV_MIN(box->y2, INT16_MAX);
    if (reach->x2 >= reach->x1) {
        x1 = LV_MIN(x1, reach->x1); y1 = LV_MIN(y1, reach->y1);
        x2 = LV_MAX(x2, reach->x2); y2 = LV_MAX(y2, reach->y2);
    }
    *reach = (s3_box_t) { (int16_t) x1, (int16_t) y1, (int16_t) x2, (int16_t) y2 };
}

/* Every item framed in draw order; what changed added to `dirty`, and each top item's reach. */
/* @cost O(items x faces x pts) per update; as s3_item_frame; bounded: each item once */
static S3_ONCE void s3_frame_all(s3_t *g, bool all, int32_t cs, int32_t sn, shapes_dirty_t *dirty)
{
    for (uint16_t o = 0; o < g->n_ord; o++) {
        uint16_t top = g->ord[o];
        bool hid = g->item[top].hidden;
        g->reach[o] = (s3_box_t) { 0, 0, -1, -1 };
        for (uint16_t k = top; k <= top + g->item[top].kids; k++) {
            s3_item_t *it = &g->item[k];
            uint32_t sig;
            lv_area_t box;
            if (it->lead) s3_side(g, it);
            s3_item_frame(g, k, k != top && hid, cs, sn, &sig, &box);
            if (!all && (sig != it->sig || memcmp(&box, &it->drawn, sizeof box))) {
                if (it->drawn.x2 >= it->drawn.x1) dirty_add(dirty, &it->drawn);
                if (box.x2 >= box.x1) dirty_add(dirty, &box);
            }
            it->sig = sig;
            it->drawn = box;
            if (box.x2 >= box.x1) s3_reach_add(&g->reach[o], &box);
        }
    }
}

#define S3_HOLD_MS 1000   /* a copy of what lies under a moving scene is kept this long after its last move */

/* Whether a flow's dots are moving: what lies under the scene is then blitted under each dot's repaint, not drawn. */
/* @cost O(flows) per call; flows: a handful */
static bool s3_flowing(const s3_t *g)
{
    for (uint16_t f = 0; f < g->n_flow; f++)
        if (g->flow[f].ld->x->flow_loop_ms) return true;
    return false;
}

#ifndef LUMILANG_LVGL_MOCK
/* @cost O(flows) per rest; as s3_flowing */
static void s3_rest(lv_timer_t *t)
{
    s3_t *g = lv_timer_get_user_data(t);
    lv_timer_pause(t);
    if (!s3_flowing(g)) bd_end(g->obj, true);   /* moving dots keep the copy: they repaint over it every frame */
}
#endif

/* The scene turned: what lies under it (a turntable's disc) is drawn once into PSRAM and blitted while it turns, as
 * under a moving look (UI-94). Only when an older sibling of it or of an ancestor draws there: a background alone
 * costs what its copy does. No PSRAM: drawn as ever. */
/* @cost O(depth x siblings) per turn after a rest; depth <= 14 (LUMILANG_MAX_DEPTH) */
static void s3_hold_under(s3_t *g)
{
#ifndef LUMILANG_LVGL_MOCK
    if (g->hold && !lv_timer_get_paused(g->hold)) {
        lv_timer_reset(g->hold);
        return;
    }
    lv_area_t a;
    lv_obj_get_coords(g->obj, &a);
    bool under = false;
    for (lv_obj_t *o = g->obj; !under && lv_obj_get_parent(o); o = lv_obj_get_parent(o))
        under = lower_sibling_over(lv_obj_get_parent(o), o, &a);
    if (!under) return;
    bd_want(g->obj);
    if (!g->hold) g->hold = lv_timer_create(s3_rest, S3_HOLD_MS, g);
    lv_timer_reset(g->hold);
    lv_timer_resume(g->hold);
#else
    (void) g;
#endif
}

/* Every lead's side not yet published written; whether any was. */
/* @cost O(items x local) per publish; items <= 4096; bounded: local_put_num finds among <= 16 local keys */
static bool s3_publish_keys(s3_t *g)
{
    g->pub_due = false;
    bool wrote = false;
    for (uint16_t k = 0; k < g->n_item; k++) {
        s3_item_t *it = &g->item[k];
        if (!it->lead || (it->pub_ok && it->pub == it->left)) continue;
        it->pub = it->left;
        it->pub_ok = true;
        if (!it->name || !*it->name || strlen(it->name) >= LUMILANG_LOCAL_KEY) continue;
        local_put_num(it->name, it->left, false);
        wrote = true;
    }
    return wrote;
}

/* The leads' sides as local state keys (`side.set`: 1 left, 0 right), out of the update that moved them: a label reads
 * its key, so a turn re-reads it only when its anchor crosses the camera's axis, never a sine a step. */
/* @cost O(items x local + fp) per publish; as s3_publish_keys and a keyed local pass; bounded: local <= 16 keys */
static void s3_publish(void *arg)
{
    s3_t *g = arg;
    /* out of any event already: a label that changes side is built in place, and only what reads a side is read */
    if (s3_publish_keys(g) && !local_patch(true, true)) local_flip(NULL);
}

/* At the build, before the labels that read them: each lead's side from the turn alone (the screen's scale and origin
 * only stretch it), so the first frame needs no second pass. */
/* @cost O(items x local) per build; items <= 4096; bounded: as s3_publish_keys */
static void s3_sides_now(s3_t *g, ctx_t *c)
{
    int32_t turn = s3_turn(g, c), cs = scene_cosine(turn), sn = s3_sin(turn);
    for (uint16_t k = 0; k < g->n_item; k++) {
        s3_item_t *it = &g->item[k];
        const int16_t *w = g->wv[it->v0 + it->nv - 1];
        if (it->lead) it->left = (int64_t) w[0] * cs + (int64_t) w[1] * sn < 0;
    }
    s3_publish_keys(g);
}

static void s3_pub_arm(s3_t *g)
{
#ifndef LUMILANG_LVGL_MOCK
    lv_async_call_cancel(s3_publish, g);
    lv_async_call(s3_publish, g);
#else
    s3_publish(g);
#endif
}

/* What lies under the scene kept as a copy while it turns or its dots move, let go once it rests. */
/* @cost O(flows) per update; as s3_flowing and s3_hold_under; bounded: s3_hold_under walks the ancestors once a rest */
static void s3_under(s3_t *g, bool turned)
{
    if (turned || s3_flowing(g)) s3_hold_under(g);   /* a turn repaints the whole scene, step after step */
    else if (g->hold && lv_timer_get_paused(g->hold)) bd_end(g->obj, true);
}

#ifndef S3_MOVING_WHOLE
#define S3_MOVING_WHOLE RAST_CHEAP   /* a turning scene's edges: RAST_FULL every frame, RAST_WHOLE pixels, RAST_CHEAP blends */
#endif
#define S3_SETTLE_MS 120    /* a scene turned again within this is moving: its faces' edges drawn cheaply */

#ifndef LUMILANG_LVGL_MOCK
/* The edge quality faces draw in now (RAST_*). @req UI-104 */
static uint8_t s3_whole(const s3_t *g)
{
#if LUMILANG_TEST_HOOKS
    if (lumilang_s3_moving >= 0) return (uint8_t) lumilang_s3_moving;
#endif
    return g->moving ? S3_MOVING_WHOLE : RAST_FULL;
}

#if S3_MOVING_WHOLE
/* S3_SETTLE_MS after the last turn: what was drawn whole is drawn again at full quality, once. */
/* @cost O(items) per settle; items <= 4096; bounded: dirty_add merges into LUMILANG_SHAPES_DIRTY areas */
static void s3_settle_cb(lv_timer_t *t)
{
    s3_t *g = lv_timer_get_user_data(t);
    /* rest: S3_SETTLE_MS since the last turn, and that turn's frame drawn a while ago (a slow drag draws back to back) */
    if (lv_tick_elaps(g->turned_at) < S3_SETTLE_MS || g->turn_pending || lv_tick_elaps(g->turn_drawn_at) < S3_SETTLE_MS / 3) return;
    lv_timer_pause(t);
    g->turned_once = false;
    if (!g->moving) return;
    g->moving = false;
#if LUMILANG_TEST_HOOKS
    lumilang_s3_settles++;
#endif
    shapes_dirty_t d = { .n = 0 };
    for (uint16_t k = 0; k < g->n_item; k++) {   /* what drew faces: lines and boxes drew as ever */
        const s3_item_t *it = &g->item[k];
        if (it->kind != S3_LINE && it->kind != S3_BILL && !it->hidden && it->drawn.x2 >= it->drawn.x1) dirty_add(&d, &it->drawn);
    }
    dirty_flush(g->host, &d);
}
#endif
#endif

/* The scene turned: within S3_SETTLE_MS of the last turn's frame it is moving, and its settle repaint waits. */
static void s3_turned(s3_t *g)
{
#if S3_MOVING_WHOLE && !defined(LUMILANG_LVGL_MOCK)
    const char *const *kinds;
    if (!lumilang_motion_kinds(lumilang_theme_cfg()->display, &kinds)) return;   /* a panel that snaps paints every turn final */
    uint32_t now = lv_tick_get();
    /* only a turn in progress moves: a finger's drag, or turns under S3_SETTLE_MS apart; the first is drawn final */
    g->moving = g->turned_once && (s_local_finger || now - g->turned_at < S3_SETTLE_MS);
    g->turned_once = true;
    g->turn_pending = true;
    g->turned_at = now;
    if (!g->settle) g->settle = lv_timer_create(s3_settle_cb, S3_SETTLE_MS / 3, g);
    lv_timer_reset(g->settle);
    lv_timer_resume(g->settle);
#else
    (void) g;
#endif
}

/* Re-reads what the state moves and repaints what changed: the turn, hidden flags, picked classes, bound points. */
/* @cost O(items x (cls + faces) + verts + faces x pts) per update; items, verts, faces <= 4096; bounded: as s3_read and s3_frame_all */
static int s3_update(s3_t *g, lumiv_t state, bool all)
{
    if (g->lay_w < 0) return 0;
    ctx_t c;
    shapes_ctx(g->host, state, &c);
    uint8_t keys = all ? 0xFF : shapes_moved_keys(g->host, state);
    if (!keys) return 0;
    s_trace_key_read = shapes_trace;   /* set here too: a document may hold no 2D group to set it */
    s_tr_g = g->host;   /* each read keeps the keys it read: a patch re-reads only what its keys reach (#1665) */
    s_tr_state = state;
    int32_t turn = g->turn;
    bool moved = all, changed = s3_read(g, &c, keys, all, &moved);
    s_tr_g = NULL;
    if (!changed) return 0;
    int32_t cs = scene_cosine(g->turn), sn = s3_sin(g->turn);
    if (moved) {
        s3_project(g, cs, sn);
        s3_order(g, cs, sn);
    }
    if (moved || all) s3_flow_pts(g);
    s3_under(g, !all && turn != g->turn);
    if (!all && turn != g->turn) s3_turned(g);
    shapes_dirty_t dirty = { .n = 0 };
    s3_frame_all(g, all, cs, sn, &dirty);
    if (g->pub_due) s3_pub_arm(g);
    if (all || dirty.n) {   /* the seams and covered rows only a repaint reads */
        s3_snaps(g);
        s3_occlude(g);
    }
    dirty_flush(g->host, &dirty);
    return dirty.n;
}

/* ------------------------------------------------------------ the draw --- */

#ifndef LUMILANG_LVGL_MOCK
/* @cost O(pts x rows x w) per face; as rast_fill */
static void s3_fill(s3_t *g, lv_layer_t *layer, const lv_area_t *cc, const s3_item_t *it, const s3_face_t *f)
{
    rast_pt_t corners[SCENE_CORNERS_MAX];
    uint8_t count = (uint8_t) LV_MIN(f->n, SCENE_CORNERS_MAX);
    for (uint8_t corner = 0; corner < count; corner++) {
        int32_t x, y;
        s3_sub_of(g, g->idx[f->i0 + corner], &x, &y);
        corners[corner] = (rast_pt_t) { x + cc->x1 * RAST_PX, y + cc->y1 * RAST_PX };
    }
    if (lumilang_s3_structures & S3_SMALL) {   /* a sliver: its area, doubled, under twice the floor */
        int32_t twice = 0;
        for (uint8_t corner = 0; corner < count; corner++)
            twice += (corners[corner].x >> RAST_FX) * (corners[(corner + 1) % count].y >> RAST_FX)
                   - (corners[(corner + 1) % count].x >> RAST_FX) * (corners[corner].y >> RAST_FX);
        if (LV_ABS(twice) < 2 * S3_SMALL_PX2) return;
    }
    lv_color_t col = it->ramp ? f->col : it->col;
    lv_area_t clip = layer->_clip_area;
    if ((lumilang_s3_structures & S3_OCCLUDE) && !s_rast_coarse && !lumilang_theme_inks_only()) {   /* the rows no later face covers */
        layer->_clip_area.y1 = LV_MAX(clip.y1, cc->y1 + f->show0);
        layer->_clip_area.y2 = LV_MIN(clip.y2, cc->y1 + f->show1);
        if (layer->_clip_area.y2 < layer->_clip_area.y1) {
            layer->_clip_area = clip;
            return;
        }
    }
    s_rast_whole = s3_whole(g);
#if LUMILANG_TEST_HOOKS
    lumilang_s3_moving_fills += s_rast_whole != RAST_FULL;
#endif
    rast_fill(layer, corners, count, col, LV_OPA_COVER, f->snap, NULL);
    s_rast_whole = RAST_FULL;
    layer->_clip_area = clip;
    lumilang_s3_faces_drawn++;
}

/* A line's segments, round-capped. */
/* @cost O(pts x rows x w) per line; pts <= 16 */
static void s3_draw_line(const s3_t *g, lv_layer_t *layer, const lv_area_t *cc, const s3_item_t *it)
{
    line_draw_t *ld = it->flow ? s3_flow_of(g, (uint16_t) (it - g->item)) : NULL;
    lv_color_t col = ld ? line_track_color(ld) : it->col;   /* under dots, a rail */
    for (uint16_t i = it->v0; i + 1 < it->v0 + it->nv + (it->lead ? 1 : 0); i++) {
        const s3_pt_t *a = &g->sv[i], *b = &g->sv[it->lead && i + 1 == it->v0 + it->nv ? i + 1 + !it->left : i + 1];
        lv_point_precise_t p = { a->x + cc->x1, a->y + cc->y1 }, q = { b->x + cc->x1, b->y + cc->y1 };
        line_seg(layer, p, q, col, LV_OPA_COVER, it->width, true, NULL);
    }
    if (!ld) return;
    lv_area_t o;
    lv_obj_get_coords(g->obj, &o);
    line_flow_draw(ld, layer, &o);
}

/* An item's shown faces, when `in` this band. */
/* @cost O(faces x pts x rows x w) per item; as s3_fill */
static void s3_fill_faces(s3_t *g, lv_layer_t *layer, const lv_area_t *cc, const s3_item_t *it, bool in)
{
    for (uint8_t fi = 0; in && fi < it->nf; fi++)
        if (g->face[it->f0 + fi].flags & S3F_VIS) s3_fill(g, layer, cc, it, &g->face[it->f0 + fi]);
}

/* @cost O(kids x faces x pts x rows x w) per item; as s3_fill */
static void s3_draw_item(s3_t *g, lv_layer_t *layer, const lv_area_t *cc, uint16_t k)
{
    const s3_item_t *it = &g->item[k];
    if (it->hidden || it->drawn.x2 < it->drawn.x1) return;
    lv_area_t a = area_on_screen(&it->drawn, cc);
    bool in = line_area_clip(&a, &layer->_clip_area);
    if (it->kind == S3_LINE) {
        if (in) s3_draw_line(g, layer, cc, it);
        return;
    }
    if (it->kind == S3_BILL) {
        lv_area_t box = area_on_screen(&it->drawn, cc);
        if (in) shape_draw_box(layer, &g->bill[it->bill].paint, &box);
        for (uint16_t d = s3_next_kid(g, k, k, -1); d; d = s3_next_kid(g, k, d, -1)) s3_draw_item(g, layer, cc, d);
        return;
    }
    if (!it->kids) {   /* no decals to place between its faces */
        s3_fill_faces(g, layer, cc, it, in);
        return;
    }
    for (uint8_t fi = 0; fi < it->nf; fi++) {
        if (in && s3_filled(&g->face[it->f0 + fi])) s3_fill(g, layer, cc, it, &g->face[it->f0 + fi]);
        for (uint16_t d = s3_next_kid(g, k, k, fi); d; d = s3_next_kid(g, k, d, fi)) s3_draw_item(g, layer, cc, d);
    }
    for (uint16_t d = s3_next_kid(g, k, k, -1); d; d = s3_next_kid(g, k, d, -1)) s3_draw_item(g, layer, cc, d);
}
#endif

/* @cost O(items x faces x pts x rows x w) per draw; as s3_draw_item; bounded: each item drawn once */
static void s3_draw(s3_t *g, lv_layer_t *layer)
{
#ifndef LUMILANG_LVGL_MOCK
    lv_area_t cc;
    lv_obj_get_content_coords(g->obj, &cc);
    const lv_area_t *clip = &layer->_clip_area;
    for (uint16_t o = 0; o < g->n_ord; o++) {
        const s3_box_t *reach = &g->reach[o];
        if (reach->x2 < reach->x1 || reach->x1 + cc.x1 > clip->x2 || reach->x2 + cc.x1 < clip->x1
            || reach->y1 + cc.y1 > clip->y2 || reach->y2 + cc.y1 < clip->y1) continue;   /* nothing of it in this band */
        s3_draw_item(g, layer, &cc, g->ord[o]);
    }
    if (g->turn_pending) {
        g->turn_pending = false;
        g->turn_drawn_at = lv_tick_get();
    }
    rast_release();
#else
    (void) g; (void) layer;
#endif
}

LUMILANG_HOT_END
/* ------------------------------------------------------------ a tree (spike, S3_BSP) --- */


typedef struct { uint16_t item, key; } s3_part_t;   /* key: the document order of the item it is a part of */

/* Point `w`'s signed distance from the plane through `o` along `n`, Q14 x 1/256 unit. */
static inline int64_t s3_bsp_dist(const int16_t n[3], const int16_t o[3], const int16_t *w)
{
    return (int64_t) n[0] * (w[0] - o[0]) + (int64_t) n[1] * (w[1] - o[1]) + (int64_t) n[2] * (w[2] - o[2]);
}

/* Whether item `k` may be cut: a solid or a face whose decals are faces, no point of either reading state. */
/* @cost O(kids) per item; kids <= 64 */
static bool s3_bsp_cuttable(const s3_t *g, uint16_t k)
{
    const s3_item_t *it = &g->item[k];
    if ((it->kind != S3_SOLID && it->kind != S3_FACE) || it->dyn_pts) return false;
    for (uint16_t d = (uint16_t) (k + 1); d <= k + it->kids; d++)
        if (g->item[d].kind != S3_FACE || g->item[d].kids || g->item[d].dyn_pts) return false;
    return true;
}

/* Which side of the plane item `k` and its decals lie: 1 in front, -1 behind, 0 in it, 2 across it. */
/* @cost O(kids x pts) per item; kids <= 64, pts <= 48 */
static int s3_bsp_side(const s3_t *g, uint16_t k, const int16_t n[3], const int16_t o[3])
{
    const s3_item_t *it = &g->item[k];
    int64_t lo = INT64_MAX, hi = INT64_MIN;
    for (uint16_t d = k; d <= k + it->kids; d++)
        for (uint16_t i = g->item[d].v0; i < g->item[d].v0 + g->item[d].nv; i++) {
            int64_t x = s3_bsp_dist(n, o, g->wv[i]);
            lo = LV_MIN(lo, x);
            hi = LV_MAX(hi, x);
        }
    const int64_t touch = (int64_t) S3_TOUCH * SCENE_NORMAL_ONE, slack = it->kind == S3_SOLID ? (int64_t) S3_BSP_SLACK * SCENE_NORMAL_ONE : touch;
    if (lo > hi) return 1;
    if (lo >= -touch && hi <= touch) return it->kind == S3_SOLID ? 1 : 0;
    if (lo >= -slack) return 1;
    if (hi <= slack) return -1;
    if (it->kind == S3_SOLID && LV_MIN(hi, -lo) <= slack) return hi > -lo ? 1 : -1;
    return 2;
}

/* A corner of a cut polygon: its world point, and where it comes from: corner `a` (a == b), or the point `t` (Q16) of the
 * way from corner `a` to corner `b`, so it projects onto their edge exactly. */
typedef struct { int16_t w[3]; uint16_t a, b, t; } s3_cut_pt_t;

/* Polygon `in` (`n` corners, by index) cut by the plane: its part on side `s` (1 front, -1 back) into `out`; its count,
 * 0 for none or past SCENE_CORNERS_MAX corners. */
/* @cost O(pts) per polygon; pts <= 32 */
static uint8_t s3_bsp_clip(const s3_t *g, const uint16_t *in, uint8_t n, const int16_t pn[3], const int16_t po[3], int s,
                           s3_cut_pt_t *out)
{
    const int64_t touch = (int64_t) S3_TOUCH * SCENE_NORMAL_ONE;
    uint8_t count = 0;
    for (uint8_t i = 0; i < n; i++) {
        uint16_t ia = in[i], ib = in[(i + 1) % n];
        const int16_t *a = g->wv[ia], *b = g->wv[ib];
        int64_t da = s * s3_bsp_dist(pn, po, a), db = s * s3_bsp_dist(pn, po, b);
        if (da >= -touch) {
            if (count == SCENE_CORNERS_MAX) return 0;
            out[count++] = (s3_cut_pt_t) { { a[0], a[1], a[2] }, ia, ia, 0 };
        }
        if ((da > touch && db < -touch) || (da < -touch && db > touch)) {
            if (count == SCENE_CORNERS_MAX) return 0;
            int64_t den = da - db;   /* the sign of da: t = da / den lies in (0, 1) */
            for (int axis = 0; axis < 3; axis++) {
                int64_t num = (int64_t) (b[axis] - a[axis]) * da, half = LV_ABS(den) / 2;
                int64_t q = (LV_ABS(num) + half) / LV_ABS(den);
                out[count].w[axis] = (int16_t) (a[axis] + ((num < 0) != (den < 0) ? -q : q));
            }
            out[count].a = ia;
            out[count].b = ib;
            out[count].t = (uint16_t) LV_MIN(65535, (LV_ABS(da) * 65536 + LV_ABS(den) / 2) / LV_ABS(den));
            count++;
        }
    }
    return count >= 3 ? count : 0;
}


typedef struct { uint32_t item, vert, face, idx; } s3_caps_t;   /* the room each array has */
#define S3_FULL (S3_NONE - 1)   /* s3_bsp_part: the arrays are full */

typedef struct {
    s3_caps_t cap;
    uint16_t *cut_of;      /* a corner's cut, S3_NONE for a corner as the document wrote it */
    s3_cut_t *cut;
    uint32_t n_cut, cap_cut;
} s3_bsp_ctx_t;

/* Point `p` as one of item `it`'s corners: an equal one it has, else a new one, a cut noted; its index, S3_NONE past
 * the room or out of memory. A corner copied from a cut is the same cut. */
/* @cost O(pts) per point; pts <= 255 */
static uint16_t s3_bsp_corner(s3_t *g, s3_item_t *it, const s3_cut_pt_t *p, s3_bsp_ctx_t *x)
{
    for (uint16_t i = it->v0; i < it->v0 + it->nv; i++)
        if (!memcmp(g->wv[i], p->w, sizeof g->wv[0])) return i;
    if (g->n_vert >= x->cap.vert || it->nv == UINT8_MAX) return S3_NONE;
    s3_cut_t cut = { g->n_vert, p->a, p->b, p->t };
    if (p->a == p->b && x->cut_of[p->a] != S3_NONE) {
        cut = x->cut[x->cut_of[p->a]];
        cut.v = g->n_vert;
    }
    if (cut.a != cut.b) {
        if (x->n_cut == x->cap_cut) {
            uint32_t grown = x->cap_cut ? 2 * x->cap_cut : 256;
            s3_cut_t *q = grown < S3_NONE ? lumilang_realloc(x->cut, grown * sizeof *q) : NULL;
            if (!q) return S3_NONE;
            x->cut = q;
            x->cap_cut = grown;
        }
        x->cut_of[g->n_vert] = (uint16_t) x->n_cut;
        x->cut[x->n_cut++] = cut;
    }
    memcpy(g->wv[g->n_vert], p->w, sizeof g->wv[0]);
    it->nv++;
    return g->n_vert++;
}

/* The arrays back to their counts before a part: its items, corners, faces, indices and cuts let go. */
/* @cost O(cuts) per undo; cuts: the part's own, <= 2 x S3_PTS a face */
static void s3_bsp_undo(s3_t *g, s3_bsp_ctx_t *x, const uint16_t was[4], uint32_t cuts)
{
    g->n_item = was[0]; g->n_vert = was[1]; g->n_face = was[2]; g->n_idx = was[3];
    while (x->n_cut > cuts) x->cut_of[x->cut[--x->n_cut].v] = S3_NONE;
}

/* Face `f`'s part on side `s` of the plane, appended to item `it`'s faces (open and empty when none lies there);
 * whether it has corners, or `*full` when the arrays ran out of room. */
/* @cost O(pts^2) per face; pts <= 32; bounded: s3_bsp_corner scans the part's own corners */
static bool s3_bsp_part_face(s3_t *g, s3_item_t *it, const s3_face_t *f, const int16_t pn[3], const int16_t po[3], int s,
                             s3_bsp_ctx_t *x, bool *full)
{
    s3_cut_pt_t pieces[SCENE_CORNERS_MAX];
    uint8_t count = (uint8_t) LV_MIN(f->n, SCENE_CORNERS_MAX), kept = count >= 3 ? s3_bsp_clip(g, &g->idx[f->i0], count, pn, po, s, pieces) : 0;
    s3_face_t *out = &g->face[g->n_face++];
    *out = *f;
    out->i0 = g->n_idx;
    out->snap = 0;
    out->tee = 0;
    *full = g->n_idx + kept > x->cap.idx;
    for (uint8_t piece = 0; piece < kept && !*full; piece++) {
        uint16_t corner = s3_bsp_corner(g, it, &pieces[piece], x);
        *full = corner == S3_NONE;
        if (!*full) g->idx[g->n_idx++] = corner;
    }
    out->n = *full ? 0 : kept;
    if (!out->n) out->flags |= S3F_OPEN;
    it->nf++;
    return out->n != 0;
}

/* The part of item `k` and its decals on side `s` of the plane, appended as a new item (a decal of `parent`, or top
 * level for S3_NONE) with its decals; its index, S3_NONE when nothing of it lies there, S3_FULL when the arrays are
 * full. A face with nothing on that side stays, open, so decals still name their face by its place. */
/* @cost O((kids + faces) x pts^2) per part; kids <= 64, faces <= 18, pts <= 32; bounded: as s3_bsp_part_face */
static uint16_t s3_bsp_part(s3_t *g, uint16_t k, const int16_t pn[3], const int16_t po[3], int s, uint16_t parent,
                            s3_bsp_ctx_t *x)
{
    const uint16_t was[4] = { g->n_item, g->n_vert, g->n_face, g->n_idx };
    const uint32_t cuts = x->n_cut;
    const s3_item_t *src = &g->item[k];
    if (g->n_item >= x->cap.item || g->n_face + src->nf > x->cap.face) return S3_FULL;
    uint16_t self = g->n_item++;
    s3_item_t *it = &g->item[self];
    *it = (s3_item_t) { .node = src->node, .v0 = g->n_vert, .f0 = g->n_face, .parent = parent, .kind = src->kind,
                        .ramp = src->ramp, .on = src->on, .bill = S3_NONE, .drawn = { 0, 0, -1, -1 } };
    it->hidden = src->hidden; it->dyn_hidden = src->dyn_hidden; it->dyn_class = src->dyn_class;
    it->decals_inside = src->decals_inside; it->km = src->km; it->col = src->col; it->width = src->width;
    it->name = src->name;
    bool any = false, full = false;
    for (uint8_t fi = 0; fi < src->nf && !full; fi++) any |= s3_bsp_part_face(g, it, &g->face[src->f0 + fi], pn, po, s, x, &full);
    for (uint16_t d = (uint16_t) (k + 1); d <= k + src->kids && !full; d++) {
        uint16_t kid = s3_bsp_part(g, d, pn, po, s, self, x);
        full = kid == S3_FULL;
        any |= kid < S3_FULL;
    }
    if (full || !any) {   /* no room, or nothing of it on this side: undone */
        s3_bsp_undo(g, x, was, cuts);
        return full ? S3_FULL : S3_NONE;
    }
    it->kids = (uint16_t) (g->n_item - self - 1);
    for (uint16_t d = self; d <= self + it->kids; d++) s3_bounds(g, d, true);
    return self;
}

/* Item `k` and its decals drawn no more: a part of each is instead. Their corners still project: cuts are read off them. */
/* @cost O(kids) per item; kids <= 64 */
static void s3_bsp_retire(s3_t *g, uint16_t k)
{
    for (uint16_t d = k; d <= k + g->item[k].kids; d++) g->item[d].nf = 0;
}

/* A new node of `b`, its arrays grown as needed; S3_NONE out of memory. */
static uint16_t s3_bsp_node_new(s3_bsp_t *b)
{
    if (b->n_node == b->cap_node) {
        uint32_t cap = b->cap_node ? 2u * b->cap_node : 64u;
        s3_node_t *p = cap < S3_NONE ? lumilang_realloc(b->node, cap * sizeof *p) : NULL;
        if (!p) return S3_NONE;
        b->node = p;
        b->cap_node = (uint16_t) cap;
    }
    b->node[b->n_node] = (s3_node_t) { .front = S3_NONE, .back = S3_NONE };
    return b->n_node++;
}

/* `n` parts appended to the node lists in document order; false out of memory. */
/* @cost O(n^2) per node; n: the parts in one plane, a handful (an insertion sort) */
static bool s3_bsp_on(s3_bsp_t *b, s3_node_t *node, s3_part_t *list, uint16_t n)
{
    if (b->n_on + n > b->cap_on) {
        uint32_t cap = LV_MAX(2u * b->cap_on, b->n_on + n + 64u);
        uint16_t *p = cap < S3_NONE ? lumilang_realloc(b->on, cap * sizeof *p) : NULL;
        if (!p) return false;
        b->on = p;
        b->cap_on = (uint16_t) cap;
    }
    for (uint16_t i = 1; i < n; i++)
        for (uint16_t j = i; j > 0 && list[j - 1].key > list[j].key; j--) { s3_part_t t = list[j]; list[j] = list[j - 1]; list[j - 1] = t; }
    node->on0 = b->n_on;
    node->on_n = n;
    for (uint16_t i = 0; i < n; i++) b->on[b->n_on++] = list[i].item;
    return true;
}

/* Item `it`'s planes into `planes` (normal, a point): a face's own, then its box's six sides; how many. */
/* @cost O(1) per item; bounded: seven planes */
static uint8_t s3_bsp_planes(const s3_t *g, const s3_item_t *it, int16_t planes[7][2][3])
{
    uint8_t count = 0;
    if (it->kind == S3_FACE && it->nf && g->face[it->f0].n >= 3) {
        const s3_face_t *f = &g->face[it->f0];
        int16_t pn[3] = { f->nx, f->ny, f->nz };
        memcpy(planes[count][0], pn, sizeof pn);
        memcpy(planes[count++][1], g->wv[g->idx[f->i0]], sizeof pn);
    }
    for (int axis = 0; axis < 3; axis++)
        for (int end = 0; end < 2; end++) {
            memset(planes[count], 0, sizeof planes[0]);
            planes[count][0][axis] = SCENE_NORMAL_ONE;
            planes[count++][1][axis] = end ? it->hi[axis] : it->lo[axis];
        }
    return count;
}

/* What splitting `list` by `plane` costs (cuts, uncut crossers, imbalance); INT64_MAX when all fall on one side. */
/* @cost O(list x kids x pts) per plane; as s3_bsp_side */
static int64_t s3_bsp_score(const s3_t *g, const s3_part_t *list, uint16_t count, int16_t plane[2][3])
{
    uint32_t on = 0, front = 0, back = 0, across = 0, whole = 0;
    for (uint16_t i = 0; i < count; i++) {
        int side = s3_bsp_side(g, list[i].item, plane[0], plane[1]);
        const s3_item_t *it = &g->item[list[i].item];
        if (side == 2 && !s3_bsp_cuttable(g, list[i].item)) {   /* drawn whole on the side its centre lies */
            whole++;
            side = s3_bsp_dist(plane[0], plane[1], (int16_t[3]) { it->cx, it->cy, it->cz }) >= 0 ? 1 : -1;
        }
        on += side == 0; front += side == 1; back += side == -1; across += side == 2;
    }
    if (!on && !across && (!front || !back)) return INT64_MAX;
    bool axis = (plane[0][0] != 0) + (plane[0][1] != 0) + (plane[0][2] != 0) == 1;
    return (int64_t) across * S3_BSP_CUT + (int64_t) whole * S3_BSP_WHOLE + LV_ABS((int32_t) front - (int32_t) back) + !axis;
}

/* Of S3_BSP_TRY parts' planes (a face's own, a box's six sides), the one that splits `list` best into `n`/`o`: fewest
 * cuts, then the most even halves, then square to an axis; whether one makes progress. */
/* @cost O(planes x list x kids x pts) per node; planes <= S3_BSP_TRY x 7 */
static bool s3_bsp_choose(const s3_t *g, const s3_part_t *list, uint16_t count, int16_t n[3], int16_t o[3])
{
    int64_t best = INT64_MAX;
    for (uint16_t t = 0; t < S3_BSP_TRY && t < count; t++) {
        int16_t planes[7][2][3];
        uint8_t np = s3_bsp_planes(g, &g->item[list[(uint32_t) t * count / LV_MIN(count, S3_BSP_TRY)].item], planes);
        for (uint8_t p = 0; p < np; p++) {
            int64_t score = s3_bsp_score(g, list, count, planes[p]);
            if (score >= best) continue;
            best = score;
            memcpy(n, planes[p][0], 3 * sizeof n[0]);
            memcpy(o, planes[p][1], 3 * sizeof o[0]);
        }
    }
    return best != INT64_MAX;
}

/* Part `p`, crossing the plane, cut into a part in front and one behind, appended to `front` and `back`; drawn
 * whole on one side when it cannot be cut, room ran out, or nothing of it lies on the other. */
/* @cost O((kids + faces) x pts^2) per part; as s3_bsp_part */
static void s3_bsp_cut(s3_t *g, s3_part_t p, const int16_t n[3], const int16_t o[3], s3_bsp_ctx_t *x, s3_part_t *front,
                       uint16_t *nf, s3_part_t *back, uint16_t *nb)
{
    const uint16_t was[4] = { g->n_item, g->n_vert, g->n_face, g->n_idx };
    const uint32_t cuts = x->n_cut;
    uint16_t ahead = s3_bsp_cuttable(g, p.item) ? s3_bsp_part(g, p.item, n, o, 1, S3_NONE, x) : S3_FULL;
    uint16_t behind = ahead != S3_FULL ? s3_bsp_part(g, p.item, n, o, -1, S3_NONE, x) : S3_FULL;
    if (ahead < S3_FULL && behind < S3_FULL) {
        lumilang_s3_bsp_stats[2]++;
        s3_bsp_retire(g, p.item);
        front[(*nf)++] = (s3_part_t) { ahead, p.key };
        back[(*nb)++] = (s3_part_t) { behind, p.key };
        return;
    }
    s3_bsp_undo(g, x, was, cuts);
    const s3_item_t *it = &g->item[p.item];
    bool whole = ahead == S3_FULL || behind == S3_FULL;
    lumilang_s3_bsp_stats[3] += whole;
    if (whole ? s3_bsp_dist(n, o, (int16_t[3]) { it->cx, it->cy, it->cz }) >= 0 : behind == S3_NONE) front[(*nf)++] = p;
    else back[(*nb)++] = p;
}

/* `list` by the plane: those in it kept at its start (their count), the rest into `front` and `back`, a crosser cut. */
/* @cost O(count x (kids + faces) x pts^2) per node; as s3_bsp_cut; bounded: s3_bsp_side walks one part's own corners */
static uint16_t s3_bsp_partition(s3_t *g, s3_part_t *list, uint16_t count, const int16_t n[3], const int16_t o[3],
                                 s3_bsp_ctx_t *x, s3_part_t *front, uint16_t *nf, s3_part_t *back, uint16_t *nb)
{
    uint16_t on = 0;
    for (uint16_t i = 0; i < count; i++) {
        int side = s3_bsp_side(g, list[i].item, n, o);
        if (side == 0) list[on++] = list[i];   /* in its plane: kept in `list`, whose rest is read already */
        else if (side == 1) front[(*nf)++] = list[i];
        else if (side == -1) back[(*nb)++] = list[i];
        else s3_bsp_cut(g, list[i], n, o, x, front, nf, back, nb);
    }
    return on;
}

/* The tree over `list` (`count` parts), its root; S3_NONE out of memory. */
/* @cost O(depth x count x planes x pts) per build; depth <= S3_BSP_DEPTH */
static uint16_t s3_bsp_build(s3_t *g, s3_bsp_t *b, s3_part_t *list, uint16_t count, unsigned depth, s3_bsp_ctx_t *x)
{
    uint16_t id = s3_bsp_node_new(b);
    int16_t n[3] = { 0, 0, 0 }, o[3] = { 0, 0, 0 };
    if (id == S3_NONE) return S3_NONE;
    if (count <= 1 || depth >= S3_BSP_DEPTH || !s3_bsp_choose(g, list, count, n, o)) {
        lumilang_s3_bsp_stats[4] += count > 1 ? count : 0;
        return s3_bsp_on(b, &b->node[id], list, count) ? id : S3_NONE;
    }
    memcpy(b->node[id].n, n, sizeof n);
    memcpy(b->node[id].o, o, sizeof o);
    s3_part_t *front = malloc(2u * count * sizeof *front), *back = front + count;
    uint16_t nf = 0, nb = 0, non = front ? s3_bsp_partition(g, list, count, n, o, x, front, &nf, back, &nb) : 0;
    uint16_t behind = S3_NONE, ahead = S3_NONE;
    bool ok = front && s3_bsp_on(b, &b->node[id], list, non);
    if (ok && nb) ok = (behind = s3_bsp_build(g, b, back, nb, depth + 1, x)) != S3_NONE;
    if (ok && nf) ok = (ahead = s3_bsp_build(g, b, front, nf, depth + 1, x)) != S3_NONE;
    b->node[id].back = behind;
    b->node[id].front = ahead;
    free(front);
    return ok ? id : S3_NONE;
}

/* A scene's trees let go. */
static void s3_bsp_free(s3_bsp_t *b)
{
    if (!b) return;
    free(b->cut);
    free(b->sub);
    free(b->is_cut);
    free(b->node);
    free(b->on);
    free(b->seg);
    free(b);
}

/* Each run of two or more sorted top-level items a tree, the rest segments of their own; false out of memory. */
/* @cost O(runs x depth x run x planes x pts) per build; as s3_bsp_build */
static bool s3_bsp_runs(s3_t *g, s3_bsp_t *b, s3_bsp_ctx_t *x)
{
    s3_part_t *list = malloc(g->n_ord * sizeof *list);
    bool ok = list != NULL;
    for (uint16_t a = 0; a < g->n_ord && ok;) {
        uint16_t e = a;
        while (e < g->n_ord && s3_sorted(&g->item[g->ord[e]])) e++;
        if (e - a < 2) {
            b->seg[b->n_seg++] = g->ord[a++];
            continue;
        }
        for (uint16_t i = a; i < e; i++) list[i - a] = (s3_part_t) { g->ord[i], g->ord[i] };
        uint16_t root = s3_bsp_build(g, b, list, (uint16_t) (e - a), 0, x);
        ok = root != S3_NONE;
        b->seg[b->n_seg++] = -(int32_t) root - 1;
        a = e;
    }
    free(list);
    return ok;
}

/* The cut corners kept with the trees, and the room their exact pixels take each update; false out of memory. */
/* @cost O(cuts + verts) per build; cuts, verts <= 32768 */
static bool s3_bsp_cut_table(const s3_t *g, s3_bsp_t *b, s3_bsp_ctx_t *x)
{
    b->cut = x->cut;
    b->n_cut = (uint16_t) x->n_cut;
    if (!x->n_cut) return true;
    b->sub = lumilang_malloc(g->n_vert * sizeof b->sub[0]);
    b->is_cut = lumilang_calloc((g->n_vert + 31u) / 32u, sizeof b->is_cut[0]);
    if (!b->sub || !b->is_cut) return false;
    for (uint32_t c = 0; c < x->n_cut; c++) b->is_cut[x->cut[c].v >> 5] |= 1u << (x->cut[c].v & 31);
    return true;
}

/* At the build: each run of two or more top-level solids, faces and boxes (none reading a point from state) a tree, the
 * rest drawn where they stand. False, the scene sorted as ever: a point reads state, or memory or room ran out. */
/* @cost O(runs x depth x run x planes x pts) per build; as s3_bsp_runs */
static bool s3_bsp_new(s3_t *g, const s3_caps_t *cap)
{
    for (uint16_t o = 0; o < g->n_ord; o++)
        if (s3_sorted(&g->item[g->ord[o]]) && (g->item[g->ord[o]].dyn_pts || g->item[g->ord[o]].dyn_size)) return false;
    const uint32_t was[4] = { g->n_item, g->n_vert, g->n_face, g->n_idx };
    s3_bsp_t *b = lumilang_calloc(1, sizeof *b);
    s3_bsp_ctx_t x = { .cap = *cap, .cut_of = malloc(cap->vert * sizeof(uint16_t)) };
    bool ok = b && x.cut_of && (b->seg = malloc(g->n_ord * sizeof *b->seg)) != NULL;
    if (ok) memset(x.cut_of, 0xFF, cap->vert * sizeof(uint16_t));
    ok = ok && s3_bsp_runs(g, b, &x);
    free(x.cut_of);
    if (b) ok = s3_bsp_cut_table(g, b, &x) && ok;
    else free(x.cut);
    if (!ok) {
        s3_bsp_free(b);
        return false;
    }
    g->bsp = b;
    lumilang_s3_bsp_stats[6] += (g->n_item - was[0]) * (sizeof(s3_item_t) + sizeof(uint16_t)) + (g->n_face - was[2]) * sizeof(s3_face_t)
                             + (g->n_vert - was[1]) * (sizeof(int16_t[3]) + sizeof(s3_pt_t)) + (g->n_idx - was[3]) * sizeof(uint16_t);
    lumilang_s3_bsp_stats[0] += b->n_node;
    lumilang_s3_bsp_stats[1] += b->n_on;
    lumilang_s3_bsp_stats[5] += b->n_node * sizeof(s3_node_t) + b->n_on * sizeof(uint16_t) + b->n_seg * sizeof(int32_t)
                             + b->n_cut * (sizeof(s3_cut_t) + sizeof b->sub[0]) + (g->n_vert + 31u) / 32u * 4u;
    return true;
}

/* ------------------------------------------------------------ a press --- */

#ifndef LUMILANG_LVGL_MOCK
#include "lumilang_hit_math.h"
/* Face `f` holds `u` (content px, doubled: a pixel is its centre). */
/* @cost O(pts) per face; pts <= 32 */
static bool s3_face_holds(const s3_t *g, const s3_face_t *f, hit_pt_t u)
{
    hit_pt_t corners[SCENE_CORNERS_MAX];
    uint8_t count = (uint8_t) LV_MIN(f->n, SCENE_CORNERS_MAX);
    for (uint8_t corner = 0; corner < count; corner++) corners[corner] = (hit_pt_t) { 2 * g->sv[g->idx[f->i0 + corner]].x, 2 * g->sv[g->idx[f->i0 + corner]].y };
    return count >= 3 && hit_outline(corners, count, u, 0);
}

/* Whether a box item's drawn area holds `u`. */
static bool s3_box_holds(const s3_item_t *it, hit_pt_t u)
{
    const lv_area_t *b = &it->drawn;
    return it->kind == S3_BILL && u.x >= 2 * b->x1 && u.x <= 2 * b->x2 + 1 && u.y >= 2 * b->y1 && u.y <= 2 * b->y2 + 1;
}

/* In s3_draw_item()'s order, `*top` becomes each of item `k` and its decals whose fill holds `u`; lines and shadows take none. */
/* @cost O(kids x faces x pts) per item; as s3_draw_item */
static void s3_item_at(const s3_t *g, uint16_t k, hit_pt_t u, int *top)
{
    const s3_item_t *it = &g->item[k];
    if (it->hidden || it->drawn.x2 < it->drawn.x1 || it->kind == S3_LINE || it->kind == S3_CAST) return;
    if (s3_box_holds(it, u)) *top = k;
    for (int fi = it->kind == S3_BILL ? it->nf : 0; fi <= it->nf; fi++) {   /* each face, then its decals; last, the rest */
        if (fi < it->nf && (g->face[it->f0 + fi].flags & S3F_VIS) && s3_face_holds(g, &g->face[it->f0 + fi], u)) *top = k;
        for (uint16_t d = s3_next_kid(g, k, k, fi < it->nf ? fi : -1); d; d = s3_next_kid(g, k, d, fi < it->nf ? fi : -1))
            s3_item_at(g, d, u, top);
    }
}

/* Whether `id` is `names`, or one of them. */
/* @cost O(names) per call; names: a target's few */
static bool s3_id_in(const char *id, unsigned len, lumiv_t names)
{
    unsigned l = 0;
    const char *n = lumiv_span(names, &l);
    if (n) return l == len && !memcmp(n, id, len);
    LUMIV_FOREACH(x, names) if (s3_id_in(id, len, x)) return true;
    return false;
}

/* Whether item `k`, or a solid it is a decal of, has an id in `names`. */
/* @cost O(depth x names) per press; depth: a decal's solid, names: a target's few */
static bool s3_named(const s3_t *g, int k, lumiv_t names)
{
    for (; k >= 0; k = g->item[k].parent == S3_NONE ? -1 : g->item[k].parent) {
        const char *id = g->item[k].name;
        if (id && !g->item[k].lead && s3_id_in(id, (unsigned) strlen(id), names)) return true;
    }
    return false;
}

/* Whether screen point (x, y) lands on a 3D item named in `names` (an id or a list) where it shows: its drawn faces and
 * decals, not where another item covers it or where it is turned away. @req UI-88 */
/* @cost O(scenes x items x kids x faces x pts) per press; as s3_item_at; bounded: each face once a scene */
static bool s3_hit(lumiv_t names, int32_t x, int32_t y)
{
    for (const s3_t *g = s_s3; g; g = g->next) {
        lv_area_t cc;
        lv_obj_get_content_coords(g->obj, &cc);
        if (x < cc.x1 || x > cc.x2 || y < cc.y1 || y > cc.y2 || !lv_obj_is_visible(g->obj)) continue;
        int top = -1;
        hit_pt_t u = { 2 * (x - cc.x1) + 1, 2 * (y - cc.y1) + 1 };
        for (uint16_t o = 0; o < g->n_ord; o++) s3_item_at(g, g->ord[o], u, &top);
        if (top >= 0 && s3_named(g, top, names)) return true;
    }
    return false;
}
#endif

/* ------------------------------------------------------------ the widget --- */

/* @cost O(items x (cls + faces) + verts) per resize; as s3_update */
static void scene_layout_changed(s3_t *scene)
{
    if (!shapes_resized(scene->obj, &scene->lay_w, &scene->lay_h)) return;
    s3_layout(scene);
    s3_update(scene, s3_state(scene), true);
}

/* @cost O(scenes) per delete; scenes: those shown, a list */
static void s3_free(s3_t *g)
{
    if (!g) return;
    if (g->hold) {
        lv_timer_delete(g->hold);
        bd_end(g->obj, true);
    }
    if (g->settle) lv_timer_delete(g->settle);
#ifndef LUMILANG_LVGL_MOCK
    lv_async_call_cancel(s3_publish, g);
#endif
    for (uint16_t f = 0; f < g->n_flow; f++) {
        lv_anim_delete(g->flow[f].ld, line_flow_anim_exec_cb);
        free(g->flow[f].ld);
    }
    s3_bsp_free(S3_TREE(g));
    for (s3_t **p = &s_s3; *p; p = &(*p)->next)
        if (*p == g) {
            *p = g->next;
            break;
        }
    free(g);
}

/* @cost O(items x faces x pts x rows x w) per draw; as s3_draw */
static void s3_cb(lv_event_t *e)
{
    s3_t *g = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) s3_free(g);
    else if (code == LV_EVENT_SIZE_CHANGED) scene_layout_changed(g);
    else if (code == LV_EVENT_DRAW_MAIN) {
        scene_layout_changed(g);
        s3_draw(g, lv_event_get_layer(e));
    }
}

static s3_t *s3_of(lv_obj_t *o) { return o ? event_user_data(o, s3_cb) : NULL; }

/* A new theme: every ramp and paint resolved again from its tokens. Whether `o` is a scene. */
/* @cost O(items x (cls + faces) + verts) per retheme; as s3_update */
static bool s3_retheme(lv_obj_t *o)
{
    s3_t *g = s3_of(o);
    if (!g) return false;
    g->n_ramp = g->n_flat = 0;
    g->ramp_full = false;
    g->host->outline = lumilang_token("outline");
    s3_update(g, s3_state(g), true);
    return true;
}

/* A patch: the scene re-read at once (it eases nothing of its own). */
/* @cost O(items x (cls + faces) + verts) per patch; as s3_update */
static bool s3_patch(lv_obj_t *o, lumiv_t state, int *moved)
{
    s3_t *g = s3_of(o);
    if (!g) return false;
    if (s3_update(g, state, false) && moved) (*moved)++;
    return true;
}

/* The scene, its host and its arrays in one block, sized to what its children count to (S3N_*); NULL past a limit. */
static s3_t *s3_new(const unsigned n[S3N_ALL])
{
    if (n[S3N_ITEMS] > S3_ITEMS_MAX || n[S3N_VERTS] > S3_VERTS_MAX || n[S3N_FACES] > S3_FACES_MAX || n[S3N_IDX] > S3_IDX_MAX) return NULL;
    const size_t sz[] = { sizeof(s3_t), sizeof(shapes_t), n[S3N_ITEMS] * sizeof(s3_item_t), n[S3N_VERTS] * sizeof(int16_t[3]),
                          n[S3N_VERTS] * sizeof(s3_pt_t), n[S3N_FACES] * sizeof(s3_face_t), n[S3N_IDX] * sizeof(uint16_t),
                          n[S3N_TOPS] * sizeof(uint16_t), n[S3N_DYN] * sizeof(s3_dyn_t), n[S3N_BILLS] * sizeof(s3_bill_t),
                          n[S3N_FLOWS] * sizeof(s3_flow_t), n[S3N_TOPS] * sizeof(s3_box_t), n[S3N_TOPS] * sizeof(uint16_t) };
    size_t off[sizeof sz / sizeof sz[0]], at = 0;
    for (unsigned i = 0; i < sizeof sz / sizeof sz[0]; i++) {
        off[i] = at;
        at += (sz[i] + 7) & ~(size_t) 7;
    }
    char *b = lumilang_calloc(1, at);
    if (!b) return NULL;
    s3_t *g = (s3_t *) b;
    g->host = (shapes_t *) (b + off[1]);
    g->item = (s3_item_t *) (b + off[2]);
    g->wv = (int16_t (*)[3]) (b + off[3]);
    g->sv = (s3_pt_t *) (b + off[4]);
    g->face = (s3_face_t *) (b + off[5]);
    g->idx = (uint16_t *) (b + off[6]);
    g->ord = (uint16_t *) (b + off[7]);
    g->dyn = (s3_dyn_t *) (b + off[8]);
    g->bill = (s3_bill_t *) (b + off[9]);
    g->flow = (s3_flow_t *) (b + off[10]);
    g->reach = (s3_box_t *) (b + off[11]);
    g->sort_tmp = (uint16_t *) (b + off[12]);
    return g;
}

/* What group `node`'s children count to (S3N_*), and the room each array has. */
/* @cost O(children x kids x pts) per build; as s3_count */
static s3_caps_t scene_sizes(lumiv_t node, unsigned counts[S3N_ALL])
{
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        s3_count(child, counts);
        counts[S3N_TOPS]++;
    }
    s3_caps_t room = { counts[S3N_ITEMS], counts[S3N_VERTS], counts[S3N_FACES], counts[S3N_IDX] };
    if (lumilang_s3_structures & S3_BSP) {   /* room for the parts a tree cuts: the spike sizes by a guess, a converter would know */
        room = (s3_caps_t) { LV_MIN(3u * counts[S3N_ITEMS], S3_ITEMS_MAX), LV_MIN(4u * counts[S3N_VERTS], S3_VERTS_MAX),
                             LV_MIN(3u * counts[S3N_FACES], S3_FACES_MAX), LV_MIN(4u * counts[S3N_IDX], S3_IDX_MAX) };
        counts[S3N_ITEMS] = room.item; counts[S3N_VERTS] = room.vert; counts[S3N_FACES] = room.face; counts[S3N_IDX] = room.idx;
        counts[S3N_TOPS] = room.item;
    }
    return room;
}

/* The scene's and its host group's fields, then its camera and its children, the top-level ones into `ord`. */
/* @cost O(children x kids x pts + items x cls) per build; as s3_child */
static void scene_set_up(s3_t *scene, ctx_t *context, lv_obj_t *object, lumiv_t node)
{
    *scene->host = (shapes_t) { .obj = object, .doc = context->doc, .state = context->state.d, .node = node.h,
                                .last = subtree_last(node), .lay_w = -1, .lay_h = -1, .outline = lumilang_token("outline"),
                                .scope = node.s };
    memcpy(scene->host->active, context->active, sizeof scene->host->active);
    scene->obj = object;
    scene->doc = context->doc;
    scene->state = context->state.d;
    scene->node = node.h;
    scene->scope = node.s;
    scene->lay_w = scene->lay_h = -1;
    s3_camera(scene, context, lumiv_get(node, LUMIK_CAMERA));
    const shapes_t *outer = context->shapes;
    context->shapes = scene->host;
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        uint16_t at = scene->n_item;
        s3_child(scene, context, child, S3_NONE);
        if (scene->n_item > at) scene->ord[scene->n_ord++] = at;
    }
    context->shapes = outer;
}

/* @cost O(children x kids x pts + items x cls) per build; children <= 1024; bounded: S3_BSP adds s3_bsp_new's tree, its own @cost */
static __attribute__((noinline)) void s3_build(ctx_t *context, lv_obj_t *object, lumiv_t node)   // namecheck: ok declared in lumilang_internal.h
{
    unsigned counts[S3N_ALL] = { 0 };
    s3_caps_t room = scene_sizes(node, counts);
    s3_t *scene = s3_new(counts);
    if (!scene) {
        LUMILOG(W, 117, "a 3D group of %u items, %u corners and %u faces is past a cap or out of memory; it is not drawn",
             counts[S3N_ITEMS], counts[S3N_VERTS], counts[S3N_FACES]);
        context->rep->ignored_props++;
        return;
    }
    scene_set_up(scene, context, object, node);
    s3_inner_sides(scene);
    if ((lumilang_s3_structures & S3_BSP) && !s3_bsp_new(scene, &room)) LUMILOG(W, 124, "a 3D group's tree could not be built; it is sorted");
#ifndef LUMILANG_LVGL_MOCK
    s3_tee_edges(scene);
#endif
    s3_sides_now(scene, context);
    scene->next = s_s3;
    s_s3 = scene;
#ifndef LUMILANG_LVGL_MOCK
    s_scene_hit = s3_hit;   /* the press path (lumilang_hit.inc) asks scenes only once one exists */
#endif
    s_scene_retheme = s3_retheme;
    lv_obj_add_event_cb(object, s3_cb, LV_EVENT_DELETE, scene);
    lv_obj_add_event_cb(object, s3_cb, LV_EVENT_SIZE_CHANGED, scene);
    lv_obj_add_event_cb(object, s3_cb, LV_EVENT_DRAW_MAIN, scene);
    lumip_add(context, object, node, LUMIP_SHAPES, false);
}
