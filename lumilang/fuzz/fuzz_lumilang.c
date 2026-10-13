/* @req DEV-21
 * @req DEV-23
 *
 * libFuzzer targets: the real lumilang.c on the real host LVGL at 480x480 under ASan+UBSan, one per
 * -DFUZZ_TARGET_<NAME> (fuzz_lumilang.py). doc: a document. state: a document, then NUL-separated patches.
 * image: byte 0 route (bit 0 inline, else lumilang_image_put()), fit (bits 1-2), second box (bit 3); bytes 1-2
 * the box; then an LVGL binary image. scene3d: a document and one drag. expr: an expression.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "images/icons_compiled.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "lumilang.h"
#include "lumilang_assets.h"
#include "lumilang_debug.h"
#include "lumilang_expr.h"
#include "lumilang_icons.h"

void host_clock_set_us(int64_t us);

#define W 480
#define H 480
#define DPI 160   /* the 4848S040: 480 px across a 76 mm square */

static int64_t s_ms;
static lv_display_t *s_disp;
static lv_indev_t *s_ptr;
static lv_point_t s_at;
static bool s_down;
static uint8_t *s_buf;

static uint32_t tick_cb(void) { return (uint32_t) s_ms; }
static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    (void) a;
    (void) px;
    lv_display_flush_ready(d);
}

static void frames(int n)
{
    for (int i = 0; i < n; i++) {
        s_ms += 16;
        host_clock_set_us(s_ms * 1000);
        lv_timer_handler();
    }
}

static void ptr_read(lv_indev_t *indev, lv_indev_data_t *d)
{
    (void) indev;
    d->point = s_at;
    d->state = s_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void setup(void)
{
    static bool done;
    if (done) return;
    done = true;
    unsetenv("LUMILANG_THEME");
    unsetenv("LUMILANG_THEME_SEED");
    unsetenv("LUMILANG_THEME_DISPLAY");
    unsetenv("LUMILANG_THEME_PALETTE");
    lv_init();
    lv_tick_set_cb(tick_cb);
    /* Partial, two 40-line bands: the board's own buffers (panel_display.c DRAW_BUFFER_LINES). */
    size_t band = (size_t) W * 40 * 2;
    s_buf = malloc(band * 2);
    s_disp = lv_display_create(W, H);
    lv_display_set_flush_cb(s_disp, flush_cb);
    lv_display_set_buffers(s_disp, s_buf, s_buf + band, (uint32_t) band, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_default(s_disp);
    s_ptr = lv_indev_create();
    lv_indev_set_type(s_ptr, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(s_ptr, ptr_read);
    lv_indev_set_mode(s_ptr, LV_INDEV_MODE_EVENT);
    lv_indev_set_display(s_ptr, s_disp);
    lumilang_icons_set(&icons_compiled);
    lumilang_set_dpi(DPI);
    lumilang_set_shape("rect");
    lumilang_set_scale(1.0f);
    lumilang_set_seed(1);
    if (!getenv("FUZZ_LUMILANG_LOG")) esp_log_level_set("*", ESP_LOG_NONE);   /* FUZZ_LUMILANG_LOG=1: the engine's warnings, for a repro */
}

/* `data` as a NUL-terminated string the caller frees. */
static __attribute__((unused)) char *cstr(const uint8_t *data, size_t n)
{
    char *s = malloc(n + 1);
    memcpy(s, data, n);
    s[n] = 0;
    return s;
}

static __attribute__((unused)) void render(const char *doc, const char *state)
{
    lumilang_report_t rep;
    if (lumilang_load(doc, state, &rep) != LUMILANG_OK) return;
    frames(3);
    lv_refr_now(s_disp);
}

static __attribute__((unused)) void drag(int x0, int y0, int dx, int dy, int steps)
{
    s_at = (lv_point_t) { x0, y0 };
    s_down = true;
    lv_indev_read(s_ptr);
    for (int i = 1; i <= steps; i++) {
        s_at = (lv_point_t) { x0 + dx * i / steps, y0 + dy * i / steps };
        lv_indev_read(s_ptr);
        frames(1);
    }
    s_down = false;
    lv_indev_read(s_ptr);
    frames(1);
    lv_refr_now(s_disp);
}

#if defined(FUZZ_TARGET_DOC)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    char *doc = cstr(data, n);
    render(doc, NULL);
    free(doc);
    return 0;
}

#elif defined(FUZZ_TARGET_STATE)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    char *all = cstr(data, n);
    char *end = all + n, *doc = all, *p = all + strlen(all) + 1;
    lumilang_report_t rep;
    if (lumilang_load(doc, NULL, &rep) == LUMILANG_OK) {
        frames(1);
        for (int k = 0; p < end && k < 64; k++) {
            if (k & 1) {
                lumilang_values_set_json(p);
                lumilang_values_apply();
            } else {
                lumilang_patch(p, &rep);
            }
            frames(1);
            p += strlen(p) + 1;
        }
        lv_refr_now(s_disp);
    }
    free(all);
    return 0;
}

#elif defined(FUZZ_TARGET_IMAGE)
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static size_t b64(const uint8_t *in, size_t n, char *out)
{
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t) in[i] << 16 | (i + 1 < n ? (uint32_t) in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = B64[v >> 18 & 63];
        out[o++] = B64[v >> 12 & 63];
        out[o++] = i + 1 < n ? B64[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? B64[v & 63] : '=';
    }
    out[o] = 0;
    return o;
}

static const char *const FIT[] = { "contain", "cover", "fill", "none" };

static char *image_doc(const char *src_json, unsigned w, unsigned h, int fit)
{
    char size[64] = "";
    if (w) snprintf(size, sizeof size, ",\"width\":%u", w * 2);
    if (h) snprintf(size + strlen(size), sizeof size - strlen(size), ",\"height\":%u", h * 2);
    size_t cap = strlen(src_json) + 256;
    char *doc = malloc(cap);
    snprintf(doc, cap,
             "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"width\":\"fill\",\"height\":\"fill\",\"children\":["
             "{\"type\":\"image\",\"id\":\"pic\",\"alt\":\"x\",\"fit\":\"%s\",\"src\":%s%s}]}}",
             FIT[fit], src_json, size);
    return doc;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    if (n < 3) return 0;
    uint8_t flags = data[0];
    unsigned w = data[1], h = data[2];
    const uint8_t *img = data + 3;
    size_t len = n - 3;
    int fit = flags >> 1 & 3;
    char *src;
    if (flags & 1) {
        src = malloc(len * 4 / 3 + 32);
        strcpy(src, "{\"data\":\"");
        size_t o = strlen(src) + b64(img, len, src + strlen(src));
        strcpy(src + o, "\"}");
    } else {
        src = strdup("\"http://fuzz.invalid/a.bin\"");
    }
    char *doc = image_doc(src, w, h, fit);
    lumilang_report_t rep;
    if (lumilang_load(doc, NULL, &rep) == LUMILANG_OK) {
        lumilang_image_want_t want;
        if (!(flags & 1) && lumilang_image_want(0, &want)) {
            void *buf = lumilang_image_begin(len);
            if (buf) {
                memcpy(buf, img, len);
                lumilang_image_put(want.slot, buf, len);
            }
        }
        frames(2);
        lv_refr_now(s_disp);
    }
    if (flags & 8) {   /* the same picture in another box: the scaled copy dropped and made again */
        free(doc);
        doc = image_doc(src, h, w, (fit + 1) & 3);
        render(doc, NULL);
    }
    free(src);
    free(doc);
    return 0;
}

#elif defined(FUZZ_TARGET_SCENE3D)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    char *doc = cstr(data, n);
    lumilang_report_t rep;
    if (lumilang_load(doc, NULL, &rep) == LUMILANG_OK) {
        frames(2);
        lv_refr_now(s_disp);
        drag(W / 2, H / 2, 120, 30, 4);
    }
    free(doc);
    return 0;
}

#elif defined(FUZZ_TARGET_EXPR)
static double lookup(void *user, const char *name, unsigned len, bool *found)
{
    (void) user;
    *found = len != 1;   /* one-letter names absent, the rest present */
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < len; i++) h = (h ^ (uint8_t) name[i]) * 16777619u;
    static const double V[] = { 0, 1, -1, 0.5, 1e30, -1e30, 360, 2147483647.0, -2147483648.0, 1e-30, 16777217.0 };
    return V[h % (sizeof V / sizeof V[0])];
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    char *src = cstr(data, n);
    lumiexpr_t e = { 0 };
    if (lumiexpr_compile(src, n, &e) == LUMIEXPR_OK) {
        static const int32_t I[][2] = { { 0, 1 }, { 3, 10 }, { -1, 0 }, { INT32_MAX, INT32_MAX }, { INT32_MIN, -1 } };
        static const uint32_t T[] = { 0, 1000, UINT32_MAX };
        for (size_t k = 0; k < sizeof I / sizeof I[0]; k++)
            for (size_t t = 0; t < sizeof T / sizeof T[0]; t++) {
                volatile double d = lumiexpr_eval(&e, I[k][0], I[k][1], T[t], lookup, NULL);
                volatile lumiexpr_num_t f = lumiexpr_eval_num(&e, I[k][0], I[k][1], T[t], lookup, NULL);
                (void) d;
                (void) f;
            }
        (void) lumiexpr_is_const(&e);
        unsigned len;
        for (unsigned k = 0; k < e.n_names; k++) (void) lumiexpr_name(&e, k, &len);   /* its contract: k < n_names */
    }
    lumiexpr_free(&e);
    lumiexpr_free(&e);   /* documented as safe on an already-freed lumiexpr_t */
    double v;
    (void) lumiexpr_constant(src, n, &v);
    free(src);
    return 0;
}

#else
#error "build with one -DFUZZ_TARGET_<DOC|STATE|IMAGE|SCENE3D|EXPR>"
#endif
