/* A closed polygon's pixels in one pass: each pixel's exact covered area, blended straight into the layer's buffer.
 * A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_poly_raster.inc is a part of lumilang.c, not a unit of its own"
#endif

/* Signed-area accumulation, as font rasterisers do: an edge leaves in each cell of a row the share of that row's
 * height it covers there, and a running sum along the row is each pixel's coverage. Vertices are in 1/256 px: a
 * polygon's are whole pixels, a stroke's outline falls between them. @req UI-93 */
#define RAST_FX 8                       /* x in 1/256 px */
#define RAST_PX (1 << RAST_FX)
#define RAST_ONE (RAST_PX * RAST_PX)    /* a whole pixel's area */
#define RAST_MAX_POINTS LV_MAX(LUMILANG_LINE_MAX_POINTS, 18)   /* a polygon's, or a stroke's outline */
#define RAST_TOUCH 48                   /* cells a row notes; past that it is read cell by cell */

typedef struct { int32_t x, y; } rast_pt_t;   /* 1/256 px */

typedef struct {
    int32_t x, q, r, err, dy;   /* x where the current row's top crosses the edge's line; a row's floor step q, remainder r */
    int32_t x0, y0, x1, y1;     /* its ends, top first */
    int32_t row0, row1;         /* the rows it crosses, [row0, row1) */
    int8_t d;                   /* +1 down, -1 up */
    uint8_t kind;               /* RAST_SOFT, or as below */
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
    int32_t run[2][2];   /* [entering, leaving] cells, first and last */
    int32_t tj[RAST_TOUCH];
} rast_row_t;

static bool s_rast_coarse;   /* the next fills are in motion (UI-93) */
#define RAST_FULL 0    /* edge quality: exact coverage */
#define RAST_WHOLE 1   /* whole pixels */
#define RAST_CHEAP 2   /* a quarter-step blend an edge */
static uint8_t s_rast_whole;   /* the next fills' edge quality while a 3D scene turns (S3_MOVING_WHOLE) */

/* A box's rounded `clip` over its line children (UI-48), built once a draw: its rect, clamped radius, LVGL's radius
 * mask and a row of mask coverage as wide as the rect. */
typedef struct {
    lv_area_t rect;
    int32_t rout;
    lv_draw_sw_mask_radius_param_t mp;
    void *masks[2];
    lv_opa_t *buf;
} rast_clip_t;

static int32_t *s_rast_acc;
static int32_t s_rast_cap;
static rast_pt_t *s_outline_points;   /* a round shape's outline past RAST_MAX_POINTS, and its edges */
static rast_edge_t *s_outline_edges;
static uint16_t s_outline_points_cap, s_outline_edges_cap;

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

/* Floor division by a positive `d`. */
static inline int64_t rast_floordiv(int64_t n, int64_t d)
{
    return n >= 0 ? n / d : -((-n + d - 1) / d);
}

static inline int32_t rast_floordiv32(int32_t n, int32_t d)
{
    return n >= 0 ? n / d : -((-n + d - 1) / d);
}

#define RAST_EDGE_32 (1 << 19)   /* an edge under 2048 px each way is stood in 32 bits: no 64-bit divide on a board */

/* e stood at row `row` (clamped to its rows) from its top: k whole rows of q and r, all in 32 bits. */
static void rast_edge_stand(rast_edge_t *e, int32_t dx, int32_t row)
{
    int32_t n = -dx * (e->y0 & (RAST_PX - 1)), f = rast_floordiv32(n, e->dy);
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
    bool narrow = dx > -RAST_EDGE_32 && dx < RAST_EDGE_32 && e->dy < RAST_EDGE_32;
    e->q = narrow ? rast_floordiv32(dx * RAST_PX, e->dy) : (int32_t) rast_floordiv((int64_t) dx * RAST_PX, e->dy);
    e->r = dx * RAST_PX - e->q * e->dy;
    e->kind = RAST_SOFT;
    if (narrow) {
        rast_edge_stand(e, dx, row);
        return true;
    }
    int64_t n = (int64_t) dx * (LV_MAX(row, p.y >> RAST_FX) * RAST_PX - p.y);
    e->x = (int32_t) (p.x + rast_floordiv(n, e->dy));
    e->err = (int32_t) (n - rast_floordiv(n, e->dy) * e->dy);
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
    lv_opa_t opa;     /* the shape's own `opacity`, over every pixel's coverage */
    int32_t bpp;      /* 0: through rast_span_slow(), with no buffer to write or under a rounded clip */
    bool whole;       /* a 1-bit panel's: a pixel is the shape's when its centre is inside, no coverage (UI-96) */
    bool cheap;       /* whole, but each edge's pixel blended a quarter step by where the edge crosses its row's centre */
    lv_layer_t *layer;
    rast_clip_t *mask;
    struct rast_pend *pend;   /* the span LVGL is yet to draw */
    uint16_t *row565;         /* plain RGB565 at full opacity: the row's first pixel, its spans need no address or opacity work */
} rast_target_t;

#ifndef LUMILANG_LVGL_MOCK
/* RGB565 mixing as LVGL's own blend does it (lv_draw_sw_blend_to_rgb565.c). */
static inline uint16_t rast_mix565(uint16_t fg, uint16_t bg, lv_opa_t a)
{
    if (fg == bg) return fg;
    uint32_t m = ((uint32_t) a + 4) >> 3;
    uint32_t b = (bg | ((uint32_t) bg << 16)) & 0x7E0F81FU, f = (fg | ((uint32_t) fg << 16)) & 0x7E0F81FU;
    uint32_t res = ((((f - b) * m) >> 5) + b) & 0x7E0F81FU;
    return (uint16_t) ((res >> 16) | res);
}

typedef uint32_t __attribute__((may_alias)) rast_u32_t;

/* An esp32s3 mixes a span 8 pixels a step (lvhook/lv_blend_pie.c) where that pays; an edge's short span, never. */
static inline __attribute__((always_inline)) bool rast_pie(uint16_t *p, int32_t n, uint16_t c, lv_opa_t a, bool swap)
{
#if CONFIG_IDF_TARGET_ESP32S3
    return n >= 16 && (a < LV_OPA_MAX || n >= 64) && !swap && lv_blend_pie_row(p, n, c, a);
#else
    (void) p; (void) n; (void) c; (void) a; (void) swap;
    return false;
#endif
}

/* @cost O(w) per span; w <= 800 px */
static void rast_span_565(uint8_t *row, int32_t n, uint16_t c, lv_opa_t a, bool swap)
{
    uint16_t *p = (uint16_t *) row;
    if (rast_pie(p, n, c, a, swap)) return;
    if (a >= LV_OPA_MAX) {
        uint16_t cs = swap ? (uint16_t) ((c >> 8) | (c << 8)) : c;
        if (n > 0 && ((uintptr_t) p & 2)) { *p++ = cs; n--; }   /* a 32-bit store needs a 4-byte address */
        rast_u32_t *q = (rast_u32_t *) p, c2 = cs | (uint32_t) cs << 16;   /* two pixels a store */
        for (int32_t i = 0; i < n >> 1; i++) q[i] = c2;
        if (n & 1) p[n - 1] = cs;
        return;
    }
    for (int32_t i = 0; i < n; i++) {
        uint16_t bg = swap ? (uint16_t) ((p[i] >> 8) | (p[i] << 8)) : p[i];
        uint16_t v = rast_mix565(c, bg, a);
        p[i] = swap ? (uint16_t) ((v >> 8) | (v << 8)) : v;
    }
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

/* Pixels [x, x+n) of row y at coverage `a`, in the layer's buffer at `bpp` bytes a pixel. */
/* @cost O(w) per span; w <= 800 px */
static void rast_span_put(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a, int32_t bpp)
{
    uint8_t *row = t->base + (size_t) (y - t->clip.y1) * t->stride + (size_t) (x - t->clip.x1) * bpp;
    if (bpp == 2) rast_span_565(row, n, t->c16, a, t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED);
    else rast_span_888(row, n, t->color, a, bpp, t->cf == LV_COLOR_FORMAT_ARGB8888);
}
#endif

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
    lv_draw_rect(t->layer, &d, &r);
    p->n = 0;
}

/* @cost O(w) per span; w <= 800 px */
static void rast_emit(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)
{
#ifndef LUMILANG_LVGL_MOCK
    if (t->base) {
        rast_span_put(t, x, y, n, a, lv_color_format_get_size(t->cf));
        return;
    }
#endif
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
#ifndef LUMILANG_LVGL_MOCK
    if (t->bpp) {
        rast_span_put(t, x, y, n, a, t->bpp);
        return;
    }
#endif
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

#ifndef LUMILANG_LVGL_MOCK
/* Whether `t` is plain RGB565 (either byte order) in the layer's buffer at full opacity: rows written through t->row565. */
static inline bool rast_plain(const rast_target_t *t)
{
    return t->bpp == 2 && (t->cf == LV_COLOR_FORMAT_RGB565 || t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED) && t->opa >= LV_OPA_MAX;
}

/* t->row565 on row y. */
static inline void rast_row_at(rast_target_t *t, int32_t y)
{
    t->row565 = (uint16_t *) (t->base + (size_t) (y - t->clip.y1) * t->stride);
}
#endif

/* Pixels [x, x+n) of the current row from the clip's left (x 0), n > 0, on a plain RGB565 target (t->row565). */
/* @cost O(w) per span; w <= 800 px */
static inline __attribute__((always_inline)) void rast_span_plain(const rast_target_t *t, int32_t x, int32_t n, lv_opa_t a)
{
#ifndef LUMILANG_LVGL_MOCK
    if (a <= LV_OPA_MIN) return;
    uint16_t *pixels = t->row565 + x;
    bool swap = t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    if (n >= 16 || swap) {   /* as rast_span_565() writes it: a byte-swapped panel's pixels too */
        rast_span_565((uint8_t *) pixels, n, t->c16, a, swap);
        return;
    }
    for (int32_t pixel = 0; pixel < n; pixel++) pixels[pixel] = a >= LV_OPA_MAX ? t->c16 : rast_mix565(t->c16, pixels[pixel], a);
#else
    (void) t; (void) x; (void) n; (void) a;
#endif
}

/* Pixels [x, x+n) of row y at one coverage `a`: a fill where it is whole. */
/* @cost O(w) per span; w <= 800 px */
static inline __attribute__((always_inline)) void rast_span(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)
{
#ifndef LUMILANG_LVGL_MOCK
    if (t->row565) {
        if (n > 0) rast_span_plain(t, x - t->clip.x1, n, a);
        return;
    }
#endif
    if (t->opa < LV_OPA_MAX) a = LV_OPA_MIX2(a, t->opa);
    if (a <= LV_OPA_MIN || n <= 0) return;
#ifndef LUMILANG_LVGL_MOCK
    if (t->bpp == 2) {
        uint8_t *row = t->base + (size_t) (y - t->clip.y1) * t->stride + (size_t) (x - t->clip.x1) * 2;
        rast_span_565(row, n, t->c16, a, t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED);
        return;
    }
#endif
    rast_span_slow(t, x, y, n, a);
}

#if !LV_USE_OS && !defined(LUMILANG_LVGL_MOCK)
/* Whether a fill writes pixels of format `cf` itself: none of them has a palette. */
static bool rast_format_direct(lv_color_format_t cf)
{
    return cf == LV_COLOR_FORMAT_RGB565 || cf == LV_COLOR_FORMAT_RGB565_SWAPPED || cf == LV_COLOR_FORMAT_RGB888
           || cf == LV_COLOR_FORMAT_XRGB8888 || cf == LV_COLOR_FORMAT_ARGB8888 || cf == LV_COLOR_FORMAT_L8;
}
#endif

#ifndef LUMILANG_LVGL_MOCK
static lv_draw_task_t *s_skipped_task;   /* the task whose pixels a fill is drawing in its place (lumilang_dial.inc) */
#endif

/* The layer's own buffer under the target's clip, if every task drawn before is: without an OS (LV_USE_OS 0) a task
 * runs as it is added, but one waiting on a layer could still land after these pixels. */
/* @cost O(tasks) per fill; tasks = draw tasks queued on the layer this band */
static bool rast_direct(lv_layer_t *layer, rast_target_t *t)
{
#if LV_USE_OS || defined(LUMILANG_LVGL_MOCK)
    (void) layer; (void) t;
    return false;
#else
    if (!line_area_clip(&t->clip, &layer->buf_area)) return false;
    for (lv_draw_task_t *k = layer->draw_task_head; k; k = k->next) {
        lv_area_t a = k->area;
        bool done = k == s_skipped_task || k->state == LV_DRAW_TASK_STATE_FINISHED || k->state == LV_DRAW_TASK_STATE_FAILED;
        if (!done && line_area_clip(&a, &t->clip)) return false;
    }
    if (!layer->draw_buf && !lv_draw_layer_alloc_buf(layer)) return false;
    const lv_draw_buf_t *draw_buffer = layer->draw_buf;
    t->cf = draw_buffer->header.cf;
    if (!rast_format_direct(t->cf)) return false;
    t->stride = (int32_t) draw_buffer->header.stride;
    t->bpp = lv_color_format_get_size(t->cf);
    t->c16 = lv_color_to_u16(t->color);
    if (!draw_buffer->data) return false;   /* lv_draw_buf_goto_xy() without its checks: no palette to skip */
    t->base = draw_buffer->data + (size_t) (t->clip.y1 - layer->buf_area.y1) * t->stride + (size_t) (t->clip.x1 - layer->buf_area.x1) * t->bpp;
    return true;
#endif
}

/* `box` in this pass and under `mask`'s rect; false: nothing of it is. */
/* @cost O(tasks) per fill; tasks = draw tasks queued on the layer this band */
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
    t->whole = s_rast_whole || inks;   /* UI-102: a palette's inks are whole too */
    t->cheap = s_rast_whole == RAST_CHEAP && !inks;
    if (!line_area_clip(&t->clip, &layer->_clip_area) || (mask && !line_area_clip(&t->clip, &mask->rect))) return false;
    if (!rast_direct(layer, t)) t->base = NULL;
    if (!t->base || mask) t->bpp = 0;
    return true;
}

/* --------------------------------------------------------------- a polygon --- */

static bool rast_scratch(int32_t w)
{
    if (w <= s_rast_cap) return true;
    int32_t *acc = realloc(s_rast_acc, (size_t) (w + 2) * sizeof *acc);
    if (!acc) return false;
    s_rast_acc = acc;
    memset(s_rast_acc, 0, (size_t) (w + 2) * sizeof *acc);
    s_rast_cap = w;
    return true;
}

/* Room for `count` of `size` bytes in `*scratch`, which holds `*capacity`. */
static bool scratch_room(void **scratch, uint16_t *capacity, uint16_t count, size_t size)
{
    if (count <= *capacity) return true;
    void *grown = realloc(*scratch, (size_t) count * size);
    if (!grown) return false;
    *scratch = grown;
    *capacity = count;
    return true;
}

/* The row scratch goes after each widget's draw: a band's polygons share it, the screen's idle time holds none. */
static void rast_release(void)
{
    free(s_rast_acc);
    s_rast_acc = NULL;
    s_rast_cap = 0;
    free(s_outline_points);
    free(s_outline_edges);
    s_outline_points = NULL;
    s_outline_edges = NULL;
    s_outline_points_cap = s_outline_edges_cap = 0;
}

/* Whether a polygon's inside sums negative: entering edges carry the inside's sign. */
/* @cost O(pts) per fill; pts <= 32 */
static int8_t rast_inside_sign(const rast_pt_t *pt, uint16_t n)
{
    int64_t a2 = 0;
    for (uint16_t i = 0; i < n; i++) {
        const rast_pt_t *p = &pt[i], *q = &pt[(i + 1) % n];
        a2 += (int64_t) p->x * q->y - (int64_t) q->x * p->y;
    }
    return a2 > 0 ? -1 : 1;
}

/* Whether every turn of the outline goes the same way: then a row meets it in one span. */
/* @cost O(pts) per fill; pts <= 32 */
static bool rast_convex(const rast_pt_t *pt, uint16_t n)
{
    int64_t s = 0;
    for (uint16_t i = 0; i < n; i++) {
        rast_pt_t a = pt[i], b = pt[(i + 1) % n], c = pt[(i + 2) % n];
        int64_t cr = (int64_t) (b.x - a.x) * (c.y - b.y) - (int64_t) (b.y - a.y) * (c.x - b.x);
        if (!cr) continue;
        if (s && (cr > 0) != (s > 0)) return false;
        s = cr;
    }
    return true;
}

static inline lv_opa_t rast_opa(int32_t sum)
{
    int32_t v = sum < 0 ? -sum : sum;
    return v >= RAST_ONE ? LV_OPA_COVER : (lv_opa_t) ((v * 255 + RAST_ONE / 2) >> (2 * RAST_FX));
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
        rast_span(t, r->lo + from - 1, y, next - from, rast_opa(sum));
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

/* The two bodies: plain RGB565 at full opacity, and every other target. */
/* @cost O(w) per row; as rast_walk_in */
static inline __attribute__((always_inline)) int32_t rast_walk(rast_row_t *r, const rast_target_t *t, int32_t y, int32_t j0,
                                                                  int32_t j1, int32_t sum)
{
#ifndef LUMILANG_LVGL_MOCK
    if (t->row565) return rast_walk_in(r, t, y, j0, j1, sum, true);
#endif
    return rast_walk_in(r, t, y, j0, j1, sum, false);
}

/* Row y of a convex outline: the entering run, the inside at one coverage, the leaving run, and a sum the clip cut
 * open to its end; runs that meet (a row through a vertex) are read as one. */
/* @cost O(w) per row; w <= 800 px; bounded: the coarse path spans at most two leaving cells, one pixel each */
static void rast_flush_runs(rast_row_t *r, const rast_target_t *t, int32_t y)
{
    int32_t n = r->hi - r->lo + 1, la = r->run[0][0], lb = r->run[0][1], ra = r->run[1][0], rb = r->run[1][1], sum;
    if (r->coarse && lb >= 0 && rb >= 0 && lb - la <= 1 && rb - ra <= 1 && lb < ra) {   /* two cells a side at most: no walk */
        int32_t *acc = r->acc, from = LV_MAX(la, 1);
        sum = acc[la];
        acc[la] = 0;
        if (lb > la) {
            if (la) rast_span(t, r->lo + la - 1, y, 1, rast_opa(sum));
            sum += acc[lb];
            acc[lb] = 0;
            from = lb;
        }
        rast_span(t, r->lo + from - 1, y, ra - from, rast_opa(sum));
        for (int32_t j = ra; j <= rb; j++) {
            sum += acc[j];
            acc[j] = 0;
            rast_span(t, r->lo + j - 1, y, 1, rast_opa(sum));
        }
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
        int32_t top = y << RAST_FX, ya = LV_MAX(top, k->y0), yb = LV_MIN(top + RAST_PX, k->y1);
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

#ifdef __XTENSA__
#define RAST_OWN_FRAME __attribute__((noinline))   /* inlined into rast_fill(), a row loop's spills sat past l32i's 1 KB reach: 3 instructions a load */
#else
#define RAST_OWN_FRAME
#endif

/* Each row of the clip: its edges' cells, then the row's pixels from the runs or the sorted list. Out of rast_fill() on
 * an esp32s3, whose frame holds the edges. */
/* @cost O(rows x (pts + w)) per draw; rows <= 40 per band, pts <= 32, w <= 800; bounded: an edge row writes only the cells that edge crosses */
static RAST_OWN_FRAME void rast_rows(rast_row_t *r, rast_target_t *t, rast_edge_t *e, uint16_t ne, int8_t in)
{
#ifndef LUMILANG_LVGL_MOCK
    bool plain = rast_plain(t);
#endif
    for (int32_t y = t->clip.y1; y <= t->clip.y2; y++) {
#ifndef LUMILANG_LVGL_MOCK
        if (plain) rast_row_at(t, y);
#endif
        r->t0 = r->run[0][0] = r->run[1][0] = INT32_MAX;
        r->t1 = r->run[0][1] = r->run[1][1] = -1;
        r->nt = 0;
        for (uint16_t edge = 0; edge < ne; edge++)
            if (y >= e[edge].row0 && y < e[edge].row1) rast_edge_at(r, &e[edge], y, in);
        if (r->runs && (r->run[0][1] >= 0 || r->run[1][1] >= 0)) rast_flush_runs(r, t, y);
        else if (r->t1 >= 0) rast_flush_row(r, t, y);
    }
}

/* A row's crossings at its pixel centres, sorted, each with its edge's direction. */
typedef struct { int32_t x; int8_t d; bool hard; } rast_cross_t;   /* hard: its edge a later polygon shares */

#ifndef LUMILANG_LVGL_MOCK
/* fg over bg at `level` quarters, by halving: (a & 0xF7DE) drops each channel's low bit so two add without a carry. */
static inline uint16_t rast_quarter(uint16_t fg, uint16_t bg, int32_t level)
{
    uint16_t half = (uint16_t) (((fg & 0xF7DEu) + (bg & 0xF7DEu)) >> 1);
    if (level == 2) return half;
    return (uint16_t) ((((level == 1 ? bg : fg) & 0xF7DEu) + (half & 0xF7DEu)) >> 1);
}

/* Pixel x of the current row at `level` quarters of the fill's colour (0 none, 4 whole). */
static inline void rast_put_quarter(const rast_target_t *t, int32_t x, int32_t level)
{
    if (level <= 0 || x < t->clip.x1 || x > t->clip.x2) return;
    uint16_t *p = t->row565 + (x - t->clip.x1);
    bool swap = t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    uint16_t bg = swap ? (uint16_t) ((*p >> 8) | (*p << 8)) : *p, v = level >= 4 ? t->c16 : rast_quarter(t->c16, bg, level);
    *p = swap ? (uint16_t) ((v >> 8) | (v << 8)) : v;
}

/* The span [xl, xr) (1/256 px) of the current row, cheaply: whole pixels inside, and each end's pixel blended by
 * how much of it the span holds at the row's centre, in quarters; a span inside one pixel still marks it. An end on
 * an edge a later polygon shares (`hard_l`, `hard_r`) is whole, so the neighbour blends over it and no seam shows. */
/* @cost O(w) per span; w <= 800 px */
static void rast_span_cheap(const rast_target_t *t, int32_t xl, int32_t xr, bool hard_l, bool hard_r)
{
    int32_t pl = xl >> RAST_FX, pr = xr >> RAST_FX;
    if (pl == pr) {
        int32_t level = LV_MAX(((xr - xl) + RAST_PX / 8) >> (RAST_FX - 2), xr > xl ? 1 : 0);
        rast_put_quarter(t, pl, hard_l || hard_r ? 4 : level);
        return;
    }
    rast_put_quarter(t, pl, hard_l ? 4 : ((RAST_PX - (xl & (RAST_PX - 1))) + RAST_PX / 8) >> (RAST_FX - 2));
    int32_t a = LV_MAX(pl + 1, t->clip.x1), b = LV_MIN(pr - 1, t->clip.x2);
    if (b >= a) rast_span_plain(t, a - t->clip.x1, b - a + 1, LV_OPA_COVER);
    rast_put_quarter(t, pr, hard_r && (xr & (RAST_PX - 1)) ? 4 : ((xr & (RAST_PX - 1)) + RAST_PX / 8) >> (RAST_FX - 2));
}
#endif

typedef struct { int32_t x, rem, dq, dr, dy, y0, y1; int8_t d; bool hard; } rast_whole_edge_t;

/* `pt`'s edges that cross a row of the clip, in outline order, stepped down the pixel centres from its first row:
 * x = p.x + floor(dx (yc - p.y) / dy); how many. */
/* @cost O(pts) per fill; pts <= 32 */
static uint8_t rast_whole_edges(const rast_target_t *t, const rast_pt_t *pt, uint8_t n, uint32_t snap, rast_whole_edge_t *e)
{
    uint8_t live = 0;
    for (uint8_t i = 0; i < n; i++) {
        rast_pt_t p = pt[i], q = pt[(i + 1) % n];
        rast_whole_edge_t *edge = &e[live];
        edge->hard = (snap >> i) & 1u;
        edge->d = p.y < q.y ? 1 : -1;
        if (edge->d < 0) { rast_pt_t s = p; p = q; q = s; }
        int32_t first = rast_floordiv32(p.y - RAST_PX / 2 + RAST_PX - 1, RAST_PX);   /* the first centre at or below p */
        edge->y1 = rast_floordiv32(q.y - RAST_PX / 2 + RAST_PX - 1, RAST_PX);   /* the first centre at or below q: out */
        edge->y0 = LV_MAX(first, t->clip.y1);
        if (edge->y0 >= edge->y1 || edge->y0 > t->clip.y2) continue;
        live++;
        int32_t dx = q.x - p.x;
        edge->dy = q.y - p.y;
        if (dx > -RAST_EDGE_32 && dx < RAST_EDGE_32 && edge->dy < RAST_EDGE_32) {   /* as rast_edge_stand(): no 64-bit divide */
            int32_t lead = dx * ((first << RAST_FX) + RAST_PX / 2 - p.y), whole = rast_floordiv32(lead, edge->dy);
            edge->dq = rast_floordiv32(dx * RAST_PX, edge->dy);
            edge->dr = dx * RAST_PX - edge->dq * edge->dy;
            int32_t rows = edge->y0 - first, rest = lead - whole * edge->dy + rows * edge->dr;
            edge->x = p.x + whole + rows * edge->dq + rest / edge->dy;
            edge->rem = rest % edge->dy;
            continue;
        }
        int64_t num = (int64_t) dx * ((edge->y0 << RAST_FX) + RAST_PX / 2 - p.y), step = (int64_t) dx * RAST_PX;
        int64_t f = rast_floordiv(num, edge->dy), fs = rast_floordiv(step, edge->dy);
        edge->x = p.x + (int32_t) f;
        edge->rem = (int32_t) (num - f * edge->dy);
        edge->dq = (int32_t) fs;
        edge->dr = (int32_t) (step - fs * edge->dy);
    }
    return live;
}

/* The edges of `e` crossing row y into `act`, in their order; the next row where that changes. */
/* @cost O(pts) per call; pts <= 32 */
static int32_t rast_whole_active(const rast_whole_edge_t *e, uint8_t n, int32_t y, uint8_t *active, uint8_t *active_count)
{
    int32_t change = INT32_MAX;
    *active_count = 0;
    for (uint8_t edge_index = 0; edge_index < n; edge_index++) {
        if (y < e[edge_index].y0) change = LV_MIN(change, e[edge_index].y0);
        else if (y < e[edge_index].y1) {
            active[(*active_count)++] = edge_index;
            change = LV_MIN(change, e[edge_index].y1);
        }
    }
    return change;
}

/* Row y's crossings at its pixel centres into `c`, sorted, each with its edge's direction; how many. */
/* @cost O(pts^2) per row; pts <= 32, an insertion sort */
static uint8_t rast_whole_row(rast_whole_edge_t *e, const uint8_t *active, uint8_t active_count, rast_cross_t *c)
{
    uint8_t m = 0;
    for (uint8_t rank = 0; rank < active_count; rank++) {   /* top in, bottom out; in outline order, as the crossings sort stably */
        rast_whole_edge_t *edge = &e[active[rank]];
        int32_t x = edge->x;
        edge->x += edge->dq;
        edge->rem += edge->dr;
        if (edge->rem >= edge->dy) { edge->x++; edge->rem -= edge->dy; }
        uint8_t k = m++;
        while (k > 0 && c[k - 1].x > x) { c[k] = c[k - 1]; k--; }
        c[k] = (rast_cross_t) { x, edge->d, edge->hard };
    }
    return m;
}

/* @req UI-96. `pt` on a 1-bit panel: a pixel is ink when its centre is inside (nonzero winding). Ties: a centre on a
 * top or left edge is in, on a bottom or right edge out, so two polygons sharing an edge neither overlap nor gap. */
/* @cost O(rows x pts^2) per draw; rows <= 40 per band, pts <= 32, insertion sort of a row's crossings */
static RAST_OWN_FRAME void rast_fill_whole(rast_target_t *t, const rast_pt_t *pt, uint8_t n, uint32_t snap)
{
    rast_whole_edge_t e[RAST_MAX_POINTS];
    uint8_t live = rast_whole_edges(t, pt, n, snap, e), active[RAST_MAX_POINTS], active_count = 0;
#ifndef LUMILANG_LVGL_MOCK
    bool plain = rast_plain(t);
#endif
    rast_cross_t c[RAST_MAX_POINTS];
    int32_t change = INT32_MIN;   /* the row where the edges crossing a row next change */
    for (int32_t y = t->clip.y1; y <= t->clip.y2; y++) {
#ifndef LUMILANG_LVGL_MOCK
        if (plain) rast_row_at(t, y);
#endif
        if (y >= change) change = rast_whole_active(e, live, y, active, &active_count);
        uint8_t m = rast_whole_row(e, active, active_count, c);
        int32_t wind = 0;
        for (uint8_t i = 0; i + 1 < m; i++) {
            wind += c[i].d;
            if (!wind) continue;
#ifndef LUMILANG_LVGL_MOCK
            if (t->cheap && t->row565) {
                rast_span_cheap(t, c[i].x, c[i + 1].x, c[i].hard, c[i + 1].hard);
                continue;
            }
#endif
            /* pixels whose centre px*256+128 is in [c[i].x, c[i+1].x) */
            int32_t a = LV_MAX((c[i].x + RAST_PX / 2 - 1) >> RAST_FX, t->clip.x1);   /* the first centre at or past x */
            int32_t b = LV_MIN((c[i + 1].x + RAST_PX / 2 - 1) >> RAST_FX, t->clip.x2 + 1);
            rast_span(t, a, y, b - a, LV_OPA_COVER);
        }
    }
    t->row565 = NULL;
}

/* `pt`'s edges that cross rows [row, last], stood at row `row`, each with its kind and its run; how many (a level edge has none). */
/* @cost O(pts) per fill; pts <= 32 */
static uint16_t rast_edges(rast_row_t *r, rast_edge_t *e, const rast_pt_t *pt, uint16_t n, uint32_t snap, int8_t in, int32_t row,
                           int32_t last)
{
    uint16_t ne = 0;
    for (uint16_t i = 0; i < n; i++) {
        rast_pt_t a = pt[i], b = pt[(i + 1) % n];
        if ((LV_MAX(a.y, b.y) + RAST_PX - 1) >> RAST_FX <= row || LV_MIN(a.y, b.y) >> RAST_FX > last) continue;   /* no row of the clip */
        if (rast_edge_init(&e[ne], a, b, row)) {
            e[ne].kind = i < 32 && (snap >> i) & 1u ? RAST_SNAP : r->coarse ? RAST_COARSE : RAST_SOFT;
            e[ne].run = r->runs ? r->run[e[ne].d != in] : NULL;
            ne++;
        }
    }
    return ne;
}

/* rast_fill()'s coverage path: its edges (1.7 KB on an esp32s3) in a frame of their own, so the whole-pixel path does not
 * carry them under rast_fill_whole()'s: together they were 3.4 KB of the LVGL task's 12 KB below a 3D scene's draw. Past
 * RAST_MAX_POINTS (a round shape's outline) they go in scratch beside the row's. */
/* @cost O(rows x (pts + w)) per draw; as rast_rows */
static __attribute__((noinline)) bool rast_fill_soft(rast_target_t *t, const lv_area_t *box, const rast_pt_t *pt, uint16_t n,
                                                     uint32_t snap)
{
    rast_row_t r = { .lo = t->clip.x1, .hi = t->clip.x2, .cells = t->clip.x2 - t->clip.x1 + 1, .runs = rast_convex(pt, n),
                     .coarse = s_rast_coarse };
    if (!rast_scratch(r.hi - r.lo + 1)) return false;
    r.acc = s_rast_acc;
    r.open = r.runs && t->clip.x1 == box->x1 && t->clip.x2 == box->x2;
    rast_edge_t own[RAST_MAX_POINTS], *e = own;
    if (n > RAST_MAX_POINTS) {
        if (!scratch_room((void **) &s_outline_edges, &s_outline_edges_cap, n, sizeof *e)) return false;
        e = s_outline_edges;
    }
    int8_t in = rast_inside_sign(pt, n);
    uint16_t ne = rast_edges(&r, e, pt, n, snap, in, t->clip.y1, t->clip.y2);
    rast_rows(&r, t, e, ne, in);
    return true;
}

/* `pt` (1/256 px) filled in `color`, under `mask` if not NULL; `snap` marks edges a later polygon shares. False: not
 * drawn, out of memory, or past RAST_MAX_POINTS on a whole-pixel panel, whose pass holds no more. */
/* @cost O(rows x (pts + w)) per draw; rows <= 40 per band, pts <= 32 (a round shape's 530), w <= 800; bounded: an edge row writes only the cells that edge crosses */
static bool rast_fill(lv_layer_t *layer, const rast_pt_t *pt, uint16_t n, lv_color_t color, lv_opa_t opa, uint32_t snap,
                      rast_clip_t *mask)
{
    if (n < 3) return true;
    rast_pt_t lo = pt[0], hi = pt[0];
    for (uint16_t i = 1; i < n; i++) {
        lo.x = LV_MIN(lo.x, pt[i].x); lo.y = LV_MIN(lo.y, pt[i].y);
        hi.x = LV_MAX(hi.x, pt[i].x); hi.y = LV_MAX(hi.y, pt[i].y);
    }
    /* the columns its cells reach, the right edge's closing cell included; rows [floor, ceil) */
    lv_area_t box = { lo.x >> RAST_FX, lo.y >> RAST_FX, (hi.x + RAST_PX - 1) >> RAST_FX, ((hi.y + RAST_PX - 1) >> RAST_FX) - 1 };
    rast_target_t t;
    struct rast_pend pend = { 0 };
    if (box.y2 < box.y1 || !rast_target(layer, &box, color, opa, mask, &t)) return true;   /* nothing of it in this pass */
    if (t.whole && n > RAST_MAX_POINTS) return false;
    t.pend = &pend;
    if (t.whole) rast_fill_whole(&t, pt, (uint8_t) n, snap);
    else if (!rast_fill_soft(&t, &box, pt, n, snap)) return false;
    if (!t.bpp) rast_pend_flush(&t);
    return true;
}

#ifndef LUMILANG_LVGL_MOCK   /* lvmock records a stroke as LVGL's line: line_seg() */
/* cos and sin of k*pi/(K+1), k = 1..K: a round cap's points from one side of the stroke round to the other. */
static const float RAST_CAP[7][7][2] = {
    {{0.000000f, 1.000000f}},
    {{0.500000f, 0.866025f}, {-0.500000f, 0.866025f}},
    {{0.707107f, 0.707107f}, {0.000000f, 1.000000f}, {-0.707107f, 0.707107f}},
    {{0.809017f, 0.587785f}, {0.309017f, 0.951057f}, {-0.309017f, 0.951057f}, {-0.809017f, 0.587785f}},
    {{0.866025f, 0.500000f}, {0.500000f, 0.866025f}, {0.000000f, 1.000000f}, {-0.500000f, 0.866025f}, {-0.866025f, 0.500000f}},
    {{0.900969f, 0.433884f}, {0.623490f, 0.781831f}, {0.222521f, 0.974928f}, {-0.222521f, 0.974928f}, {-0.623490f, 0.781831f},
     {-0.900969f, 0.433884f}},
    {{0.923880f, 0.382683f}, {0.707107f, 0.707107f}, {0.382683f, 0.923880f}, {0.000000f, 1.000000f}, {-0.382683f, 0.923880f},
     {-0.707107f, 0.707107f}, {-0.923880f, 0.382683f}},
};

static inline rast_pt_t rast_fx(float x, float y)
{
    return (rast_pt_t) { (int32_t) lroundf(x * RAST_PX), (int32_t) lroundf(y * RAST_PX) };
}

/* rast_fx() of a point built in y pixels, x scaled back by `aspect` (s_pixel_aspect); square takes rast_fx() as it was. */
static inline rast_pt_t fixed_on_axes(float x, float y, float aspect)
{
    return aspect == 1.0f ? rast_fx(x, y) : rast_fx(x * aspect, y);
}

/* The points a round cap of `radius` px takes between its two sides (RAST_CAP's row). */
static inline int cap_point_count(float radius)
{
    return radius < 1.0f ? 1 : radius < 2.0f ? 2 : radius < 4.0f ? 3 : radius < 8.0f ? 5 : 7;
}

/* A segment `width` px wide from a to b, round-capped or cut square at its ends, as one outline
 * through rast_fill(): the same coverage wherever a band or clip edge falls (#1685). Where pixels are not square the
 * outline is built in millimetres, its offset and caps included (HW-95). False: not drawn. @req UI-93 */
/* @cost O(rows x (pts + w)) per segment; rows <= 40 per band, pts <= 18, w <= 800 px */
static bool rast_stroke(lv_layer_t *layer, lv_point_precise_t a, lv_point_precise_t b, int32_t width, lv_color_t color,
                        lv_opa_t opa, bool round, rast_clip_t *mask)
{
    float aspect = s_pixel_aspect, grow = aspect == 1.0f ? 1.0f : (float) (LV_MAX(s_dpi_x, s_dpi_y) / s_dpi_mean);
    int32_t m = (int32_t) ((float) width * grow) / 2 + 2;   /* past a and b its outline reaches half the width, the half-pixel offset and a ceil */
    lv_area_t reach = { LV_MIN(a.x, b.x) - m, LV_MIN(a.y, b.y) - m, LV_MAX(a.x, b.x) + m, LV_MAX(a.y, b.y) + m };
    if (width <= 0 || !line_area_clip(&reach, &layer->_clip_area)) return true;   /* this band: no outline to build */
    float dx = (float) (b.x - a.x), dy = (float) (b.y - a.y), r = (float) width * 0.5f;
    float o = width & 1 ? 0.5f : 0.0f;   /* as lv_draw_line(): an odd width centres on the pixel, an even one between two */
    float ax = (float) a.x + o, ay = (float) a.y + o, bx = (float) b.x + o, by = (float) b.y + o;
    if (aspect != 1.0f) {   /* into y pixels, where a millimetre is as wide as it is tall */
        dx /= aspect;
        ax /= aspect;
        bx /= aspect;
        r *= (float) (s_dpi_y / s_dpi_mean);
    }
    float len = sqrtf(dx * dx + dy * dy);
    if (!round && len == 0.0f) return true;
    float tx = len > 0.0f ? dx / len : 1.0f, ty = len > 0.0f ? dy / len : 0.0f, nx = -ty * r, ny = tx * r;
    int k = round ? cap_point_count(r) : 0;
    rast_pt_t p[4 + 2 * 7];
    uint8_t n = 0;
    p[n++] = fixed_on_axes(ax + nx, ay + ny, aspect);
    for (int i = 0; i < k; i++) {
        float c = RAST_CAP[k - 1][i][0], s = RAST_CAP[k - 1][i][1] * r;
        p[n++] = fixed_on_axes(ax + c * nx - s * tx, ay + c * ny - s * ty, aspect);
    }
    p[n++] = fixed_on_axes(ax - nx, ay - ny, aspect);
    p[n++] = fixed_on_axes(bx - nx, by - ny, aspect);
    for (int i = 0; i < k; i++) {
        float c = RAST_CAP[k - 1][i][0], s = RAST_CAP[k - 1][i][1] * r;
        p[n++] = fixed_on_axes(bx - c * nx + s * tx, by - c * ny + s * ty, aspect);
    }
    p[n++] = fixed_on_axes(bx + nx, by + ny, aspect);
    return rast_fill(layer, p, n, color, opa, 0, mask);
}

/* ------------------------------------------------- round shapes, pixels not square --- */

/* Where pixels are not square a millimetre circle is an ellipse in pixels, which LVGL's one-radius arc and corner cannot
 * draw: these build it as one outline for rast_fill(), so no edge between parts of it shows. @req HW-95 @req UI-93 */
#define ELLIPSE_CHORD_DEPTH 0.2f           /* px a chord may fall inside its ellipse */
#define ELLIPSE_CHAIN_SEGMENTS 256     /* a chain's ceiling: a 600 px radius takes about 120 */

/* Up to four elliptical arcs of one pair of radii in turn, each `steps` segments on from where the last ended, with an
 * inner chain of radii of its own about centres of its own: an ellipse's arc, or a box's four corners. */
typedef struct {
    float outer_x[4], outer_y[4], inner_x[4], inner_y[4];   /* each arc's outer and inner centre */
    float radius_x, radius_y, inner_radius_x, inner_radius_y;
    float cosine, sine, cosine_step, sine_step;
    uint16_t steps, step;
    uint8_t arc;
} ellipse_chains_t;

typedef struct { float x, y; } float_point_t;

/* Degrees an arc of `radius` px may turn per segment for its chord to stay within ELLIPSE_CHORD_DEPTH of it. */
static float ellipse_step_degrees(float radius)
{
    return radius > ELLIPSE_CHORD_DEPTH ? sqrtf(8.0f * ELLIPSE_CHORD_DEPTH / radius) * (180.0f / 3.14159265f) : 90.0f;
}

/* The chains' next point, outer and inner; the angle steps on, or at an arc's end the next arc starts there. */
static void ellipse_chains_next(ellipse_chains_t *chains, float_point_t *outer, float_point_t *inner)
{
    uint8_t arc = chains->arc;
    *outer = (float_point_t) { chains->outer_x[arc] + chains->radius_x * chains->cosine,
                               chains->outer_y[arc] + chains->radius_y * chains->sine };
    *inner = (float_point_t) { chains->inner_x[arc] + chains->inner_radius_x * chains->cosine,
                               chains->inner_y[arc] + chains->inner_radius_y * chains->sine };
    if (chains->step == chains->steps) {
        chains->step = 0;
        chains->arc++;
        return;
    }
    float cosine = chains->cosine;
    chains->cosine = cosine * chains->cosine_step - chains->sine * chains->sine_step;
    chains->sine = chains->sine * chains->cosine_step + cosine * chains->sine_step;
    chains->step++;
}

/* A round end's `count` points between `from` and `to`, half a millimetre circle bulging the way the sweep runs on
 * from `from` (cap_point_count()'s row of RAST_CAP). */
/* @cost O(count) per cap; count <= 7 */
static void ellipse_cap(rast_pt_t *out, int count, float_point_t from, float_point_t to)
{
    float aspect = s_pixel_aspect;
    float_point_t mid = { (from.x + to.x) / 2, (from.y + to.y) / 2 };
    float half_x = from.x - mid.x, half_y = from.y - mid.y;
    float turn_x = -half_y * aspect, turn_y = half_x / aspect;   /* the chord turned a quarter in millimetres */
    for (int point = 0; point < count; point++) {
        float cosine = RAST_CAP[count - 1][point][0], sine = RAST_CAP[count - 1][point][1];
        out[point] = rast_fx(mid.x + cosine * half_x + sine * turn_x, mid.y + cosine * half_y + sine * turn_y);
    }
}

/* `chains`' `count` outer points as one outline in s_outline_points, filled: with `hole` its inner chain back, a ring
 * closed by a bridge whose two edges cancel, else an arc's round caps between the chains when `capped`; without, a
 * fill or a fan about `centre`. False: not drawn (rast_fill()). */
/* @cost O(rows x (pts + w)) per draw; pts <= 530, as rast_fill */
static bool ellipse_outline_fill(lv_layer_t *layer, ellipse_chains_t *chains, uint16_t count, bool closed, bool hole,
                                 bool capped, float_point_t centre, lv_color_t color, lv_opa_t opacity)
{
    uint16_t chain = (uint16_t) (closed && hole ? count + 1 : count);
    int cap = capped ? cap_point_count(LV_MAX(chains->radius_x - chains->inner_radius_x,
                                              chains->radius_y - chains->inner_radius_y) / 2) : 0;
    uint16_t total = (uint16_t) (hole ? 2 * chain + 2 * cap : closed ? chain : chain + 1);
    if (!scratch_room((void **) &s_outline_points, &s_outline_points_cap, total, sizeof *s_outline_points)) return false;
    rast_pt_t *outline = s_outline_points;
    float_point_t first_outer = { 0 }, first_inner = { 0 }, outer = { 0 }, inner = { 0 };
    for (uint16_t point = 0; point < chain; point++) {
        if (point < count) ellipse_chains_next(chains, &outer, &inner);
        else outer = first_outer, inner = first_inner;   /* the ring round again to its first point */
        if (!point) first_outer = outer, first_inner = inner;
        outline[point] = rast_fx(outer.x, outer.y);
        if (hole) outline[chain + cap + (chain - 1 - point)] = rast_fx(inner.x, inner.y);
    }
    if (cap) {
        ellipse_cap(&outline[chain], cap, outer, inner);
        ellipse_cap(&outline[total - cap], cap, first_inner, first_outer);
    }
    if (!hole && !closed) outline[chain] = rast_fx(centre.x, centre.y);
    return rast_fill(layer, outline, total, color, opacity, 0, NULL);
}

/* The ellipse `radius` about `centre`, `width` in from it on each axis, `start` to `start + sweep` degrees clockwise
 * (360 the ring), round-capped or cut: a millimetre circle's arc where pixels are not square. False: not drawn. */
/* @cost O(rows x (pts + w)) per draw; as ellipse_outline_fill */
static bool ellipse_arc_fill(lv_layer_t *layer, float_point_t centre, float_point_t radius, float_point_t width, float start,
                             float sweep, bool round, lv_color_t color, lv_opa_t opacity)
{
    bool full = sweep >= 360.0f;
    uint16_t segments = (uint16_t) LV_CLAMP(1.0f, ceilf(sweep / ellipse_step_degrees(LV_MAX(radius.x, radius.y))),
                                            (float) ELLIPSE_CHAIN_SEGMENTS);
    float step = sweep / segments;
    ellipse_chains_t chains = { .outer_x = { centre.x }, .outer_y = { centre.y }, .inner_x = { centre.x },
                                .inner_y = { centre.y }, .radius_x = radius.x, .radius_y = radius.y,
                                .inner_radius_x = LV_MAX(radius.x - width.x, 0.0f),
                                .inner_radius_y = LV_MAX(radius.y - width.y, 0.0f), .cosine = fx_sin_f(start + 90.0f),
                                .sine = fx_sin_f(start), .cosine_step = fx_sin_f(step + 90.0f), .sine_step = fx_sin_f(step),
                                .steps = segments };
    bool hole = chains.inner_radius_x > 0.0f && chains.inner_radius_y > 0.0f;
    return ellipse_outline_fill(layer, &chains, full ? segments : (uint16_t) (segments + 1), full, hole,
                                round && !full && hole, centre, color, opacity);
}

/* Whether a corner of `radius` px, drawn with one radius, would miss its millimetre ellipse by a pixel or more. */
static inline bool corner_too_wide(int32_t radius)
{
    float off = s_pixel_aspect > 1.0f ? s_pixel_aspect - 1.0f : 1.0f - s_pixel_aspect;
    return (float) radius * off >= 1.0f;
}

/* `area` with corners of `radius` px (on the mean) as millimetre ellipses: filled, or with `border` > 0 the band that
 * wide along its edge. False: not drawn. */
/* @cost O(rows x (pts + w)) per draw; pts <= 130, as ellipse_outline_fill */
static bool ellipse_box_fill(lv_layer_t *layer, const lv_area_t *area, int32_t radius, int32_t border, lv_color_t color,
                             lv_opa_t opacity)
{
    float left = (float) area->x1, top = (float) area->y1, right = (float) area->x2 + 1, bottom = (float) area->y2 + 1;
    float per_x = (float) (s_dpi_x / s_dpi_mean), per_y = (float) (s_dpi_y / s_dpi_mean);   /* a mean pixel on each axis */
    float radius_x = (float) radius * per_x, radius_y = (float) radius * per_y;
    float fit = LV_MIN(1.0f, LV_MIN((right - left) / 2 / radius_x, (bottom - top) / 2 / radius_y));
    radius_x *= fit;
    radius_y *= fit;
    float border_x = (float) border * per_x, border_y = (float) border * per_y;
    float inner_x = LV_MAX(radius_x - border_x, 0.0f), inner_y = LV_MAX(radius_y - border_y, 0.0f);
    uint16_t steps = (uint16_t) LV_CLAMP(1.0f, ceilf(90.0f / ellipse_step_degrees(LV_MAX(radius_x, radius_y))), 15.0f);
    ellipse_chains_t chains = {
        .outer_x = { left + radius_x, right - radius_x, right - radius_x, left + radius_x },
        .outer_y = { top + radius_y, top + radius_y, bottom - radius_y, bottom - radius_y },
        .inner_x = { left + border_x + inner_x, right - border_x - inner_x, right - border_x - inner_x, left + border_x + inner_x },
        .inner_y = { top + border_y + inner_y, top + border_y + inner_y, bottom - border_y - inner_y, bottom - border_y - inner_y },
        .radius_x = radius_x, .radius_y = radius_y, .inner_radius_x = inner_x, .inner_radius_y = inner_y, .cosine = -1.0f,
        .sine = 0.0f, .cosine_step = fx_sin_f(90.0f / steps + 90.0f), .sine_step = fx_sin_f(90.0f / steps), .steps = steps };
    bool hole = border > 0 && 2 * border_x < right - left && 2 * border_y < bottom - top;
    return ellipse_outline_fill(layer, &chains, (uint16_t) (4 * (steps + 1)), true, hole, false, (float_point_t) { 0, 0 },
                                color, opacity);
}
#endif
