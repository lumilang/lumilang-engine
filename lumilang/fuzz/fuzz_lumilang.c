/* @req DEV-21
 * @req DEV-23
 *
 * libFuzzer targets: the real lumilang.c on the real host LVGL at 480x480 under ASan+UBSan, one per
 * -DFUZZ_TARGET_<NAME> (fuzz_lumilang.py). doc: a document. state: a document, then NUL-separated patches.
 * image: byte 0 route (bit 0 inline, else lumilang_image_put()), fit (bits 1-2), second box (bit 3); bytes 1-2
 * the box; then an LVGL binary image. scene3d: a document and one drag. expr: an expression.
 */
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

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
static unsigned s_flushes;

/* How far inputs got, shared by every -fork worker through one mapped FILE: what measure.py reports. */
enum { STAGE_RUNS, STAGE_PARSED, STAGE_BUILT, STAGE_DRAWN, STAGE_WIDGETS, STAGE_PATCHES, STAGE_PATCHED, STAGE_COUNT };
static uint64_t *s_stage_counts;

static void stage_add(int stage, uint64_t amount)
{
#if __SIZEOF_POINTER__ == 8   /* estimate's 32-bit build has no 8-byte atomics without libatomic; it counts none */
    if (s_stage_counts) __atomic_add_fetch(&s_stage_counts[stage], amount, __ATOMIC_RELAXED);
#else
    (void) stage, (void) amount;
#endif
}

static void stages_open(void)
{
    const char *path = getenv("FUZZ_LUMILANG_STATS");
    if (!path) return;
    int descriptor = open(path, O_RDWR | O_CREAT, 0644);
    size_t bytes = STAGE_COUNT * sizeof(uint64_t);
    if (descriptor < 0 || ftruncate(descriptor, (off_t) bytes) != 0) {
        perror("FUZZ_LUMILANG_STATS");
        exit(2);
    }
    void *mapped = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, descriptor, 0);
    close(descriptor);
    if (mapped == MAP_FAILED) {
        perror("FUZZ_LUMILANG_STATS");
        exit(2);
    }
    s_stage_counts = mapped;
}

/* What a load reached: parsed (no parse position in the report), built (LUMILANG_OK), drawn (a band flushed). */
static void stages_count(lumilang_err_t result, const lumilang_report_t *report, unsigned flushes_before)
{
    stage_add(STAGE_RUNS, 1);
    if (report->err_line || report->err_col) return;
    stage_add(STAGE_PARSED, 1);
    if (result != LUMILANG_OK) return;
    stage_add(STAGE_BUILT, 1);
    stage_add(STAGE_WIDGETS, (uint64_t) report->nodes);
    if (s_flushes != flushes_before) stage_add(STAGE_DRAWN, 1);
}

static uint32_t tick_cb(void) { return (uint32_t) s_ms; }
static void flush_ready(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    (void) area;
    (void) pixels;
    s_flushes++;
    lv_display_flush_ready(display);
}

static void frames(int count)
{
    for (int frame = 0; frame < count; frame++) {
        s_ms += 16;
        host_clock_set_us(s_ms * 1000);
        lv_timer_handler();
    }
}

static void pointer_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void) indev;
    data->point = s_at;
    data->state = s_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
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
    stages_open();
    lv_init();
    lv_tick_set_cb(tick_cb);
    /* Partial, two 40-line bands: the board's own buffers (panel_display.c DRAW_BUFFER_LINES). */
    size_t band = (size_t) W * 40 * 2;
    s_buf = malloc(band * 2);
    s_disp = lv_display_create(W, H);
    lv_display_set_flush_cb(s_disp, flush_ready);
    lv_display_set_buffers(s_disp, s_buf, s_buf + band, (uint32_t) band, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_default(s_disp);
    s_ptr = lv_indev_create();
    lv_indev_set_type(s_ptr, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(s_ptr, pointer_read);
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
static __attribute__((unused)) char *text_of(const uint8_t *data, size_t size)
{
    char *text = malloc(size + 1);
    memcpy(text, data, size);
    text[size] = 0;
    return text;
}

static __attribute__((unused)) void render(const char *doc, const char *state)
{
    lumilang_report_t report;
    unsigned flushes_before = s_flushes;
    lumilang_err_t result = lumilang_load(doc, state, &report);
    if (result == LUMILANG_OK) {
        frames(3);
        lv_refr_now(s_disp);
    }
    stages_count(result, &report, flushes_before);
}

static __attribute__((unused)) void drag(int x0, int y0, int dx, int dy, int steps)
{
    s_at = (lv_point_t) { x0, y0 };
    s_down = true;
    lv_indev_read(s_ptr);
    for (int step = 1; step <= steps; step++) {
        s_at = (lv_point_t) { x0 + dx * step / steps, y0 + dy * step / steps };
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
    char *doc = text_of(data, n);
    render(doc, NULL);
    free(doc);
    return 0;
}

#elif defined(FUZZ_TARGET_STATE)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    char *all = text_of(data, n);
    char *end = all + n, *doc = all, *p = all + strlen(all) + 1;
    lumilang_report_t rep;
    unsigned flushes_before = s_flushes;
    lumilang_err_t result = lumilang_load(doc, NULL, &rep);
    if (result == LUMILANG_OK) {
        frames(1);
        for (int k = 0; p < end && k < 64; k++) {
            if (k & 1) {
                lumilang_values_set_json(p);
                lumilang_values_apply();
            } else {
                lumilang_report_t patch_report;
                stage_add(STAGE_PATCHES, 1);
                if (lumilang_patch(p, &patch_report) == LUMILANG_OK) stage_add(STAGE_PATCHED, 1);
            }
            frames(1);
            p += strlen(p) + 1;
        }
        lv_refr_now(s_disp);
    }
    stages_count(result, &rep, flushes_before);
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
    char *doc = text_of(data, n);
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
    char *src = text_of(data, n);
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

#elif defined(FUZZ_TARGET_PERF) || defined(FUZZ_TARGET_ESTIMATE)
/* @req CI-33
 *
 * perf keeps an input that raises a cost_probe.h counter per byte past every earlier input; estimate one that
 * raises real cost over budget_check()'s, and aborts on a document costing more than it (CAP-1). Feedback is
 * libFuzzer's extra counters: a row of LEVELS bytes a counter, every level up to the input's set, so a new
 * feature is a new maximum.
 */
#include <math.h>
#include "cost_probe.h"

#define LEVELS 160   /* 2^20 per byte at 8 levels a doubling */
__attribute__((section("__libfuzzer_extra_counters"))) static uint8_t s_levels[COST_COUNTERS][LEVELS];

static void raise_level(int counter, double ratio, double steps_per_doubling)
{
    int level = (int) (steps_per_doubling * log2(1.0 + ratio));
    for (int index = 0; index <= level && index < LEVELS; index++) s_levels[counter][index] = 1;
}

/* Every widget kind once, drawn before a process's first measurement: what the first of each allocates for good
 * (theme styles, classes) is then nobody's cost. */
static const char WARM[] =
    "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"label\",\"text\":\"a\"},"
    "{\"type\":\"button\",\"text\":\"b\"},{\"type\":\"bar\",\"value\":1},{\"type\":\"arc\",\"value\":1},"
    "{\"type\":\"toggle\"},{\"type\":\"slider\",\"value\":1},{\"type\":\"scale\"},{\"type\":\"spacer\"},"
    "{\"type\":\"row\",\"children\":[{\"type\":\"box\"}]}]}}";

/* Measured as in a fresh process: after WARM, the device's unload and the same blank screen, so what an earlier
 * input left is not counted against this one. In one long run an engine buffer kept at an earlier input's size can
 * still move pool and work by about 1 %; fuzz_lumilang.py --rank measures each input in a process of its own. */
static bool measure(const char *doc, uint64_t counts[COST_COUNTERS])
{
    static bool warmed;
    if (!warmed) {
        cost_probe_attach(s_disp);
        render(WARM, NULL);
        warmed = true;
    }
    lumilang_unload();   /* the device's own reset: icons, images and evictable caches go */
    lumilang_resume();
    render("{\"lumilang\":1,\"root\":{\"type\":\"col\"}}", NULL);
    cost_probe_begin();
    lumilang_report_t report;
    bool loaded = lumilang_load(doc, NULL, &report) == LUMILANG_OK;
    if (loaded) {
        frames(3);
        lv_refr_now(s_disp);
    }
    cost_probe_end(counts);
    counts[COST_NODES] = loaded ? (uint64_t) report.nodes : 0;
    return loaded;
}

/* FUZZ_LUMILANG_COUNTERS=1: one @@COUNTERS line an input, for fuzz_lumilang.py's counters(). */
static void print_counts(const uint64_t counts[COST_COUNTERS], size_t bytes)
{
    if (!getenv("FUZZ_LUMILANG_COUNTERS")) return;
    fprintf(stderr, "@@COUNTERS {\"bytes\":%zu,\"counts\":", bytes);
    cost_probe_print(stderr, counts);
    if (getenv("FUZZ_LUMILANG_HOT")) {
        fputs(",\"hot\":", stderr);
        cost_probe_print_hot(stderr, 40);
    }
    fputs("}\n", stderr);
}

#if defined(FUZZ_TARGET_PERF)
/* FUZZ_LUMILANG_PERF_FLOOR=COUNTER:RATIO aborts an input at or past RATIO of COUNTER per byte: triage.py minimises
 * a worst case with it as it would a crash. */
static void abort_past_floor(const uint64_t counts[COST_COUNTERS], size_t bytes)
{
    const char *floor_text = getenv("FUZZ_LUMILANG_PERF_FLOOR");
    const char *colon = floor_text ? strchr(floor_text, ':') : NULL;
    if (!colon) return;
    for (int counter = 0; counter < COST_COUNTERS; counter++) {
        const char *name = cost_counter_names[counter];
        if (strlen(name) != (size_t) (colon - floor_text) || strncmp(floor_text, name, strlen(name))) continue;
        if ((double) counts[counter] / (double) bytes >= atof(colon + 1)) {
            fprintf(stderr, "ERROR: lumilang-perf: %s %llu in %zu bytes\n", cost_counter_names[counter],
                    (unsigned long long) counts[counter], bytes);
            abort();
        }
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)   // namecheck: ok libFuzzer's entry point
{
    setup();
    char *doc = text_of(data, size);
    uint64_t counts[COST_COUNTERS];
    measure(doc, counts);
    free(doc);
    size_t bytes = size ? size : 1;
    for (int counter = 0; counter < COST_COUNTERS; counter++)
        if (counter != COST_POOL_ESTIMATE && counter != COST_NODES_ESTIMATE)
            raise_level(counter, (double) counts[counter] / (double) bytes, 8);
    print_counts(counts, size);
    abort_past_floor(counts, bytes);
    return 0;
}

#else
static void over_estimate(const char *what, uint64_t real, uint64_t estimate, const uint64_t counts[COST_COUNTERS])
{
    fprintf(stderr, "ERROR: lumilang-estimate: %s %llu over %llu estimated\n", what, (unsigned long long) real,
            (unsigned long long) estimate);
    cost_probe_print(stderr, counts);
    fputc('\n', stderr);
    abort();
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)   // namecheck: ok libFuzzer's entry point
{
    setup();
    char *doc = text_of(data, size);
    uint64_t counts[COST_COUNTERS];
    bool loaded = measure(doc, counts);
    free(doc);
    print_counts(counts, size);
    if (!loaded) return 0;
    uint64_t estimate = counts[COST_POOL_ESTIMATE], drawing = estimate + LUMILANG_POOL_RESERVE;
    raise_level(COST_POOL_BUILT, (double) counts[COST_POOL_BUILT] / (double) (estimate ? estimate : 1), 32);
    raise_level(COST_POOL_PEAK, (double) counts[COST_POOL_PEAK] / (double) drawing, 32);
    uint64_t nodes_estimate = counts[COST_NODES_ESTIMATE] ? counts[COST_NODES_ESTIMATE] : 1;
    raise_level(COST_NODES, (double) counts[COST_NODES] / (double) nodes_estimate, 32);
    if (counts[COST_POOL_BUILT] > estimate) over_estimate("pool", counts[COST_POOL_BUILT], estimate, counts);
    if (counts[COST_POOL_PEAK] > drawing) over_estimate("peak", counts[COST_POOL_PEAK], drawing, counts);
    if (counts[COST_NODES] > counts[COST_NODES_ESTIMATE])
        over_estimate("nodes", counts[COST_NODES], counts[COST_NODES_ESTIMATE], counts);
    return 0;
}
#endif

#else
#error "build with one -DFUZZ_TARGET_<DOC|STATE|IMAGE|SCENE3D|EXPR|PERF|ESTIMATE>"
#endif
