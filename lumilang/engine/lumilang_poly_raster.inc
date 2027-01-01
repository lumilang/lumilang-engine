/* A closed polygon's pixels in one pass: each pixel's exact covered area, blended straight into the layer's buffer.
 * A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_poly_raster.inc is a part of lumilang.c, not a unit of its own"
#endif
#include "lumilang_shadow_math.h"   /* a large corner's cover */

/* Signed-area accumulation, as font rasterisers do: an edge leaves in each cell of a row the share of that row's
 * height it covers there, and a running sum along the row is each pixel's coverage. Vertices are in 1/256 px: a
 * polygon's are whole pixels, a stroke's outline falls between them. @req UI-93 */
#define RAST_FX 8                       /* x in 1/256 px */
#define RAST_PX (1 << RAST_FX)
#define RAST_ONE (RAST_PX * RAST_PX)    /* a whole pixel's area */
#define RAST_MAX_POINTS LV_MAX(LUMILANG_LINE_MAX_POINTS, 18)   /* a fill's points its frame holds; past them, the unit's scratch */   // namecheck: ok RAST_ is the rasteriser's existing prefix
#define RAST_TOUCH 48                   /* cells a row notes; past that it is read cell by cell */

typedef struct { int32_t x, y; } rast_pt_t;   /* 1/256 px */

typedef struct {
    int32_t x, q, r, err, dy;   /* x where the current row's top crosses the edge's line; a row's floor step q, remainder r */
    int32_t x0, y0, x1, y1;     /* its ends, top first */
    int32_t row0, row1;         /* the rows it crosses, [row0, row1) */
    int8_t d;                   /* +1 down, -1 up */
    uint8_t kind;               /* RAST_SOFT, or as below */
    uint16_t next;              /* the next edge of its list in raster_rows() */
    int32_t *run;               /* a convex outline's: the row's run of cells it widens (entering or leaving), else NULL */
} rast_edge_t;
enum {
    RAST_SOFT,
    RAST_SNAP,     /* drawn hard and outward: a later polygon shares it and blends over it */
    RAST_COARSE,   /* in motion: each row's cover from where the line crosses mid-row, over that cell and the next */
};

typedef struct {
    int32_t *acc;     /* acc[0]: everything left of `lo`; acc[1 + x - lo]: pixel x */
    int32_t lo, hi;   /* the clip's columns */
    int32_t cells;    /* hi - lo + 1 */
    int32_t t0, t1;   /* the cells this row touched */
    uint8_t nt;       /* how many in `tj`, RAST_TOUCH + 1 once it overflowed: then every cell in [t0, t1] is read */
    bool runs;        /* a convex outline: no list, its entering and its leaving edges each touch one run of cells */
    bool open;        /* a convex outline whose columns the clip does not cut: every cell lands, unchecked */
    bool coarse;      /* its edges RAST_COARSE but the ones it snaps */
    bool even_odd;    /* a path's coverage folds its winding even-odd, not non-zero */
    bool hard;        /* a path on a whole-pixel target: a pixel at half coverage or more is whole, else empty */
    int32_t run[2][2];   /* [entering, leaving] cells, first and last */
    int32_t tj[RAST_TOUCH];
} rast_row_t;

static bool s_rast_coarse;   /* the next fills are in motion (UI-93) */
#if LUMILANG_EXACT_MOTION
static bool s_exact_motion;   /* every motion cut off: a moving edge is drawn as at rest @req UI-205 */
void lumilang_set_exact_motion(bool exact) { s_exact_motion = exact; }
bool lumilang_exact_motion(void) { return s_exact_motion; }
#endif
#define RAST_FULL 0    /* edge quality: exact coverage */
#define RAST_WHOLE 1   /* whole pixels */
#define RAST_CHEAP 2   /* a quarter-step blend an edge */
#if LUMILANG_SCENE3D
static uint8_t s_rast_whole;   /* the next fills' edge quality while a 3D scene turns (S3_MOVING_WHOLE) */
#else
static const uint8_t s_rast_whole = RAST_FULL;   /* only a turning scene sets a quality: a write does not compile @req UI-208 */
#endif
#define RAST_WHOLE_DRAWN (LUMILANG_SCENE3D || LUMILANG_EPAPER)   /* else s_rast_whole and a palette's inks are constants @req UI-208 */

#if LUMILANG_FRAME_LIST   /* @req CAP-15 a whole frame as one ordered list a graphics chip draws (lumilang/frame_list/); a host port's alone */
#ifndef LUMILANG_FULL_COLOUR
#error "LUMILANG_FRAME_LIST is a host port's (32-bit colour) alone: no firmware build defines it"
#endif
#include "lumilang_frame_hooks.h"
#endif

/* A box's rounded `clip` over its line children (UI-48), built once a draw: its rect, clamped radius, LVGL's radius
 * mask and a row of mask coverage as wide as the rect. */
typedef struct {
    lv_area_t rect;
    int32_t rout;
    lv_draw_sw_mask_radius_param_t mp;
    void *masks[2];
    lv_opa_t *buf;
} rast_clip_t;

/* A box's `clip` for one draw of its line, into `storage`; NULL when it has none or no row buffer (drawn unclipped). @req UI-48 */
static rast_clip_t *line_fill_clip_build(rast_clip_t *storage, int32_t clip_r, const lv_area_t *clip_rect)
{
    if (clip_r <= 0 || !clip_rect) return NULL;
    int32_t cw = clip_rect->x2 - clip_rect->x1 + 1;
    int32_t ch = clip_rect->y2 - clip_rect->y1 + 1;
    int32_t rout = box_radius_drawn(clip_r, cw, ch);
    if (rout <= 0 || cw <= 0) return NULL;
    storage->buf = lv_malloc((size_t) cw);
    if (!storage->buf) return NULL;
    storage->rect = *clip_rect;
    storage->rout = rout;
    lv_draw_sw_mask_radius_init(&storage->mp, clip_rect, rout, false);
    storage->masks[0] = &storage->mp;
    storage->masks[1] = NULL;
    return storage;
}

static void line_fill_clip_free(rast_clip_t *clip)
{
    if (!clip) return;
    lv_draw_sw_mask_free_param(&clip->mp);
    lv_free(clip->buf);
}

/* One draw unit's scratch: the row cells of a fill, and the edges of a path's cut or of an outline past RAST_MAX_POINTS
 * with that outline's points (line_fill()). A draw unit is a thread, so each owns its own, freed when its widget's draw
 * ends (rast_release): two units never share a byte, and none holds any between draws. @req UI-181 */
typedef struct {
    int32_t *cells;
    int32_t cell_capacity;
    uint32_t edge_bytes;
    void *edges;
    const line_draw_t *refused_line;   /* the outline whose fill line_fill() found no memory for */
} raster_scratch_t;
static __thread raster_scratch_t s_raster_scratch;

/* The edge scratch grown to `size` bytes, the largest of this widget's draw; NULL out of memory. */
static void *raster_edges(uint32_t size)
{
    if (size <= s_raster_scratch.edge_bytes) return s_raster_scratch.edges;
    void *grown = realloc(s_raster_scratch.edges, size);
    if (!grown) return NULL;
    s_raster_scratch.edges = grown;
    s_raster_scratch.edge_bytes = size;
    return grown;
}

/* Whether edge `edge` is one `snap` marks. A mask holds the first SNAP_POINTS_MAX edges; an outline past them gets none
 * (shape_poly_n()), so the modulo, free in a shift, never reads another edge's bit. */
#define SNAP_POINTS_MAX 32u
static inline bool edge_snapped(uint32_t snap, unsigned edge)
{
    return snap >> (edge % SNAP_POINTS_MAX) & 1u;
}

/* `run`: a convex outline's run this cell widens, else NULL and the cell is noted in the list. */
static inline __attribute__((always_inline)) void rast_put_in(rast_row_t *r, int32_t x, int32_t v, int32_t *run)
{
    if (x > r->hi) return;
    int32_t j = x < r->lo ? 0 : x - r->lo + 1;
    if (run) {
        run[0] = LV_MIN(run[0], j);
        run[1] = LV_MAX(run[1], j);
        r->acc[j] += v;
        return;
    }
    if (!r->acc[j] && r->nt <= RAST_TOUCH) {
        if (r->nt < RAST_TOUCH) r->tj[r->nt] = j;
        r->nt++;
    }
    r->acc[j] += v;
    r->t0 = LV_MIN(r->t0, j);
    r->t1 = LV_MAX(r->t1, j);
}

static inline __attribute__((always_inline)) void rast_put(rast_row_t *r, int32_t x, int32_t v)
{
    rast_put_in(r, x, v, NULL);
}

/* `v` in each of cells [a, b): left of the clip summed into its carry, right of it dropped. */
/* @cost O(w) per edge row; w <= 800 px (2960 on tablets) */
static inline __attribute__((always_inline)) void rast_put_run(rast_row_t *r, int32_t a, int32_t b, int32_t v, int32_t *run)
{
    if (a < r->lo) {
        int32_t k = LV_MIN(b, r->lo) - a;
        rast_put_in(r, a, v * k, run);
        a += k;
    }
    for (b = LV_MIN(b, r->hi + 1); a < b; a++) rast_put_in(r, a, v, run);
}

/* One edge's share of one row, from `xt` (top) to `xb` (bottom), direction `d`, over `h` of the row's 256. */
/* @cost O(w) per edge row; w <= 800 px */
static inline __attribute__((always_inline)) void rast_edge_row_in(rast_row_t *r, int32_t xt, int32_t xb, int32_t d, int32_t h,
                                                                     int32_t *run)
{
    int32_t x0 = LV_MIN(xt, xb), x1 = LV_MAX(xt, xb), tot = d * (RAST_ONE / RAST_PX) * h;
    int32_t c0 = x0 >> RAST_FX, c1 = (x1 + RAST_PX - 1) >> RAST_FX;   /* floor, ceil */
    if (c1 <= c0 + 1) {
        int32_t xmf = ((xt + xb) >> 1) - c0 * RAST_PX, v = d * (RAST_PX - xmf) * h;
        rast_put_in(r, c0, v, run);
        rast_put_in(r, c0 + 1, tot - v, run);
        return;
    }
    int32_t w = x1 - x0, x0f = x0 - c0 * RAST_PX, x1f = x1 - (c1 - 1) * RAST_PX;   /* a product: c0 may be negative */
    /* in RAST_ONE units: a0 = (1 - x0f)^2 / 2w and am = x1f^2 / 2w, the corners; s a whole cell's share */
    int32_t a0 = ((RAST_ONE / 2 / RAST_PX) * (RAST_PX - x0f) * (RAST_PX - x0f) / w) * h >> RAST_FX;
    int32_t am = ((RAST_ONE / 2 / RAST_PX) * x1f * x1f / w) * h >> RAST_FX;
    rast_put_in(r, c0, d * a0, run);
    if (c1 == c0 + 2) {
        rast_put_in(r, c0 + 1, tot - d * (a0 + am), run);
    } else {
        int32_t s = (RAST_ONE * RAST_PX / w) * h >> RAST_FX;
        int32_t a1 = (RAST_ONE * (RAST_PX * 3 / 2 - x0f) / w) * h >> RAST_FX;
        rast_put_in(r, c0 + 1, d * (a1 - a0), run);
        rast_put_run(r, c0 + 2, c1 - 1, d * s, run);
        rast_put_in(r, c1 - 1, tot - d * (a1 + (c1 - c0 - 3) * s + am), run);
    }
    rast_put_in(r, c1, d * am, run);
}

/* rast_edge_row_in() for an open row: cells from c0 on, the run widened once. A vertical edge on its last column's
 * right boundary adds 0 to the spare cell past the clip, which the run does not reach. */
/* @cost O(w) per edge row; w <= 800 px */
static void rast_edge_row_open(rast_row_t *r, int32_t xt, int32_t xb, int32_t d, int32_t h, int32_t *run)
{
    int32_t x0 = LV_MIN(xt, xb), x1 = LV_MAX(xt, xb), tot = d * (RAST_ONE / RAST_PX) * h;
    int32_t c0 = x0 >> RAST_FX, c1 = (x1 + RAST_PX - 1) >> RAST_FX, j0 = c0 - r->lo + 1, *a = r->acc + j0, m;
    if (c1 <= c0 + 1) {
        int32_t v = d * (RAST_PX - (((xt + xb) >> 1) - c0 * RAST_PX)) * h;
        a[0] += v;
        a[1] += tot - v;
        m = 1;
    } else {
        int32_t w = x1 - x0, x0f = x0 - c0 * RAST_PX, x1f = x1 - (c1 - 1) * RAST_PX;   /* a product: c0 may be negative */
        int32_t a0 = ((RAST_ONE / 2 / RAST_PX) * (RAST_PX - x0f) * (RAST_PX - x0f) / w) * h >> RAST_FX;
        int32_t am = ((RAST_ONE / 2 / RAST_PX) * x1f * x1f / w) * h >> RAST_FX;
        m = c1 - c0;
        a[0] += d * a0;
        if (m == 2) {
            a[1] += tot - d * (a0 + am);
        } else {
            int32_t s = (RAST_ONE * RAST_PX / w) * h >> RAST_FX;
            int32_t a1 = (RAST_ONE * (RAST_PX * 3 / 2 - x0f) / w) * h >> RAST_FX, ds = d * s;
            a[1] += d * (a1 - a0);
            for (int32_t i = 2; i < m - 1; i++) a[i] += ds;
            a[m - 1] += tot - d * (a1 + (m - 3) * s + am);
        }
        a[m] += d * am;
    }
    run[0] = LV_MIN(run[0], j0);
    run[1] = LV_MAX(run[1], LV_MIN(j0 + m, r->cells));
}

/* The two bodies the compiler makes of it: the noted list, and a convex outline's runs. */
/* @cost O(w) per edge row; w <= 800 px */
static void rast_edge_row(rast_row_t *r, int32_t xt, int32_t xb, int32_t d, int32_t h)
{
    rast_edge_row_in(r, xt, xb, d, h, NULL);
}

/* @cost O(w) per edge row; w <= 800 px */
static void rast_edge_row_runs(rast_row_t *r, int32_t xt, int32_t xb, int32_t d, int32_t h, int32_t *run)
{
    if (!run) __builtin_unreachable();
    rast_edge_row_in(r, xt, xb, d, h, run);
}

/* floor(`value` x `times` / `divisor`) modulo 2^32 for `divisor` > 0, its remainder in *rest: an edge's x and step past
 * RAST_EDGE_32, exactly as a 64-bit product, in 32 bits (the products here wrap; the remainder lies in [0, divisor)). */
static __attribute__((noinline)) int32_t edge_scaled_floor(int32_t value, int32_t times, int32_t divisor, int32_t *rest)
{
    uint32_t whole = (uint32_t) lumim_scale_truncated(times, value, divisor);
    int32_t left = (int32_t) ((uint32_t) value * (uint32_t) times - whole * (uint32_t) divisor);
    if (left < 0) whole--, left += divisor;
    *rest = left;
    return (int32_t) whole;
}

#define RAST_EDGE_32 (1 << 19)   /* an edge under 2048 px each way is stood by divides alone, a longer one by edge_scaled_floor() */   // namecheck: ok RAST_ is the rasteriser's existing prefix

/* e stood at row `row` (clamped to its rows) from its top: k whole rows of q and r, all in 32 bits. */
static void rast_edge_stand(rast_edge_t *e, int32_t dx, int32_t row)
{
    int32_t n = -dx * (e->y0 & (RAST_PX - 1)), f = floor_divide(n, e->dy);
    int32_t k = LV_MIN(LV_MAX(row, e->row0), e->row1) - e->row0, t = n - f * e->dy + k * e->r;
    e->x = e->x0 + f + k * e->q + t / e->dy;
    e->err = t % e->dy;
}

/* p to q as an edge, ordered top to bottom so two polygons sharing it step it alike, stood at row `row`'s top. */
static bool rast_edge_init(rast_edge_t *e, rast_pt_t p, rast_pt_t q, int32_t row)
{
    e->d = 1;
    if (p.y > q.y) {
        rast_pt_t t = p; p = q; q = t;
        e->d = -1;
    }
    if (p.y == q.y) return false;
    e->x0 = p.x; e->y0 = p.y; e->x1 = q.x; e->y1 = q.y;
    e->row0 = p.y >> RAST_FX;
    e->row1 = (q.y + RAST_PX - 1) >> RAST_FX;
    e->dy = q.y - p.y;
    int32_t dx = q.x - p.x;
    e->kind = RAST_SOFT;
    if (dx > -RAST_EDGE_32 && dx < RAST_EDGE_32 && e->dy < RAST_EDGE_32) {
        e->q = floor_divide(dx * RAST_PX, e->dy);
        e->r = dx * RAST_PX - e->q * e->dy;
        rast_edge_stand(e, dx, row);
        return true;
    }
    e->q = edge_scaled_floor(dx, RAST_PX, e->dy, &e->r);
    e->x = p.x + edge_scaled_floor(dx, LV_MAX(row, e->row0) * RAST_PX - p.y, e->dy, &e->err);   // namecheck: ok RAST_PX is the rasteriser's existing macro
    return true;
}

static inline int32_t rast_edge_step(rast_edge_t *e)
{
    int32_t x = e->x + e->q;
    e->err += e->r;
    if (e->err >= e->dy) { x++; e->err -= e->dy; }
    e->x = x;
    return x;
}

/* ------------------------------------------------------------ the target --- */

typedef struct {
    uint8_t *base;    /* the clip's top-left pixel */
    int32_t stride;
    lv_color_format_t cf;
    lv_area_t clip;
    lv_color_t color;
    uint16_t c16;     /* the colour as RGB565 */
    uint16_t colour_stored;   /* c16 as the buffer holds it: byte-swapped on a byte-swapped panel */
    bool swapped;     /* an RGB565 target stored byte-swapped: asked once a target, not a span */
    lv_opa_t opa;     /* the shape's own `opacity`, over every pixel's coverage */
    int32_t bpp;      /* 0: through rast_span_slow(), with no buffer to write or under a rounded clip */
    bool whole;       /* a 1-bit panel's: a pixel is the shape's when its centre is inside, no coverage (UI-96) */
    bool cheap;       /* whole, but each edge's pixel blended a quarter step by where the edge crosses its row's centre */
    lv_layer_t *layer;
    rast_clip_t *mask;
    struct rast_pend *pend;   /* the span LVGL is yet to draw */
    uint16_t *row565;         /* plain RGB565 at full opacity: the row's first pixel, its spans need no address or opacity work */
} rast_target_t;

/* The 4x4 ordered threshold every dithered draw reads: a fill's ramp and marks, a glow's mix, two inks. */
static const uint8_t PAINT_BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
#define PAINT_BAYER_HELD 1

/* RGB565 mixing as LVGL's own blend does it (lv_draw_sw_blend_to_rgb565.c), each channel rounded by `dither`, the
 * pixel's ordered threshold (1..31 of 32) in each packed channel, or down at 0: a changing alpha (a glow) dithered
 * never bands, and a channel moves by at most one level. @req UI-134 */
#define RAST_SPREAD 0x7E0F81FU   /* RGB565's channels spread apart in 32 bits, each with room for its product */

static inline __attribute__((always_inline)) uint32_t rast_spread(uint16_t c)
{
    return (c | ((uint32_t) c << 16)) & RAST_SPREAD;
}

/* `bg` mixed toward the spread colour `f` by weight `m` (0..32); equal colours give `bg` back at any dither. */
static inline __attribute__((always_inline)) uint16_t rast_mix_spread(uint32_t f, uint16_t bg, uint32_t m, uint32_t dither)
{
    uint32_t b = rast_spread(bg), res = ((((f - b) * m + dither) >> 5) + b) & RAST_SPREAD;
    return (uint16_t) ((res >> 16) | res);
}

static inline uint16_t rast_mix565d(uint16_t fg, uint16_t bg, lv_opa_t a, uint32_t dither)
{
    if (fg == bg) return fg;
    return rast_mix_spread(rast_spread(fg), bg, ((uint32_t) a + 4) >> 3, dither);
}

static inline uint16_t rast_mix565(uint16_t fg, uint16_t bg, lv_opa_t a) { return rast_mix565d(fg, bg, a, 0); }

typedef uint32_t __attribute__((may_alias)) rast_u32_t;

#ifdef LUMILANG_FULL_COLOUR
#include "lumilang_mix_math.h"
#endif

/* A span through the one RGB565 colour fill LVGL's fills use too (lvhook/color_fill_rgb565.h), inlined here so the
 * rasteriser's calls keep their registers. */
/* @cost O(w) per span; w <= 800 px */
static void rast_span_565(uint8_t *row, int32_t count, uint16_t colour, lv_opa_t opacity, bool swapped)   // namecheck: ok rast_, the rasteriser part every span writer here carries
{
    PIXEL_METER_SPAN(count);
    color_fill_rgb565((uint16_t *) row, count, 1, 0, colour, opacity, swapped, false);
}

static inline uint8_t rast_mix8(uint8_t f, uint8_t b, lv_opa_t a)
{
    return (uint8_t) ((f * a + b * (255 - a)) / 255);
}

/* 1 byte a pixel (L8, the e-paper frame: the colour's luminance), or 3 or 4 bytes, B G R [A]; an alpha layer composites
 * over what it holds. L8 rides this call, not a branch of the inlined rast_span: that is copied into every edge walk. */
/* @cost O(w) per span; w <= 800 px */
static void rast_span_888(uint8_t *p, int32_t n, lv_color_t c, lv_opa_t a, int32_t bpp, bool alpha)
{
    PIXEL_METER_SPAN(n);
    if (bpp == 1) {
        uint8_t l = lv_color_luminance(c);
        for (int32_t i = 0; i < n; i++) p[i] = a >= LV_OPA_MAX ? l : rast_mix8(l, p[i], a);
        return;
    }
    for (int32_t i = 0; i < n; i++, p += bpp) {
        uint8_t da = alpha ? p[3] : 255;
        if (a >= LV_OPA_MAX || da == 0) {
            p[0] = c.blue; p[1] = c.green; p[2] = c.red;
            if (alpha) p[3] = a;
            continue;
        }
        uint8_t ra = alpha ? (uint8_t) (255 - (255 - a) * (255 - da) / 255) : 255;
        lv_opa_t w = alpha ? (lv_opa_t) (a * 255 / ra) : a;
        p[0] = rast_mix8(c.blue, p[0], w);
        p[1] = rast_mix8(c.green, p[1], w);
        p[2] = rast_mix8(c.red, p[2], w);
        if (alpha) p[3] = ra;
    }
}

#ifdef LUMILANG_FULL_COLOUR
/* `colour` as lumilang_mix_math.h takes it. */
static inline __attribute__((always_inline)) uint32_t rast_colour_word(lv_color_t colour)   // namecheck: ok rast_, the rasteriser part every span writer here carries
{
    return (uint32_t) colour.red << 16 | (uint32_t) colour.green << 8 | colour.blue;
}

/* The pixels from `first` on, up to `count`, whose alpha byte is 0xff or is not, as the first one's: how many. */
/* @cost O(run) per call; the runs of a row share one sweep of it */
static inline __attribute__((always_inline)) int32_t rast_opaque_run(const uint8_t *pixels, int32_t first, int32_t count)   // namecheck: ok rast_, as rast_colour_word
{
    const bool opaque = pixels[(size_t) first * 4 + 3] == 0xff;
    int32_t end = first + 1;
    while (end < count && (pixels[(size_t) end * 4 + 3] == 0xff) == opaque) end++;
    return end - first;
}

/* A span of a 32-bit layer: its opaque pixels mixed by pixel_mix_span(); a pixel of a layer with alpha that is not opaque composites as rast_span_888() has it. In line: rast_span() reaches it with no call between. */
/* @cost O(w) per span; w <= 800 px; bounded: the runs and their pixels share one sweep */
static inline __attribute__((always_inline)) void rast_span_words(uint8_t *pixels, int32_t count, lv_color_t colour, lv_opa_t opacity, bool has_alpha)   // namecheck: ok rast_, as rast_colour_word
{
    if (!has_alpha) {
        PIXEL_METER_SPAN(count);
        pixel_mix_span(pixels, count, rast_colour_word(colour), opacity);
        return;
    }
    for (int32_t first = 0, run; first < count; first += run) {
        run = rast_opaque_run(pixels, first, count);
        if (pixels[(size_t) first * 4 + 3] != 0xff) {
            rast_span_888(pixels + (size_t) first * 4, run, colour, opacity >= LV_OPA_MAX ? LV_OPA_COVER : opacity, 4, true);   /* it stores the opacity as the pixel's alpha */
            continue;
        }
        PIXEL_METER_SPAN(run);
        pixel_mix_span(pixels + (size_t) first * 4, run, rast_colour_word(colour), opacity);
    }
}
#endif

/* Pixels [x, x+n) of row y at coverage `a`, in the layer's buffer at `bpp` bytes a pixel. */
/* @cost O(w) per span; w <= 800 px */
static void rast_span_put(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a, int32_t bpp)
{
    uint8_t *row = t->base + (size_t) (y - t->clip.y1) * t->stride + (size_t) (x - t->clip.x1) * bpp;
    if (bpp == 2) rast_span_565(row, n, t->c16, a, t->swapped);
#ifdef LUMILANG_FULL_COLOUR
    else if (bpp == 4) rast_span_words(row, n, t->color, a, t->cf == LV_COLOR_FORMAT_ARGB8888);
#endif
    else rast_span_888(row, n, t->color, a, bpp, t->cf == LV_COLOR_FORMAT_ARGB8888);
}

/* A span LVGL draws, joined to the one before when it continues it at the same coverage. */
struct rast_pend { int32_t x, y, n; lv_opa_t a; };

static void rast_pend_flush(const rast_target_t *t)
{
    struct rast_pend *p = t->pend;
    if (!p->n) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = t->color;
    d.bg_opa = p->a;
    lv_area_t r = { p->x, p->y, p->x + p->n - 1, p->y };
    PIXEL_METER_HINT(s_pixel_meter_kind);
    lv_draw_rect(t->layer, &d, &r);
    PIXEL_METER_UNHINT();
    p->n = 0;
}

/* The bytes a pixel of `format` takes when a fill writes it itself, as lv_color_format_get_size() counts them; 0 for a
 * format it leaves to LVGL (a palette, an alpha-only or a planar one). Inline: asked for every shape's target. */
static inline __attribute__((always_inline)) int32_t rast_format_bytes(lv_color_format_t format)   // namecheck: ok rast_, the rasteriser part every span writer here carries
{
    switch (format) {
    case LV_COLOR_FORMAT_L8: return 1;
    case LV_COLOR_FORMAT_RGB565: case LV_COLOR_FORMAT_RGB565_SWAPPED: return 2;
    case LV_COLOR_FORMAT_RGB888: return 3;
    case LV_COLOR_FORMAT_XRGB8888: case LV_COLOR_FORMAT_ARGB8888: return 4;
    default: return 0;
    }
}

/* @cost O(w) per span; w <= 800 px */
static void rast_emit(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)
{
    if (t->base) {
        rast_span_put(t, x, y, n, a, rast_format_bytes(t->cf));
        return;
    }
    struct rast_pend *p = t->pend;
    if (p->n && p->y == y && p->x + p->n == x && p->a == a) {
        p->n += n;
        return;
    }
    rast_pend_flush(t);
    *p = (struct rast_pend) { x, y, n, a };
}

/* A span not RGB565 in the buffer: 3 or 4 bytes a pixel, under a rounded clip cut into runs of the clip's own coverage
 * (LVGL's radius mask), or one LVGL draws. */
/* @cost O(w) per span; w <= 800 px; bounded: the run loop and its scan share one sweep of the span */
static void rast_span_slow(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)
{
    if (t->bpp) {
        rast_span_put(t, x, y, n, a, t->bpp);
        return;
    }
    rast_clip_t *c = t->mask;
    if (!c || (y >= c->rect.y1 + c->rout && y <= c->rect.y2 - c->rout)) {
        rast_emit(t, x, y, n, a);
        return;
    }
    memset(c->buf, LV_OPA_COVER, (size_t) n);   /* the mask composites into what the buffer holds */
    lv_draw_sw_mask_res_t res = lv_draw_sw_mask_apply(c->masks, c->buf, x, y, n);
    if (res == LV_DRAW_SW_MASK_RES_TRANSP) return;
    if (res != LV_DRAW_SW_MASK_RES_CHANGED) {
        rast_emit(t, x, y, n, a);
        return;
    }
    for (int32_t i = 0, j; i < n; i = j) {
        lv_opa_t m = c->buf[i];
        for (j = i + 1; j < n && c->buf[j] == m; j++) {}
        if (m) rast_emit(t, x + i, y, j - i, m >= LV_OPA_MAX ? a : LV_OPA_MIX2(m, a));
    }
}

/* Whether `t` is plain RGB565 (either byte order) in the layer's buffer at full opacity: rows written through t->row565. */
/* Forced inline: a third caller (a lying label) outlined it, and every fill in every scene then paid the call. */
__attribute__((always_inline))
static inline bool rast_plain(const rast_target_t *t)
{
    return t->bpp == 2 && (t->cf == LV_COLOR_FORMAT_RGB565 || t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED) && t->opa >= LV_OPA_MAX;
}

/* t->row565 on row y. */
static inline void rast_row_at(rast_target_t *t, int32_t y)
{
    t->row565 = (uint16_t *) (t->base + (size_t) (y - t->clip.y1) * t->stride);
}

/* Pixels [x, x+n) of the current row from the clip's left (x 0), n > 0, on a plain RGB565 target (t->row565). */
/* @cost O(w) per span; w <= 800 px */
static inline __attribute__((always_inline)) void rast_span_plain(const rast_target_t *t, int32_t x, int32_t n, lv_opa_t a)
{
    if (a <= LV_OPA_MIN) return;
    uint16_t *pixels = t->row565 + x;
    if (n >= 16 || a < LV_OPA_MAX) {   /* as rast_span_565() writes it: every mix, and a long run */
        rast_span_565((uint8_t *) pixels, n, t->c16, a, t->swapped);
        return;
    }
    PIXEL_METER_SPAN(n);
    for (int32_t pixel = 0; pixel < n; pixel++) pixels[pixel] = t->colour_stored;   /* a short opaque span, either byte order */
}

/* Pixels [x, x+n) of row y at one coverage `a`: a fill where it is whole. */
/* @cost O(w) per span; w <= 800 px */
static inline __attribute__((always_inline)) void rast_span(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)
{
    if (t->row565) {
        if (n > 0) rast_span_plain(t, x - t->clip.x1, n, a);
        return;
    }
    if (t->opa < LV_OPA_MAX) a = LV_OPA_MIX2(a, t->opa);
    if (a <= LV_OPA_MIN || n <= 0) return;
    if (t->bpp == 2) {
        uint8_t *row = t->base + (size_t) (y - t->clip.y1) * t->stride + (size_t) (x - t->clip.x1) * 2;
        rast_span_565(row, n, t->c16, a, t->swapped);
        return;
    }
#ifdef LUMILANG_FULL_COLOUR
    if (t->bpp == 4) {   /* the layer's own 32-bit buffer: an edge's one pixel is mixed here, as rast_span_put() would */
        rast_span_words(t->base + (size_t) (y - t->clip.y1) * t->stride + (size_t) (x - t->clip.x1) * 4, n, t->color, a, t->cf == LV_COLOR_FORMAT_ARGB8888);
        return;
    }
#endif
    rast_span_slow(t, x, y, n, a);
}

/* The layer's own buffer under the target's clip, if every task drawn before is: without an OS (LV_USE_OS 0) a task
 * runs as it is added, but one waiting on a layer could still land after these pixels. */
/* @cost O(tasks) per fill; tasks = draw tasks queued on the layer this band */
static bool rast_direct(lv_layer_t *layer, rast_target_t *t)
{
#if LV_USE_OS
    (void) layer; (void) t;
    return false;
#else
    if (!line_area_clip(&t->clip, &layer->buf_area)) return false;
    for (lv_draw_task_t *k = layer->draw_task_head; k; k = k->next) {
        lv_area_t a = k->_real_area;   /* where a scaled or turned layer lands */
        bool done = k->state == LV_DRAW_TASK_STATE_FINISHED || k->state == LV_DRAW_TASK_STATE_FAILED;
        if (!done && line_area_clip(&a, &t->clip)) return false;
    }
    if (!layer->draw_buf && !lv_draw_layer_alloc_buf(layer)) return false;
    const lv_draw_buf_t *draw_buffer = layer->draw_buf;
    t->cf = draw_buffer->header.cf;
    t->bpp = rast_format_bytes(t->cf);
    if (!t->bpp) return false;   /* a palette's format: LVGL draws it */
    t->stride = (int32_t) draw_buffer->header.stride;
    t->c16 = lv_color_to_u16(t->color);
    t->swapped = t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    t->colour_stored = t->swapped ? lv_color_swap_16(t->c16) : t->c16;
    if (!draw_buffer->data) return false;   /* lv_draw_buf_goto_xy() without its checks: no palette to skip */
    t->base = draw_buffer->data + (size_t) (t->clip.y1 - layer->buf_area.y1) * t->stride + (size_t) (t->clip.x1 - layer->buf_area.x1) * t->bpp;
    return true;
#endif
}

/* `box` in this pass and under `mask`'s rect; false: nothing of it is. Forced inline, as rast_plain. */
/* @cost O(tasks) per fill; tasks = draw tasks queued on the layer this band */
inline __attribute__((always_inline))
static bool rast_target(lv_layer_t *layer, const lv_area_t *box, lv_color_t color, lv_opa_t opa, rast_clip_t *mask,
                        rast_target_t *t)
{
    t->clip = *box;
    t->color = color;
    t->opa = opa;
    t->layer = layer;
    t->mask = mask;
    t->base = NULL;
    t->row565 = NULL;
    bool inks = lumilang_theme_inks_only();
    t->whole = RAST_WHOLE_DRAWN && (s_rast_whole || inks);   /* UI-102: a palette's inks are whole too */
    t->cheap = s_rast_whole == RAST_CHEAP && !inks;
    if (!line_area_clip(&t->clip, &layer->_clip_area) || (mask && !line_area_clip(&t->clip, &mask->rect))) return false;
#if LUMILANG_FRAME_LIST
    lumilang_frame_left(layer, &t->clip);   /* every write the list did not take comes through here: its box is listed */
#endif
    if (!rast_direct(layer, t)) t->base = NULL;
    if (!t->base || mask) t->bpp = 0;
    return true;
}

#if LUMILANG_TEST_HOOKS
void lumilang_box_drawn_debug(const lv_area_t *box, lv_color_t colour, lv_opa_t opacity);   /* each box the direct fill takes, as a test sees lv_draw_rect() */
#define BOX_DRAWN_DEBUG(box, colour, opacity) lumilang_box_drawn_debug(box, colour, opacity)
#else
#define BOX_DRAWN_DEBUG(box, colour, opacity) ((void) 0)
#endif
_Static_assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 6, "box_fill_direct() does what LVGL 9.6's lv_draw_sw_blend() does for a plain fill: compare it with the new one");
/* Column `x` of the row `pixels` (the clip's first) mixed toward the target's colour by `cover`, if the clip holds it. */
static void box_corner_pixel(const rast_target_t *target, uint16_t *pixels, int32_t x, lv_opa_t cover)
{
    if (x < target->clip.x1 || x > target->clip.x2) return;
    uint16_t *pixel = pixels + (x - target->clip.x1), under = target->swapped ? lv_color_swap_16(*pixel) : *pixel;
    under = rast_mix565(target->c16, under, cover);
    *pixel = target->swapped ? lv_color_swap_16(under) : under;
}

/* A corner past this radius is not drawn from LVGL's table, which takes 22 B of pool a pixel of radius: a box far larger than the
 * screen would take more than a load is admitted with. @req CAP-1 */
#define BOX_TABLE_RADIUS 200
#define BOX_ROUND_RADIUS 4096   /* what shadow_round_row() holds in 32 bits */

/* Row `y`'s columns [x, last] at one corner of such a box, its quarter circle centred on column and row edge (`centre_x`, `centre_y`). */
/* @cost O(columns) per call; columns <= the clip's */
static void box_round_cells(const rast_target_t *target, uint8_t *row, int32_t radius, int32_t centre_x, int32_t centre_y,
                            int32_t x, int32_t last, int32_t y, lv_opa_t opacity)
{
    shadow_fall_t edge;
    shadow_round_t disc;
    shadow_fall_make(&edge, 0, 0, opacity);
    shadow_round_make(&disc, centre_x * SHADOW_UNIT, centre_y * SHADOW_UNIT, radius * SHADOW_UNIT, radius * SHADOW_UNIT,
                      radius * SHADOW_UNIT, SHADOW_TURN_ONE, 0, &edge);
    last = LV_MIN(last, target->clip.x2);
    for (x = LV_MAX(x, target->clip.x1); x <= last; x++) {
        uint8_t cover;
        shadow_round_row(&disc, x, y, 1, &cover);
        if (cover) box_corner_pixel(target, (uint16_t *) row, x, cover);
    }
}

/* A box of corner radius `radius` (0: square) filled in an RGB565 target as lv_draw_sw_fill() fills it, without a mask a row: the
 * corners' covers are LVGL's own circle (lv_draw_sw_mask_radius_init()), each written where it falls; the rest of such a row and the
 * rows between the corners are each one fill by the function LVGL's task ends in (lv_draw_sw_blend() of one colour). */
/* @cost O(rows x w) per fill; rows <= 40 per band, w <= 800; bounded: a row's corner cells lie in its columns */
static void box_fill_rows(const rast_target_t *target, const lv_area_t *box, int32_t radius, lv_opa_t opacity)
{
    const lv_area_t *clip = &target->clip;
    lv_draw_sw_mask_radius_param_t corner;
    const bool table = radius > 0 && (radius <= BOX_TABLE_RADIUS || radius > BOX_ROUND_RADIUS);
    if (table) {
        lv_draw_sw_mask_radius_init(&corner, box, radius, false);
        if (!corner.circle) return;   /* no room for it, and LVGL draws nothing either */
    }
    lv_draw_sw_blend_fill_dsc_t fill = { .dest_stride = target->stride, .color = target->color, .opa = opacity };
    uint8_t *row = target->base;
    for (int32_t y = clip->y1; y <= clip->y2; y += fill.dest_h, row += (size_t) fill.dest_h * target->stride) {
        int32_t up = radius - 1 - LV_MIN(y - box->y1, box->y2 - y), inset = 0;   /* the circle's row, counted from its middle */
        fill.dest_h = up >= 0 ? 1 : LV_MIN(box->y2 - radius, clip->y2) - y + 1;
        if (up >= 0 && !table) {
            const int32_t centre_y = y - box->y1 < box->y2 - y ? box->y1 + radius : box->y2 + 1 - radius, outer = box_round_inset(radius, 2 * up) - 1;
            inset = LV_MIN(box_round_inset(radius, 2 * up + 2) + 1, radius);   /* whole from here: half a pixel inside the circle */
            box_round_cells(target, row, radius, box->x1 + radius, centre_y, box->x1 + outer, box->x1 + inset - 1, y, opacity);
            box_round_cells(target, row, radius, box->x2 + 1 - radius, centre_y, box->x2 - inset + 1, box->x2 - outer, y, opacity);
        } else if (up >= 0) {
            const uint16_t *first = &corner.circle->opa_start_on_y[up];
            inset = radius - corner.circle->x_start_on_y[up];
            for (int32_t cell = 0; cell < first[1] - first[0]; cell++) {
                lv_opa_t cover = corner.circle->cir_opa[first[1] - 1 - cell];
                if (opacity < LV_OPA_MAX) cover = (lv_opa_t) LV_UDIV255(cover * opacity);
                box_corner_pixel(target, (uint16_t *) row, box->x1 + inset - 1 - cell, cover);
                box_corner_pixel(target, (uint16_t *) row, box->x2 - inset + 1 + cell, cover);
            }
        }
        int32_t from = LV_MAX(box->x1 + inset, clip->x1);
        fill.dest_w = LV_MIN(box->x2 - inset, clip->x2) - from + 1;
        if (up >= 0) PIXEL_METER_PX(LUMILANG_PX_MASKED, lv_area_get_width(clip) - LV_MAX(fill.dest_w, 0));   /* the row's corners: their area, as patch 0020 files a mask's */
        if (fill.dest_w <= 0) continue;
        fill.dest_buf = row + (size_t) (from - clip->x1) * target->bpp;
        PIXEL_METER_FILL(opacity, (int64_t) fill.dest_w * fill.dest_h);
#if LV_DRAW_SW_SUPPORT_RGB565_SWAPPED
        if (target->swapped) { lv_draw_sw_blend_color_to_rgb565_swapped(&fill); continue; }
#endif
#if LV_DRAW_SW_SUPPORT_RGB565
        lv_draw_sw_blend_color_to_rgb565(&fill);
#endif
    }
    if (table) lv_draw_sw_mask_free_param(&corner);
}

/* A box's plain fill blended into the layer's own buffer as LVGL's fill task would, without the task; false: LVGL
 * must draw it (another format, a blend handler of its own, whole-pixel corners, or a task still to land under it). `radius` rounds its corners. */
/* @cost O(tasks + w x h) per fill; tasks as rast_direct, w x h the box in the band */
static bool box_fill_direct(lv_layer_t *layer, lv_color_t colour, lv_opa_t opacity, const lv_area_t *box, int32_t radius)
{
    rast_target_t target;   /* rast_direct() reads the clip and colour and sets the rest it writes through */
    target.clip = *box;
    target.color = colour;
    if (opacity <= LV_OPA_MIN || !line_area_clip(&target.clip, &layer->_clip_area)) {   /* LVGL's task would draw nothing either */
        BOX_DRAWN_DEBUG(box, colour, opacity);
        return true;
    }
    if (!rast_direct(layer, &target) || target.cf != layer->color_format || lv_draw_sw_get_blend_handler(target.cf)) return false;   /* lv_draw_sw_blend()'s choice */
    if (target.cf != LV_COLOR_FORMAT_RGB565 && target.cf != LV_COLOR_FORMAT_RGB565_SWAPPED) return false;   /* lv_draw_sw_blend_color()'s two RGB565 arms */
    if (radius > 0 && !lv_display_get_antialiasing(layer->display)) return false;   /* e-paper: LVGL's mask gives a corner whole pixels (patch 0009) */
    BOX_DRAWN_DEBUG(box, colour, opacity);
    if (radius > 0) radius = LV_MIN(radius, LV_MIN(lv_area_get_width(box), lv_area_get_height(box)) >> 1);
    box_fill_rows(&target, box, radius, opacity);
    return true;
}

/* --------------------------------------------------------------- a polygon --- */

static bool rast_scratch(int32_t w)
{
    if (w <= s_raster_scratch.cell_capacity) return true;
    int32_t *grown = realloc(s_raster_scratch.cells, (size_t) (w + 2) * sizeof *grown);
    if (!grown) return false;
    s_raster_scratch.cells = grown;
    memset(grown, 0, (size_t) (w + 2) * sizeof *grown);
    s_raster_scratch.cell_capacity = w;
    return true;
}

/* This unit's scratch goes after each widget's draw: a band's polygons share it, the screen's idle time holds none. */
static void rast_release(void)
{
    free(s_raster_scratch.cells);
    free(s_raster_scratch.edges);
    s_raster_scratch = (raster_scratch_t) { 0 };
}

/* Whether a polygon's inside sums negative: entering edges carry the inside's sign. `narrow`: its points lie close
 * enough (rast_narrow()) that each term is two products under 2^30 in int32. */
/* @cost O(pts) per fill; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static int8_t rast_inside_sign(const rast_pt_t *pt, unsigned n, bool narrow)   // namecheck: ok names as before; the line only widens a point count past 255
{
    uint32_t high = 0, low = 0;   /* twice the signed area about pt[0]: n - 2 terms under 2^41 each */
    for (unsigned corner = 1; corner + 1 < n; corner++) {
        int32_t px = pt[corner].x - pt[0].x, py = pt[corner].y - pt[0].y, qx = pt[corner + 1].x - pt[0].x, qy = pt[corner + 1].y - pt[0].y;
        uint32_t term_high, term_low;
        if (narrow) {
            int32_t term = px * qy - qx * py;
            term_high = (uint32_t) (term >> 31), term_low = (uint32_t) term;
        } else
            fixed_cross_wide(px, qy, qx, py, &term_high, &term_low);
        low += term_low;
        high += term_high + (low < term_low);
    }
    return (int32_t) high > 0 || (!high && low) ? -1 : 1;
}

/* Whether every turn of the outline goes the same way: then a row meets it in one span. `narrow` as rast_inside_sign's. */
/* @cost O(pts) per fill; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static bool rast_convex(const rast_pt_t *pt, unsigned n, bool narrow)   // namecheck: ok names as before; the line only widens a point count past 255
{
    int turned = 0;
    for (unsigned corner = 0; corner < n; corner++) {
        rast_pt_t a = pt[corner], b = pt[(corner + 1) % n], c = pt[(corner + 2) % n];   // namecheck: ok names as before; the line only widens a point count past 255
        int32_t cross = narrow ? (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) : 0;
        int turn = narrow ? (cross > 0) - (cross < 0) : fixed_cross_sign(b.x - a.x, c.y - b.y, b.y - a.y, c.x - b.x);
        if (!turn) continue;
        if (turned && turn != turned) return false;
        turned = turn;
    }
    return true;
}

/* Whether the points `box` (rast_fill()'s, whole pixels) holds differ by at most W across and H down (1/256 px) with
 * W x H < 2^30: then each product of the outline tests is under 2^30 and a difference of two stays in int32. */
static bool rast_narrow(const lv_area_t *box)
{
    uint32_t across = (uint32_t) (box->x2 - box->x1), down = (uint32_t) (box->y2 - box->y1 + 1);   /* W <= across x 256, H <= down x 256 */
    return across < 16384u && down < 16384u && across * down < 16384u;
}

static inline lv_opa_t rast_opa(int32_t sum)
{
    int32_t v = sum < 0 ? -sum : sum;
    return v >= RAST_ONE ? LV_OPA_COVER : (lv_opa_t) ((v * 255 + RAST_ONE / 2) >> (2 * RAST_FX));
}

/* A row's coverage from its winding sum as `row`'s fill rule and target take it. */
static inline lv_opa_t rast_cover(const rast_row_t *row, int32_t sum)
{
    if (!row->even_odd && !row->hard) return rast_opa(sum);
    int32_t wound = sum < 0 ? -sum : sum;
    if (row->even_odd) {
        wound %= 2 * RAST_ONE;
        if (wound > RAST_ONE) wound = 2 * RAST_ONE - wound;
    }
    lv_opa_t cover = rast_opa(wound);
    return row->hard ? (cover >= LV_OPA_50 ? LV_OPA_COVER : LV_OPA_TRANSP) : cover;
}

/* @cost O(edges^2) per row; edges <= 32 crossings, insertion sort */
static void rast_sort(int32_t *v, uint8_t n)
{
    for (uint8_t i = 1; i < n; i++) {
        int32_t x = v[i];
        uint8_t k = i;
        while (k > 0 && v[k - 1] > x) { v[k] = v[k - 1]; k--; }
        v[k] = x;
    }
}

/* Row y: between two touched cells the coverage holds, so each run is one span; a sum left open runs to the clip.
 * The touched cells are the noted few, sorted, or past RAST_TOUCH every nonzero cell of [t0, t1]. */
/* @cost O(w) per row; w <= 800 px; bounded: the cell runs and the crossings share one sweep */
static void rast_flush_row(rast_row_t *r, const rast_target_t *t, int32_t y)
{
    int32_t n = r->hi - r->lo + 1, sum = 0;
    bool dense = r->nt > RAST_TOUCH;
    if (!dense) rast_sort(r->tj, r->nt);
    uint8_t i = 0;
    int32_t c = dense ? r->t0 : r->tj[0];
    while (c <= n) {
        sum += r->acc[c];
        r->acc[c] = 0;
        int32_t next;
        if (dense) {
            for (next = c + 1; next <= r->t1 && !r->acc[next]; next++) {}
            if (next > r->t1) next = n + 1;
        } else {
            while (++i < r->nt && r->tj[i] == c) {}
            next = i < r->nt ? r->tj[i] : n + 1;
        }
        int32_t from = LV_MAX(c, 1);
        rast_span(t, r->lo + from - 1, y, next - from, rast_cover(r, sum));
        c = next;
    }
    r->nt = 0;
}

/* Cells [j0, j1] read and cleared from `sum` on, each pixel at its running coverage, equal neighbours as one span. */
/* @cost O(w) per row; w <= 800 px; bounded: equal neighbours join one span, so the spans cover each cell once */
static inline __attribute__((always_inline)) int32_t rast_walk_in(rast_row_t *r, const rast_target_t *t, int32_t y, int32_t j0,
                                                                     int32_t j1, int32_t sum, bool plain)
{
    int32_t *acc = r->acc, lo = r->lo, cell = j0;
    if (cell == 0 && cell <= j1) {   /* cell 0 carries what lies left of the clip: summed, never drawn */
        sum += acc[0];
        acc[0] = 0;
        cell = 1;
    }
    if (cell > j1) return sum;
    sum += acc[cell];
    acc[cell] = 0;
    int32_t from = cell;
    lv_opa_t a = rast_opa(sum);
    for (cell++; cell <= j1; cell++) {
        sum += acc[cell];
        acc[cell] = 0;
        lv_opa_t o = rast_opa(sum);
        if (o == a) continue;
        if (plain) rast_span_plain(t, from - 1, cell - from, a);
        else rast_span(t, lo + from - 1, y, cell - from, a);
        from = cell;
        a = o;
    }
    if (plain) rast_span_plain(t, from - 1, j1 + 1 - from, a);
    else rast_span(t, lo + from - 1, y, j1 + 1 - from, a);
    return sum;
}

/* Out of line: a walk of any other target is written out once, not at each of rast_walk()'s calls. */
/* @cost O(w) per row; as rast_walk_in */
static __attribute__((noinline)) int32_t rast_walk_other(rast_row_t *row, const rast_target_t *target, int32_t y, int32_t first_cell,   // namecheck: ok rast_, the rasteriser's prefix
                                                         int32_t last_cell, int32_t sum)
{
    return rast_walk_in(row, target, y, first_cell, last_cell, sum, false);
}

/* The two bodies: plain RGB565 at full opacity, and every other target. */
/* @cost O(w) per row; as rast_walk_in */
static inline __attribute__((always_inline)) int32_t rast_walk(rast_row_t *r, const rast_target_t *t, int32_t y, int32_t j0,
                                                                  int32_t j1, int32_t sum)
{
    if (t->row565) return rast_walk_in(r, t, y, j0, j1, sum, true);
    return rast_walk_other(r, t, y, j0, j1, sum);
}

/* Row y when each run is at most two cells: the cells are read straight from the accumulator, no walk; the sum the right run ends on. */
/* @cost O(1) per row; bounded: at most two leaving cells and a right run of two, one pixel each */
static int32_t coarse_runs_flush(rast_row_t *row, const rast_target_t *target, int32_t y)
{
    int32_t left_first = row->run[0][0], left_last = row->run[0][1], right_first = row->run[1][0], right_last = row->run[1][1];
    int32_t *accumulator = row->acc, from = LV_MAX(left_first, 1), sum = accumulator[left_first];
    accumulator[left_first] = 0;
    if (left_last > left_first) {
        if (left_first) rast_span(target, row->lo + left_first - 1, y, 1, rast_opa(sum));
        sum += accumulator[left_last];
        accumulator[left_last] = 0;
        from = left_last;
    }
    rast_span(target, row->lo + from - 1, y, right_first - from, rast_opa(sum));
    for (int32_t cell = right_first; cell <= right_last; cell++) {
        sum += accumulator[cell];
        accumulator[cell] = 0;
        rast_span(target, row->lo + cell - 1, y, 1, rast_opa(sum));
    }
    return sum;
}

/* Row y of a convex outline: the entering run, the inside at one coverage, the leaving run, and a sum the clip cut
 * open to its end; runs that meet (a row through a vertex) are read as one. */
/* @cost O(w) per row; w <= 800 px; as coarse_runs_flush and rast_walk */
static void rast_flush_runs(rast_row_t *r, const rast_target_t *t, int32_t y)
{
    int32_t n = r->hi - r->lo + 1, la = r->run[0][0], lb = r->run[0][1], ra = r->run[1][0], rb = r->run[1][1], sum;
    if (r->coarse && lb >= 0 && rb >= 0 && lb - la <= 1 && rb - ra <= 1 && lb < ra) {   /* two cells a side at most: no walk */
        sum = coarse_runs_flush(r, t, y);
    } else if (lb >= 0 && rb >= 0 && lb < ra) {
        sum = rast_walk(r, t, y, la, lb, 0);
        rast_span(t, r->lo + lb, y, ra - lb - 1, rast_opa(sum));
        sum = rast_walk(r, t, y, ra, rb, sum);
    } else {
        sum = rast_walk(r, t, y, LV_MIN(la, ra), LV_MAX(lb, rb), 0);
    }
    int32_t end = LV_MAX(LV_MAX(lb, rb) + 1, 1);
    if (sum) rast_span(t, r->lo + end - 1, y, n + 1 - end, rast_opa(sum));
}

/* Edge `k`'s share of row `y`: soft, hard at its outer pixel boundary (RAST_SNAP), or split by where it crosses
 * mid-row over that cell and the next, its slope ignored (RAST_COARSE: soft on steep edges, stepped on shallow ones). */
/* @cost O(w) per edge row; w <= 800 px */
static void rast_edge_at(rast_row_t *r, rast_edge_t *k, int32_t y, int8_t in)
{
    int32_t xt = k->x, xb = rast_edge_step(k), h = RAST_PX;
    if (y == k->row0 || y + 1 >= k->row1) {   /* its first or last row: it may start or end inside it, elsewhere the row is whole */
        int32_t top = y * RAST_PX, ya = LV_MAX(top, k->y0), yb = LV_MIN(top + RAST_PX, k->y1);
        if (ya == k->y0) xt = k->x0;
        if (yb == k->y1) xb = k->x1;
        h = yb - ya;
    }
    int32_t *run = k->run;
    if (!k->kind && r->open) rast_edge_row_open(r, xt, xb, k->d, h, run);
    else if (!k->kind && run) rast_edge_row_runs(r, xt, xb, k->d, h, run);
    else if (!k->kind) rast_edge_row(r, xt, xb, k->d, h);
    else if (k->kind == RAST_COARSE) {
        int32_t xm = (xt + xb) >> 1, c = xm >> RAST_FX, v = k->d * (RAST_PX - (xm & (RAST_PX - 1))) * h;
        rast_put_in(r, c, v, run);
        rast_put_in(r, c + 1, k->d * (RAST_ONE / RAST_PX) * h - v, run);
    }
    else if (k->d == in) rast_put_in(r, LV_MIN(xt, xb) >> RAST_FX, k->d * (RAST_ONE / RAST_PX) * h, run);
    else rast_put_in(r, (LV_MAX(xt, xb) + RAST_PX - 1) >> RAST_FX, k->d * (RAST_ONE / RAST_PX) * h, run);
}

/* One copy, called: inlined into rast_fill() on an esp32s3 a row loop's spills sat past l32i's 1 KB reach (3 instructions
 * a load), and a path's fill is its second caller, which a host build would otherwise inline twice (7 KB). */
#define RAST_OWN_FRAME __attribute__((noinline))

#define RAST_ROW_LISTS 8u   /* lists of waiting edges by the row they start on, a power of two: few of a fill's edges share one */   // namecheck: ok RAST_ is the rasteriser's existing prefix
_Static_assert((RAST_ROW_LISTS & (RAST_ROW_LISTS - 1u)) == 0, "a row above the screen wraps to its own list only when the count is a power of two");
#define RAST_LIST_END 0xFFFFu   // namecheck: ok RAST_ is the rasteriser's existing prefix
_Static_assert(RAST_LIST_END > LUMILANG_POINTS_MAX_EXPANDED, "an edge's place in its fill fits rast_edge_t's next");   /* `>`: lizard reads an assertion's `<` as a template and loses every function after it */

/* Each row of the clip: the cells of the edges that cross it, then the row's pixels from the runs or the sorted list. An
 * edge waits in the list of the row it starts on, and is let go past its last row. Out of
 * rast_fill() on an esp32s3, whose frame holds the edges; a path's edges come through here too (lumilang_path.inc). */
/* @cost O(edges + rows x w + edge rows) per draw; rows <= 40 per band, edges <= LUMILANG_POINTS_MAX_EXPANDED or LUMILANG_PATH_EDGES_MAX, w <= 800; bounded: an edge row writes only the cells that edge crosses */
static RAST_OWN_FRAME void raster_rows(rast_row_t *row, rast_target_t *target, rast_edge_t *edges, const rast_edge_t *end, int8_t in)
{
    bool plain = rast_plain(target);
    uint16_t waiting[RAST_ROW_LISTS], crossing = RAST_LIST_END;
    memset(waiting, 0xFF, sizeof waiting);
    for (rast_edge_t *edge = edges; edge < end; edge++) {
        uint16_t *list = edge->row0 <= target->clip.y1 ? &crossing : &waiting[(uint32_t) edge->row0 % RAST_ROW_LISTS];
        edge->next = *list;
        *list = (uint16_t) (edge - edges);
    }
    for (int32_t y = target->clip.y1; y <= target->clip.y2; y++) {
        if (plain) rast_row_at(target, y);
        row->t0 = row->run[0][0] = row->run[1][0] = INT32_MAX;
        row->t1 = row->run[0][1] = row->run[1][1] = -1;
        row->nt = 0;
        for (uint16_t *link = &waiting[(uint32_t) y % RAST_ROW_LISTS]; *link != RAST_LIST_END;) {
            uint16_t at = *link;
            rast_edge_t *edge = &edges[at];
            if (edge->row0 > y) { link = &edge->next; continue; }   /* a later row of this list */
            *link = edge->next;
            edge->next = crossing;
            crossing = at;
        }
        for (uint16_t *link = &crossing; *link != RAST_LIST_END;) {
            rast_edge_t *edge = &edges[*link];
            if (y >= edge->row1) { *link = edge->next; continue; }
            rast_edge_at(row, edge, y, in);
            link = &edge->next;
        }
        if (row->runs && (row->run[0][1] >= 0 || row->run[1][1] >= 0)) rast_flush_runs(row, target, y);
        else if (row->t1 >= 0) rast_flush_row(row, target, y);
    }
}

/* A row's crossings at its pixel centres, sorted, each with its edge's direction. */
typedef struct { int32_t x; int8_t d; bool hard; } rast_cross_t;   /* hard: its edge a later polygon shares */

/* fg over bg at `level` quarters, by halving: (a & 0xF7DE) drops each channel's low bit so two add without a carry. */
static inline uint16_t rast_quarter(uint16_t fg, uint16_t bg, int32_t level)
{
    uint16_t half = (uint16_t) (((fg & 0xF7DEu) + (bg & 0xF7DEu)) >> 1);
    if (level == 2) return half;
    return (uint16_t) ((((level == 1 ? bg : fg) & 0xF7DEu) + (half & 0xF7DEu)) >> 1);
}

/* @cost O(w) per span; w <= 800 px */
/* Pixels [x, x+n) of row y at coverage `a` on a target that is not plain RGB565: rast_span() past its plain row, through
 * the one out-of-line writer, so the edge paths copy no writer of their own. */
static __attribute__((noinline)) void rast_span_other(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)   // namecheck: ok rast_, the rasteriser part every span writer here carries
{
    if (t->opa < LV_OPA_MAX) a = LV_OPA_MIX2(a, t->opa);
    if (a > LV_OPA_MIN) rast_span_slow(t, x, y, n, a);
}

/* Pixel x of row y at `level` quarters of the fill's colour (0 none, 4 whole): halved in place on a plain RGB565 row, else
 * mixed at that opacity by the target's own span writer, so every depth draws the same edge. @req UI-104 */
/* @cost O(w) per call; w = 1 px, one pixel through rast_span() */
static inline void rast_put_quarter(const rast_target_t *t, int32_t x, int32_t y, int32_t level)   // namecheck: ok rast_ and t, as every span writer here
{
    if (level <= 0 || x < t->clip.x1 || x > t->clip.x2) return;
    if (!t->row565) {
        rast_span_other(t, x, y, 1, level >= 4 ? LV_OPA_COVER : (lv_opa_t) (level * 64));
        return;
    }
    uint16_t *p = t->row565 + (x - t->clip.x1);
    bool swap = t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    uint16_t bg = swap ? (uint16_t) ((*p >> 8) | (*p << 8)) : *p, v = level >= 4 ? t->c16 : rast_quarter(t->c16, bg, level);
    *p = swap ? (uint16_t) ((v >> 8) | (v << 8)) : v;
}

/* The span [xl, xr) (1/256 px) of row y, cheaply: whole pixels inside, and each end's pixel blended by how much of it
 * the span holds at the row's centre, in quarters; a span inside one pixel still marks it. An end on an edge a later
 * polygon shares (`hard_left`, `hard_right`) is whole, so the neighbour blends over it and no seam shows. */
/* @cost O(w) per span; w <= 800 px */
static void rast_span_cheap(const rast_target_t *target, int32_t y, int32_t left, int32_t right, bool hard_left, bool hard_right)   // namecheck: ok rast_, the rasteriser part every span writer here carries
{
    int32_t first = left >> RAST_FX, last = right >> RAST_FX, left_level, right_level = 0;   /* one pixel: its level on the left */
    if (first == last)
        left_level = hard_left || hard_right ? 4 : LV_MAX(((right - left) + RAST_PX / 8) >> (RAST_FX - 2), right > left ? 1 : 0);
    else {
        left_level = hard_left ? 4 : ((RAST_PX - (left & (RAST_PX - 1))) + RAST_PX / 8) >> (RAST_FX - 2);
        right_level = hard_right && (right & (RAST_PX - 1)) ? 4 : ((right & (RAST_PX - 1)) + RAST_PX / 8) >> (RAST_FX - 2);
    }
    rast_put_quarter(target, first, y, left_level);
    int32_t from = LV_MAX(first + 1, target->clip.x1), to = LV_MIN(last - 1, target->clip.x2);
    if (to >= from && target->row565) rast_span_plain(target, from - target->clip.x1, to - from + 1, LV_OPA_COVER);
    else if (to >= from) rast_span_other(target, from, y, to - from + 1, LV_OPA_COVER);
    rast_put_quarter(target, last, y, right_level);
}

typedef struct { int32_t x, rem, dq, dr, dy, y0, y1; int8_t d; bool hard; } rast_whole_edge_t;
/* Bytes rast_fill_whole() takes a point: an edge, a crossing and an active entry, in that order in one block. */
#define RASTER_WHOLE_POINT_BYTES (sizeof(rast_whole_edge_t) + sizeof(rast_cross_t) + sizeof(uint16_t))
_Static_assert(sizeof(rast_whole_edge_t) % _Alignof(rast_cross_t) == 0 && sizeof(rast_cross_t) % _Alignof(uint16_t) == 0,
               "rast_fill_whole()'s edges, crossings and active list share one block, in that order");

/* `pt`'s edges that cross a row of the clip, in outline order, stepped down the pixel centres from its first row:
 * x = p.x + floor(dx (yc - p.y) / dy); how many. */
/* @cost O(pts) per fill; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static unsigned rast_whole_edges(const rast_target_t *t, const rast_pt_t *pt, unsigned n, uint32_t snap, rast_whole_edge_t *e)   // namecheck: ok names as before; the line only widens a point count past 255
{
    unsigned live = 0;
    for (unsigned corner = 0; corner < n; corner++) {
        rast_pt_t p = pt[corner], q = pt[(corner + 1) % n];   // namecheck: ok names as before; the line only widens a point count past 255
        rast_whole_edge_t *edge = &e[live];
        edge->hard = edge_snapped(snap, corner);
        edge->d = p.y < q.y ? 1 : -1;
        if (edge->d < 0) { rast_pt_t s = p; p = q; q = s; }
        int32_t first = floor_divide(p.y - RAST_PX / 2 + RAST_PX - 1, RAST_PX);   /* the first centre at or below p */
        edge->y1 = floor_divide(q.y - RAST_PX / 2 + RAST_PX - 1, RAST_PX);   /* the first centre at or below q: out */
        edge->y0 = LV_MAX(first, t->clip.y1);
        if (edge->y0 >= edge->y1 || edge->y0 > t->clip.y2) continue;
        live++;
        int32_t dx = q.x - p.x;
        edge->dy = q.y - p.y;
        if (dx > -RAST_EDGE_32 && dx < RAST_EDGE_32 && edge->dy < RAST_EDGE_32) {   /* as rast_edge_stand(): no 64-bit divide */
            int32_t lead = dx * (first * RAST_PX + RAST_PX / 2 - p.y), whole = floor_divide(lead, edge->dy);
            edge->dq = floor_divide(dx * RAST_PX, edge->dy);
            edge->dr = dx * RAST_PX - edge->dq * edge->dy;
            int32_t rows = edge->y0 - first, rest = lead - whole * edge->dy + rows * edge->dr;
            edge->x = p.x + whole + rows * edge->dq + rest / edge->dy;
            edge->rem = rest % edge->dy;
            continue;
        }
        edge->x = p.x + edge_scaled_floor(dx, edge->y0 * RAST_PX + RAST_PX / 2 - p.y, edge->dy, &edge->rem);
        edge->dq = edge_scaled_floor(dx, RAST_PX, edge->dy, &edge->dr);
    }
    return live;
}

/* The edges of `e` crossing row y into `act`, in their order; the next row where that changes. */
/* @cost O(pts) per call; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static int32_t rast_whole_active(const rast_whole_edge_t *e, unsigned n, int32_t y, uint16_t *active, uint16_t *active_count)   // namecheck: ok names as before; the line only widens a point count past 255
{
    int32_t change = INT32_MAX;
    *active_count = 0;
    for (unsigned edge_index = 0; edge_index < n; edge_index++) {
        if (y < e[edge_index].y0) change = LV_MIN(change, e[edge_index].y0);
        else if (y < e[edge_index].y1) {
            active[(*active_count)++] = (uint16_t) edge_index;
            change = LV_MIN(change, e[edge_index].y1);
        }
    }
    return change;
}

/* Row y's crossings at its pixel centres into `c`, sorted, each with its edge's direction; how many. */
/* @cost O(crossings^2) per row; crossings <= pts <= LUMILANG_POINTS_MAX_EXPANDED, an insertion sort */
static unsigned rast_whole_row(rast_whole_edge_t *e, const uint16_t *active, unsigned active_count, rast_cross_t *c)   // namecheck: ok names as before; the line only widens a point count past 255
{
    unsigned crossings = 0;
    for (unsigned rank = 0; rank < active_count; rank++) {   /* top in, bottom out; in outline order, as the crossings sort stably */
        rast_whole_edge_t *edge = &e[active[rank]];
        int32_t x = edge->x;
        edge->x += edge->dq;
        edge->rem += edge->dr;
        if (edge->rem >= edge->dy) { edge->x++; edge->rem -= edge->dy; }
        unsigned slot = crossings++;
        while (slot > 0 && c[slot - 1].x > x) { c[slot] = c[slot - 1]; slot--; }
        c[slot] = (rast_cross_t) { x, edge->d, edge->hard };
    }
    return crossings;
}

/* @req UI-96. `pt` on a 1-bit panel: a pixel is ink when its centre is inside (nonzero winding). Ties: a centre on a
 * top or left edge is in, on a bottom or right edge out, so two polygons sharing an edge neither overlap nor gap. */
/* @cost O(rows x (pts + crossings^2)) per draw; rows <= 40 per band, pts <= LUMILANG_POINTS_MAX_EXPANDED, insertion sort of a row's crossings */
static RAST_OWN_FRAME void rast_fill_whole(rast_target_t *t, const rast_pt_t *pt, unsigned n, uint32_t snap)   // namecheck: ok names as before; the line only widens a point count past 255
{
    _Alignas(rast_whole_edge_t) char near[RAST_MAX_POINTS * RASTER_WHOLE_POINT_BYTES];
    rast_whole_edge_t *edges = n > RAST_MAX_POINTS ? raster_edges(n * (uint32_t) RASTER_WHOLE_POINT_BYTES) : (void *) near;
    if (!edges) return;   /* only a caller that reserved nothing: line_fill() reserves a long outline's */
    rast_cross_t *row_crossings = (rast_cross_t *) (edges + n);
    uint16_t *active = (uint16_t *) (row_crossings + n), active_count = 0;
    unsigned live = rast_whole_edges(t, pt, n, snap, edges);
    bool plain = rast_plain(t);
    int32_t change = INT32_MIN;   /* the row where the edges crossing a row next change */
    for (int32_t y = t->clip.y1; y <= t->clip.y2; y++) {
        if (plain) rast_row_at(t, y);
        if (y >= change) change = rast_whole_active(edges, live, y, active, &active_count);
        unsigned crossings = rast_whole_row(edges, active, active_count, row_crossings);
        int32_t wind = 0;
        for (unsigned left = 0; left + 1 < crossings; left++) {
            const rast_cross_t *from = &row_crossings[left], *to = &row_crossings[left + 1];
            wind += from->d;
            if (!wind) continue;
            if (t->cheap) {
                rast_span_cheap(t, y, from->x, to->x, from->hard, to->hard);
                continue;
            }
            /* pixels whose centre px*256+128 is in [from->x, to->x) */
            int32_t first = LV_MAX((from->x + RAST_PX / 2 - 1) >> RAST_FX, t->clip.x1);   /* the first centre at or past x */
            int32_t end = LV_MIN((to->x + RAST_PX / 2 - 1) >> RAST_FX, t->clip.x2 + 1);
            rast_span(t, first, y, end - first, LV_OPA_COVER);
        }
    }
    t->row565 = NULL;
}

/* `pt`'s edges that cross rows [row, last] into `edge` on, stood at row `row`, each with its kind and its run; the end (a level edge has none). */
/* @cost O(pts) per fill; pts <= LUMILANG_POINTS_MAX_EXPANDED */
static rast_edge_t *rast_edges(rast_row_t *r, rast_edge_t *edge, const rast_pt_t *pt, unsigned n, uint32_t snap, int8_t in,   // namecheck: ok names as before; the line only widens a point count past 255
                               int32_t row, int32_t last)
{
    for (unsigned corner = 0; corner < n; corner++) {
        rast_pt_t a = pt[corner], b = pt[(corner + 1) % n];   // namecheck: ok names as before; the line only widens a point count past 255
        if ((LV_MAX(a.y, b.y) + RAST_PX - 1) >> RAST_FX <= row || LV_MIN(a.y, b.y) >> RAST_FX > last) continue;   /* no row of the clip */
        if (rast_edge_init(edge, a, b, row)) {
            edge->kind = edge_snapped(snap, corner) ? RAST_SNAP : r->coarse ? RAST_COARSE : RAST_SOFT;
            edge->run = r->runs ? r->run[edge->d != in] : NULL;
            edge++;
        }
    }
    return edge;
}

/* rast_fill()'s coverage path: its edges (1.7 KB on an esp32s3) in a frame of their own, so the whole-pixel path does not
 * carry them under rast_fill_whole()'s: together they were 3.4 KB of the LVGL task's 12 KB below a 3D scene's draw. */
/* @cost O(rows x (pts + w)) per draw; as raster_rows */
static __attribute__((noinline)) bool rast_fill_soft(rast_target_t *t, const lv_area_t *box, const rast_pt_t *pt, unsigned n,   // namecheck: ok names as before; the line only widens a point count past 255
                                                     uint32_t snap, int8_t winding)
{
    bool narrow = rast_narrow(box);
    rast_row_t row = { .lo = t->clip.x1, .hi = t->clip.x2, .cells = t->clip.x2 - t->clip.x1 + 1, .runs = winding || rast_convex(pt, n, narrow),
                     .coarse = s_rast_coarse };
    if (!rast_scratch(row.hi - row.lo + 1)) return false;
    row.acc = s_raster_scratch.cells;
    row.open = row.runs && t->clip.x1 == box->x1 && t->clip.x2 == box->x2;
    rast_edge_t near_edges[RAST_MAX_POINTS], *e = near_edges;
    if (n > RAST_MAX_POINTS && !(e = raster_edges(n * (uint32_t) sizeof *e))) return false;
    int8_t in = winding ? winding : rast_inside_sign(pt, n, narrow);
    raster_rows(&row, t, e, rast_edges(&row, e, pt, n, snap, in, t->clip.y1, t->clip.y2), in);
    return true;
}

/* `pt` (1/256 px) filled in `color`, under `mask` if not NULL; `snap` marks edges a later polygon shares; `winding` 0, or
 * the inside's sign of an outline known to be convex (a stroke's), which spares the fill both tests. */
/* @cost O(rows x (pts + w)) per draw; rows <= 40 per band, pts <= LUMILANG_POINTS_MAX_EXPANDED, w <= 800; bounded: an edge row writes only the cells that edge crosses */
static void rast_fill(lv_layer_t *layer, const rast_pt_t *pt, unsigned n, lv_color_t color, lv_opa_t opa, uint32_t snap,   // namecheck: ok names as before; the line only widens a point count past 255
                      rast_clip_t *mask, int8_t winding)
{
    if (n < 3) return;
#if LUMILANG_FRAME_LIST
    _Static_assert(sizeof(rast_pt_t) == 2 * sizeof(int32_t), "lumilang_frame_polygon() reads points as int32 pairs");
    if (lumilang_frame_polygon(layer, (const int32_t *) pt, n, lv_color_to_u32(color) & 0xFFFFFF, opa, mask != NULL)) return;   /* under a rounded mask a fill stays the CPU's */
#endif
    rast_pt_t lo = pt[0], hi = pt[0];
    for (unsigned corner = 1; corner < n; corner++) {
        lo.x = LV_MIN(lo.x, pt[corner].x); lo.y = LV_MIN(lo.y, pt[corner].y);
        hi.x = LV_MAX(hi.x, pt[corner].x); hi.y = LV_MAX(hi.y, pt[corner].y);
    }
    /* the columns its cells reach, the right edge's closing cell included; rows [floor, ceil) */
    lv_area_t box = { lo.x >> RAST_FX, lo.y >> RAST_FX, (hi.x + RAST_PX - 1) >> RAST_FX, ((hi.y + RAST_PX - 1) >> RAST_FX) - 1 };
    rast_target_t t;
    struct rast_pend pend = { 0 };
    if (box.y2 < box.y1 || !rast_target(layer, &box, color, opa, mask, &t)) return;   /* nothing of it in this pass */
    PIXEL_METER_CALL(s_pixel_meter_kind);
    t.pend = &pend;
    if (RAST_WHOLE_DRAWN && t.whole) rast_fill_whole(&t, pt, n, snap);   /* the compiler cannot see through rast_target() */
    else if (!rast_fill_soft(&t, &box, pt, n, snap, winding)) return;   /* out of memory: not drawn */
    if (!t.bpp) rast_pend_flush(&t);
}

/* A round cap's points from one side of a stroke round to the other: cos and sin of k*pi/(steps+1), k = 1..steps, in
 * Q15, a row for each step count stroke_cap_steps() picks; a `line`'s round caps read it. */
static const struct { int16_t cosine; uint16_t sine; } STROKE_CAP[] = {
    {0, 32768},
    {16384, 28378}, {-16384, 28378},
    {23170, 23170}, {0, 32768}, {-23170, 23170},
    {28378, 16384}, {16384, 28378}, {0, 32768}, {-16384, 28378}, {-28378, 16384},
    {30274, 12540}, {23170, 23170}, {12540, 30274}, {0, 32768}, {-12540, 30274}, {-23170, 23170}, {-30274, 12540},
};

/* How many points a round cap `width` px wide takes, and its row's first entry in STROKE_CAP. */
static int stroke_cap_steps(int32_t width, int *first)
{
    static const uint8_t STROKE_CAP_ROW[7] = { 0, 1, 3, 0, 6, 0, 11 };   /* by step count - 1 */
    int steps = width < 2 ? 1 : width < 4 ? 2 : width < 8 ? 3 : width < 16 ? 5 : 7;
    *first = STROKE_CAP_ROW[steps - 1];
    return steps;
}

/* (`fraction` x `value` + 2^14) >> 15 for a Q15 |`fraction`| <= 2^15, exactly in 32 bits: `value` split at bit 15, each part's product fits. */
static inline int32_t scale_by_fraction(int32_t fraction, int32_t value) { return fraction * (value >> 15) + ((fraction * (value & 0x7FFF) + (1 << 14)) >> 15); }

/* rast_stroke()'s outline: Q8 points (RAST_PX), a Q15 unit tangent from one integer sqrt (lumim_isqrt, lumilang_imath.h),
 * integers on every chip (#3312). */
/* @cost O(k) per segment; k <= 7, the round cap's step count */
static uint8_t outline_q(int32_t ax0, int32_t ay0, int32_t bx0, int32_t by0, int32_t width, bool round, rast_pt_t *p)
{
    int32_t dx = bx0 - ax0, dy = by0 - ay0;
    uint32_t d2 = (uint32_t) (dx * dx + dy * dy);
    if (!round && !d2) return 0;
    int32_t tx = 1 << 15, ty = 0, r = width * (RAST_PX / 2);   /* the unit tangent, Q15; the half width, Q8 */
    if (d2) {
        int s = (__builtin_clz(d2) - 2) / 2;   /* d2 * 4^s below 2^30 */
        if (s < 0) s = 0;   /* d2 already past 2^30 (a segment past ~46000 px): skip the shift rather than one by a negative count (UB) */
        uint32_t len = lumim_isqrt(d2 << (2 * s));  /* |d| * 2^s */
        tx = dx * (1 << (15 + s)) / (int32_t) len;   /* a product: dx may be negative */
        ty = dy * (1 << (15 + s)) / (int32_t) len;
    }
    int32_t normal_x = -scale_by_fraction(ty, r), normal_y = scale_by_fraction(tx, r), o = width & 1 ? RAST_PX / 2 : 0;   /* an odd width centres on the pixel */
    int32_t ax = ax0 * RAST_PX + o, ay = ay0 * RAST_PX + o, bx = bx0 * RAST_PX + o, by = by0 * RAST_PX + o;
    int first = 0, k = round ? stroke_cap_steps(width, &first) : 0;
    uint8_t n = 0;
    p[n++] = (rast_pt_t) { ax + normal_x, ay + normal_y };
    for (int i = 0; i < k; i++) {
        int32_t cosine = STROKE_CAP[first + i].cosine, sr = scale_by_fraction(STROKE_CAP[first + i].sine, r);
        p[n++] = (rast_pt_t) { ax + scale_by_fraction(cosine, normal_x) - scale_by_fraction(tx, sr), ay + scale_by_fraction(cosine, normal_y) - scale_by_fraction(ty, sr) };
    }
    p[n++] = (rast_pt_t) { ax - normal_x, ay - normal_y };
    p[n++] = (rast_pt_t) { bx - normal_x, by - normal_y };
    for (int i = 0; i < k; i++) {
        int32_t cosine = STROKE_CAP[first + i].cosine, sr = scale_by_fraction(STROKE_CAP[first + i].sine, r);
        p[n++] = (rast_pt_t) { bx - scale_by_fraction(cosine, normal_x) + scale_by_fraction(tx, sr), by - scale_by_fraction(cosine, normal_y) + scale_by_fraction(ty, sr) };
    }
    p[n++] = (rast_pt_t) { bx + normal_x, by + normal_y };
    return n;
}

/* A segment `width` px wide from a to b, round-capped or cut square at its ends, as one outline
 * through rast_fill(): the same coverage wherever a band or clip edge falls (#1685). */
/* @cost O(rows x (pts + w)) per segment; rows <= 40 per band, pts <= 18, w <= 800 px */
static void rast_stroke(lv_layer_t *layer, lv_point_precise_t a, lv_point_precise_t b, int32_t width, lv_color_t color,
                        lv_opa_t opa, bool round, rast_clip_t *mask)
{
    int32_t m = width / 2 + 2;   /* past a and b its outline reaches half the width, the half-pixel offset and a ceil */
    lv_area_t reach = { LV_MIN(a.x, b.x) - m, LV_MIN(a.y, b.y) - m, LV_MAX(a.x, b.x) + m, LV_MAX(a.y, b.y) + m };
    if (width <= 0 || !line_area_clip(&reach, &layer->_clip_area)) return;   /* this band: no outline to build */
    rast_pt_t p[4 + 2 * 7];
    uint8_t n = outline_q(a.x, a.y, b.x, b.y, width, round, p);
    if (!n) return;
    rast_fill(layer, p, n, color, opa, 0, mask, -1);   /* convex, and wound so its inside sums negative */
}
