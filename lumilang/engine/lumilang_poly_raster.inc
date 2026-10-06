/* A closed polygon's pixels in one pass: each pixel's exact covered area, blended straight into the layer's buffer.
 * A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_poly_raster.inc is a part of lumilang.c, not a unit of its own"
#endif

/* Signed-area accumulation, as font rasterisers do: an edge leaves in each cell of a row the share of that row's
 * height it covers there, and a running sum along the row is each pixel's coverage. Vertices are whole pixels
 * (lv_value_precise_t is int32 here), so an edge crossing a row spans all of it. @req UI-93 */
#define RAST_FX 8                       /* x in 1/256 px */
#define RAST_PX (1 << RAST_FX)
#define RAST_ONE (RAST_PX * RAST_PX)    /* a whole pixel's area */
#define RAST_TOUCH 48                   /* cells a row notes; past that it is read cell by cell */

typedef struct {
    int32_t x, q, r, err, dy;   /* x at the current row's top, 1/256 px; floor step q, remainder r over dy */
    int32_t y0, y1;             /* rows [y0, y1) */
    int8_t d;                   /* +1 down, -1 up */
    bool snap;                  /* drawn hard and outward: a later polygon shares it and blends over it */
} rast_edge_t;

typedef struct {
    int32_t *acc;     /* acc[0]: everything left of `lo`; acc[1 + x - lo]: pixel x */
    int32_t lo, hi;   /* the clip's columns */
    int32_t t0, t1;   /* the cells this row touched */
    uint8_t nt;       /* how many in `tj`, RAST_TOUCH + 1 once it overflowed: then every cell in [t0, t1] is read */
    int32_t tj[RAST_TOUCH];
} rast_row_t;

#ifndef LUMILANG_LVGL_MOCK
static int32_t *s_rast_acc;
static int32_t s_rast_cap;

static inline __attribute__((always_inline)) void rast_put(rast_row_t *r, int32_t x, int32_t v)
{
    if (x > r->hi) return;
    int32_t j = x < r->lo ? 0 : x - r->lo + 1;
    if (!r->acc[j] && r->nt <= RAST_TOUCH) {
        if (r->nt < RAST_TOUCH) r->tj[r->nt] = j;
        r->nt++;
    }
    r->acc[j] += v;
    r->t0 = LV_MIN(r->t0, j);
    r->t1 = LV_MAX(r->t1, j);
}

/* `v` in each of cells [a, b): left of the clip summed into its carry, right of it dropped. */
static void rast_put_run(rast_row_t *r, int32_t a, int32_t b, int32_t v)
{
    if (a < r->lo) {
        int32_t k = LV_MIN(b, r->lo) - a;
        rast_put(r, a, v * k);
        a += k;
    }
    for (b = LV_MIN(b, r->hi + 1); a < b; a++) rast_put(r, a, v);
}

/* One edge's share of one row, from `xt` (top) to `xb` (bottom), direction `d`. */
static void rast_edge_row(rast_row_t *r, int32_t xt, int32_t xb, int32_t d)
{
    int32_t x0 = LV_MIN(xt, xb), x1 = LV_MAX(xt, xb);
    int32_t c0 = x0 >> RAST_FX, c1 = (x1 + RAST_PX - 1) >> RAST_FX;   /* floor, ceil */
    if (c1 <= c0 + 1) {
        int32_t xmf = ((xt + xb) >> 1) - (c0 << RAST_FX);
        rast_put(r, c0, d * ((RAST_PX - xmf) << RAST_FX));
        rast_put(r, c0 + 1, d * (xmf << RAST_FX));
        return;
    }
    int32_t w = x1 - x0, x0f = x0 - (c0 << RAST_FX), x1f = x1 - ((c1 - 1) << RAST_FX);
    /* in RAST_ONE units: a0 = (1 - x0f)^2 / 2w and am = x1f^2 / 2w, the corners; s a whole cell's share */
    int32_t a0 = (RAST_ONE / 2 / RAST_PX) * (RAST_PX - x0f) * (RAST_PX - x0f) / w;
    int32_t am = (RAST_ONE / 2 / RAST_PX) * x1f * x1f / w;
    rast_put(r, c0, d * a0);
    if (c1 == c0 + 2) {
        rast_put(r, c0 + 1, d * (RAST_ONE - a0 - am));
    } else {
        int32_t s = RAST_ONE * RAST_PX / w;
        int32_t a1 = RAST_ONE * (RAST_PX * 3 / 2 - x0f) / w;
        rast_put(r, c0 + 1, d * (a1 - a0));
        rast_put_run(r, c0 + 2, c1 - 1, d * s);
        rast_put(r, c1 - 1, d * (RAST_ONE - (a1 + (c1 - c0 - 3) * s) - am));
    }
    rast_put(r, c1, d * am);
}

/* Floor division by a positive `d`. */
static inline int64_t rast_floordiv(int64_t n, int64_t d)
{
    return n >= 0 ? n / d : -((-n + d - 1) / d);
}

/* p to q as an edge, ordered top to bottom so two polygons sharing it step it alike, stood at row `y`. */
static bool rast_edge_init(rast_edge_t *e, lv_point_precise_t p, lv_point_precise_t q, int32_t y)
{
    e->d = 1;
    if (p.y > q.y) {
        lv_point_precise_t t = p; p = q; q = t;
        e->d = -1;
    }
    e->y0 = (int32_t) p.y;
    e->y1 = (int32_t) q.y;
    if (e->y0 == e->y1) return false;
    e->dy = e->y1 - e->y0;
    int32_t dx = (int32_t) (q.x - p.x) * RAST_PX;
    e->q = (int32_t) rast_floordiv(dx, e->dy);
    e->r = dx - e->q * e->dy;
    int32_t k = LV_MAX(y - e->y0, 0);
    int64_t n = (int64_t) dx * k;
    e->x = (int32_t) ((int64_t) p.x * RAST_PX + rast_floordiv(n, e->dy));
    e->err = (int32_t) (n - rast_floordiv(n, e->dy) * e->dy);
    e->snap = false;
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
    int32_t bpp;
} rast_target_t;

/* RGB565 mixing as LVGL's own blend does it (lv_draw_sw_blend_to_rgb565.c). */
static inline uint16_t rast_mix565(uint16_t fg, uint16_t bg, lv_opa_t a)
{
    if (fg == bg) return fg;
    uint32_t m = ((uint32_t) a + 4) >> 3;
    uint32_t b = (bg | ((uint32_t) bg << 16)) & 0x7E0F81FU, f = (fg | ((uint32_t) fg << 16)) & 0x7E0F81FU;
    uint32_t res = ((((f - b) * m) >> 5) + b) & 0x7E0F81FU;
    return (uint16_t) ((res >> 16) | res);
}

static void rast_span_565(uint8_t *row, int32_t n, uint16_t c, lv_opa_t a, bool swap)
{
    uint16_t *p = (uint16_t *) row;
    if (a >= LV_OPA_MAX) {
        uint16_t cs = swap ? (uint16_t) ((c >> 8) | (c << 8)) : c;
        for (int32_t i = 0; i < n; i++) p[i] = cs;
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

/* 3 or 4 bytes a pixel, B G R [A]; an alpha layer composites over what it holds. */
static void rast_span_888(uint8_t *p, int32_t n, lv_color_t c, lv_opa_t a, int32_t bpp, bool alpha)
{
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

/* Pixels [x, x+n) of row y at one coverage `a`: a fill where it is whole. */
static void rast_span(const rast_target_t *t, int32_t x, int32_t y, int32_t n, lv_opa_t a)
{
    if (t->opa < LV_OPA_MAX) a = LV_OPA_MIX2(a, t->opa);
    if (a <= LV_OPA_MIN || n <= 0) return;
    uint8_t *row = t->base + (size_t) (y - t->clip.y1) * t->stride + (size_t) (x - t->clip.x1) * t->bpp;
    if (t->bpp == 2) rast_span_565(row, n, t->c16, a, t->cf == LV_COLOR_FORMAT_RGB565_SWAPPED);
    else rast_span_888(row, n, t->color, a, t->bpp, t->cf == LV_COLOR_FORMAT_ARGB8888);
}

/* The layer's own buffer under `box`, if every task drawn before is: without an OS (LV_USE_OS 0) a task runs
 * as it is added, but one waiting on a layer could still land after these pixels. */
static bool rast_target(lv_layer_t *layer, const lv_area_t *box, lv_color_t color, rast_target_t *t)
{
#if LV_USE_OS
    return false;
#else
    t->clip = *box;
    if (!line_area_clip(&t->clip, &layer->_clip_area) || !line_area_clip(&t->clip, &layer->buf_area)) return false;
    for (lv_draw_task_t *k = layer->draw_task_head; k; k = k->next) {
        lv_area_t a = k->area;
        bool done = k->state == LV_DRAW_TASK_STATE_FINISHED || k->state == LV_DRAW_TASK_STATE_FAILED;
        if (!done && line_area_clip(&a, &t->clip)) return false;
    }
    if (!lv_draw_layer_alloc_buf(layer)) return false;
    t->cf = layer->draw_buf->header.cf;
    if (t->cf != LV_COLOR_FORMAT_RGB565 && t->cf != LV_COLOR_FORMAT_RGB565_SWAPPED && t->cf != LV_COLOR_FORMAT_RGB888
        && t->cf != LV_COLOR_FORMAT_XRGB8888 && t->cf != LV_COLOR_FORMAT_ARGB8888) return false;
    t->stride = (int32_t) layer->draw_buf->header.stride;
    t->base = lv_draw_layer_go_to_xy(layer, t->clip.x1 - layer->buf_area.x1, t->clip.y1 - layer->buf_area.y1);
    t->color = color;
    t->c16 = lv_color_to_u16(color);
    t->bpp = lv_color_format_get_size(t->cf);
    return t->base != NULL;
#endif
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

/* The row scratch goes after each widget's draw: a band's polygons share it, the screen's idle time holds none. */
static void rast_release(void)
{
    free(s_rast_acc);
    s_rast_acc = NULL;
    s_rast_cap = 0;
}

/* Whether a polygon's inside sums negative: entering edges carry the inside's sign. */
static int8_t rast_inside_sign(const lv_point_precise_t *pt, uint8_t n)
{
    int64_t a2 = 0;
    for (uint8_t i = 0; i < n; i++) {
        const lv_point_precise_t *p = &pt[i], *q = &pt[(i + 1) % n];
        a2 += (int64_t) p->x * q->y - (int64_t) q->x * p->y;
    }
    return a2 > 0 ? -1 : 1;
}

static inline lv_opa_t rast_opa(int32_t sum)
{
    int32_t v = sum < 0 ? -sum : sum;
    return v >= RAST_ONE ? LV_OPA_COVER : (lv_opa_t) ((v * 255 + RAST_ONE / 2) >> (2 * RAST_FX));
}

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

/* `pt` filled in `color`; `snap` marks edges a later polygon shares. False draws nothing: the caller falls back. */
static bool rast_polygon(lv_layer_t *layer, const lv_point_precise_t *pt, uint8_t n, lv_color_t color, lv_opa_t opa,
                         uint32_t snap)
{
    lv_area_t box;
    line_pts_bounds(pt, n, &box);
    box.x2 += 1;   /* the right edge's partial pixel */
    box.y2 -= 1;   /* rows [y1, y2) */
    lv_area_t on = box;
    if (box.y2 < box.y1 || !line_area_clip(&on, &layer->_clip_area)) return true;   /* nothing of it in this pass */
    rast_target_t t;
    if (!rast_target(layer, &box, color, &t)) return false;
    t.opa = opa;
    rast_row_t r = { .lo = t.clip.x1, .hi = t.clip.x2 };
    if (!rast_scratch(r.hi - r.lo + 1)) return false;
    r.acc = s_rast_acc;
    rast_edge_t e[LUMILANG_LINE_MAX_POINTS];
    uint8_t ne = 0;
    int8_t in = rast_inside_sign(pt, n);
    for (uint8_t i = 0; i < n; i++)
        if (rast_edge_init(&e[ne], pt[i], pt[(i + 1) % n], t.clip.y1)) e[ne++].snap = (snap >> i) & 1u;
    for (int32_t y = t.clip.y1; y <= t.clip.y2; y++) {
        r.t0 = INT32_MAX;
        r.t1 = -1;
        r.nt = 0;
        for (uint8_t i = 0; i < ne; i++) {
            rast_edge_t *k = &e[i];
            if (y < k->y0 || y >= k->y1) continue;
            int32_t xt = k->x, xb = rast_edge_step(k);
            if (!k->snap) rast_edge_row(&r, xt, xb, k->d);
            else if (k->d == in) rast_put(&r, LV_MIN(xt, xb) >> RAST_FX, k->d * RAST_ONE);
            else rast_put(&r, (LV_MAX(xt, xb) + RAST_PX - 1) >> RAST_FX, k->d * RAST_ONE);
        }
        if (r.t1 >= 0) rast_flush_row(&r, &t, y);
    }
    return true;
}
#else
/* lvmock has no layer buffer: every polygon takes UI-50's row fill there. */
static bool rast_polygon(lv_layer_t *layer, const lv_point_precise_t *pt, uint8_t n, lv_color_t color, lv_opa_t opa,
                         uint32_t snap)
{
    (void) layer; (void) pt; (void) n; (void) color; (void) opa; (void) snap;
    return false;
}

static void rast_release(void) {}
#endif
