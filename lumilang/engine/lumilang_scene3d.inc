/* A `shapes` group with a `camera`: a 3D scene the panel projects, culls, shades and depth-sorts itself. A part of
 * lumilang.c. Every per-update step is integer: world in 1/256 unit, trig and normals Q15/Q14. @req UI-104
 * @lumilang-cap scene3d */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_shadow_math.h"   /* a shadow's hull */

#ifdef __XTENSA__
#define S3_ONCE __attribute__((noinline))   /* once an update: -O2 inlined copies cost an s3 2 KB, the call nothing */
#else
#define S3_ONCE
#endif
#define SCENE_INLINE static inline __attribute__((always_inline))   /* a helper for code written out at each use: no call */
#ifdef CONFIG_COMPILER_OPTIMIZATION_DEBUG
#define SCENE_HOOK_INLINE static inline   /* at -Og, always_inline on a function the hook table reaches is a compile error */
#else
#define SCENE_HOOK_INLINE SCENE_INLINE
#endif
#define S3_FX 8                  /* world units and screen pixels in 1/256 */
#define S3_ONE (1 << S3_FX)
#define S3_NONE 0xFFFFu
#define S3_TOUCH 4               /* 1/256 unit: boxes this far into each other touch (centres kept to 1/100) */
#define SCENE_NORMAL_BITS 14   /* a unit normal or light direction: Q14 */
#define SCENE_NORMAL_ONE (1 << SCENE_NORMAL_BITS)
#define SCENE_SHADE_BITS 28    /* normal·light of 1, as `levels` and a ramp's knots hold it, is 1 << this */
#define SCENE_SHADE_ONE (1 << SCENE_SHADE_BITS)
#define SCENE_LEVEL_MAX (3 * SCENE_SHADE_ONE)   /* hazard: two knots must be under 2^31 apart, as lumim_share_of_255() takes them */
_Static_assert(2LL * (SCENE_LEVEL_MAX + SCENE_SHADE_ONE / 10) <= INT32_MAX, "two knots' distance fits an int32");
#define SCENE_NUMBER_MAX 1e6     /* a number read past this either way is no scene's: 0 */
#define SCENE_PITCH_DEFAULT 30   /* degrees */
#define SCENE_LEAD_STEPS 100     /* a lead end's steps per percent of the group */

/* The limits a scene is held to, all here; lumilangcheck's checkScene3d() refuses a document past them. A world
 * coordinate is an int16 in 1/256 unit, so a scene spans +-127 units. */
#define S3_RAMPS 16              /* distinct shade ramps a scene names; past it an item draws flat (F118) */
#define S3_STEPS 8               /* colours a ramp holds, `name0`..`name7`; `levels` holds one fewer */
#define S3_PTS 16                /* a face's, a line's or a profile's points */
#define SCENE_CORNERS_MAX (2 * S3_PTS) /* a solid's corners, so a shadow hull's or a cut face's */
_Static_assert(SCENE_CORNERS_MAX <= SHADOW_HULL_MAX, "a shadow's corners fit one hull");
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
enum { S3T_NONE, S3T_BOX, S3T_PRISM, S3T_EXTRUDE, S3T_FACE, S3T_LINE, S3T_BILL, S3T_TEXT };

enum { S3F_OPEN = 1, S3F_VIS = 2, S3F_UNDER = 4 };   /* UNDER: a decal covers all of it, so it is not filled */

typedef struct { int16_t x, y; } s3_pt_t;

/* One face of a solid, or a decal's only face: its vertices in g->idx, its outward normal in the item's frame. */
typedef struct {
    uint16_t i0;
    uint8_t n, flags;
    lv_color_t col;            /* a ramp's face: its shade now */
    uint8_t tee;               /* a box face's edges other solids' faces in its plane cover in a T (s3_tee_edges) */
    int16_t nx, ny, nz;        /* Q14 */
    uint32_t snap;             /* edges a later polygon of this update shares (UI-93's seam rule) */
} s3_face_t;

/* Whether item `it` draws a lead: never without the part (s3_lead() refuses one). */
#define S3_LEAD(it) (LUMILANG_SCENE_LEADS && (it)->lead)

/* A face this update fills: seen, and not wholly under a decal. */
static inline bool s3_filled(const s3_face_t *f) { return (f->flags & (S3F_VIS | S3F_UNDER)) == S3F_VIS; }

/* One drawn thing: a solid, a decal (after its parent), a ground face or line, a box at a world point, a shadow. */
typedef struct {
    uint16_t node, v0, f0, kids;   /* kids: decals stored right after it */
    uint16_t parent;               /* a decal's item, S3_NONE at the top */
    uint8_t nv, nf, kind, ramp;    /* ramp: 1 + its shade ramp, 0 a flat colour */
    int8_t on;                     /* a decal's face of its parent, -1 none */
    bool hidden : 1, dyn_hidden : 1, dyn_class : 1, dyn_size : 1;   /* dyn_size: a box's width or height reads state;
                                                                      dyn_class: also a lying label's bound `text` */
    bool live : 1;                 /* what places it reads state or the clock: placed again, kept out of the build's seam rules */
    bool lead : 1, left : 1, pub : 1, pub_ok : 1;   /* a lead; its anchor projects left of the camera; that side published */
    bool flow : 1;                 /* dots ride it (`motion: {kind: flow}`) */
    bool decals_inside : 1;        /* its decals are fixed faces within its world box: they draw nowhere it does not */
    bool place_whole : 1;          /* not a face or line, or its `on-face` or `lead` may read state: placed again as built */
    uint8_t place_axes : 3;        /* the axes (bit 0 x) on which a point reads state: a face or line reads only these again */
    lv_color_t col;                /* flat fill or stroke */
    int16_t width;                 /* a line's stroke, px */
    int16_t cx, cy, cz;            /* centroid, for the sort */
    int16_t lo[3], hi[3];          /* its corners' world box, for the sort's separating planes */
    uint32_t km, place_km;         /* the keys its hidden and paint read, and its place (shapes_key_bits()) */
    int32_t depth;
    s3_pt_t screen_lo, screen_hi;  /* the pixels it and its decals may cover this update, a top-level item's, for the sort */
    uint32_t sig;                  /* what it painted last: faces drawn, steps, colour */
    lv_area_t drawn;               /* x2 < x1: nothing */
    uint16_t bill;                 /* a box's entry in g->bill, S3_NONE otherwise */
    const char *name;              /* its id (what `hit-items` names), or a lead's side key as the scope writes it */
#if LUMILANG_SCENE_SINK
    bool hosted;                   /* the WebGL host draws it: it is not projected, sorted or filled here */
    uint8_t type;                  /* S3T_*: a shadow's faces are made from its solid's corners */
#endif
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

#define SCENE_TEXT_MAX 32          /* bytes a label holds, with its end; a longer one is cut at a letter */
#define SCENE_TEXT_FRACTION 16         /* the map's fixed point: pixels and texels in 1/65536 */
#define SCENE_TEXT_EDGE_MAX (1 << 21)   /* a face edge past 8192 px (Q8) is not drawn: the draw's sums stay in 32 bits */
_Static_assert(LV_TEXT_ALIGN_CENTER == LV_TEXT_ALIGN_LEFT + 1 && LV_TEXT_ALIGN_RIGHT == LV_TEXT_ALIGN_LEFT + 2, "the slack's share is the alignment's step from left");
#define SCENE_TEXT_AREA_MIN 42949673   /* |area scale| below 0.01 px^2 per texel^2 (Q32): an edge-on face is not drawn */

/* One label lying in its parent's face (UI-135): what it says, in what colour and font, and this update's map. Its
 * quad is its parent's own face, not points of its own. */
typedef struct {
    uint8_t length, align;         /* align: LV_TEXT_ALIGN_LEFT, _CENTER, _RIGHT */
    bool plain;                 /* every glyph readable where it lies, and some has ink */
    bool drawn;                 /* the map is valid: not edge-on */
    lv_color_t color;
    const lv_font_t *font;
    int16_t width, ink, rise;   /* in font px: the advances' sum; the letters' ink from lowest to highest; that top above the baseline */
    /* this update's map, Q16 px (the content box): text pixel (u, v) lands at anchor + map[0] u + map[1] v; inverse: its inverse */
    int32_t anchor[2];          /* anchor and map are one run of bytes: the signature takes them whole */
    int32_t map[2][2];
    int32_t inverse[4];        /* texels per px: u = inverse[0] dx + inverse[1] dy, v = inverse[2] dx + inverse[3] dy */
    char text[SCENE_TEXT_MAX];
} scene_text_t;

typedef struct s3_s {
    const luminode_doc_t *doc;
    uint16_t node, scope;
    shapes_t *host;                /* a group of no shapes: expression compiles, its `binding` names and the outline colour */
    uint16_t n_item, n_vert, n_face, n_idx, n_bill, n_ord;   // namecheck: ok the file's short names, renamed with it
    s3_item_t *item;
    int16_t (*wv)[3];              /* world vertices, 1/256 unit */
    s3_pt_t *sv;                   /* their pixels in the content box */
    s3_face_t *face;
    uint16_t *idx, *ord;           /* ord: top-level items in draw order */
    uint16_t *sort_tmp;            /* the depth sort's merge buffer, as long as ord */
    area16_t *reach;               /* content px, x2 < x1: nothing; beside ord: what ord[o] and its decals paint, so a band skips them whole */
    s3_bill_t *bill;
    s3_flow_t *flow;
    uint16_t n_flow;
    scene_text_t *texts;               /* labels lying on a face (UI-135), one entry per `item.bill` */
    uint16_t text_count;
    s3_ramp_t ramp[S3_RAMPS];
    uint8_t n_ramp, n_flat;   // namecheck: ok the file's short names, renamed with it
    uint32_t cam_km, view_km;      /* the keys the angle, and pitch, scale and at, read */   // namecheck: ok the file's short names, renamed with it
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
    bool pub_due;                  /* a lead's side changed: published after the update */
    bool light_live;               /* the lighting reads state or the clock: read again with the view */
    bool view_fixed;               /* pitch, scale and at are literals: the build's reading stands */
    bool ramp_full;                /* F118 said once */
#if LUMILANG_SCENE_SINK
    bool sink;                     /* the WebGL host takes its solids, faces, lines and shadows */
    bool sink_sort;                /* a top-level box or face stays on the CPU: it is sorted among the solids, so they are projected and sorted here too */
    bool sink_cpu;                 /* something of the scene stays on the CPU: the host draws it at its place in the order, from what the CPU left in the frame */
#endif
} s3_t;
static s3_t *s_s3;
#if LUMILANG_SCENE_SINK
static bool s_sink_pick;   /* a press is being answered: the hosted items are projected, sorted and framed too, as the CPU draws them */
/* Whether a sort or a press needs the hosted items projected and framed here. */
static bool scene_sink_wants(const s3_t *scene) { return scene->sink_sort || s_sink_pick; }
/* Whether the host, not this code, projects and frames `item`: hosted, not a flow's dots, and nothing here wants it. */
static bool scene_sink_leaves(const s3_item_t *item, bool wanted) { return item->hosted && !item->flow && !wanted; }
#endif

uint32_t lumilang_s3_faces_drawn;     /* test and bench: faces filled */
#if LUMILANG_TEST_HOOKS
uint32_t lumilang_s3_settles, lumilang_s3_moving_fills;   /* test: settle repaints; faces filled at less than full quality */
uint32_t lumilang_scene_placed_again;                  /* test: live items placed again */
uint32_t lumilang_scene_placed_stale;                  /* test: of those, the ones a read of every axis right after still moved */
int lumilang_s3_moving = -1;          /* test: -1 as its turns come, else the edge quality always: 0 full, 1 whole, 2 cheap */
void (*lumilang_s3_shade_hook)(unsigned face, uint16_t rgb565);   /* test: each shaded face's colour */
#endif

/* ------------------------------------------------------------ fixed point --- */

/* sin of `u` 1/4096 degree, Q15, between fx_sin_deg()'s whole degrees: fixed_sine_q27()'s, floored. */
LUMILANG_HOT static int32_t scene_sine(int32_t steps) { return fixed_sine_q27(steps) >> 12; }

SCENE_INLINE int32_t scene_cosine(int32_t turn) { return scene_sine(turn + 90 * FX_STEPS); }

/* Build-time geometry is single precision: an esp32s3's FPU is, and an esp32c3 links float's soft routines already. */
static int16_t scene_world_units(float value) { return (int16_t) LV_CLAMP(-32767, line_fixed(value, S3_FX), 32767); }

/* ------------------------------------------------------------- the values --- */

/* A number, a binding or an expression, read now; `missing` when `v` is absent, 0 when it reads no number. */
/* @cost O(program) per call; as value_number */
static double s3_number(ctx_t *c, lumiv_t v, double missing)
{
    v = lumiv_val(v);
    if (!lumiv_ok(v)) return missing;
    if (lumiv_is_num(v)) return lumiv_dbl(v);
    c->bound_read = true;
    double n = 0;
    float number = 0.0f;
    if (lumiv_is_expr_binding(v)) {
        value_number(c, v, 0, 0, &number, NULL), n = number_to_double(number);   /* absent keys as 0 */
    } else {
        lumiv_t read = bound(c, v);
        if (lumiv_is_num(read)) n = lumiv_dbl(read);
    }
    return fabs(n) < SCENE_NUMBER_MAX ? n : 0;   /* NaN too */
}

/* s3_number() of `v` as a float, a literal read as one (no soft double on a chip): the one place a scene's number narrows. */
/* @cost O(instr) per call; as s3_number */
static __attribute__((noinline)) float scene_number_float(ctx_t *context, lumiv_t value)
{
    return lumiv_is_num(value) ? lumiv_number(value) : (float) s3_number(context, value, 0);
}

/* A solid's face an `on-face` or an `open` entry names; -1 for none. */
/* @cost O(instr) per call; as s3_number */
static int scene_face_index(ctx_t *context, lumiv_t value)
{
    int index = lumiv_ok(value) ? line_fixed(scene_number_float(context, value), 0) : -1;   /* no double helper (FMT-30) */
    return index >= 0 && index < 32 ? index : -1;
}

/* A `levels` or `ramps` entry as normal·light, read as a float (no double, FMT-30), held to -3..3. @req SEC-22 */
/* @cost O(len) per entry; len <= 40 (LUMINODE_MAX_NUMBER) */
static int32_t scene_level(ctx_t *context, lumiv_t level)
{
    float given = scene_number_float(context, level);
    int32_t read = line_fixed(given, SCENE_SHADE_BITS), held = LV_CLAMP(-SCENE_LEVEL_MAX, read, SCENE_LEVEL_MAX);
    if (held != read) {
        s_guard.camera_held++;
        LUMILOG(W, 232, "a camera's level or ramp entry past -3..3 is held there");
    }
    return held;
}

/* ------------------------------------------------------------- the ramps --- */

/* Where each of `r`'s colours is reached: the middle of its span of the camera's `levels` or its own `ramps` entry. */
/* @cost O(steps) per ramp; steps <= 8; bounded: a level read is one literal of at most 40 bytes */
static void s3_knots(const s3_t *g, ctx_t *context, s3_ramp_t *r)   // namecheck: ok the file's short names, renamed with it
{
    int32_t lv[S3_STEPS - 1];
    uint8_t nl = g->nl;
    memcpy(lv, g->lv, sizeof lv);
    lumiv_t over = lumiv_val(lumiv_get_name(lumiv_get(g->cam, LUMIK_RAMPS), r->name, r->len));
    if (lumiv_is_arr(over)) {
        nl = 0;
        LUMIV_FOREACH(t, over) if (nl < S3_STEPS - 1) lv[nl++] = scene_level(context, t);
    }
    r->n = (uint8_t) LV_MIN(r->n, nl + 1);
    for (int k = 0; k < r->n; k++)
        r->kn[k] = k == 0 ? lv[0] : k == r->n - 1 ? lv[k - 1] : lv[k - 1] / 2 + lv[k] / 2;
    if (r->n == 2) {   /* one level blends over 0.1 either side of it */
        r->kn[0] -= SCENE_SHADE_ONE / 10;
        r->kn[1] += SCENE_SHADE_ONE / 10;
    }
}

/* The members of `styles` named `name` ([0]) and `name0` to `name7` ([1 + step]), the first of each name as lumiv_get_name()
 * finds it, 0 for none, in one walk: a ramp's lookups no longer walk the classes once per step. */
/* @cost O(keys) per call; keys = the document's classes (turntable_house_3d 96) */
static void scene_ramp_classes(lumiv_t styles, const char *name, unsigned length, uint16_t found[1 + S3_STEPS])
{
    memset(found, 0, (1 + S3_STEPS) * sizeof *found);
    if (!lumiv_ok(styles) || luminode_type(styles.d, styles.h) != LUMIN_OBJECT) return;
    for (uint16_t member = luminode_first(styles.d, styles.h); member; member = luminode_next(styles.d, member)) {
        unsigned key_length = 0;
        const char *key = luminode_key_span(styles.d, member, &key_length);
        unsigned at = key_length == length ? 0u : key_length == length + 1u ? (unsigned) (key[length] - '0') + 1u : ~0u;
        if (key && at <= S3_STEPS && !found[at] && !memcmp(key, name, length)) found[at] = member;
    }
}

/* A ramp made from `name0`, `name1`... when `name0` is a class; -1 when it is none, or past S3_RAMPS (F118). */
/* @cost O(steps x keys) per ramp; steps <= 8 */
static int scene_ramp_make(s3_t *scene, ctx_t *context, const char *name, unsigned length)
{
    if (length >= 31u || scene->n_ramp == S3_RAMPS) {
        if (!scene->ramp_full) LUMILOG(W, 118, "a 3D scene names more than %d shade ramps; the rest draw flat", S3_RAMPS);
        scene->ramp_full = true;
        return -1;
    }
    uint16_t found[1 + S3_STEPS];
    scene_ramp_classes(context->styles, name, length, found);
    const luminode_doc_t *doc = context->styles.d;
    s3_ramp_t ramp = { .len = (uint8_t) length };
    unsigned key_length;   /* a name is held as its class's key, which outlives a class value's pick */
    for (int step = 0; step < S3_STEPS && found[1 + step]; step++) {
        if (!step) ramp.name = luminode_key_span(doc, found[1], &key_length);
        ramp.col[ramp.n++] = token_of(lumiv_get(lumiv_in(context->styles, found[1 + step]), LUMIK_FILL_COLOR));
    }
    if (!ramp.n) {   /* a name that is no class is not held */
        if (found[0] && scene->n_flat < S3_RAMPS * 2)
            scene->flat[scene->n_flat++] = (typeof(scene->flat[0])) { luminode_key_span(doc, found[0], &key_length), (uint8_t) length };
        return -1;
    }
    context->bound_read = false;
    s3_knots(scene, context, &ramp);
    if (context->bound_read) {
        scene->light_live = true;
        scene->view_km = UINT32_MAX;   /* the next update's view read notes the keys this ramp's own `ramps` entry reads */
    }
    scene->ramp[scene->n_ramp] = ramp;
    return scene->n_ramp++;
}

/* The ramp named `name`, made on first use when `name0` is a class; -1 when it is no ramp. */
/* @cost O(ramps + steps x keys) per call; ramps <= 16, steps <= 8 */
static int s3_ramp_of(s3_t *g, ctx_t *c, const char *name, unsigned len)   // namecheck: ok the file's short names, renamed with it
{
    for (int k = 0; k < g->n_ramp; k++)
        if (g->ramp[k].len == len && !memcmp(g->ramp[k].name, name, len)) return k;
    for (int k = 0; k < g->n_flat; k++)
        if (g->flat[k].len == len && !memcmp(g->flat[k].name, name, len)) return -1;
    return scene_ramp_make(g, c, name, len);
}

#define S3_NAME_ROOM 48   /* a class name a value picks, as value_class() reads one */

/* The last class name `ref` resolves to, a class value's pick written into `line`, as a span; NULL for none. */
/* @cost O(cls x program) per call; cls <= 8 a node's classes, program <= VALUE_PROGRAM_MAX (255) a class value's */
static const char *s3_last_name(ctx_t *c, lumiv_t ref, unsigned *len, int depth, char *line)
{
    if (depth > LUMILANG_NODE_CLASSES) return NULL;
    ref = lumiv_val(ref);
    if (lumiv_is_str(ref)) return lumiv_span(ref, len);
    const char *out = NULL;
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) {
            unsigned l = 0;
            const char *n = s3_last_name(c, r, &l, depth + 1, line);
            if (n) { out = n; *len = l; }
        }
    } else if (value_is(ref) && (out = value_name(c, ref, line, S3_NAME_ROOM))) {   /* a class value: the name it picks @req FMT-29 */
        *len = (unsigned) strlen(out);
    }
    return out;
}

/* Whether the glyph's bitmap is lv_font_conv's plain table at 1, 2, 4 or 8 bpp, which scene_text_draw reads in place. */
static bool scene_glyph_plain(const lv_font_glyph_dsc_t *glyph)
{
    const lv_font_t *face = glyph->resolved_font;
    const lv_font_fmt_txt_dsc_t *table = face ? face->dsc : NULL;
    return table && face->get_glyph_bitmap == lv_font_get_bitmap_fmt_txt && table->bitmap_format == LV_FONT_FMT_TXT_PLAIN
        && (table->bpp == 1 || table->bpp == 2 || table->bpp == 4 || table->bpp == 8);
}

/* Whether every glyph of the text can be read in place (lv_font_conv's plain table at 1, 2, 4 or 8 bpp), and what it
 * measures: the advances, and the ink's own height above the baseline - a letter may come from a fallback font, so
 * the primary font's line says nothing of where it lies. The mock has no glyph-bitmap API at all (scene_text_draw,
 * the only reader of this answer, is real-LVGL only), so there width is a rough estimate: no shape runs through it. */
/* @cost O(bytes) per text change; bytes < SCENE_TEXT_MAX */
static bool scene_text_measure(scene_text_t *x)
{
    uint32_t at = 0, letter, next;
    int32_t width = 0, top = INT16_MIN, bottom = INT16_MAX;
    while (x->text[at]) {
        lv_text_encoded_letter_next_2(x->text, &letter, &next, &at);
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(x->font, &glyph, letter, next)) return false;   /* LVGL's placeholder box */
        width += glyph.adv_w;
        if (!glyph.box_w || !glyph.box_h) continue;
        top = LV_MAX(top, glyph.ofs_y + glyph.box_h);
        bottom = LV_MIN(bottom, glyph.ofs_y);
        if (!scene_glyph_plain(&glyph)) return false;
    }
    x->width = (int16_t) width;
    x->ink = (int16_t) (top - bottom);
    x->rise = (int16_t) top;
    return top > bottom && width > 0;   /* a text of spaces has no ink to lay out */
}

/* A lying label's colour (the last class stating one wins), its text cut at a letter to SCENE_TEXT_MAX, and what that
 * measures. Its font is always the title role: the quad fits any size, a small table magnified blurs, and the display
 * and numeral roles carry digits only. */
/* @cost O(cls + bytes) per read; cls <= 8, bytes < SCENE_TEXT_MAX */
static void scene_text_read(s3_t *scene, ctx_t *context, s3_item_t *it, lumiv_t node)
{
    scene_text_t *x = &scene->texts[it->bill];
    context->cls_valid = false;
    resolve_node_classes(context, node);
    x->color = token_by_id(LUMIVV_FG);
    for (int index = 0; index < context->n_cls; index++) {
        lumiv_t color = patched(context, cls_node(context, index), LUMIK_COLOR);
        if (lumiv_ok(color)) x->color = token_of(color);
    }
    lumiv_t given = lumiv_get(node, LUMIK_TEXT);
    char buffer[LUMILANG_TEXT_MAX];
    const char *text = node_text(context, LUMIVV_LABEL, given, buffer, sizeof buffer, NULL);
    if (!text) text = "";
    size_t length = utf8_cut_length(text, strlen(text), SCENE_TEXT_MAX - 1);   /* at a letter's first byte */
    memcpy(x->text, text, length);
    x->text[length] = 0;
    x->length = (uint8_t) length;
    x->align = text_align_of(lumiv_get(node, LUMIK_TEXT_ALIGN));   /* LEFT absent or unrecognised, as a 2D label's own default is */
    x->font = font_role_v(LUMIVV_TITLE);
    x->plain = x->font && scene_text_measure(x);
}

/* The face of `item`'s parent solid that `item` lies on; NULL for an item on no solid's face. */
LUMIV_INLINE const s3_face_t *scene_parent_face(const s3_t *scene, const s3_item_t *item)
{
    const s3_item_t *owner = item->parent == S3_NONE ? NULL : &scene->item[item->parent];
    return owner && owner->kind == S3_SOLID && item->on >= 0 && item->on < owner->nf ? &scene->face[owner->f0 + item->on] : NULL;
}

/* A lying label's quad: its parent's own face of its `on-face` index, exactly 4 corners (a cuboid's, a prism's, or
 * an extrusion's side; never an end cap past 4 profile points, which lumilangcheck already refuses). */
/* @cost O(1) per text; bounded: one solid's face lookup */
static void scene_text_new(s3_t *scene, ctx_t *context, lumiv_t node, s3_item_t *it)
{
    if (!LUMILANG_SCENE_TEXT) return (void) (s_part_left_out = "scene-text");   /* the part is left out @req UI-208 */
    const s3_face_t *face = scene_parent_face(scene, it);
    if (!face || face->n != 4) LUMILOG(W, 169, "a label with `lie` needs a solid's own face of 4 corners; it is not drawn");
    it->bill = scene->text_count++;
    it->dyn_class = lumiv_is_bound(lumiv_get(node, LUMIK_TEXT));   /* a bound text is read again each update, as a conditional class is */
    scene_text_read(scene, context, it, node);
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
    if (LUMILANG_SCENE_TEXT && it->bill != S3_NONE) {   /* a label lying on its parent's face (UI-135): S3_BILL returned above, a line never sets `bill` */
        scene_text_read(g, c, it, node);
        return;
    }
    unsigned len = 0;
    char line[S3_NAME_ROOM];
    const char *name = s3_last_name(c, lumiv_get(node, LUMIK_CLASS), &len, 0, line);
    int r = name && it->kind != S3_LINE ? s3_ramp_of(g, c, name, len) : -1;
    it->ramp = (uint8_t) (r + 1);
    if (r >= 0) return;
    union { line_draw_t ld; char room[sizeof(line_draw_t) + 2 * sizeof(lv_point_precise_t)]; } b;
    memset(&b, 0, sizeof b);
    b.ld.color = b.ld.fill_color = g->host->outline;
    b.ld.width = LUMILANG_PX(2);
    line_style_classes(c, &b.ld, node);
    it->col = it->kind == S3_LINE ? b.ld.color : b.ld.fill_color;
    it->width = (int16_t) b.ld.width;
}

/* ------------------------------------------------------------ the build --- */

static bool s3_is_solid(int t) { return t == S3T_BOX || t == S3T_PRISM || t == S3T_EXTRUDE; }

_Static_assert(S3T_FACE + 1 == S3T_LINE && S3T_LINE + 1 == S3T_BILL, "the kinds s3_points() reads are one range, a box its last");
/* How many kinds past a face `type` is: 0 a face, 1 a line, 2 a box, which s3_points() reads; more for the others. */
static inline unsigned scene_points_kind(int type) { return (unsigned) (type - S3T_FACE); }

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
    case LUMIVV_LABEL: return lumiv_is_true(lumiv_get(k, LUMIK_LIE)) ? S3T_TEXT : S3T_NONE;
    default: return S3T_NONE;
    }
}

/* A profile's pair count: the parser packs a `points` list of small (y, z) pairs (luminode_pack_points). */
static unsigned s3_profile_len(lumiv_t pr) { return lumiv_packed_len(pr) ? lumiv_packed_len(pr) : (unsigned) lumiv_len(pr); }

/* @cost O(i + instr) per pair; bounded: lumiv_at walks at most S3_PTS pairs, as s3_number */
static void s3_profile_at(ctx_t *context, lumiv_t pr, unsigned i, float *y, float *z)   // namecheck: ok the file's short names, renamed with it
{
    if (lumiv_packed_len(pr)) {
        uint16_t u, v;
        luminode_packed_pair(pr.d, pr.h, i, &u, &v);
        *y = u / 100.0f;
        *z = v / 100.0f;
        return;
    }
    lumiv_t q = lumiv_at(pr, i);
    *y = scene_number_float(context, lumiv_at(q, 0));
    *z = scene_number_float(context, lumiv_at(q, 1));
}

enum { S3N_ITEMS, S3N_VERTS, S3N_FACES, S3N_IDX, S3N_BILLS, S3N_TOPS, S3N_NAMES, S3N_FLOWS, S3N_TEXTS, S3N_ALL };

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
    if (!LUMILANG_SCENE_SHADOWS || !s3_is_solid(t)) return;
    lumiv_t cast = lumiv_get(k, LUMIK_CAST);
    if (lumiv_is_true(cast)) { *f = 1; *i = SCENE_CORNERS_MAX; }   /* the hull, every corner */
    else if (lumiv_is_bound(cast)) *i = LV_MAX(*i, SCENE_CORNERS_MAX);   /* room for either */
}

/* What one child (and its decals) adds to each of the scene's arrays (S3N_*): what s3_new() sizes them by. */
/* @cost O(kids x pts) per child; kids < S3_ITEMS_MAX (4096; 23 at most in the examples), pts <= 16 */
static void s3_count(lumiv_t k, unsigned n[S3N_ALL])
{
    int t = s3_type(k);
    unsigned v, f, i;
    s3_count_own(k, t, &v, &f, &i);
    n[S3N_BILLS] += t == S3T_BILL;
    n[S3N_TEXTS] += t == S3T_TEXT;
    if (t == S3T_LINE && lumiv_ok(lumiv_get(k, LUMIK_LEAD))) v += 2;   /* a lead's two screen ends */
    n[S3N_FLOWS] += t == S3T_LINE && s3_is_flow(k);
    n[S3N_ITEMS]++; n[S3N_VERTS] += v; n[S3N_FACES] += f; n[S3N_IDX] += i;
    LUMIV_FOREACH(d, lumiv_get(k, LUMIK_CHILDREN)) s3_count(d, n);
}

/* @cost O(instr) per call; three members, as s3_number */
static void s3_xyz(ctx_t *context, lumiv_t v, float out[3])   // namecheck: ok the file's short names, renamed with it
{
    lumiv_t member = lumiv_first(v);
    for (int k = 0; k < 3; k++, member = lumiv_next(member)) out[k] = scene_number_float(context, member);   // namecheck: ok the file's short names, renamed with it
}

/* `vector` scaled to length 1 << SCENE_NORMAL_BITS (`sign` -1 turns it round) and rounded; a zero vector stays 0. */
/* @cost O(1) per call; bounded: three axes */
static void scene_unit(const float vector[3], int sign, int32_t out[3])
{
    float length = sqrtf(vector[0] * vector[0] + vector[1] * vector[1] + vector[2] * vector[2]);
    if (length <= 0) length = 1;
    for (int axis = 0; axis < 3; axis++) out[axis] = sign * line_fixed(vector[axis] / length, SCENE_NORMAL_BITS);
}

/* Newell's normal of face `f`, turned outward from `centre` when `orient`, as Q14. */
/* @cost O(pts) per face; pts <= 16 */
static void s3_normal(s3_t *g, s3_face_t *f, const float centre[3], bool orient)
{
    float n[3] = { 0, 0, 0 }, m[3] = { 0, 0, 0 }, corners = (float) f->n;   /* the mean only orients: one conversion a face */
    for (uint8_t i = 0; i < f->n; i++) {
        const int16_t *a = g->wv[g->idx[f->i0 + i]], *b = g->wv[g->idx[f->i0 + (i + 1) % f->n]];
        n[0] += (float) (a[1] - b[1]) * (float) (a[2] + b[2]);
        n[1] += (float) (a[2] - b[2]) * (float) (a[0] + b[0]);
        n[2] += (float) (a[0] - b[0]) * (float) (a[1] + b[1]);
        for (int k = 0; orient && k < 3; k++) m[k] += (float) a[k] / corners;
    }
    int sign = orient && (n[0] * (m[0] - centre[0]) + n[1] * (m[1] - centre[1]) + n[2] * (m[2] - centre[2])) < 0 ? -1 : 1;
    int32_t unit[3];
    scene_unit(n, sign, unit);
    f->nx = (int16_t) unit[0];
    f->ny = (int16_t) unit[1];
    f->nz = (int16_t) unit[2];
}

/* A face of `it` over its corners `v[0..n)`, or with no `v` its first `n` in order. */
/* @cost O(pts) per face; pts <= 16 */
static void s3_face_add(s3_t *g, s3_item_t *it, const uint16_t *v, uint8_t n)
{
    s3_face_t *f = &g->face[g->n_face++];
    f->i0 = g->n_idx;   /* its flags and shade stay: a face placed again that did not move paints as before */
    f->n = n;
    for (uint8_t corner = 0; corner < n; corner++) g->idx[g->n_idx++] = (uint16_t) (it->v0 + (v ? v[corner] : corner));
    it->nf++;
}

/* A solid's corners in its own frame (x along its length, z up from `position`); how many. */
/* @cost O(pts + instr) per solid; pts <= 16; bounded: lumiv_at walks a 2-element pair, `size` has five members */
static unsigned s3_corners(ctx_t *context, lumiv_t k, int t, float l[2 * S3_PTS][3])   // namecheck: ok the file's short names, renamed with it
{
    float sz[5] = { 1, 1, 1, -1, -1 };
    unsigned ns = 0;
    LUMIV_FOREACH(v, lumiv_get(k, LUMIK_SIZE)) if (ns < 5) sz[ns++] = scene_number_float(context, v);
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
        s3_profile_at(context, pr, i, &l[i][1], &l[i][2]);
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

_Static_assert((S3_ONE & (S3_ONE - 1)) == 0 && S3_ONE <= 65536 && SCENE_CORNERS_MAX <= 256,   /* no shift here: lizard reads two < at file scope as a template and loses the file */
               "a corner count over S3_ONE is an exact float: one division by it rounds as a multiply by S3_ONE and a division by the count do");

/* What a coordinate is divided by to be its share of the mean of `count` corners in 1/256 unit: exact, and the
 * coordinate times S3_ONE is exact too, so the one division rounds the same quotient the two steps did. */
SCENE_INLINE float scene_mean_share(unsigned count) { return (float) count / S3_ONE; }

_Static_assert(offsetof(s3_item_t, col) == offsetof(s3_item_t, on) + 3, "an item's flags fill two bytes: `place_axes` and `place_whole` took spare bits");
_Static_assert(offsetof(s3_item_t, cy) == offsetof(s3_item_t, cx) + sizeof(int16_t) && offsetof(s3_item_t, cz) == offsetof(s3_item_t, cx) + 2 * sizeof(int16_t), "an item's centre is three int16 in a row, x first");

/* An item's centre on `axes` (bit 0 x) from `mean`, the mean of its corners in 1/256 unit. */
/* @cost O(1) per call; bounded: three axes */
SCENE_INLINE void scene_centre_at(s3_item_t *item, const float mean[3], unsigned axes)
{
    for (int axis = 0; axes; axis++, axes >>= 1)
        if (axes & 1u) (&item->cx)[axis] = (int16_t) lroundf(mean[axis]);
}

/* Writes `value` (world units) to coordinate `axis` of corner `vertex`; whether it moved. */
static bool scene_corner_put(s3_t *scene, uint16_t vertex, int axis, float value)
{
    int16_t units = scene_world_units(value);
    bool moved = units != scene->wv[vertex][axis];
    scene->wv[vertex][axis] = units;
    return moved;
}

/* A solid's corners about its `position` (axis-aligned: no document turns one), and its faces; a shadow's one hull face.
 * Whether a corner, an open face or `cast` differs from what it held. */
/* @cost O(corners + open + faces x pts) per solid; corners <= 32 (SCENE_CORNERS_MAX), faces <= S3_PTS + 2, pts <= 16 a face (s3_normal), open = its `open` list */
static bool s3_solid(s3_t *g, ctx_t *context, lumiv_t k, s3_item_t *it, int t)   // namecheck: ok the file's short names, renamed with it
{
    float at[3], local[SCENE_CORNERS_MAX][3], mean[3] = { 0, 0, 0 };
    s3_xyz(context, lumiv_get(k, LUMIK_POSITION), at);
    unsigned count = s3_corners(context, k, t, local);
    lumiv_t cast = lumiv_get(k, LUMIK_CAST);
    if (!LUMILANG_SCENE_SHADOWS && lumiv_ok(cast)) s_part_left_out = "scene-shadows";   /* the part is left out @req UI-208 */
    context->bound_read |= lumiv_is_bound(cast);
    uint8_t kind = LUMILANG_SCENE_SHADOWS && truthy(context, cast) ? S3_CAST : S3_SOLID;
    bool changed = kind != it->kind;
    it->kind = kind;
    float share = scene_mean_share(count);
    for (unsigned corner = 0; corner < count; corner++) {
        float world[3] = { at[0] + local[corner][0], at[1] + local[corner][1], at[2] + local[corner][2] };
        for (int axis = 0; axis < 3; axis++) {
            changed |= scene_corner_put(g, (uint16_t) (it->v0 + corner), axis, world[axis]);
            mean[axis] += world[axis] / share;
        }
    }
    it->nv = (uint8_t) count;
    scene_centre_at(it, mean, 7);
    if (kind == S3_CAST) {   /* s3_item_frame() writes the hull's corners each update */
        s3_face_t *hull = &g->face[g->n_face++];
        if (changed) *hull = (s3_face_t) { 0 };   /* a solid's face's shade is not the shadow's; the frame writes the rest */
        hull->i0 = g->n_idx;
        it->nf = 1;
        return changed;
    }
    uint32_t open = 0;
    LUMIV_FOREACH(o, lumiv_get(k, LUMIK_OPEN)) {
        int face = scene_face_index(context, o);
        if (face >= 0) open |= 1u << face;
    }
    s3_faces(g, it, t);
    for (uint8_t index = 0; index < it->nf; index++) {
        s3_face_t *face = &g->face[it->f0 + index];
        uint8_t flags = (uint8_t) ((face->flags & ~S3F_OPEN) | (open >> index & 1u ? S3F_OPEN : 0));
        changed |= flags != face->flags;
        face->flags = flags;
        s3_normal(g, face, mean, true);
    }
    return changed;
}

/* Item `k`'s points (a box's one `position`), as many as the build counted (`nv`), read now; whether a corner moved.
 * Not `whole`, a live face or line placed again: only its axes on which a point reads state are read (the build
 * notes them here, by `bound_read`), the others' corners and centre stand, as does its face. */
/* @cost O(pts x instr) per item; pts <= 16; bounded: three coordinates a point, as s3_number */
static bool s3_points(s3_t *g, ctx_t *c, lumiv_t k, s3_item_t *it, bool whole)   // namecheck: ok the file's short names, renamed with it
{
    lumiv_t point = it->kind == S3_BILL ? lumiv_get(k, LUMIK_POSITION) : lumiv_first(lumiv_get(k, LUMIK_POINTS));
    unsigned count = it->nv, axes = it->place_axes, noted = 0;   /* every axis at the build */
    float mean[3] = { 0, 0, 0 }, share = scene_mean_share(count);
    int16_t *corner = g->wv[it->v0];
    bool moved = false, read = c->bound_read;
    for (unsigned left_points = count; left_points; corner += 3) {
        lumiv_t member = lumiv_first(point);
        for (unsigned axis = 0, left = axes; left; axis++, member = lumiv_next(member)) {   /* no step past the last axis read */
            if (left & 1u) {
                c->bound_read = false;
                float coordinate = scene_number_float(c, member);
                if (c->bound_read) noted |= 1u << axis;
                int16_t units = scene_world_units(coordinate);
                moved |= units != corner[axis];
                corner[axis] = units;
                mean[axis] += coordinate / share;
            }
            if (!(left >>= 1)) break;
        }
        if (--left_points) point = lumiv_next(point);
    }
    c->bound_read = read || noted;
    it->place_axes = (uint8_t) noted;   /* those just read, or fewer: a literal stays one */
    scene_centre_at(it, mean, axes);
    if (it->kind != S3_FACE || count < 3) return moved;
    if (whole) s3_face_add(g, it, NULL, (uint8_t) count);
    s3_normal(g, &g->face[it->f0], mean, false);
    return moved;
}

/* A lead (`lead`: its screen end left and right of the camera, in % of the group): the ends kept after its points
 * in 1/100 %, placed by s3_layout(); drawn from its last point to the end on the side that point projects to.
 * Whether an end moved. */
/* @cost O(instr) per lead; bounded: two ends of two coordinates */
static bool s3_lead(s3_t *g, ctx_t *context, lumiv_t k, s3_item_t *it)   // namecheck: ok the file's short names, renamed with it
{
    lumiv_t to = lumiv_get(k, LUMIK_LEAD);
    if (!LUMILANG_SCENE_LEADS) {   /* the part is left out @req UI-208 */
        if (lumiv_ok(to)) s_part_left_out = "scene-leads";
        return false;
    }
    if (!lumiv_is_arr(to) || lumiv_len(to) != 2 || !it->nv) return false;
    it->lead = true;
    bool moved = false;
    for (unsigned end = 0; end < 2; end++)
        for (unsigned axis = 0; axis < 2; axis++) {
            long steps = lroundf(scene_number_float(context, lumiv_at(lumiv_val(lumiv_at(to, end)), axis)) * SCENE_LEAD_STEPS);
            int16_t held = (int16_t) LV_CLAMP(-32767, steps, 32767);
            int16_t *kept = &g->wv[it->v0 + it->nv + end][axis];
            moved |= held != *kept;
            *kept = held;
        }
    return moved;
}

/* Where item `k` of kind `t` is, read now: the face it lies on, a solid's corners and faces, a face's or line's points
 * and lead, a box's point. Whether any of it differs from what it held. The build's one reading, run again for a live item. */
/* @cost O(pts x instr + corners + faces x pts) per item; as s3_solid and s3_points */
static bool scene_item_place(s3_t *scene, ctx_t *context, lumiv_t node, s3_item_t *item, int type)
{
    s_tr_bits = 0;
    int on = scene_face_index(context, lumiv_get(node, LUMIK_ON_FACE));
    bool changed = on != item->on;
    item->on = (int8_t) on;
    bool whole = context->bound_read;   /* at the build `bound_read` is this item's own; later the flag is set already */
    if (s3_is_solid(type)) {
        changed |= s3_solid(scene, context, node, item, type);
    } else if (type == S3T_FACE || type == S3T_LINE) {
        changed |= s3_points(scene, context, node, item, true);
        if (type == S3T_LINE) changed |= s3_lead(scene, context, node, item);
    } else if (type == S3T_BILL) {
        changed |= s3_points(scene, context, node, item, true);
        memcpy(&item->cx, scene->wv[item->v0], sizeof scene->wv[0]);   /* its centre is its point, as held */
    }
    if (whole || S3_LEAD(item)) item->place_whole = true;
    item->place_km = s_tr_bits;
    return changed;
}

/* A live item placed again in its own faces and indices; whether it changed. */
/* @cost O(pts x instr + corners + faces x pts + items) per item; as scene_item_place; the order restarts when `cast` flips */
static bool scene_item_again(s3_t *scene, ctx_t *context, lumiv_t node, s3_item_t *item)
{
#if LUMILANG_TEST_HOOKS
    lumilang_scene_placed_again++;
#endif
    if (!item->place_whole) {   /* a face or line only points of which read state */
        s_tr_bits = 0;
        bool moved = s3_points(scene, context, node, item, false);
        item->place_km = s_tr_bits;
#if LUMILANG_TEST_HOOKS
        int16_t centre[3];   /* an axis left out held a literal: every axis read now moves no corner and no centre */
        uint8_t axes = item->place_axes;
        memcpy(centre, &item->cx, sizeof centre);
        item->place_axes = 7;
        if (s3_points(scene, context, node, item, false) || memcmp(centre, &item->cx, sizeof centre) || item->place_axes != axes) lumilang_scene_placed_stale++;
        item->place_axes = axes;
#endif
        return moved;
    }
    uint16_t faces = scene->n_face, indices = scene->n_idx;
    uint8_t kind = item->kind;
    scene->n_face = item->f0;
    if (item->nf) scene->n_idx = scene->face[item->f0].i0;
    item->nf = 0;
    bool changed = scene_item_place(scene, context, node, item, s3_type(node));
    scene->n_face = faces;
    scene->n_idx = indices;
    if (item->kind != kind)   /* a shadow ends the run the sort orders: it starts again from the document's order, as built */
        for (uint16_t top = 0, order = 0; order < scene->n_ord; top = (uint16_t) (top + 1u + scene->item[top].kids)) scene->ord[order++] = top;
    return changed;
}

/* A flow line's 2D flow state, as apply_flow() reads `motion` (count, bound value and its range); its anim starts at
 * the first update that reads the value. Off where the display draws no flow. */
/* @cost O(len) per flow; as bound_range_of */
static void s3_flow_new(s3_t *g, ctx_t *c, lumiv_t k, s3_item_t *it)
{
    if (!LUMILANG_FLOWS) return (void) (s_part_left_out = "flows");   /* the part is left out @req UI-208 */
    c->rep->motion_declared++;
    if (!lumilang_motion_draws(lumilang_theme_cfg()->display, "flow") || it->nv < 2) return;
    line_draw_t *ld = calloc(1, sizeof *ld + it->nv * sizeof ld->pt[0] + sizeof(line_ext_t));
    if (!ld) return;
    lumiv_t mo = lumiv_get(k, LUMIK_MOTION);
    int32_t cnt = lumiv_int(lumiv_get(mo, LUMIK_COUNT), 3);
    ld->x = (line_ext_t *) ((char *) ld + sizeof *ld + it->nv * sizeof ld->pt[0]);
    ld->n = ld->n_alloc = it->nv;
    ld->flow_active = true;
    ld->x->flow_count = (uint8_t) clampi(cnt, 1, LUMILANG_FLOW_COUNT_MAX);
    bound_range_t range = bound_range_of(lumiv_get(mo, LUMIK_VALUE));
    ld->x->flow_min = range.min;
    ld->x->flow_max = range.max;
    line_flow_keep(ld);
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
    lumiv_t magnitude = lumiv_get(lumiv_get(node, LUMIK_MOTION), LUMIK_VALUE);
    int32_t reading = lumiv_ok(magnitude) ? bound_value_reading(c, magnitude, bound_range_of(magnitude), ld->x->flow_min) : ld->x->flow_max;
    uint32_t was = ld->x->flow_loop_ms;
    uint16_t mag = ld->x->flow_mag;
    uint32_t loop = line_flow_loop_for(ld, reading);
    line_flow_retime(ld, g->item[k].hidden ? 0 : loop, false);
    return was != ld->x->flow_loop_ms || mag != ld->x->flow_mag;
}

/* The flow lines' points, stroke and colour from the projection, in the scene's own box as a `line`'s are. */
/* @cost O(flows x pts) per update; flows a handful, pts <= 16 */
/* @lv-obj-del FH1 s3_flow_pts.arm: lv_obj_get_content_coords lv_obj_get_coords -> none */
static void s3_flow_pts(s3_t *g)
{
    lv_area_t o, cc;
    group_coords(g->host, &o, &cc);   /* a record's box (lumilang_tree_kinds.inc) */
    for (uint16_t f = 0; f < g->n_flow; f++) {
        const s3_item_t *it = &g->item[g->flow[f].item];
        line_draw_t *ld = g->flow[f].ld;
        ld->color = it->col;
        ld->width = it->width;
        for (unsigned point = 0; point < ld->n; point++)
            ld->pt[point] = (lv_point_precise_t) { g->sv[it->v0 + point].x + cc.x1 - o.x1, g->sv[it->v0 + point].y + cc.y1 - o.y1 };
    }
}

/* Item `k`'s world box (a box with boxes of its own: theirs too, its centre the middle). Its kids' first. */
/* @cost O(pts + kids) per item; pts <= 32 */
static void s3_bounds(s3_t *g, uint16_t k)   // namecheck: ok the file's short names, renamed with it
{
    s3_item_t *it = &g->item[k];
    for (int a = 0; a < 3; a++) {
        it->lo[a] = INT16_MAX;
        it->hi[a] = INT16_MIN;
        for (uint16_t i = it->v0; i < it->v0 + it->nv; i++) {
            it->lo[a] = LV_MIN(it->lo[a], g->wv[i][a]);
            it->hi[a] = LV_MAX(it->hi[a], g->wv[i][a]);
        }
    }
    if (it->kind != S3_BILL || !it->kids) return;
    for (uint16_t d = (uint16_t) (k + 1); d <= k + it->kids; d++)   /* a drawing of boxes: the world box of their points */
        for (int a = 0; a < 3; a++) {
            it->lo[a] = LV_MIN(it->lo[a], g->item[d].lo[a]);
            it->hi[a] = LV_MAX(it->hi[a], g->item[d].hi[a]);
        }
    for (int axis = 0; axis < 3; axis++) (&it->cx)[axis] = (int16_t) ((it->lo[axis] + it->hi[axis]) / 2);
}

/* Whether decal `d` is face `f`'s own outline: as many corners, each on one of the face's. */
/* @cost O(pts^2) per decal; pts <= 16 */
static bool s3_decal_is_face(const s3_t *g, const s3_item_t *d, const s3_face_t *f)
{
    if (d->kind != S3_FACE || d->live || d->nv != f->n) return false;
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
/* @cost O(kids x pts^2) per solid; kids < S3_ITEMS_MAX (4096; 23 at most in the examples), pts <= 16 */
static void s3_cover_faces(s3_t *g, uint16_t self)
{
    s3_item_t *it = &g->item[self];
    if (it->kind != S3_SOLID || it->live) return;
    for (uint16_t decal = (uint16_t) (self + 1); decal <= self + it->kids; decal = (uint16_t) (decal + 1 + g->item[decal].kids)) {
        const s3_item_t *d = &g->item[decal];
        if (d->on >= 0 && d->on < it->nf && s3_decal_is_face(g, d, &g->face[it->f0 + d->on])) g->face[it->f0 + d->on].flags |= S3F_UNDER;
    }
}

/* Whether item `self`'s decals are fixed faces within its world box: they draw nowhere it does not. */
/* @cost O(kids) per item; kids < S3_ITEMS_MAX (4096; 23 at most in the examples); bounded: three axes */
static bool scene_decals_inside(const s3_t *scene, uint16_t self)
{
    const s3_item_t *item = &scene->item[self];
    for (uint16_t decal = (uint16_t) (self + 1); decal <= self + item->kids; decal++) {
        const s3_item_t *inner = &scene->item[decal];
        if (inner->kind != S3_FACE || inner->live || item->live) return false;
        for (int axis = 0; axis < 3; axis++)
            if (inner->lo[axis] < item->lo[axis] - S3_TOUCH || inner->hi[axis] > item->hi[axis] + S3_TOUCH) return false;
    }
    return true;
}

/* @cost O(kids x pts x pts) per child; kids < S3_ITEMS_MAX (4096; 23 at most in the examples), pts <= 32: a decal is matched corner by corner to the face it names; a scene's sum is items x depth x pts x pts, depth <= LUMINODE_MAX_DEPTH (32); measured linear in decals and in depth (3.8 k Ir a level a child) */
static void s3_child(s3_t *g, ctx_t *c, lumiv_t k, uint16_t parent)
{
    int t = s3_type(k);
    if (t == S3T_NONE) {
        LUMILOG(W, 116, "a 3D scene draws cuboid, prism, extrusion, face, polyline and box; a child is not drawn");
        c->rep->ignored_props++;
        return;
    }
    s3_item_t *it = &g->item[g->n_item++];
    uint16_t self = (uint16_t) (g->n_item - 1), first_index = g->n_idx;
    *it = (s3_item_t) { .node = k.h, .v0 = g->n_vert, .f0 = g->n_face, .on = -1, .parent = parent, .bill = S3_NONE,
                        .kind = t == S3T_LINE ? S3_LINE : t == S3T_BILL ? S3_BILL : S3_FACE, .drawn = { 0, 0, -1, -1 },
                        .place_whole = scene_points_kind(t) > 1u, .place_axes = 7 };
#if LUMILANG_SCENE_SINK
    it->type = (uint8_t) t;
#endif
    if (t == S3T_BILL) it->bill = g->n_bill++;
    unsigned corners, faces, indices;
    s3_count_own(k, t, &corners, &faces, &indices);
    if (scene_points_kind(t) <= 2u) it->nv = (uint8_t) LV_MIN(corners, S3_PTS);   /* s3_points() reads this many: a box's one */
    c->bound_read = false;
    scene_item_place(g, c, k, it, t);
    it->live = c->bound_read;   /* placing it read the state or the clock */
    g->n_face = (uint16_t) (it->f0 + faces);   /* a bound `cast` fills less than its room */
    g->n_idx = (uint16_t) (first_index + indices);
    g->n_vert = (uint16_t) (g->n_vert + it->nv + (S3_LEAD(it) ? 2 : 0));
    if (t == S3T_BILL) it->dyn_size = lumiv_is_bound(lumiv_get(k, LUMIK_WIDTH)) || lumiv_is_bound(lumiv_get(k, LUMIK_HEIGHT));
    if (t == S3T_LINE && s3_is_flow(k)) s3_flow_new(g, c, k, it);
    if (t == S3T_TEXT) scene_text_new(g, c, k, it);
    lumiv_t h = lumiv_get(k, LUMIK_HIDDEN);
    it->dyn_hidden = lumiv_is_bound(h);
    it->dyn_class |= class_is_conditional(lumiv_get(k, LUMIK_CLASS), 0);
    it->hidden = truthy(c, h);
    it->name = S3_LEAD(it) ? scoped_name(c, P(c, lumiv_get(k, LUMIK_SIDE), LUMIK_SET), LUMIS_KEY) : name_of(c, P(c, k, LUMIK_ID));
    if (it->flow) s3_flow_tune(g, c, self, k);   /* its dots start with the build, as a line's do */
    LUMIV_FOREACH(d, lumiv_get(k, LUMIK_CHILDREN)) s3_child(g, c, d, self);
    g->item[self].kids = (uint16_t) (g->n_item - self - 1);
    s3_bounds(g, self);
    g->item[self].decals_inside = scene_decals_inside(g, self);
    s3_cover_faces(g, self);
}

/* Whether item `it` is an untapered cuboid that always shows: every corner on its world box's, no `hidden`. */
/* @cost O(1) per item; bounded: 8 corners by 3 axes */
static bool s3_is_block(const s3_t *g, const s3_item_t *it)
{
    if (it->kind != S3_SOLID || it->nv != 8 || it->nf != 5 || it->hidden || it->dyn_hidden || it->live) return false;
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
    uint32_t covered = 0, area = (uint32_t) (a->hi[across] - a->lo[across]) * (uint32_t) (a->hi[along] - a->lo[along]);   /* sides < 2^16 */
    uint8_t count = 0;
    for (uint16_t o = 0; o < g->n_ord; o++) {
        const s3_item_t *b = &g->item[g->ord[o]];
        if (b == a || LV_ABS((upper ? b->lo[axis] : b->hi[axis]) - plane) > S3_TOUCH || !s3_is_block(g, b)) continue;
        int16_t *r = rect[count];
        r[0] = LV_MAX(b->lo[across], a->lo[across]); r[1] = LV_MIN(b->hi[across], a->hi[across]);
        r[2] = LV_MAX(b->lo[along], a->lo[along]); r[3] = LV_MIN(b->hi[along], a->hi[along]);
        if (r[1] - r[0] <= S3_TOUCH || r[3] - r[2] <= S3_TOUCH) continue;   /* beside it, or touching an edge */
        if (s3_rect_overlaps(rect, count, r) || ++count == S3_COVERERS) return false;
        uint32_t piece = (uint32_t) (r[1] - r[0]) * (uint32_t) (r[3] - r[2]);
        covered = covered + piece < covered ? UINT32_MAX : covered + piece;   /* past 2^32 it covers any area */
    }
    /* every gap a corner's rounding leaves is under S3_TOUCH wide: allow that much along the whole perimeter */
    uint32_t seam = S3_TOUCH * 2 * (uint32_t) ((a->hi[across] - a->lo[across]) + (a->hi[along] - a->lo[along]));
    return count && (area <= seam || covered >= area - seam);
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

/* The ranges a camera's numbers are held to, whole numbers: a call names one, it passes no doubles. */
enum { SCENE_HELD_PITCH, SCENE_HELD_SCALE, SCENE_HELD_AT, SCENE_HELD_SHADOW };
static const struct { int16_t least, most; const char *what; } SCENE_HELD[] = {
    [SCENE_HELD_PITCH] = { 0, 90, "pitch" }, [SCENE_HELD_SCALE] = { 0, S3_SCALE_MAX, "scale" },
    [SCENE_HELD_AT] = { -S3_AT_MAX, S3_AT_MAX, "at" }, [SCENE_HELD_SHADOW] = { -255, 255, "shadow reach" },
};

/* `value` held to range `range` of SCENE_HELD, a NaN to its least. */
static float scene_number_held(double value, unsigned range)
{
    double least = SCENE_HELD[range].least, most = SCENE_HELD[range].most, held = least;
    if (value >= least) {
        if (value <= most) return (float) value;
        held = most;
    }
    s_guard.camera_held++;
    LUMILOG(W, 131, "a camera's %s of %.0f is outside %.0f..%.0f: %.0f used", SCENE_HELD[range].what, value, least, most, held);
    return (float) held;
}

/* A shadow's offset per unit of height: +-255 keeps s3_project()'s int16 height times it in int32. */
static __attribute__((noinline)) int32_t scene_shadow_offset(float slope)
{
    return line_fixed(scene_number_held(slope, SCENE_HELD_SHADOW), S3_FX);
}

/* The light, the shadow it casts, the levels and every ramp's knots, each read now. */
/* @cost O(ramps x steps x instr + overrides x instr) per read; ramps <= 16, steps <= 8; bounded: an entry is one program */
static void scene_light(s3_t *scene, ctx_t *context)
{
    float light[3] = { -0.7f, 0.45f, 0.6f };
    lumiv_t given = lumiv_get(scene->cam, LUMIK_LIGHT);
    if (lumiv_ok(given)) s3_xyz(context, given, light);
    _Static_assert(offsetof(s3_t, sd) == offsetof(s3_t, su) + sizeof(int32_t), "a shadow's two offsets are written as an array");
    int32_t toward[3];
    scene_unit(light, 1, toward);
    scene->lu = toward[0];
    scene->ld = toward[1];
    scene->lz = toward[2];
    float shadow = LUMILANG_SCENE_SHADOWS ? scene_number_float(context, lumiv_get(scene->cam, LUMIK_SHADOW)) : 0;
    for (int axis = 0; LUMILANG_SCENE_SHADOWS && axis < 2; axis++) (&scene->su)[axis] = light[2] > 0 ? scene_shadow_offset(-light[axis] / light[2] * shadow) : 0;
    scene->nl = 0;
    LUMIV_FOREACH(level, lumiv_get(scene->cam, LUMIK_LEVELS)) if (scene->nl < S3_STEPS - 1) scene->lv[scene->nl++] = scene_level(context, level);
    for (int k = 0; k < scene->n_ramp; k++) s3_knots(scene, context, &scene->ramp[k]);   // namecheck: ok the file's short names, renamed with it
}

/* Pitch, scale and at read now; whether one changed. None of them reading state (`bound_read`, false before the build's
 * call) notes the view as fixed. */
/* @cost O(instr) per read; bounded: five values, each one program */
static bool scene_view_read(s3_t *g, ctx_t *c)   // namecheck: ok the file's short names, renamed with it
{
    int32_t pitch = line_fixed(scene_number_held(s3_number(c, lumiv_get(g->cam, LUMIK_PITCH), SCENE_PITCH_DEFAULT), SCENE_HELD_PITCH), 12);   /* FX_STEPS = 2^12 */
    bool changed = pitch != g->pitch;
    g->pitch = pitch;
    g->sp = scene_sine(pitch);
    g->cp = scene_cosine(pitch);
    lumiv_t scale = lumiv_get(g->cam, LUMIK_SCALE), at = lumiv_get(g->cam, LUMIK_AT);
    for (unsigned axis = 0; axis < 2; axis++) {
        float scale_held = scene_number_held(s3_number(c, lumiv_at(scale, axis), 0), SCENE_HELD_SCALE);
        float at_held = scene_number_held(s3_number(c, lumiv_at(at, axis), 0), SCENE_HELD_AT);
        changed |= scale_held != g->scale[axis] || at_held != g->at[axis];
        g->scale[axis] = scale_held;
        g->at[axis] = at_held;
    }
    if (!c->bound_read) g->view_fixed = true;   /* never unset: an earlier read of the update may have set `bound_read` */
    return changed;
}

/* The camera read now: pitch, scale and at unless they are literals, position, and its lighting; whether one changed. */
/* @cost O(ramps x steps x instr) per read; ramps <= 16, steps <= 8; bounded: a value is one program, as scene_light */
static bool s3_view(s3_t *g, ctx_t *c)
{
    bool changed = false;
#if LUMILANG_TEST_HOOKS
    if (scene_view_read(g, c)) {   /* test: a fixed view read again does not change */
        if (g->view_fixed && g->lay_w >= 0) lumilang_scene_placed_stale++;
        changed = true;
    }
#else
    if (!g->view_fixed) changed = scene_view_read(g, c);
#endif
    float shift[3];
    s3_xyz(c, lumiv_get(g->cam, LUMIK_POSITION), shift);
    for (unsigned axis = 0; axis < 3; axis++) {
        int32_t position = scene_world_units(shift[axis]);
        changed |= position != g->shift[axis];
        g->shift[axis] = position;
    }
    if (g->light_live) scene_light(g, c);   /* a live lighting counts as moved: what it shades is painted again */
    return changed || g->light_live;
}

/* The camera as it reads now, before its first turn. */
/* @cost O(ramps x steps x instr) per build; as s3_view */
static void s3_camera(s3_t *g, ctx_t *c, lumiv_t cam)
{
    g->cam = cam;
    g->angle = lumiv_get(cam, LUMIK_ANGLE);
    if (!LUMILANG_SCENE_TURN && lumiv_ok(g->angle) && !lumiv_is_num(lumiv_val(g->angle))) s_part_left_out = "scene-turn";   /* the part is left out @req UI-208 */
    c->bound_read = false;
    s3_view(g, c);   /* light_live is still false: the lighting is read once, here */
    c->bound_read = false;
    scene_light(g, c);
    g->light_live = c->bound_read;   /* a ramp made later adds its own (scene_ramp_make()) */
    g->turn = INT32_MIN;
}

LUMILANG_HOT_BEGIN   /* what a drag step runs: -O2 on a LUMILANG_LEAN board, the build and the widget -Os */
static void s3_pub_arm(s3_t *g);   /* also ends the marker for tools that read declarations */
/* ------------------------------------------------------------ an update --- */

/* The camera's turn, 1/4096 degree: fmodf(angle, 360) rounded, from the float's bits (a NaN or infinity reads 0). */
/* @cost O(instr) per update; instr <= 64, as value_number; the reduction's loops are bounded (53 bits, 88 doublings) */
__attribute__((noinline))   /* one float-to-double widening, not one per caller */
static S3_ONCE int32_t s3_turn(const s3_t *g, ctx_t *c)
{
    return fixed_turn_steps_double(scene_number_float(c, g->angle));
}

#define S3_HELD 0x3FFFFFFF   /* Q8 px a point is held to: past it s3_project() clamps it off the glass and scene_text_map() refuses it */   // namecheck: ok S3_HELD: this file's s3_ prefix

/* Whether |`value`| <= `bound`, INT32_MIN included. */
static inline bool s3_within(int32_t value, uint32_t bound)   // namecheck: ok s3_within: this file's s3_ prefix
{
    return (uint32_t) value + bound <= 2 * bound;
}

/* `base` + (two-word `high`:`low` >> S3_FX, floored) into `out`: Q8 px as two words, the high one first. */
static void s3_wide_add(uint32_t out[2], const uint32_t base[2], uint32_t high, uint32_t low)   // namecheck: ok s3_wide_add: this file's s3_ prefix
{
    uint32_t shifted = high << (32 - S3_FX) | low >> S3_FX;
    out[1] = base[1] + shifted;
    out[0] = base[0] + (uint32_t) ((int32_t) high >> S3_FX) + (out[1] < shifted);
}

/* Two-word Q8 px `value` held to +-S3_HELD. */
static int32_t s3_held(const uint32_t value[2])   // namecheck: ok s3_held: this file's s3_ prefix
{
    int32_t low = (int32_t) value[1];
    if ((int32_t) value[0] == low >> 31 && s3_within(low, S3_HELD)) return low;
    return (int32_t) value[0] < 0 ? -S3_HELD : S3_HELD;
}

/* World (x, y, z)'s point at turn (cosine, sine), Q8 px from `base`, unrounded: x then y, two words each (s3_wide_add()):
 * the camera's `position` from the scene's origin, then a label's corners. */
/* two words: a vertex times a wide layout's scale passes int32 (A-crafted F6, fuzz #2037) */
static __attribute__((noinline)) void scene_point(const s3_t *scene, const int32_t world[3], int32_t cosine, int32_t sine, const uint32_t base[4], uint32_t out[4])
{
    int32_t right = (world[0] * cosine + world[1] * sine) >> 15, depth = (world[1] * cosine - world[0] * sine) >> 15;   /* int16 world (scene_world_units) by a Q15 turn */
    uint32_t high, low;
    fixed_multiply_signed(right, scene->kx, &high, &low);
    s3_wide_add(&out[0], &base[0], high, low);
    fixed_cross_wide(depth, scene->kd, world[2], scene->kz, &high, &low);
    s3_wide_add(&out[2], &base[2], high, low);
}

/* The camera's `position` from the scene's origin at turn (cosine, sine), as scene_point() gives it. */
static void s3_origin(const s3_t *g, int32_t cosine, int32_t sine, uint32_t origin[4])   // namecheck: ok s3_origin, g: this file's s3_ prefix and its own parameter names
{
    const uint32_t base[4] = { (uint32_t) (g->ox >> 31), (uint32_t) g->ox, (uint32_t) (g->oy >> 31), (uint32_t) g->oy };
    scene_point(g, g->shift, cosine, sine, base, origin);
}

/* Every vertex's pixel at turn (cs, sn); a shadow's moved along the light by its height. */
/* @cost O(verts) per update; verts <= 4096; bounded: the inner loop walks one item's own vertices */
static void s3_project(s3_t *g, int32_t cs, int32_t sn)
{
    uint32_t origin[4];
    s3_origin(g, cs, sn, origin);
    const int32_t origin_x = s3_held(&origin[0]), origin_y = s3_held(&origin[2]);
    bool narrow = s3_within(origin_x, 1u << 29) && s3_within(origin_y, 1u << 29) && s3_within(g->kx, 16383) && s3_within(g->kd, 16383) && s3_within(g->kz, 16383);
#if LUMILANG_SCENE_SINK
    const bool wanted = scene_sink_wants(g);
#endif
    for (uint16_t k = 0; k < g->n_item; k++) {
        const s3_item_t *it = &g->item[k];
#if LUMILANG_SCENE_SINK
        if (scene_sink_leaves(it, wanted)) continue;   /* the host projects it */
#endif
        bool cast = LUMILANG_SCENE_SHADOWS && it->kind == S3_CAST;
        for (uint16_t i = it->v0; i < it->v0 + it->nv; i++) {
            int32_t x = g->wv[i][0], y = g->wv[i][1], z = g->wv[i][2];
            int32_t u = (x * cs + y * sn) >> 15, d = (y * cs - x * sn) >> 15;
            if (cast) {
                u += (z * g->su) >> S3_FX;
                d += (z * g->sd) >> S3_FX;
                z = 0;
            }
            int32_t px, py;
            if (narrow && s3_within(u, 65535) && s3_within(d, 65535)) {   /* |u|, |d| < 2^16, |z| <= 2^15, scales < 2^14: products in int32 */
                px = origin_x + ((u * g->kx) >> S3_FX);
                py = origin_y + ((d * g->kd - z * g->kz) >> S3_FX);
            } else {
                uint32_t high, low, at[2];
                fixed_multiply_signed(u, g->kx, &high, &low);
                s3_wide_add(at, &origin[0], high, low);
                px = s3_held(at);
                fixed_cross_wide(d, g->kd, z, g->kz, &high, &low);
                s3_wide_add(at, &origin[2], high, low);
                py = s3_held(at);
            }
            px = (px + S3_ONE / 2) >> S3_FX;
            py = (py + S3_ONE / 2) >> S3_FX;
            g->sv[i] = (s3_pt_t) { (int16_t) LV_MAX(INT16_MIN, LV_MIN(px, INT16_MAX)), (int16_t) LV_MAX(INT16_MIN, LV_MIN(py, INT16_MAX)) };   /* off any glass */
        }
    }
}

#if LUMILANG_SCENE_SINK
/* Proof of concept (tools/webgl-poc/): the host draws what `hosted` marks from these int32 words and puts back what the CPU drew among it. @req CAP-15 */
enum { SINK_HEADER_WORDS = 8, SINK_ITEM_WORDS = 11, SINK_FACE_WORDS = 6, SINK_RAMP_WORDS = 1 + 2 * S3_STEPS, SINK_CAMERA_WORDS = 24, SINK_FRAME_WORDS = 5 };
enum { SINK_CAM_GENERATION, SINK_CAM_COS, SINK_CAM_SIN, SINK_CAM_PITCH_SIN, SINK_CAM_PITCH_COS, SINK_CAM_KX, SINK_CAM_KD, SINK_CAM_KZ,
       SINK_CAM_ORIGIN_X, SINK_CAM_ORIGIN_Y, SINK_CAM_NARROW, SINK_CAM_LIGHT_U, SINK_CAM_LIGHT_D, SINK_CAM_LIGHT_Z, SINK_CAM_SHADOW_U,
       SINK_CAM_SHADOW_D, SINK_CAM_CONTENT_X, SINK_CAM_CONTENT_Y, SINK_CAM_WIDTH, SINK_CAM_HEIGHT, SINK_CAM_UNDER, SINK_CAM_CPU };

static struct {
    int32_t *words, *frame, camera[SINK_CAMERA_WORDS];   /* frame: each update the draw order, then each entry's reach, x1 y1 x2 y2 in content px */
    uint16_t *under;               /* RGB565 of the scene's box as it was when the scene came to be drawn */
    uint16_t *after;               /* and as the scene left it: what a later draw changes from it lies over the scene whole */
    uint32_t word_count, under_count, after_count;
    bool enabled, dirty;
    s3_t *scene;
} s_sink;

/* A shadow's faces from its solid's corners (0xFFFF ends a face): the tables s3_faces() holds for its types. */
/* @cost O(faces x pts) per shadow; faces <= 18, pts <= 16 */
static uint8_t scene_sink_cast_faces(const s3_item_t *it, uint16_t faces[S3_PTS + 2][S3_PTS])
{
    static const uint8_t BOX[5][4] = { { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 }, { 1, 2, 6, 5 }, { 4, 5, 6, 7 } };
    static const uint8_t ROOF[2][4] = { { 1, 0, 3, 2 }, { 4, 5, 2, 3 } };
    uint16_t half = (uint16_t) (it->nv / 2);
    uint8_t count = it->type == S3T_BOX ? 5 : it->type == S3T_PRISM ? 2 : (uint8_t) (half + 2);
    for (uint8_t face = 0; face < count; face++) {
        for (uint8_t corner = 0; corner < S3_PTS; corner++) faces[face][corner] = 0xFFFF;
        if (it->type == S3T_BOX || it->type == S3T_PRISM)
            for (uint8_t corner = 0; corner < 4; corner++) faces[face][corner] = it->type == S3T_BOX ? BOX[face][corner] : ROOF[face][corner];
        else if (face < half) {
            const uint16_t quad[4] = { face, (uint16_t) ((face + 1) % half), (uint16_t) (half + (face + 1) % half), (uint16_t) (half + face) };
            for (uint8_t corner = 0; corner < 4; corner++) faces[face][corner] = quad[corner];
        } else
            for (uint16_t corner = 0; corner < half; corner++) faces[face][corner] = (uint16_t) ((face - half) * half + corner);
    }
    return count;
}

enum { SINK_SHADOWS_COUNT, SINK_SHADOWS_FACES, SINK_SHADOWS_CORNERS };

/* The shadows' faces, after the scene's own: counted into `*faces_added` and `*corners_added`, written as face records, or as their corner numbers. */
/* @cost O(items x faces x pts) per export; items <= 4096, faces <= 18, pts <= 16 */
static int32_t *scene_sink_shadows(int32_t *out, const s3_t *scene, int mode, uint32_t *faces_added, uint32_t *corners_added)
{
    uint32_t index_at = scene->n_idx;
    for (uint16_t index = 0; index < scene->n_item; index++) {
        if (!(scene->item[index].hosted && scene->item[index].kind == S3_CAST)) continue;
        uint16_t faces[S3_PTS + 2][S3_PTS];
        uint8_t count = scene_sink_cast_faces(&scene->item[index], faces);
        for (uint8_t face = 0; face < count; face++) {
            uint8_t corners = 0;
            while (corners < S3_PTS && faces[face][corners] != 0xFFFF) corners++;
            if (mode == SINK_SHADOWS_COUNT) { (*faces_added)++; *corners_added += corners; }
            if (mode == SINK_SHADOWS_FACES) { *out++ = (int32_t) index_at; *out++ = corners; *out++ = 0; *out++ = 0; *out++ = 0; *out++ = 0; }
            for (uint8_t corner = 0; mode == SINK_SHADOWS_CORNERS && corner < corners; corner++) *out++ = scene->item[index].v0 + faces[face][corner];
            index_at += corners;
        }
    }
    return out;
}

/* Which top-level items stay on the CPU (sink_cpu), whether one is sorted among the solids (sink_sort), and the room for the host's order and reach words. False: no memory. */
/* @cost O(items) per build; items <= S3_ITEMS_MAX (4096) */
static bool scene_sink_keeps(s3_t *scene)
{
    for (uint16_t index = 0; index < scene->n_item; index++) {
        const s3_item_t *top = &scene->item[index];
        if (top->parent != S3_NONE) continue;
        scene->sink_cpu |= !top->hosted || top->flow;
        scene->sink_sort |= !top->hosted && (top->kind == S3_SOLID || top->kind == S3_FACE || top->kind == S3_BILL);
    }
    if (scene->sink_cpu) s_sink.frame = lumilang_malloc((size_t) scene->n_ord * SINK_FRAME_WORDS * sizeof *s_sink.frame);
    return !scene->sink_cpu || s_sink.frame;
}

/* Which top-level items the host takes (and their decals), if the scene is one it can take: no label lying on a face, the first scene only. */
/* @cost O(items x decals + shadows x faces x pts) per build; items <= 4096 */
static void scene_sink_classify(s3_t *scene)
{
    if (!s_sink.enabled || s_sink.scene || scene->text_count) return;
    for (uint16_t index = 0; index < scene->n_item; index++) {
        const s3_item_t *top = &scene->item[index];
        if (top->parent != S3_NONE) continue;
        bool takes = !top->lead && top->kind != S3_BILL;
        for (uint16_t decal = index + 1; decal <= index + top->kids; decal++) takes &= scene->item[decal].kind == S3_FACE || scene->item[decal].kind == S3_LINE;
        for (uint16_t member = index; member <= index + top->kids; member++) scene->item[member].hosted = takes;
    }
    uint32_t faces_added = 0, corners_added = 0;
    scene_sink_shadows(NULL, scene, SINK_SHADOWS_COUNT, &faces_added, &corners_added);
    s_sink.word_count = SINK_HEADER_WORDS + scene->n_ord + 1 + S3_RAMPS * SINK_RAMP_WORDS + scene->n_item * SINK_ITEM_WORDS
                        + (scene->n_face + faces_added) * SINK_FACE_WORDS + scene->n_idx + corners_added + scene->n_vert * 3u;
    s_sink.words = lumilang_malloc(s_sink.word_count * sizeof *s_sink.words);
    if (!s_sink.words) {   /* out of memory: the CPU draws all of it */
        for (uint16_t index = 0; index < scene->n_item; index++) scene->item[index].hosted = false;
        return;
    }
    scene->sink = true;
    if (!scene_sink_keeps(scene)) {   /* out of memory: the CPU draws all of it */
        for (uint16_t index = 0; index < scene->n_item; index++) scene->item[index].hosted = false;
        free(s_sink.words);
        s_sink.words = NULL;
        scene->sink = scene->sink_cpu = false;
        return;
    }
    s_sink.scene = scene;
    s_sink.dirty = true;
}

/* The ramps, each its colour count, colours and knots. */
static int32_t *scene_sink_put_ramps(int32_t *out, const s3_t *scene)
{
    for (uint8_t ramp = 0; ramp < S3_RAMPS; ramp++) {
        const s3_ramp_t *shades = &scene->ramp[ramp];
        *out++ = ramp < scene->n_ramp ? shades->n : 0;
        for (uint8_t step = 0; step < S3_STEPS; step++) *out++ = (int32_t) lv_color_to_u32(shades->col[step]) & 0xFFFFFF;
        for (uint8_t step = 0; step < S3_STEPS; step++) *out++ = shades->kn[step];
    }
    return out;
}

/* Each item: kind and type, flags, ramp, colour, width, corners, faces (a shadow's, those after the scene's own), parent, decals. */
/* @cost O(items x faces x pts) per export; as scene_sink_shadows */
static int32_t *scene_sink_put_items(int32_t *out, const s3_t *scene)
{
    uint32_t cast_face_at = scene->n_face;
    for (uint16_t index = 0; index < scene->n_item; index++) {
        const s3_item_t *it = &scene->item[index];
        line_draw_t *flow = it->flow ? s3_flow_of(scene, index) : NULL;
        lv_color_t colour = flow ? line_track_color(flow) : it->col;
        bool cast = it->hosted && it->kind == S3_CAST;
        uint16_t faces[S3_PTS + 2][S3_PTS];
        uint8_t cast_count = cast ? scene_sink_cast_faces(it, faces) : 0;
        *out++ = it->kind | it->type << 8;
        *out++ = (it->hosted ? 1 : 0) | (it->hidden ? 2 : 0) | (it->flow ? 4 : 0);
        *out++ = it->ramp;
        *out++ = (int32_t) lv_color_to_u32(colour) & 0xFFFFFF;
        *out++ = it->width;
        *out++ = it->v0; *out++ = it->nv;
        *out++ = cast ? (int32_t) cast_face_at : it->f0;
        *out++ = cast ? cast_count : it->nf;
        *out++ = (it->parent & 0xFFFF) | (it->on & 0xFF) << 16;
        *out++ = it->kids;
        cast_face_at += cast_count;
    }
    return out;
}

/* The scene's geometry as words: header, draw order, ramps, items, faces, corner indices, world corners. */
/* @cost O(items x faces x pts + corners) per export; items <= 4096, faces <= 18, pts <= 16 a shadow, corners <= 32768 */
static void scene_sink_export(s3_t *scene)
{
    int32_t *out = s_sink.words;
    uint32_t faces_added = 0, corners_added = 0;
    scene_sink_shadows(NULL, scene, SINK_SHADOWS_COUNT, &faces_added, &corners_added);
    *out++ = scene->n_item; *out++ = scene->n_face + (int32_t) faces_added; *out++ = scene->n_idx + (int32_t) corners_added; *out++ = scene->n_vert;
    *out++ = scene->n_ord; *out++ = ++s_sink.camera[SINK_CAM_GENERATION]; *out++ = S3_RAMPS; *out++ = 0;
    for (uint16_t order = 0; order < scene->n_ord; order++) *out++ = scene->ord[order];
    *out++ = -1;
    out = scene_sink_put_items(scene_sink_put_ramps(out, scene), scene);
    for (uint16_t face = 0; face < scene->n_face; face++) {
        const s3_face_t *record = &scene->face[face];
        *out++ = record->i0; *out++ = record->n; *out++ = record->flags; *out++ = record->nx; *out++ = record->ny; *out++ = record->nz;
    }
    out = scene_sink_shadows(out, scene, SINK_SHADOWS_FACES, NULL, NULL);
    for (uint16_t at = 0; at < scene->n_idx; at++) *out++ = scene->idx[at];
    out = scene_sink_shadows(out, scene, SINK_SHADOWS_CORNERS, NULL, NULL);
    for (uint16_t vertex = 0; vertex < scene->n_vert; vertex++)
        for (int axis = 0; axis < 3; axis++) *out++ = scene->wv[vertex][axis];
    s_sink.dirty = false;
}

/* This update's camera in the integers s3_project() uses, after the geometry where it changed. */
/* @cost O(items x faces x pts + corners) per update that changed geometry, else O(1); as scene_sink_export */
static __attribute__((noinline)) void scene_sink_frame(s3_t *scene, int32_t cosine, int32_t sine)
{
    if (!scene->sink) return;
    if (s_sink.dirty) scene_sink_export(scene);
    uint32_t origin[4];
    s3_origin(scene, cosine, sine, origin);
    int32_t origin_x = s3_held(&origin[0]), origin_y = s3_held(&origin[2]);
    int32_t *camera = s_sink.camera;
    camera[SINK_CAM_COS] = cosine; camera[SINK_CAM_SIN] = sine; camera[SINK_CAM_PITCH_SIN] = scene->sp; camera[SINK_CAM_PITCH_COS] = scene->cp;
    camera[SINK_CAM_KX] = scene->kx; camera[SINK_CAM_KD] = scene->kd; camera[SINK_CAM_KZ] = scene->kz;
    camera[SINK_CAM_ORIGIN_X] = origin_x; camera[SINK_CAM_ORIGIN_Y] = origin_y;
    camera[SINK_CAM_NARROW] = s3_within(origin_x, 1u << 29) && s3_within(origin_y, 1u << 29) && s3_within(scene->kx, 16383) && s3_within(scene->kd, 16383) && s3_within(scene->kz, 16383);
    camera[SINK_CAM_LIGHT_U] = scene->lu; camera[SINK_CAM_LIGHT_D] = scene->ld; camera[SINK_CAM_LIGHT_Z] = scene->lz;
    camera[SINK_CAM_SHADOW_U] = scene->su; camera[SINK_CAM_SHADOW_D] = scene->sd;
    camera[SINK_CAM_WIDTH] = scene->lay_w; camera[SINK_CAM_HEIGHT] = scene->lay_h;
    camera[SINK_CAM_CPU] = scene->sink_cpu;
    for (uint16_t order = 0; scene->sink_cpu && order < scene->n_ord; order++) {
        int32_t *entry = s_sink.frame + (size_t) order * SINK_FRAME_WORDS;
        entry[0] = scene->ord[order];
        entry[1] = scene->reach[order].x1, entry[2] = scene->reach[order].y1, entry[3] = scene->reach[order].x2, entry[4] = scene->reach[order].y2;
    }
}

/* The part of the scene's box this draw reaches, from the layer into `*copy` (one row each memcpy). */
/* @cost O(rows) per call; rows <= the layer's height, one memcpy each */
static void scene_sink_copy(uint16_t **copy, uint32_t *copy_count, const s3_t *scene, const lv_layer_t *layer, const lv_area_t *content)
{
    const lv_draw_buf_t *buffer = layer->draw_buf;
    uint32_t width = (uint32_t) scene->lay_w, height = (uint32_t) scene->lay_h;
    if (!buffer || !buffer->data || buffer->header.cf != LV_COLOR_FORMAT_RGB565 || scene->lay_w <= 0 || scene->lay_h <= 0) return;   /* the host needs RGB565 */
    if (!*copy || *copy_count < width * height) {
        free(*copy);
        *copy_count = 0;
        *copy = lumilang_calloc((size_t) width * height, sizeof **copy);
        if (!*copy) return;
        *copy_count = width * height;
    }
    lv_area_t area = layer->_clip_area;
    if (!line_area_clip(&area, content) || !line_area_clip(&area, &layer->buf_area)) return;
    for (int32_t y = area.y1; y <= area.y2; y++)
        memcpy(*copy + (size_t) (y - content->y1) * width + (size_t) (area.x1 - content->x1),
               buffer->data + (size_t) (y - layer->buf_area.y1) * buffer->header.stride + (size_t) (area.x1 - layer->buf_area.x1) * 2,
               (size_t) (area.x2 - area.x1 + 1) * 2);
}

/* What lies under the scene as it comes to be drawn: the host puts what is drawn after it back over its pixels. */
/* @cost O(rows) per draw; as scene_sink_copy */
static __attribute__((noinline)) void scene_sink_snapshot(s3_t *scene, lv_layer_t *layer, const lv_area_t *content)
{
    scene_sink_copy(&s_sink.under, &s_sink.under_count, scene, layer, content);
    if (!s_sink.under) return;
    s_sink.camera[SINK_CAM_CONTENT_X] = content->x1;
    s_sink.camera[SINK_CAM_CONTENT_Y] = content->y1;
    s_sink.camera[SINK_CAM_UNDER] = 1;
}

/* What lies there once the scene's own CPU items are drawn: only a draw after the scene differs from it. */
/* @cost O(rows) per draw; as scene_sink_copy */
static __attribute__((noinline)) void scene_sink_after(s3_t *scene, lv_layer_t *layer, const lv_area_t *content)
{
    if (scene->sink_cpu) scene_sink_copy(&s_sink.after, &s_sink.after_count, scene, layer, content);
}

static void scene_sink_free(s3_t *scene)
{
    if (scene != s_sink.scene) return;
    free(s_sink.words);
    free(s_sink.frame);
    free(s_sink.under);
    free(s_sink.after);
    s_sink.words = NULL;
    s_sink.frame = NULL;
    s_sink.under = s_sink.after = NULL;
    s_sink.word_count = s_sink.under_count = s_sink.after_count = 0;
    s_sink.scene = NULL;
    s_sink.camera[SINK_CAM_UNDER] = 0;
}

__attribute__((export_name("lumilang_scene_enable"))) void lumilang_scene_enable(void) { s_sink.enabled = true; }
__attribute__((export_name("lumilang_scene_words"))) const int32_t *lumilang_scene_words(void) { return s_sink.words; }
__attribute__((export_name("lumilang_scene_word_count"))) int lumilang_scene_word_count(void) { return (int) s_sink.word_count; }
__attribute__((export_name("lumilang_scene_camera"))) const int32_t *lumilang_scene_camera(void) { return s_sink.camera; }
__attribute__((export_name("lumilang_scene_under"))) const uint16_t *lumilang_scene_under(void) { return s_sink.under; }
__attribute__((export_name("lumilang_scene_after"))) const uint16_t *lumilang_scene_after(void) { return s_sink.after; }
__attribute__((export_name("lumilang_scene_frame"))) const int32_t *lumilang_scene_frame(void) { return s_sink.frame; }
#endif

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
    uint32_t span = (uint32_t) r->kn[k + 1] - (uint32_t) r->kn[k];   /* kn[k] < L < kn[k + 1] */
    return lv_color_mix(r->col[k + 1], r->col[k], (uint8_t) lumim_share_of_255((uint32_t) L - (uint32_t) r->kn[k], span));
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
/* @cost O(pts^2) per shadow; pts <= 32, as shadow_hull_order */
static void s3_frame_hull(s3_t *g, const s3_item_t *it, uint32_t *sig, lv_area_t *box)
{
    shadow_point_t corners[SCENE_CORNERS_MAX];
    uint8_t order[SCENE_CORNERS_MAX], count = (uint8_t) LV_MIN(it->nv, SCENE_CORNERS_MAX);   /* the face's room */
    for (uint8_t corner = 0; corner < count; corner++) corners[corner] = (shadow_point_t) { g->sv[it->v0 + corner].x, g->sv[it->v0 + corner].y };
    count = (uint8_t) shadow_hull_order(corners, count, order);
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
    for (uint16_t i = it->v0; i < it->v0 + it->nv + (S3_LEAD(it) ? 1 : 0); i++) {   /* a lead: and its end */
        scene_take_point(&g->sv[S3_LEAD(it) && i == it->v0 + it->nv ? i + !it->left : i], box, sig);
    }
    if (it->kind == S3_BILL) {
        const s3_bill_t *b = &g->bill[it->bill];
        int32_t x = g->sv[it->v0].x - b->w / 2, y = g->sv[it->v0].y - b->h / 2;
        *box = (lv_area_t) { x, y, x + b->w - 1, y + b->h - 1 };
        *sig = lumim_fnv_word(lumim_fnv_word(*sig, lv_color_to_u32(b->paint.bg)), lv_color_to_u32(b->paint.ramp.to));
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

/* The straight length, 1/256 unit, from world vertex `from` to `to`; past 256 units it stops there. */
/* @cost O(1) per call; bounded: one 32-bit square root */
static LUMIM_LEAN uint32_t scene_text_length(const int16_t *from, const int16_t *to)
{
    uint32_t sum = 0;
    for (int axis = 0; axis < 3; axis++) {
        int32_t step = to[axis] - from[axis];
        uint32_t span = (uint32_t) (step < 0 ? -step : step), square = span * span;   /* span < 2^16 */
        sum = sum + square < sum ? UINT32_MAX : sum + square;
    }
    return lumim_isqrt(sum);
}

/* (`edge` x `factor` x `sign` / `length`, truncated as C divides) >> 8 in 32 bits, for |`edge`| <= 2^21 and 0 < `length`
 * < 2^16: floor over 256 x `length`, and a negative one a step further down where the dropped part reaches `length`. */
static LUMIM_LEAN int32_t scene_text_share(int32_t edge, int sign, uint32_t factor, uint32_t length)
{
    uint32_t magnitude = edge < 0 ? 0u - (uint32_t) edge : (uint32_t) edge, whole = length << 8;
    uint32_t quotient = lumim_scale_magnitude(magnitude, factor, whole);
    uint32_t dropped = magnitude * factor - whole * quotient;   /* under 2^24, so exact modulo 2^32 */
    return (edge < 0) != (sign < 0) ? -(int32_t) (quotient + (dropped >= length)) : (int32_t) quotient;
}

/* trunc(`numerator` x 2^32 / the two-word |area| `high`:`low`) modulo 2^32, restoring one bit a step; false where it
 * reaches 2^32 (|`numerator`| >= |area|). */
/* @cost O(32) per call: one restoring step per quotient bit */
static LUMIM_LEAN bool scene_text_inverse(int32_t numerator, bool negative, uint32_t high, uint32_t low, int32_t *out)
{
    uint32_t rest_high = 0, rest_low = numerator < 0 ? 0u - (uint32_t) numerator : (uint32_t) numerator, quotient = 0;
    if (!high && rest_low >= low) return false;
    for (int bit = 0; bit < 32; bit++) {   /* rest < area < 2^60, so doubling it fits two words */
        rest_high = rest_high << 1 | rest_low >> 31;
        rest_low <<= 1;
        quotient <<= 1;
        if (rest_high > high || (rest_high == high && rest_low >= low)) {
            rest_high -= high + (rest_low < low);
            rest_low -= low;
            quotient |= 1;
        }
    }
    *out = (int32_t) ((numerator < 0) != negative ? 0u - quotient : quotient);
    return true;
}

/* The inverse of a text's map, Q16 texels per px, over its area taken in two words; false where the area or an entry is
 * out of range. */
/* @cost O(1) per text; bounded: four scene_text_inverse()s */
static LUMIM_LEAN bool scene_text_invert(scene_text_t *x)
{
    uint32_t area_high, area_low;   /* map[0][0] x map[1][1] - map[0][1] x map[1][0], Q32 px^2 per texel^2 */
    fixed_cross_wide(x->map[0][0], x->map[1][1], x->map[0][1], x->map[1][0], &area_high, &area_low);
    bool negative = area_high >> 31;
    if (negative) area_high = ~area_high + !area_low, area_low = 0u - area_low;
    if (!area_high && area_low < SCENE_TEXT_AREA_MIN) return false;
    const int32_t numerator[4] = { x->map[1][1], -x->map[1][0], -x->map[0][1], x->map[0][0] };
    for (int entry = 0; entry < 4; entry++)
        if (!scene_text_inverse(numerator[entry], negative, area_high, area_low, &x->inverse[entry])) return false;
    return true;
}

/* A text's map from its texels to the screen, its anchor and the inverse of the map, from three screen points (its
 * origin, across, up) and its two side lengths; false, and the text not drawn, where a corner, the area or the inverse
 * is out of range. */
/* @cost O(1) per text; bounded: eight scene_text_share()s and scene_text_invert()'s four inverses */
static S3_ONCE LUMIM_LEAN bool scene_text_map(scene_text_t *x, const uint32_t length[2], int32_t point[3][2])
{
    uint32_t pad = LV_MIN(length[0], length[1]) >> 4;   /* a margin of 1/16 of the shorter side kept clear all round */
    uint32_t inner = (length[0] - 2 * pad) << SCENE_TEXT_FRACTION;                    /* across, Q16 world */
    uint32_t scale = ((length[1] - 2 * pad) << SCENE_TEXT_FRACTION) / (uint32_t) x->ink;   /* world per font px, Q16 */
    scale = LV_MIN(scale, inner / (uint32_t) x->width);                        /* shrunk to its width */
    uint32_t slack = inner - (uint32_t) x->width * scale;
    unsigned side_of = (unsigned) (x->align - LV_TEXT_ALIGN_LEFT);   /* 0, 1, 2: none, half, all of the slack */
    uint32_t lead = (pad << SCENE_TEXT_FRACTION) + (side_of ? slack >> (2 - side_of) : 0);
    uint32_t up = (length[1] << (SCENE_TEXT_FRACTION - 1)) + ((uint32_t) x->ink * scale >> 1);   /* the ink's top from the bottom */
    const uint32_t place[2] = { lead, up };
    for (int axis = 0; axis < 2; axis++) {   /* Q8 px x (Q16 world / 1/256-unit world) = Q24 px; >> 8 = Q16 */
        int32_t shares = 0;   /* a place is at most its side's length (Q16): each share within +-2^29 */
        for (int side = 0; side < 2; side++) {
            int32_t edge = point[side + 1][axis] - point[0][axis];   /* held points (s3_held()): within int32 */
            if (edge > SCENE_TEXT_EDGE_MAX || edge < -SCENE_TEXT_EDGE_MAX) return false;
            x->map[side][axis] = scene_text_share(edge, side ? -1 : 1, scale, length[side]);
            shares += scene_text_share(edge, 1, place[side], length[side]);
        }
        int32_t whole = point[0][axis] + (shares >> 8);   /* the anchor point[0] x 256 + shares, in steps of 256 */
        if (whole < -(1 << 23) || whole >= 1 << 23) return false;   /* a corner past 32768 px */
        x->anchor[axis] = (int32_t) ((uint32_t) whole << 8 | ((uint32_t) shares & 255u));
    }
    return scene_text_invert(x);
}

/* A lying label's map and box. Laid out as tall as its face's quad, shrunk to fit its width and aligned across, its
 * pixel (u, v) lands at anchor + map[0] u + map[1] v: exact, the scene being orthographic. Corner 0 to 1 reads a viewer's
 * left to right on a box's faces and 1 to 0 on a roof's, so the screen turn of corners (0, 1, 3) picks the corners. */
/* @cost O(1) per text; bounded: three points, and scene_text_map's eight shares and four inverses */
static S3_ONCE LUMIM_LEAN void scene_text_frame(s3_t *scene, const s3_item_t *it, const s3_face_t *parent_face, int32_t cosine, int32_t sine, uint32_t *signature, lv_area_t *box)
{
    scene_text_t *x = &scene->texts[it->bill];
    x->drawn = false;
    *signature = lumim_fnv_word(*signature, lumim_fnv(LUMIM_FNV0, x->text, x->length) ^ (uint32_t) lv_color_to_u16(x->color) << 16 ^ (uint32_t) (uintptr_t) x->font);
    if (!x->plain) return;
    const uint16_t *corner = &scene->idx[parent_face->i0];
    for (uint8_t entry = 0; entry < 4; entry++) scene_take_point(&scene->sv[corner[entry]], box, signature);
    *box = (lv_area_t) { box->x1 - 1, box->y1 - 1, box->x2 + 1, box->y2 + 1 };   /* a soft edge's last pixel */
    const s3_pt_t *first = &scene->sv[corner[0]], *second = &scene->sv[corner[1]], *fourth = &scene->sv[corner[3]];
    bool flip = (int32_t) ((uint32_t) (second->x - first->x) * (uint32_t) (fourth->y - first->y) - (uint32_t) (second->y - first->y) * (uint32_t) (fourth->x - first->x)) > 0;
    const uint16_t vertex[3] = { corner[flip], corner[!flip], corner[flip ? 2 : 3] };   /* its origin, across, up */
    uint32_t origin[4], wide[4];   /* Q8 px, two words an axis */
    int32_t point[3][2];
    s3_origin(scene, cosine, sine, origin);
    for (int entry = 0; entry < 3; entry++) {
        const int32_t world[3] = { scene->wv[vertex[entry]][0], scene->wv[vertex[entry]][1], scene->wv[vertex[entry]][2] };
        scene_point(scene, world, cosine, sine, origin, wide);
        point[entry][0] = s3_held(&wide[0]);
        point[entry][1] = s3_held(&wide[2]);
    }
    uint32_t length[2] = { scene_text_length(scene->wv[vertex[0]], scene->wv[vertex[1]]), scene_text_length(scene->wv[vertex[0]], scene->wv[vertex[2]]) };
    if (!length[0] || !length[1]) return;
    if (!scene_text_map(x, length, point)) return;
    x->drawn = true;
    *signature = lumim_fnv(*signature, x->anchor, sizeof x->anchor + sizeof x->map);
}

/* An item's faces shaded and its bounds and signature taken; a decal shows only with its solid's face. */
/* @cost O(faces x pts) per item; as s3_frame_faces and s3_frame_hull */
static void s3_item_frame(s3_t *g, uint16_t k, bool parent_hidden, int32_t cs, int32_t sn, uint32_t *sig, lv_area_t *box)
{
    s3_item_t *it = &g->item[k];
    *box = (lv_area_t) { 0, 0, -1, -1 };
    *sig = LUMIM_FNV0;
    const s3_face_t *parent_face = scene_parent_face(g, it);
    if (it->hidden || parent_hidden || (parent_face && !(parent_face->flags & S3F_VIS))) {
        for (uint8_t fi = 0; fi < it->nf; fi++) g->face[it->f0 + fi].flags &= (uint8_t) ~S3F_VIS;
        return;
    }
    if (LUMILANG_SCENE_SHADOWS && it->kind == S3_CAST) s3_frame_hull(g, it, sig, box);
    else if (it->kind == S3_LINE || it->kind == S3_BILL) s3_frame_points(g, it, sig, box);
    else if (it->bill == S3_NONE) s3_frame_faces(g, it, parent_face, cs, sn, sig, box);
    else if (LUMILANG_SCENE_TEXT && parent_face && parent_face->n == 4) scene_text_frame(g, it, parent_face, cs, sn, sig, box);
    *sig = lumim_fnv_word(lumim_fnv_word(*sig, (uint32_t) it->on), (uint32_t) lv_color_to_u16(it->col) ^ (uint32_t) it->ramp << 16 ^ (uint32_t) it->width << 24);
}

/* 1 when item `b`'s corners all lie on the viewer's side of face `a`'s plane, -1 all behind it, 0 across it or none. */
/* @cost O(pts) per pair; pts <= 32 */
static int s3_plane_side(const s3_t *g, const s3_item_t *a, const s3_item_t *b, const int32_t v[3])
{
    if (a->kind != S3_FACE || !a->nf) return 0;
    const s3_face_t *f = &g->face[a->f0];
    const int16_t *o = g->wv[g->idx[f->i0]];
    int32_t facing = f->nx * v[0] + f->ny * v[1] + f->nz * v[2];   /* a Q14 unit normal (s3_normal()): |nx| + |ny| + |nz| < 28,400 */
    unsigned sides = 0;
    for (uint16_t i = b->v0; facing && i < b->v0 + b->nv; i++) {
        const int16_t *w = g->wv[i];
        int32_t distance = f->nx * (w[0] - o[0]) + f->ny * (w[1] - o[1]) + f->nz * (w[2] - o[2]);
        sides |= distance > S3_TOUCH * SCENE_NORMAL_ONE ? 1u : distance < -S3_TOUCH * SCENE_NORMAL_ONE ? 2u : 0u;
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

/* Whether two-word `first` (the high word first) is below `second`. */
static bool s3_wide_below(const uint32_t first[2], const uint32_t second[2])   // namecheck: ok s3_wide_below: this file's s3_ prefix
{
    return (int32_t) first[0] < (int32_t) second[0] || (first[0] == second[0] && first[1] < second[1]);
}

/* Item `k`'s and its decals' screen points projected on the normal of edge (start, end): their least and greatest, two words each. */
/* @cost O(kids x pts) per call; kids < S3_ITEMS_MAX (4096; 23 at most in the examples), pts <= 32 */
static void s3_span(const s3_t *g, uint16_t k, s3_pt_t start, s3_pt_t end, uint32_t least[2], uint32_t greatest[2])   // namecheck: ok s3_span, g, k: this file's s3_ prefix and its own parameter names
{
    least[0] = INT32_MAX, least[1] = UINT32_MAX;
    greatest[0] = (uint32_t) INT32_MIN, greatest[1] = 0;
    for (uint16_t part = k; part <= k + g->item[k].kids; part++)
        for (uint16_t point = g->item[part].v0; point < g->item[part].v0 + g->item[part].nv; point++) {
            uint32_t offset[2];
            fixed_cross_wide(end.y - start.y, g->sv[point].x - start.x, end.x - start.x, g->sv[point].y - start.y, &offset[0], &offset[1]);
            if (s3_wide_below(offset, least)) memcpy(least, offset, sizeof offset);
            if (s3_wide_below(greatest, offset)) memcpy(greatest, offset, sizeof offset);
        }
}

/* Whether faces `a` and `b` cover no pixel in common though their screen boxes may: an edge of either is a line on
 * screen with all of one on its one side and all of the other beyond it. Any edge that separates is proof, so a
 * concave face or a decal does no harm. */
/* @cost O(pts x kids x pts) per pair; pts <= 16, kids < S3_ITEMS_MAX (4096; 23 at most in the examples) */
static bool s3_faces_apart(const s3_t *g, const s3_item_t *a, const s3_item_t *b)
{
    if (a->kind != S3_FACE || b->kind != S3_FACE || !a->nf || !b->nf) return false;
    for (int side = 0; side < 2; side++) {
        const s3_face_t *face = &g->face[(side ? b : a)->f0];
        for (uint8_t edge = 0; edge < face->n; edge++) {
            s3_pt_t start = g->sv[g->idx[face->i0 + edge]], end = g->sv[g->idx[face->i0 + (edge + 1) % face->n]];
            if (start.x == end.x && start.y == end.y) continue;
            uint32_t a_least[2], a_greatest[2], b_least[2], b_greatest[2];
            s3_span(g, (uint16_t) (a - g->item), start, end, a_least, a_greatest);
            s3_span(g, (uint16_t) (b - g->item), start, end, b_least, b_greatest);
            if (s3_wide_below(a_greatest, b_least) || s3_wide_below(b_greatest, a_least)) return true;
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

/* The pixels item `k` and its decals may cover, as a box. */
/* @cost O(kids x pts) per item; kids < S3_ITEMS_MAX (4096; 23 at most in the examples), pts <= 32 */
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
static S3_ONCE void s3_constraints(const s3_t *g, uint16_t a, uint16_t n, const int32_t v[3], const uint8_t *rank,   // namecheck: ok s3_constraints, g, a, n, v: this file's s3_ prefix and its own parameter names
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
            if (!r) r = rank[i] < rank[j] ? 1 : -1;   /* no plane between them: the farther centroid first */
            if (r > 0) {
                before[j] |= 1u << i;
                after[i] |= 1u << j;
            } else {
                before[i] |= 1u << j;
                after[j] |= 1u << i;
            }
        }
}

/* Run [a, b) of `ord` back to front, as s3_constraints() orders it: each pick the farthest (lowest `rank`) whose `before`
 * are all placed, in a cycle the farthest left. Ranks by key make each pick a bit scan, not a pass over the run. */
/* @cost O(run^2) per run; run <= 32 (S3_RUN); bounded: the constraints' pairs, then one insertion sort of the keys */
static void s3_order_run(s3_t *g, uint16_t a, uint16_t b, const int32_t v[3])
{
    uint16_t n = (uint16_t) (b - a), out[S3_RUN];
    uint32_t before[S3_RUN] = { 0 }, after[S3_RUN] = { 0 }, placed = 0, ready = 0;   /* ready: by rank */
    uint8_t by_rank[S3_RUN], rank[S3_RUN] = { 0 };   /* hazard: an -O2 chip build cannot see each slot set below */
    for (uint16_t slot = 0; slot < n; slot++) {
        uint16_t at = slot;   /* a window is near depth order already: the insertion moves few */
        for (; at > 0 && s3_farther(g, g->ord[a + slot], g->ord[a + by_rank[at - 1]]); at--) by_rank[at] = by_rank[at - 1];
        by_rank[at] = (uint8_t) slot;
    }
    for (uint16_t at = 0; at < n; at++) rank[by_rank[at]] = (uint8_t) at;
    s3_constraints(g, a, n, v, rank, before, after);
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
static uint32_t s3_reach(const s3_t *g, uint16_t k, const int32_t v[3])   // namecheck: ok s3_reach, g, k, v: this file's s3_ prefix and its own parameter names
{
    const s3_item_t *it = &g->item[k];
    if (it->hi[0] < it->lo[0]) return 0;   /* no corner: its box is empty (s3_bounds()) */
    uint32_t reach = 0;   /* |v| near 2^15 (SCENE_TOWARD_CAMERA), sides < 2^16: under 2^15 x sqrt(3) x 2^16 < 2^32 */
    for (int axis = 0; axis < 3; axis++) reach += (uint32_t) LV_ABS(v[axis]) * (uint32_t) (it->hi[axis] - it->lo[axis]);
    return reach;
}

/* Of run [a, b), sorted by depth, the up to S3_DEEP items reaching deeper than a stride of the run spans, deepest
 * first, moved out of it into `deep`: a window holds only items near in centroid depth, and one of these overlaps
 * items whole windows away (an 8 m wall face and a slab beside its foot). The run left closes up; how many. */
/* @cost O(run x S3_DEEP) per long run; bounded: an insertion into a list of at most S3_DEEP */
static S3_ONCE uint16_t s3_take_deep(s3_t *g, uint16_t a, uint16_t b, const int32_t v[3], uint16_t *deep)
{
    uint32_t depth_span = (uint32_t) g->item[g->ord[b - 1]].depth - (uint32_t) g->item[g->ord[a]].depth;   /* sorted: >= 0 */
    uint32_t span = lumim_scale_floor(depth_span, S3_STRIDE, (uint32_t) (b - a)), reach[S3_DEEP];
    uint16_t count = 0;
    for (uint16_t position = a; position < b; position++) {
        uint32_t own = s3_reach(g, g->ord[position], v);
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
 * kids < S3_ITEMS_MAX (4096; 23 at most in the examples)) only when meeting */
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
    uint32_t broken[2] = { 0, 0 }, fewest[2] = { 0, 0 };   /* two words, the high one first: up to 4096 weights under 2^33 */
    uint16_t at = a, after_last = a;   /* just after the last item it must follow */
    for (uint16_t position = a; position < b; position++) {
        lv_area_t overlap = own, other = s3_screen_of(g, g->ord[position]);
        if (!line_area_clip(&overlap, &other)) continue;
        int r = s3_sep(g, &g->item[g->ord[position]], &g->item[k], v);
        if (r != 1 && r != -1) continue;   /* no plane says: the windows' order stands */
        if (r == 1) after_last = (uint16_t) (position + 1);
        uint32_t high, low;   /* the overlap's area */
        fixed_multiply_wide((uint32_t) lv_area_get_width(&overlap), (uint32_t) lv_area_get_height(&overlap), &high, &low);
        if (r == 1) broken[0] -= high + (broken[1] < low), broken[1] -= low;   /* past an item it must follow, less broken */
        else broken[1] += low, broken[0] += high + (broken[1] < low);          /* past one it must precede, more */
        if (s3_wide_below(broken, fewest)) { memcpy(fewest, broken, sizeof broken); at = (uint16_t) (position + 1); }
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

/* The edges the solids' faces can give, four a face. */
/* @cost O(items) per build; items <= 4096 */
static uint32_t scene_tee_room(const s3_t *scene)
{
    uint32_t room = 0;
    for (uint16_t item = 0; item < scene->n_item; item++)
        if (scene->item[item].kind == S3_SOLID) room += 4u * scene->item[item].nf;
    return room;
}

/* The edges of every shown solid's faces into `list`, how many. */
/* @cost O(items x faces) per build; items <= 4096, faces <= 18 a solid; bounded: four edges a face */
static uint32_t scene_tee_collect(const s3_t *scene, s3_line_edge_t *list)
{
    uint32_t count = 0;
    for (uint16_t index = 0; index < scene->n_item; index++) {
        const s3_item_t *item = &scene->item[index];
        for (uint8_t face = 0; item->kind == S3_SOLID && !item->hidden && !item->dyn_hidden && !item->live && face < item->nf; face++)
            count += s3_face_line_edges(scene, index, face, &list[count]);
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
    uint32_t room = scene_tee_room(g);
    s3_line_edge_t *list = room ? malloc(room * sizeof *list) : NULL;
    if (!list) return;
    uint32_t count = scene_tee_collect(g, list);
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
/* @cost O(kids) per call; kids < S3_ITEMS_MAX (4096; 23 at most in the examples) */
static uint16_t s3_next_kid(const s3_t *g, uint16_t k, uint16_t d, int fi)
{
    const s3_item_t *it = &g->item[k];
    for (d = (uint16_t) (d == k ? k + 1 : d + 1 + g->item[d].kids); d <= k + it->kids; d += (uint16_t) (1 + g->item[d].kids)) {
        int on = g->item[d].on;
        if (on == fi || (fi < 0 && (on < 0 || on >= it->nf))) return d;
    }
    return 0;
}


/* The layout's scale and origin, 1/256 px. */
/* @cost O(items) per layout; items <= 4096; bounded: a lead's two ends */
static void s3_layout(s3_t *g)
{
    g->kx = (int32_t) lroundf(g->lay_w * g->scale[0] / 100.0f * S3_ONE);
    int32_t ky = (int32_t) lroundf(g->lay_h * g->scale[1] / 100.0f * S3_ONE);
    uint32_t high, low;
    fixed_multiply_signed(ky, g->sp, &high, &low);
    g->kd = fixed_wide_floor(high, low, 15);
    fixed_multiply_signed(ky, g->cp, &high, &low);
    g->kz = fixed_wide_floor(high, low, 15);
    g->ox = (int32_t) lroundf(g->lay_w * g->at[0] / 100.0f * S3_ONE);
    g->oy = (int32_t) lroundf(g->lay_h * g->at[1] / 100.0f * S3_ONE);
    for (uint16_t k = 0; k < g->n_item; k++) {
        const s3_item_t *it = &g->item[k];
        for (uint16_t e = it->v0 + it->nv; S3_LEAD(it) && e < it->v0 + it->nv + 2; e++)
            g->sv[e] = (s3_pt_t) { (int16_t) ((g->lay_w * g->wv[e][0] + 50 * SCENE_LEAD_STEPS) / (100 * SCENE_LEAD_STEPS)),
                                   (int16_t) ((g->lay_h * g->wv[e][1] + 50 * SCENE_LEAD_STEPS) / (100 * SCENE_LEAD_STEPS)) };
    }
}

/* What follows items placed again: their bounds, and the leads' screen ends where a lead is live. */
/* @cost O(items x pts) per update; as s3_bounds and s3_layout; run only when an item changed */
static void scene_placed(s3_t *scene)
{
    bool leads = false;
    for (uint16_t index = scene->n_item; index-- > 0;) {   /* kids before the box that holds them */
        const s3_item_t *item = &scene->item[index];
        leads |= item->live && S3_LEAD(item);
        if (item->live || (item->kind == S3_BILL && item->kids)) s3_bounds(scene, index);
    }
    if (leads) s3_layout(scene);
}

/* The camera's turn and view read again where a key they read moved, the keys each read kept. */
/* @cost O(items + ramps x steps x instr) per update; items <= 4096 (s3_layout), instr <= 64, ramps <= 16, steps <= 8, as s3_turn and s3_view */
SCENE_INLINE void scene_read_camera(s3_t *scene, ctx_t *context, unsigned keys, bool all, bool *moved)
{
    if (all || (scene->cam_km & keys)) {
        s_tr_bits = 0;
        int32_t turn = s3_turn(scene, context);
        scene->cam_km = s_tr_bits;
        *moved |= turn != scene->turn;
        scene->turn = turn;
    }
    if (all || (scene->view_km & keys)) {   /* a new pitch, scale, at or position: laid out once, not each turn */
        s_tr_bits = 0;
        if (s3_view(scene, context)) {
            s3_layout(scene);
            *moved = true;
        }
        scene->view_km = s_tr_bits;
    }
}

/* One item's place, then its `hidden`, paint and flow, each read again where a key it read moved; whether any of it
 * changed, `*placed` its place. */
/* @cost O(cls x keys + flows + instr + pts) per item; cls <= 8, keys <= 48 (s3_paint), flows = the scene's, as s3_flow_tune, truthy and scene_item_place */
SCENE_INLINE bool scene_read_item(s3_t *scene, ctx_t *context, uint16_t item_index, unsigned keys, bool all, bool *placed)
{
    s3_item_t *item = &scene->item[item_index];
    bool paint = all || (item->km & keys), place = (item->place_km & keys) != 0;   /* only a live item noted a key */
    if (!paint && !place) return false;
    lumiv_t node = lumiv_at_scope(scene->doc, item->node, scene->scope);
    bool changed = false;
    if (place) {
        changed = scene_item_again(scene, context, node, item);
        *placed |= changed;
    }
    if (!paint) return changed;
    s_tr_bits = 0;
    bool hidden = (all || item->dyn_hidden) ? truthy(context, lumiv_get(node, LUMIK_HIDDEN)) : item->hidden;
    changed |= hidden != item->hidden;
    item->hidden = hidden;
    if (all || item->dyn_class || item->dyn_size) {
        s3_paint(scene, context, item);
        changed = true;
    }
    if (item->flow) changed |= s3_flow_tune(scene, context, item_index, node);
    item->km = s_tr_bits;
#if LUMILANG_SCENE_SINK
    if (changed) s_sink.dirty = true;
#endif
    return changed;
}

/* The bindings a moved key reaches read again, with the keys each read kept: the camera, then each item. Whether the
 * scene moved (`*moved`: the camera or an item's place) or changed at all. */
/* @cost O(items x (cls + instr)) per update; items <= 4096; bounded: an item re-reads only when a key it read moved */
static S3_ONCE bool s3_read(s3_t *g, ctx_t *c, unsigned keys, bool all, bool *moved)   // namecheck: ok the file's short names, renamed with it
{
    scene_read_camera(g, c, keys, all, moved);
    bool changed = false, placed = false;
    for (uint16_t item_index = 0; item_index < g->n_item; item_index++) changed |= scene_read_item(g, c, item_index, keys, all, &placed);
    if (placed) scene_placed(g);
    *moved |= placed;
    return changed || *moved;
}

/* A lead's side: where its anchor projects against the camera's vertical axis; a change to publish. */
static void s3_side(s3_t *g, s3_item_t *it)
{
    it->left = (int32_t) g->sv[it->v0 + it->nv - 1].x * S3_ONE < g->ox;   /* a multiply: a left shift of a negative x is UB */
    g->pub_due |= !it->pub_ok || it->pub != it->left;
}

/* `box` joined to `reach`, clamped to int16 (a point off any glass is clamped there already, a margin may pass it). */
static void s3_reach_add(area16_t *reach, const lv_area_t *box)
{
    int32_t x1 = LV_MAX(box->x1, INT16_MIN), y1 = LV_MAX(box->y1, INT16_MIN);
    int32_t x2 = LV_MIN(box->x2, INT16_MAX), y2 = LV_MIN(box->y2, INT16_MAX);
    if (reach->x2 >= reach->x1) {
        x1 = LV_MIN(x1, reach->x1); y1 = LV_MIN(y1, reach->y1);
        x2 = LV_MAX(x2, reach->x2); y2 = LV_MAX(y2, reach->y2);
    }
    *reach = (area16_t) { (int16_t) x1, (int16_t) y1, (int16_t) x2, (int16_t) y2 };
}

/* Every item framed in draw order; what changed added to `dirty`, and each top item's reach. */
/* @cost O(items x faces x pts) per update; as s3_item_frame; bounded: each item once */
static S3_ONCE void s3_frame_all(s3_t *g, bool all, int32_t cs, int32_t sn, shapes_dirty_t *dirty)
{
#if LUMILANG_SCENE_SINK
    const bool wanted = s_sink_pick;
#endif
    for (uint16_t o = 0; o < g->n_ord; o++) {
        uint16_t top = g->ord[o];
        bool hid = g->item[top].hidden;
        g->reach[o] = (area16_t) { 0, 0, -1, -1 };
        for (uint16_t k = top; k <= top + g->item[top].kids; k++) {
            s3_item_t *it = &g->item[k];
#if LUMILANG_SCENE_SINK
            if (scene_sink_leaves(it, wanted)) continue;   /* the host draws it: `drawn` stays empty, so no band here paints it */
#endif
            uint32_t sig;
            lv_area_t box;
            if (S3_LEAD(it)) s3_side(g, it);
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

/* Whether a flow's dots are moving: what lies under the scene is then blitted under each dot's repaint, not drawn. */
/* @cost O(flows) per call; flows: a handful */
static bool s3_flowing(const s3_t *g)
{
    for (uint16_t f = 0; f < g->n_flow; f++)
        if (g->flow[f].ld->x->flow_loop_ms) return true;
    return false;
}

/* @lv-obj-del D1 s3_rest,s3_hold_under.arm: lv_obj_get_coords lv_obj_get_parent*3 -> none */
static void s3_hold_under(s3_t *g)
{
    (void) g;
}

/* Every lead's side not yet published written; whether any was. */
/* @cost O(items x local) per publish; items <= 4096; bounded: local_put_num finds among <= 16 local keys */
static bool s3_publish_keys(s3_t *g)
{
    g->pub_due = false;
    bool wrote = false;
    for (uint16_t k = 0; k < g->n_item; k++) {
        s3_item_t *it = &g->item[k];
        if (!S3_LEAD(it) || (it->pub_ok && it->pub == it->left)) continue;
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
    if (s3_publish_keys(g) && !local_patch(true)) local_flip(NULL);
}

/* At the build, before the labels that read them: each lead's side from the turn alone (the screen's scale and origin
 * only stretch it), so the first frame needs no second pass. */
/* @cost O(items x local) per build; items <= 4096; bounded: as s3_publish_keys */
static void s3_sides_now(s3_t *g, ctx_t *c)
{
    int32_t turn = s3_turn(g, c), cs = scene_cosine(turn), sn = scene_sine(turn);
    for (uint16_t k = 0; k < g->n_item; k++) {
        s3_item_t *it = &g->item[k];
        const int16_t *w = g->wv[it->v0 + it->nv - 1];
        if (S3_LEAD(it)) it->left = (int32_t) w[0] * cs + (int32_t) w[1] * sn < 0;   /* |w| <= 2^15 sqrt 2, |(cs, sn)| <= 2^15: below 2^31 */
    }
    if (!LUMILANG_SCENE_LEADS) return;   /* no lead: no side to publish */
    s_local_built = c->state;   /* a key is new against the state built, or a re-send of it gives the side away */
    s3_publish_keys(g);
    s_local_built = lumiv_none();
}

/* @cost O(items x local + fp) per arm; as s3_publish, which only the mocked build runs here (lv_async_call defers it otherwise) */
static void s3_pub_arm(s3_t *g)
{
    lv_async_call_cancel(s3_publish, g);
    lv_async_call(s3_publish, g);
}

/* What lies under the scene kept as a copy while it turns or its dots move, let go once it rests. */
/* @cost O(flows) per update; as s3_flowing */
static void s3_under(s3_t *g, bool turned)
{
    if (turned || s3_flowing(g)) s3_hold_under(g);   /* a turn repaints the whole scene, step after step */
}

#ifndef S3_MOVING_WHOLE
#define S3_MOVING_WHOLE RAST_CHEAP   /* a turning scene's edges: RAST_FULL every frame, RAST_WHOLE pixels, RAST_CHEAP blends */
#endif
#define S3_SETTLE_MS 120    /* a scene turned again within this is moving: its faces' edges drawn cheaply */

/* The edge quality faces draw in now (RAST_*). @req UI-104 */
static uint8_t s3_whole(const s3_t *g)
{
#if LUMILANG_TEST_HOOKS
    if (lumilang_s3_moving >= 0) return (uint8_t) lumilang_s3_moving;
#endif
    return LUMILANG_SCENE_TURN && g->moving ? S3_MOVING_WHOLE : RAST_FULL;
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
    shapes_dirty_t d;
    d.n = 0;
    for (uint16_t k = 0; k < g->n_item; k++) {   /* what drew faces: lines and boxes drew as ever */
        const s3_item_t *it = &g->item[k];
        if (it->kind != S3_LINE && it->kind != S3_BILL && !it->hidden && it->drawn.x2 >= it->drawn.x1) dirty_add(&d, &it->drawn);
    }
    dirty_flush(g->host, &d);
}
#endif

/* The scene turned: within S3_SETTLE_MS of the last turn's frame it is moving, and its settle repaint waits. */
static void s3_turned(s3_t *g)
{
#if S3_MOVING_WHOLE
    const char *const *kinds;
    if (!lumilang_motion_kinds(lumilang_theme_cfg()->display, &kinds)) return;   /* a panel that snaps paints every turn final */
#if LUMILANG_EXACT_MOTION
    if (s_exact_motion) return;   /* every turn drawn final, as at rest */
#endif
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

/* The group's `binding` names read now, `w` and `h` the scene's size (0 before its layout), each at its target: a
 * scene runs no ease. Whether one moved. */
/* @cost O(binds x (texts + instr)) per update; binds <= 8; as shapes_bindings */
static bool scene_names_read(s3_t *scene, ctx_t *context)
{
    shapes_t *host = scene->host;
    if (!host->n_bind) return false;
    host->layout_width = (int16_t) LV_CLAMP(0, scene->lay_w, INT16_MAX);
    host->layout_height = (int16_t) LV_CLAMP(0, scene->lay_h, INT16_MAX);
    uint8_t mode = s_ease_mode;
    s_ease_mode = EASE_OFF;
    uint8_t moved = shapes_bindings(context, host, false);
    s_ease_mode = mode;
    host->layout_width = host->layout_height = -1;   /* a scene's repaints find its box themselves (dirty_flush()) */
    return moved != 0;
}

/* Reads what the state moved into the scene: whether anything changed, `*moved` whether a point or the turn did, `*turned` whether a patch turned it. */
/* @cost O(items x cls + verts) per update; items, verts <= 4096; bounded: as s3_read */
static bool scene_reread(s3_t *scene, lumiv_t state, bool all, bool *moved, bool *turned)
{
    if (scene->lay_w < 0) return false;
    ctx_t c;
    shapes_ctx(scene->host, state, &c);
    bool named = scene_names_read(scene, &c);
    /* a frame moves no key: it reads what kept SHAPES_KEY_BIND, a `binding` name or the clock (value_evaluate()); `all`
     * (a new box) repaints everything but places only what a moved key or name reaches */
    unsigned keys = (shapes_moved_keys(scene->host, state) & ~SHAPES_KEY_REST) | (scene->host->tick || named ? SHAPES_KEY_BIND : 0u);
    if (!keys && !all) return false;
    shapes_trace_from(scene->host, state);   /* each read keeps its keys: a patch re-reads only what they reach (#1665) */
    int32_t turn = scene->turn;
    *moved = all;
    bool changed = s3_read(scene, &c, keys, all, moved);
    s_tr_g = NULL;
    *turned = !all && turn != scene->turn;
    return changed;
}

/* Re-reads what the state moves and repaints what changed: the turn, hidden flags, picked classes, bound points. */
/* @cost O(items x (cls + faces) + verts + faces x pts) per update; items, verts, faces <= 4096; bounded: as scene_reread and s3_frame_all */
static int s3_update(s3_t *g, lumiv_t state, bool all)
{
    bool moved, turned;
    if (!scene_reread(g, state, all, &moved, &turned)) return 0;
    int32_t cs = scene_cosine(g->turn), sn = scene_sine(g->turn);
    if (moved) {
        s3_project(g, cs, sn);
#if LUMILANG_SCENE_SINK
        if (!g->sink || g->sink_sort)   /* the host's depth buffer orders what it draws, but not where the CPU's items fall among it */
#endif
        s3_sort(g, cs, sn);
    }
    if (moved || all) s3_flow_pts(g);
    s3_under(g, turned);
    if (LUMILANG_SCENE_TURN && turned) s3_turned(g);
    shapes_dirty_t dirty;
    dirty.n = 0;
    s3_frame_all(g, all, cs, sn, &dirty);
    if (LUMILANG_SCENE_LEADS && g->pub_due) s3_pub_arm(g);
#if LUMILANG_SCENE_SINK
    scene_sink_frame(g, cs, sn);
    if (!g->sink)
#endif
    if (all || dirty.n) s3_snaps(g);   /* the seams only a repaint reads */
    dirty_flush(g->host, &dirty);
    return dirty.n;
}

/* ------------------------------------------------------------ the draw --- */

/* @cost O(pts x rows x w) per face; as rast_fill */
static void s3_fill(s3_t *g, lv_layer_t *layer, const lv_area_t *cc, const s3_item_t *it, const s3_face_t *f)
{
    rast_pt_t corners[SCENE_CORNERS_MAX];
    uint8_t count = (uint8_t) LV_MIN(f->n, SCENE_CORNERS_MAX);
    for (uint8_t corner = 0; corner < count; corner++) {
        const s3_pt_t *at = &g->sv[g->idx[f->i0 + corner]];
        corners[corner] = (rast_pt_t) { (at->x + cc->x1) * RAST_PX, (at->y + cc->y1) * RAST_PX };
    }
    lv_color_t col = it->ramp ? f->col : it->col;
#if LUMILANG_SCENE3D   /* without scenes s_rast_whole is a constant (lumilang_poly_raster.inc) */
    s_rast_whole = s3_whole(g);
#if LUMILANG_TEST_HOOKS
    lumilang_s3_moving_fills += s_rast_whole != RAST_FULL;
#endif
#endif
    rast_fill(layer, corners, count, col, LV_OPA_COVER, f->snap, NULL, 0);
#if LUMILANG_SCENE3D
    s_rast_whole = RAST_FULL;
#endif
    lumilang_s3_faces_drawn++;
}

/* A line's segments, round-capped. */
/* @cost O(pts x rows x w) per line; pts <= 16 */
static void s3_draw_line(const s3_t *g, lv_layer_t *layer, const lv_area_t *cc, const s3_item_t *it)
{
    line_draw_t *ld = it->flow ? s3_flow_of(g, (uint16_t) (it - g->item)) : NULL;
    lv_color_t col = ld ? line_track_color(ld) : it->col;   /* under dots, a rail */
#if LUMILANG_SCENE_SINK
    if (!it->hosted)   /* the host draws the rail */
#endif
    for (uint16_t i = it->v0; i + 1 < it->v0 + it->nv + (S3_LEAD(it) ? 1 : 0); i++) {
        const s3_pt_t *a = &g->sv[i], *b = &g->sv[S3_LEAD(it) && i + 1 == it->v0 + it->nv ? i + 1 + !it->left : i + 1];
        lv_point_precise_t p = { a->x + cc->x1, a->y + cc->y1 }, q = { b->x + cc->x1, b->y + cc->y1 };
        line_seg(layer, p, q, col, LV_OPA_COVER, it->width, true, NULL);
    }
    if (!ld) return;
    lv_area_t o;
    /* @lv-obj-del D1 s3_draw_line.arm: lv_obj_get_coords -> group_coords */
    group_coords(g->host, &o, NULL);
    line_flow_draw(ld, layer, &o, LV_OPA_COVER);
}

/* An item's shown faces, when `in` this band. */
/* @cost O(faces x pts x rows x w) per item; as s3_fill */
static void s3_fill_faces(s3_t *g, lv_layer_t *layer, const lv_area_t *cc, const s3_item_t *it, bool in)
{
    for (uint8_t fi = 0; in && fi < it->nf; fi++)
        if (g->face[it->f0 + fi].flags & S3F_VIS) s3_fill(g, layer, cc, it, &g->face[it->f0 + fi]);
}

typedef struct {
    const uint8_t *bits;
    int32_t box_width, box_height;
    uint32_t bits_per_pixel, row_bits;
    uint32_t gain;              /* lv_font_conv's alpha of a `bpp` bit value is v * 255 / (2^bpp - 1): 255 divides by 1, 3, 15 and 255 */
} scene_bitmap_t;

/* The texel (column, row) of a glyph as an alpha; outside its box, 0. */
static inline uint32_t scene_bitmap_alpha(const scene_bitmap_t *bitmap, int32_t column, int32_t row)
{
    if ((uint32_t) column >= (uint32_t) bitmap->box_width || (uint32_t) row >= (uint32_t) bitmap->box_height) return 0;
    uint32_t bit = (uint32_t) row * bitmap->row_bits + (uint32_t) column * bitmap->bits_per_pixel;
    return ((bitmap->bits[bit >> 3] >> (8 - bitmap->bits_per_pixel - (bit & 7))) & ((1u << bitmap->bits_per_pixel) - 1)) * bitmap->gain;
}

/* What one lying label's glyphs share: the target, the map, and the edge quality `mode` (RAST_*). At RAST_FULL a pixel
 * averages 2 x 2 taps, quarter pixels either side of its centre (in texels); at CHEAP and WHOLE it reads its centre. */
typedef struct {
    rast_target_t target;
    const scene_text_t *text;
    int32_t anchor[2];          /* the map's origin in the layer's px, Q16 */
    int32_t tap_along[4], tap_down[4], reach;
    uint8_t mode, taps;   /* taps: 4 at RAST_FULL, else 1 */
    bool plain;
} scene_ink_t;

/* (`first` x `dx` + `second` x `dy`) >> SCENE_TEXT_FRACTION, floored, as its low 32 bits: a row's first texel, Q16. */
static int32_t scene_text_row(int32_t first, int32_t dx, int32_t second, int32_t dy)
{
    uint32_t high, low, second_high, second_low;
    fixed_multiply_signed(first, dx, &high, &low);
    fixed_multiply_signed(second, dy, &second_high, &second_low);
    low += second_low;
    return fixed_wide_floor(high + second_high + (low < second_low), low, SCENE_TEXT_FRACTION);
}

/* One pixel's alpha at texel (along, down), Q16: the mean of 4 taps at RAST_FULL, else the centre's own texel. */
/* @cost O(1) per pixel; 4 texel reads at RAST_FULL, one else */
static inline uint32_t scene_ink_alpha(const scene_bitmap_t *tx, uint8_t taps, uint8_t mode, const int32_t tap_along[4], const int32_t tap_down[4], int32_t along, int32_t down)
{
    uint32_t alpha = 0;
    if (taps == 1) {
        alpha = scene_bitmap_alpha(tx, along >> SCENE_TEXT_FRACTION, down >> SCENE_TEXT_FRACTION);
        return mode == RAST_WHOLE ? (alpha >= 128 ? 255 : 0) : alpha;
    }
    for (uint8_t tap = 0; tap < 4; tap++) alpha += scene_bitmap_alpha(tx, (along + tap_along[tap]) >> SCENE_TEXT_FRACTION, (down + tap_down[tap]) >> SCENE_TEXT_FRACTION);
    return (alpha + 2) >> 2;
}

/* A glyph's top left at text pixel (glyph_x, glyph_y) as Q16 layer px `at`, and the whole pixels its parallelogram spans from it. */
/* The sums wrap (unsigned) rather than overflow: a face within SCENE_TEXT_EDGE_MAX keeps them in 32 bits, a crafted one only garbles. */
/* @cost O(1) per glyph; bounded: two axes */
static void scene_ink_box(const scene_ink_t *ink, const lv_font_glyph_dsc_t *glyph, int32_t glyph_x, int32_t glyph_y, int32_t at[2], lv_area_t *box)
{
    const scene_text_t *x = ink->text;
    int32_t low[2], high[2];
    for (int axis = 0; axis < 2; axis++) {   /* the corner at (glyph_x, glyph_y) and the two edges, whichever way they run */
        int32_t across = (int32_t) ((uint32_t) x->map[0][axis] * (uint32_t) glyph->box_w), down = (int32_t) ((uint32_t) x->map[1][axis] * (uint32_t) glyph->box_h);
        uint32_t corner = (uint32_t) ink->anchor[axis] + (uint32_t) x->map[0][axis] * (uint32_t) glyph_x + (uint32_t) x->map[1][axis] * (uint32_t) glyph_y;
        at[axis] = (int32_t) corner;
        low[axis] = (int32_t) (corner + (uint32_t) LV_MIN(across, 0) + (uint32_t) LV_MIN(down, 0)) >> SCENE_TEXT_FRACTION;
        high[axis] = (int32_t) (corner + (uint32_t) LV_MAX(across, 0) + (uint32_t) LV_MAX(down, 0)) >> SCENE_TEXT_FRACTION;
    }
    *box = (lv_area_t) { low[0], low[1], high[0], high[1] };
}

/* One glyph whose box has its top left at text pixel (glyph_x, glyph_y): each pixel of its parallelogram through the inverse map. */
/* @cost O(bbox px) per glyph; the parallelogram's box, 2 x 2 taps a px at RAST_FULL; bounded: one pixel a span */
static void scene_text_glyph(scene_ink_t *ink, const lv_font_glyph_dsc_t *glyph, int32_t glyph_x, int32_t glyph_y)
{
    const scene_text_t *x = ink->text;
    rast_target_t *target = &ink->target;
    const lv_font_fmt_txt_dsc_t *table = glyph->resolved_font->dsc;
    scene_bitmap_t tx = { &table->glyph_bitmap[table->glyph_dsc[glyph->gid.index].bitmap_index], glyph->box_w, glyph->box_h, table->bpp,
                       glyph->stride ? (uint32_t) glyph->stride * 8u : (uint32_t) glyph->box_w * table->bpp, 255u / ((1u << table->bpp) - 1) };
    int32_t at[2];
    lv_area_t box;
    scene_ink_box(ink, glyph, glyph_x, glyph_y, at, &box);
    if (!lv_area_intersect(&box, &box, &target->clip)) return;
    const uint8_t taps = ink->taps, mode = ink->mode;
    int32_t tap_along[4], tap_down[4];
    memcpy(tap_along, ink->tap_along, sizeof tap_along);
    memcpy(tap_down, ink->tap_down, sizeof tap_down);
    const int32_t along_low = -ink->reach, along_high = (glyph->box_w << SCENE_TEXT_FRACTION) + ink->reach;
    const int32_t down_low = -ink->reach, down_high = (glyph->box_h << SCENE_TEXT_FRACTION) + ink->reach;
    const int32_t dy = (int32_t) (((uint32_t) box.y1 << SCENE_TEXT_FRACTION) + (1u << (SCENE_TEXT_FRACTION - 1)) - (uint32_t) at[1]);
    const int32_t dx = (int32_t) (((uint32_t) box.x1 << SCENE_TEXT_FRACTION) + (1u << (SCENE_TEXT_FRACTION - 1)) - (uint32_t) at[0]);
    int32_t row_along = scene_text_row(x->inverse[0], dx, x->inverse[1], dy), row_down = scene_text_row(x->inverse[2], dx, x->inverse[3], dy);
    for (int32_t y = box.y1; y <= box.y2; y++, row_along += x->inverse[1], row_down += x->inverse[3]) {   /* a row down adds inverse[1], inverse[3] whole */
        int32_t along = row_along, down = row_down;
        if (ink->plain) rast_row_at(target, y);
        for (int32_t px = box.x1; px <= box.x2; px++, along += x->inverse[0], down += x->inverse[2]) {
            if (along < along_low || along >= along_high || down < down_low || down >= down_high) continue;
            uint32_t alpha = scene_ink_alpha(&tx, taps, mode, tap_along, tap_down, along, down);
            if (alpha <= LV_OPA_MIN) continue;
            if (ink->plain) rast_span_plain(target, px - target->clip.x1, 1, (lv_opa_t) alpha);
            else rast_span_slow(target, px, y, 1, (lv_opa_t) alpha);
        }
    }
}

/* The target for a text drawn into `clip`, its taps and its origin in the layer; false: nothing of it is drawn. */
/* @cost O(1) per text; bounded: four taps */
static bool scene_ink_open(scene_ink_t *ink, lv_layer_t *layer, const lv_area_t *clip, const lv_area_t *content, struct rast_pend *pending)
{
    const scene_text_t *x = ink->text;
    if (!rast_target(layer, clip, x->color, LV_OPA_COVER, NULL, &ink->target)) return false;
    ink->target.pend = pending;   /* rast_target() leaves this unset; a target with no direct buffer (an e-paper board) needs it */
    if (ink->mode == RAST_FULL && lumilang_theme_inks_only()) ink->mode = RAST_WHOLE;   /* a palette's inks have no blend */
    ink->plain = rast_plain(&ink->target);
    ink->taps = ink->mode == RAST_FULL ? 4 : 1;
    for (int tap = 0; tap < 4 && ink->taps == 4; tap++) {
        int32_t step_x = (tap & 1) ? 1 : -1, step_y = (tap & 2) ? 1 : -1;
        ink->tap_along[tap] = (x->inverse[0] * step_x + x->inverse[1] * step_y) / 4;
        ink->tap_down[tap] = (x->inverse[2] * step_x + x->inverse[3] * step_y) / 4;
        ink->reach = LV_MAX(ink->reach, LV_MAX(LV_ABS(ink->tap_along[tap]), LV_ABS(ink->tap_down[tap])));
    }
    ink->anchor[0] = (int32_t) ((uint32_t) x->anchor[0] + ((uint32_t) content->x1 << SCENE_TEXT_FRACTION));
    ink->anchor[1] = (int32_t) ((uint32_t) x->anchor[1] + ((uint32_t) content->y1 << SCENE_TEXT_FRACTION));
    return true;
}

/* A lying label drawn into this band, letter by letter, through its parent's own face. Out of line: inlined, it tripled s3_draw_item's frame. */
/* @cost O(letters x bbox px) per text; as scene_text_glyph */
static __attribute__((noinline)) void scene_text_draw(s3_t *scene, lv_layer_t *layer, const lv_area_t *content, const s3_item_t *it, bool in)
{
    const scene_text_t *x = &scene->texts[it->bill];
    const s3_item_t *owner = &scene->item[it->parent];
    if (!in || !x->drawn || !(scene->face[owner->f0 + it->on].flags & S3F_VIS)) return;
    lv_area_t clip = area_on_screen(&it->drawn, content);
    scene_ink_t ink = { .text = x, .mode = s3_whole(scene) };
    struct rast_pend pending = { 0 };
    if (!line_area_clip(&clip, &layer->_clip_area) || !scene_ink_open(&ink, layer, &clip, content, &pending)) return;
    int32_t advance = 0;
    uint32_t at = 0, letter, next;
    while (x->text[at]) {
        lv_text_encoded_letter_next_2(x->text, &letter, &next, &at);
        lv_font_glyph_dsc_t glyph;
        lv_font_get_glyph_dsc(x->font, &glyph, letter, next);
        if (glyph.box_w && glyph.box_h && glyph.resolved_font) scene_text_glyph(&ink, &glyph, advance + glyph.ofs_x, x->rise - glyph.box_h - glyph.ofs_y);
        advance += glyph.adv_w;
    }
    if (!ink.target.bpp) rast_pend_flush(&ink.target);
}

/* What an item draws of itself, when `in` this band: a line, a box, a label's letters, or a solid or face with no decal
 * to place between its faces. True when its faces and its decals still follow; a box has no face, only decals. */
/* @cost O(faces x pts x rows x w) per item; as s3_fill */
static bool scene_draw_own(s3_t *scene, lv_layer_t *layer, const lv_area_t *content, const s3_item_t *item, bool in)
{
    if (item->kind == S3_LINE) {
        if (in) s3_draw_line(scene, layer, content, item);
        return false;
    }
    if (item->kind == S3_BILL) {
        lv_area_t box = area_on_screen(&item->drawn, content);
        if (in) shape_draw_box(layer, &scene->bill[item->bill].paint, &box);
        return true;
    }
    if (LUMILANG_SCENE_TEXT && item->bill != S3_NONE) {   /* a label lying on its parent's face: no fill of its own */
        scene_text_draw(scene, layer, content, item, in);
        return false;
    }
    if (item->kids) return true;
    s3_fill_faces(scene, layer, content, item, in);
    return false;
}

/* @cost O(kids x faces x pts x rows x w) per item; as s3_fill */
static void s3_draw_item(s3_t *g, lv_layer_t *layer, const lv_area_t *cc, uint16_t k)
{
    const s3_item_t *it = &g->item[k];
    if (it->hidden || it->drawn.x2 < it->drawn.x1) return;
    lv_area_t a = area_on_screen(&it->drawn, cc);
    bool in = line_area_clip(&a, &layer->_clip_area);
    if (!scene_draw_own(g, layer, cc, it, in)) return;
    for (uint8_t fi = 0; fi < it->nf; fi++) {
        if (in && s3_filled(&g->face[it->f0 + fi])) s3_fill(g, layer, cc, it, &g->face[it->f0 + fi]);
        for (uint16_t d = s3_next_kid(g, k, k, fi); d; d = s3_next_kid(g, k, d, fi)) s3_draw_item(g, layer, cc, d);
    }
    for (uint16_t d = s3_next_kid(g, k, k, -1); d; d = s3_next_kid(g, k, d, -1)) s3_draw_item(g, layer, cc, d);
}

/* @cost O(items x faces x pts x rows x w) per draw; as s3_draw_item; bounded: each item drawn once */
static void s3_draw(s3_t *g, lv_layer_t *layer)
{
    lv_area_t cc;
    /* @lv-obj-del D1 s3_draw.arm: lv_obj_get_content_coords -> group_coords */
    group_coords(g->host, NULL, &cc);
#if LUMILANG_SCENE_SINK
    if (g->sink) scene_sink_snapshot(g, layer, &cc);
#endif
    const lv_area_t *clip = &layer->_clip_area;
    for (uint16_t o = 0; o < g->n_ord; o++) {
        const area16_t *reach = &g->reach[o];
        if (reach->x2 < reach->x1 || reach->x1 + cc.x1 > clip->x2 || reach->x2 + cc.x1 < clip->x1
            || reach->y1 + cc.y1 > clip->y2 || reach->y2 + cc.y1 < clip->y1) continue;   /* nothing of it in this band */
        s3_draw_item(g, layer, &cc, g->ord[o]);
    }
#if LUMILANG_SCENE_SINK
    if (g->sink) scene_sink_after(g, layer, &cc);
#endif
    if (g->turn_pending) {
        g->turn_pending = false;
        g->turn_drawn_at = lv_tick_get();
    }
    rast_release();
}

LUMILANG_HOT_END
static void s3_free(s3_t *g);   /* also ends the marker for tools that read declarations */

/* ------------------------------------------------------------ a press --- */

#include "lumilang_hit_math.h"
/* Face `f` holds `u` (content px, doubled: a pixel is its centre). */
/* @cost O(pts) per face; pts <= 32 */
static bool s3_face_holds(const s3_t *g, const s3_face_t *f, hit_pt_t u)
{
    int32_t corners[2 * SCENE_CORNERS_MAX];
    uint8_t count = (uint8_t) LV_MIN(f->n, SCENE_CORNERS_MAX);
    for (uint8_t corner = 0; corner < count; corner++) {
        corners[2 * corner] = g->sv[g->idx[f->i0 + corner]].x;
        corners[2 * corner + 1] = g->sv[g->idx[f->i0 + corner]].y;
    }
    return count >= 3 && hit_outline(corners, count, u, 0);
}

/* Whether a box item's drawn area holds `u`. */
static bool s3_box_holds(const s3_item_t *it, hit_pt_t u)
{
    const lv_area_t *b = &it->drawn;
    return it->kind == S3_BILL && u.x >= 2 * b->x1 && u.x <= 2 * b->x2 + 1 && u.y >= 2 * b->y1 && u.y <= 2 * b->y2 + 1;
}

/* Whether `item` is drawn where a press can land: lines and shadows take none. */
static bool scene_item_shows(const s3_item_t *item)
{
    return !item->hidden && item->drawn.x2 >= item->drawn.x1 && item->kind != S3_LINE && item->kind != S3_CAST;
}

/* Whether face `face` of `item` is shown and holds `point`. */
/* @cost O(pts) per face; pts <= 32 */
static bool scene_face_shown(const s3_t *scene, const s3_item_t *item, int face, hit_pt_t point)
{
    return (scene->face[item->f0 + face].flags & S3F_VIS) && s3_face_holds(scene, &scene->face[item->f0 + face], point);
}

/* In s3_draw_item()'s order, `*top` becomes each of item `k` and its decals whose fill holds `u`; lines and shadows take none. */
/* @cost O(kids x faces x pts) per item; as s3_draw_item */
static void s3_item_at(const s3_t *g, uint16_t k, hit_pt_t u, int *top)
{
    const s3_item_t *it = &g->item[k];
    if (!scene_item_shows(it)) return;
    if (s3_box_holds(it, u)) *top = k;
    for (int fi = it->kind == S3_BILL ? it->nf : 0; fi <= it->nf; fi++) {   /* each face, then its decals; last, the rest */
        int decal_face = fi < it->nf ? fi : -1;
        if (decal_face >= 0 && scene_face_shown(g, it, fi, u)) *top = k;
        for (uint16_t decal = s3_next_kid(g, k, k, decal_face); decal; decal = s3_next_kid(g, k, decal, decal_face)) s3_item_at(g, decal, u, top);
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
        if (id && !S3_LEAD(&g->item[k]) && s3_id_in(id, (unsigned) strlen(id), names)) return true;
    }
    return false;
}

/* records: scene `g`'s box inside its record's padding (`*cc`, an object's content box), and whether screen point (x, y)
 * lands in it where it shows: a scene of the entered tree, so a press lands in one tree (s3_hit()). */
/* @cost O(trees x hosts + depth) per call; as tree_host_record and tree_shown_up */
static bool s3_record_under(const s3_t *g, int32_t x, int32_t y, lv_area_t *cc)
{
    const tree_node_t *record = tree_host_record(g->host);
    if (!record || !tree_shown_up((uint16_t) (record - s_tree.n))) return false;
    group_coords(g->host, NULL, cc);
    return x >= cc->x1 && x <= cc->x2 && y >= cc->y1 && y <= cc->y2;
}

#if LUMILANG_SCENE_SINK
typedef struct { uint16_t *order; area16_t *reach; } sink_pick_t;

/* The hosted items made ready for a press at this turn, as the CPU draws them; what the update left is kept in `*kept`. False: no memory, nothing was changed. */
/* @cost O(items x faces x pts) per press; as s3_update */
static bool scene_sink_pick_begin(s3_t *scene, sink_pick_t *kept)
{
    kept->order = lumilang_malloc((size_t) scene->n_ord * sizeof *kept->order);
    kept->reach = lumilang_malloc((size_t) scene->n_ord * sizeof *kept->reach);
    if (!kept->order || !kept->reach) {
        free(kept->order);
        free(kept->reach);
        return false;
    }
    memcpy(kept->order, scene->ord, (size_t) scene->n_ord * sizeof *kept->order);
    memcpy(kept->reach, scene->reach, (size_t) scene->n_ord * sizeof *kept->reach);
    int32_t cs = scene_cosine(scene->turn), sn = scene_sine(scene->turn);
    s_sink_pick = true;
    s3_project(scene, cs, sn);
    s3_sort(scene, cs, sn);
    s3_frame_all(scene, true, cs, sn, NULL);
    s_sink_pick = false;
    return true;
}

/* The draw order and reach the update left, and the hosted items drawn nowhere here again. */
/* @cost O(items) per press; items <= S3_ITEMS_MAX (4096) */
static void scene_sink_pick_end(s3_t *scene, sink_pick_t *kept)
{
    memcpy(scene->ord, kept->order, (size_t) scene->n_ord * sizeof *kept->order);
    memcpy(scene->reach, kept->reach, (size_t) scene->n_ord * sizeof *kept->reach);
    for (uint16_t index = 0; index < scene->n_item; index++)
        if (scene->item[index].hosted && !scene->item[index].flow) scene->item[index].drawn = (lv_area_t) { 0, 0, -1, -1 };
    free(kept->order);
    free(kept->reach);
}
#endif

/* Whether screen point (x, y) lands on a 3D item named in `names` (an id or a list) where it shows: its drawn faces and
 * decals, not where another item covers it or where it is turned away. @req UI-88 */
/* @cost O(scenes x items x kids x faces x pts) per press; as s3_item_at; bounded: each face once a scene */
static bool s3_hit(lumiv_t names, int32_t x, int32_t y)
{
    for (const s3_t *g = s_s3; g; g = g->next) {
        lv_area_t cc;
        /* @lv-obj-del D1 s3_hit.arm: lv_obj_get_content_coords lv_obj_is_visible -> s3_record_under */
        if (!s3_record_under(g, x, y, &cc)) continue;
        int top = -1;
        hit_pt_t u = { 2 * (x - cc.x1) + 1, 2 * (y - cc.y1) + 1 };
#if LUMILANG_SCENE_SINK
        sink_pick_t kept;
        if (g->sink && !scene_sink_pick_begin((s3_t *) g, &kept)) continue;   /* out of memory: what the host drew cannot be asked */
        if (g->sink) {
            for (uint16_t order = 0; order < g->n_ord; order++) s3_item_at(g, g->ord[order], u, &top);
            bool named = top >= 0 && s3_named(g, top, names);
            scene_sink_pick_end((s3_t *) g, &kept);
            if (named) return true;
            continue;
        }
#endif
        for (uint16_t o = 0; o < g->n_ord; o++) s3_item_at(g, g->ord[o], u, &top);
        if (top >= 0 && s3_named(g, top, names)) return true;
    }
    return false;
}

/* ------------------------------------------------------------ the widget --- */

/* records: whether a scene's box inside its record's padding, as an object's content box, is not the size last kept,
 * which then keeps the new one (shapes_resized()). */
/* @cost O(trees x hosts) per call; as group_coords */
static inline __attribute__((always_inline)) bool scene_record_resized(s3_t *scene)
{
    lv_area_t content;
    group_coords(scene->host, NULL, &content);
    int32_t w = lv_area_get_width(&content), h = lv_area_get_height(&content);
    if (w == scene->lay_w && h == scene->lay_h) return false;
    scene->lay_w = w;
    scene->lay_h = h;
    return true;
}

/* A scene laid out and read again for its new box; out of line, the draw calls it only when its box moved. */
/* @cost O(items x (cls + faces) + verts) per resize; as s3_update */
static __attribute__((noinline)) void scene_relayout(s3_t *scene)
{
    if (!LUMILANG_SCENE3D) return;   /* the part is left out */
    s3_layout(scene);
    s3_update(scene, lumilang_live_state(scene->doc), true);
}

/* @cost O(scenes) per delete; scenes: those shown; bounded: an s3 flow line frees no point expressions, and a scene's host holds no per-shape list */
static void s3_free(s3_t *g)
{
    if (g->hold) lv_timer_delete(g->hold);
    if (g->settle) lv_timer_delete(g->settle);
    if (LUMILANG_SCENE_LEADS) lv_async_call_cancel(s3_publish, g);
    for (uint16_t f = 0; f < g->n_flow; f++) {
        line_draw_free(g->flow[f].ld);
    }
    for (s3_t **p = &s_s3; *p; p = &(*p)->next)
        if (*p == g) {
            *p = g->next;
            break;
        }
    shapes_release(g->host);   /* the keys its reads kept, a box's shadows */
#if LUMILANG_SCENE_SINK
    scene_sink_free(g);
#endif
    free(g);
}

/* The scene, its host and its arrays in one block, sized to what its children count to (S3N_*); NULL past a limit. */
static s3_t *s3_new(const unsigned n[S3N_ALL])
{
    if (n[S3N_ITEMS] > S3_ITEMS_MAX || n[S3N_VERTS] > S3_VERTS_MAX || n[S3N_FACES] > S3_FACES_MAX || n[S3N_IDX] > S3_IDX_MAX) return NULL;
    /* the second part is the host and its `binding` slots, as group_bind() finds them */
    const size_t sz[] = { sizeof(s3_t), SHAPES_BIND_AT + n[S3N_NAMES] * sizeof(shapes_bind_t), n[S3N_ITEMS] * sizeof(s3_item_t), n[S3N_VERTS] * sizeof(int16_t[3]),   // namecheck: ok the file's short names, renamed with it
                          n[S3N_VERTS] * sizeof(s3_pt_t), n[S3N_FACES] * sizeof(s3_face_t), n[S3N_IDX] * sizeof(uint16_t),
                          n[S3N_TOPS] * sizeof(uint16_t), n[S3N_BILLS] * sizeof(s3_bill_t),
                          n[S3N_FLOWS] * sizeof(s3_flow_t), n[S3N_TOPS] * sizeof(area16_t), n[S3N_TOPS] * sizeof(uint16_t),
                          n[S3N_TEXTS] * sizeof(scene_text_t) };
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
    g->bill = (s3_bill_t *) (b + off[8]);
    g->flow = (s3_flow_t *) (b + off[9]);
    g->reach = (area16_t *) (b + off[10]);
    g->sort_tmp = (uint16_t *) (b + off[11]);
    g->texts = (scene_text_t *) (b + off[12]);
    return g;
}

/* What group `node`'s children count to (S3N_*). */
/* @cost O(children x kids x pts) per build; as s3_count */
static void scene_sizes(lumiv_t node, unsigned counts[S3N_ALL])
{
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        s3_count(child, counts);
        counts[S3N_TOPS]++;
    }
    counts[S3N_NAMES] = LV_MIN(lumiv_len(lumiv_get(node, LUMIK_BINDING)), LUMILANG_SHAPES_BINDINGS);
}

/* The scene's and its host group's fields, then its camera and its children, the top-level ones into `ord`. */
/* @cost O(items x depth x pts x pts + items x cls) per build; as s3_child over every item, depth <= LUMINODE_MAX_DEPTH (32) */
static void scene_set_up(s3_t *scene, ctx_t *context, lumiv_t node, unsigned names)
{
    *scene->host = (shapes_t) { .doc = context->doc, .node = node.h,
                                .end = luminode_end(node.d, node.h), .layout_width = -1, .layout_height = -1, .outline = token_by_id(LUMIVV_OUTLINE),
                                .scope = node.s, .cap_bind = (uint8_t) names };
    scene->host->active = context->active;
    scene->doc = context->doc;
    scene->node = node.h;
    scene->scope = node.s;
    scene->lay_w = scene->lay_h = -1;
    bool reads = false;
    shapes_names_take(scene->host, node, &reads);
    scene->host->tick = (uint8_t) (scene->host->tick | subtree_reads_tick(context, node));
    const shapes_t *outer = context->shapes;
    context_group_set(context, scene->host);
    scene_names_read(scene, context);
    shapes_trace_from(scene->host, context->state);
    s3_camera(scene, context, lumiv_get(node, LUMIK_CAMERA));
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN)) {
        uint16_t at = scene->n_item;
        s3_child(scene, context, child, S3_NONE);
        if (scene->n_item > at) scene->ord[scene->n_ord++] = at;
    }
    s_tr_g = NULL;
    context_group_set(context, outer);
}

/* @cost O(items x depth x pts x pts + items x cls) per build; items <= S3_ITEMS_MAX (4096), depth <= LUMINODE_MAX_DEPTH (32); as scene_set_up */
static __attribute__((noinline)) void s3_build(ctx_t *context, lumiv_t node)   // namecheck: ok declared in lumilang_internal.h
{
    if (!LUMILANG_SCENE3D) return;   /* the part is left out */
    unsigned counts[S3N_ALL] = { 0 };
    scene_sizes(node, counts);
    s3_t *scene = s3_new(counts);
    if (!scene) {
        LUMILOG(W, 117, "a 3D group of %u items, %u corners and %u faces is past a cap or out of memory; it is not drawn",
             counts[S3N_ITEMS], counts[S3N_VERTS], counts[S3N_FACES]);
        context->rep->ignored_props++;
        return;
    }
    scene_set_up(scene, context, node, counts[S3N_NAMES]);
#if LUMILANG_SCENE_SINK
    scene_sink_classify(scene);
#endif
    s3_inner_sides(scene);
    s3_tee_edges(scene);
    s3_sides_now(scene, context);
    scene->next = s_s3;
    s_s3 = scene;
    if (LUMILANG_SCENE_PRESS) s_scene_hit = s3_hit;   /* the press path (lumilang_hit.inc) asks scenes only once one exists */
    /* @lv-obj-del BL1 s3_build.arm: lv_obj_add_event_cb*3 -> tree_host_add */
    if (!tree_host_add((uint16_t) (s_tree_kinds.building - 1u), (uint8_t) TK_SHAPES, scene->host)) {   /* the record hosts its group; the tree frees it */
        s3_free(scene);
        tree_refused("memory");
    }
}

/* records: the scene whose host group is `group` (lumilang_tree_kinds.inc hosts it); NULL for a group that is no scene. */
/* @cost O(scenes) per call; scenes: those built, a handful */
static s3_t *scene_of_group(const shapes_t *group)
{
    if (!LUMILANG_SCENE3D) return NULL;   /* the part is left out */
    for (s3_t *scene = s_s3; scene; scene = scene->next)
        if (scene->host == group) return scene;
    return NULL;
}

/* records: a hosted scene drawn into `layer`, laid out first where its box moved, as its object's DRAW_MAIN does; with
 * no layer laid out only, as the tree's other groups are at build (UI-160). */
/* @cost O(scenes + items x faces x pts x rows x w) per draw; as scene_of_group, scene_relayout and s3_draw */
SCENE_HOOK_INLINE bool scene_record_draw(shapes_t *group, lv_layer_t *layer)
{
    s3_t *scene = scene_of_group(group);
    if (!scene) return false;
    if (scene_record_resized(scene)) scene_relayout(scene);
    if (layer) s3_draw(scene, layer);
    return true;
}

/* records: a state change read by a hosted scene, as its patch entry reads it (s3_patch()). */
/* @cost O(scenes + items x (cls + faces) + verts) per patch; as scene_of_group and s3_update */
static bool scene_record_patch(shapes_t *group, lumiv_t state)
{
    if (!LUMILANG_SCENE3D) return false;   /* the part is left out */
    s3_t *scene = scene_of_group(group);
    if (scene) s3_update(scene, state, false);
    return scene != NULL;
}

/* records: whether a scene draws `group`, whose shapes are then not what it paints. */
/* @cost O(scenes) per call; as scene_of_group */
static bool scene_record_owns(const shapes_t *group)
{
    return scene_of_group(group) != NULL;
}

/* records: a hosted scene freed with its tree, as its object's DELETE frees it. */
/* @cost O(scenes) per free; as scene_of_group and s3_free */
static bool scene_record_free(shapes_t *group)
{
    s3_t *scene = scene_of_group(group);
    if (scene) s3_free(scene);
    return scene != NULL;
}

/* records: the host group of the scene whose flow line `line` is, whose record's box its dots are drawn and repainted
 * in; NULL for any other line. */
/* @cost O(scenes x flows) per call; scenes and their flow lines: a handful each */
static const shapes_t *scene_flow_group(const line_draw_t *line)
{
    for (const s3_t *scene = s_s3; scene; scene = scene->next)
        for (uint16_t flow = 0; flow < scene->n_flow; flow++)
            if (scene->flow[flow].ld == line) return scene->host;
    return NULL;
}
