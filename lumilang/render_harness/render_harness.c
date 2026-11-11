/* @req UI-27
 *
 * A tiny render harness for static documents, built once by build.py.
 * One shot to a PNG, or --serve PORT answering POST /render on 127.0.0.1.
 *
 * Both modes call render_document(), which reads no clock and keeps no state,
 * so their PNGs are byte-identical.
 *
 * --display dithers the finished pixels only; it never selects a `when:
 * {display: ...}` branch or a theme. A box whose `id` names a PNG in --assets
 * is overlaid by overlay_images(). LV_USE_LODEPNG is a per-file -D (build.py):
 * lv_target_config.h must follow the target's sdkconfig (PLG-21). */
#define _POSIX_C_SOURCE 200809L
#define LV_USE_LODEPNG 1

#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>   /* the server's SIGPIPE */
#include <sys/socket.h>

#include "lvgl.h"
#include "images/icons_compiled.h"
#include "misc/cache/instance/lv_image_cache.h"          /* lv_image_cache_drop() */
#include "misc/cache/instance/lv_image_header_cache.h"   /* lv_image_header_cache_drop() */
#include "draw/lv_draw_buf.h"                            /* lv_draw_buf_t, lv_draw_buf_destroy() */
#include "lodepng.h"

#include "esp_timer.h"

#include "esp_err.h"
#include "lumilang.h"
#include "lumilang_debug.h"
#include "lumilang_icons.h"
#include "lumilang_input.h"
#include "lumilang_dump.h"
#include "lumilang_imath.h"   /* lumim_fnv(): the probe's hashes */
#include "lumibundle.h"
#include "lumilazy.h"
#include "png_write.h"
#include "fb_format.h"
#include "dither.h"
#include "cost_probe.h"
#if LUMILANG_RECORDS
#include "fps_overlay.h"
#endif

/* ------------------------------------------------------------- display -- */
/* host_render.c's flush, through the same fb_format.h, in the board's colour format (--color). */

static uint8_t *s_rgb;
static int s_w, s_h;
static lv_color_format_t s_cf = LV_COLOR_FORMAT_NATIVE;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    fb_flush(s_cf, area, px, s_rgb, s_w, 3);
    lv_display_flush_ready(disp);
}

static uint32_t s_epoch_ms;   /* --epoch: where the ms tick starts, to look across its 32-bit wrap */

static uint32_t tick_cb(void)
{
    return s_epoch_ms + (uint32_t) (esp_timer_get_time() / 1000);
}

static lv_display_t *s_disp;
static lv_indev_t *s_pointer;   /* --tap/--hold's finger, below */
static void pointer_open(void);
static void *s_buf, *s_buf2;
static bool s_partial;      /* --partial: the board's two 40-line bands (panel_display.c DRAW_BUFFER_LINES), not one full buffer */
static int s_band = 40;     /* --band LINES: partial, with bands this tall */
#if LUMILANG_RECORDS
static bool s_fps;          /* --fps: the panel's FPS overlay setting; on this branch it draws nothing */
static bool s_direct;       /* --direct: one whole-frame buffer drawn into in place and flushed area by area, the QEMU bench board's mode */

/* A direct display's flush: the area's rows lie in the whole frame at `px`. */
static void flush_direct_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    uint32_t stride = lv_draw_buf_width_to_stride((uint32_t) s_w, s_cf);
    px += (size_t) area->y1 * stride + (size_t) area->x1 * lv_color_format_get_size(lv_display_get_color_format(disp));
    for (int32_t y = area->y1; y <= area->y2; y++, px += stride) {
        lv_area_t row = { area->x1, y, area->x2, y };
        fb_flush(s_cf, &row, px, s_rgb, s_w, 3);
    }
    lv_display_flush_ready(disp);
}
#endif

/* A fresh display of this size, every render: a render harness is asked for
 * many different documents in one server process and a document that
 * inherited state from the one before it would hide exactly the class of
 * bug a render tool exists to show. Mirrors host_render.c's display_open(),
 * minus the shape/nav/scale plumbing this tool does not expose - a static
 * document has no navbar and no gesture strip to draw. */
static void display_open(int w, int h, int dpi, const char *shape)
{
    free(s_rgb);
    free(s_buf);
    free(s_buf2);
    s_w = w;
    s_h = h;
    s_rgb = calloc((size_t) w * h, 3);
    size_t bytes = fb_band_bytes(s_cf, w, s_partial ? s_band : h);
    s_buf = malloc(bytes);
    s_buf2 = s_partial ? malloc(bytes) : NULL;

#if LUMILANG_RECORDS
    if (s_disp) fps_overlay_set_enabled(false);   /* its chart and its count are the old display's */
#endif
    if (s_disp) lv_display_delete(s_disp);
    lv_theme_default_deinit();   /* else lv_display_create() keeps the last display's theme paddings */
    s_disp = lv_display_create(w, h);
    lv_display_set_color_format(s_disp, s_cf);
    lv_display_set_flush_cb(s_disp, flush_cb);
    lv_display_set_buffers(s_disp, s_buf, s_buf2, (uint32_t) bytes,
                           s_partial ? LV_DISPLAY_RENDER_MODE_PARTIAL : LV_DISPLAY_RENDER_MODE_FULL);
#if LUMILANG_RECORDS
    if (s_direct && !s_partial && s_cf != LV_COLOR_FORMAT_I1) {   /* a 1-bit frame is whole bytes across: not flushed by rows here */
        lv_display_set_flush_cb(s_disp, flush_direct_cb);
        lv_display_set_buffers(s_disp, s_buf, NULL, (uint32_t) bytes, LV_DISPLAY_RENDER_MODE_DIRECT);
    }
#endif
    lv_display_set_default(s_disp);
    lumilang_icons_set(&icons_compiled);
    lumilang_set_dpi(dpi);
    lumilang_set_shape(shape ? shape : "rect");
    lumilang_set_scale(1.0f);
    pointer_open();   /* before the load: LumiLang wraps the one pointer for grab areas, as a board's */
#if LUMILANG_RECORDS
    if (s_fps) fps_overlay_set_enabled(true);
#endif
}

/* ------------------------------------------------------ runtime images -- */
/* See this file's header comment ("RUNTIME IMAGE LOADING") for the design:
 * a box's `id` names a file in the assets directory, and this is the code
 * that finds those nodes and drops an image into them after layout. */

/* lodepng.c's default allocators (LODEPNG_COMPILE_ALLOCATORS) route through
 * lv_malloc/lv_realloc/lv_free, LVGL's own pool; build.py compiles it with
 * -DLODEPNG_NO_COMPILE_ALLOCATORS instead, and these three plain libc
 * wrappers are what it links against - decodeGeneric()'s *internal* working
 * buffers (zlib window, Huffman tables) are ordinary lodepng_malloc()/free()
 * pairs, so this keeps them plain malloc()'d rather than pool-allocated for
 * no reason this tool needs. Its main *output* buffer is a separate story -
 * see load_image()'s own header comment. */
void *lodepng_malloc(size_t size) { return malloc(size); }
void *lodepng_realloc(void *ptr, size_t new_size) { return realloc(ptr, new_size); }
void lodepng_free(void *ptr) { free(ptr); }

#define MAX_IMAGES 64
static struct { lv_obj_t *img; void *data; lv_image_dsc_t *dsc; } s_images[MAX_IMAGES];
static int64_t s_tick_ms = 1000;
/* --state's contents, or NULL. A file holding a JSON ARRAY is a SEQUENCE
 * of readings: each is applied in turn before the screenshot, so an
 * example whose point is history shows one through the ordinary patch
 * path rather than a special case. */
static char *s_state_json;
#define MAX_STATE_STEPS 32
static char *s_state_step[MAX_STATE_STEPS];
static int s_n_state_steps;
/* Clock time between one --state array step and the next; 0 applies them all at once. */
static int64_t s_step_ms;
static int s_n_images;

/* Called at the START of the next render, not the end of this one - see
 * render_document()'s call site for why. lumilang_load() legitimately skips
 * rebuilding when asked for the same document, state and geometry twice in
 * a row (its own doc_same/state_same fast path), and on that path the
 * screen this function attached last render's image widgets to is still
 * the live one: freeing their dsc/data right after drawing them, the more
 * obvious place, left a *live* lv_image_t pointed at freed memory the very
 * next time that fast path was taken - reproducibly, on the second of two
 * identical requests in one server process, which is exactly the
 * determinism this tool exists to have none of a version of. Deleting the
 * widget (when it is still attached - always true here, since nothing
 * between one render_document() call and the next can have destroyed it
 * except a *later* call, which has not happened yet) before lumilang_load()
 * runs again removes the stale overlay whether or not the tree underneath
 * it gets rebuilt. */
static void clear_images(void)
{
    for (int i = 0; i < s_n_images; i++) {
        lv_obj_delete(s_images[i].img);
        /* LVGL's own image cache (lv_image_decoder.c's try_cache()) keys
         * purely on the `src` pointer value - it has no way to know this
         * dsc's *content* is about to change, only that it saw this address
         * before. free()+malloc() routinely hands the very next allocation
         * the address just freed, and without this drop that reused address
         * served the PREVIOUS render's decoded pixels under the NEW dsc -
         * reproducibly, on the second of two identical requests in one
         * process, because the freed-and-reused dsc address was the only
         * thing that made them identical requests rather than two draws of
         * different data. lv_canvas_set_buffer() calls this same function
         * for the same reason when a canvas's backing buffer is replaced.
         * The header cache is a second, separate table keyed the same way
         * - dropping only the pixel cache left the header cache free to
         * answer a stale w/h/cf for a reused address. */
        lv_image_cache_drop(s_images[i].dsc);
        lv_image_header_cache_drop(s_images[i].dsc);
        free(s_images[i].data);
        free(s_images[i].dsc);
    }
    s_n_images = 0;
}

/* PNG bytes -> a raw lv_image_dsc_t LVGL can draw with no decoder callback
 * involved: RGB565 (this project's own colour depth, so flush_cb() above
 * converts it back exactly as it does every other pixel) followed by a
 * separate 8-bit alpha plane - LV_COLOR_FORMAT_RGB565A8, which
 * lv_target_config.h already turns on (CONFIG_LV_DRAW_SW_SUPPORT_RGB565A8,
 * for arc masking) so this needed no LVGL configuration change at all.
 *
 * The file is read with plain fopen()/fread() rather than
 * lodepng_decode32_file(): this LVGL version's vendored lodepng routes its
 * `_file` calls through lv_fs (lodepng_load_file() -> lodepng_filesize(),
 * which opens the path as an LVGL filesystem drive), and this tool
 * registers no `lv_lumis_drv_t` - the whole point of decoding straight to a
 * raw `lv_image_dsc_t` below is to stay off LVGL's decoder and filesystem
 * subsystems entirely, needing no config this tool would otherwise have to
 * add.
 *
 * A second, deeper LVGL coupling ruled out `lodepng_decode32()`'s ordinary
 * contract entirely, not just its `_file` sibling: this vendored copy's
 * `decodeGeneric()` - the one internal function every public decode
 * entry point funnels through - allocates its output with
 * `lv_draw_buf_create_ex(..., LV_COLOR_FORMAT_ARGB8888, ...)` and hands
 * back the resulting `lv_draw_buf_t*`, cast to `unsigned char*`. There is
 * no setting that turns this off: it is the *only* buffer this decoder
 * ever produces, whatever colour type was requested - a struct pointer
 * masquerading as a pixel array, meant to be read through `->data` and
 * freed with `lv_draw_buf_destroy()`, never `free()`. Its bytes are R, G,
 * B, A in that order, measured directly against a single-pixel-per-quadrant
 * test PNG - not `lv_color32_t`'s usual B,G,R,A, despite the
 * `LV_COLOR_FORMAT_ARGB8888` name both share. Treating `*out` as a raw RGBA
 * buffer (this file's first attempt) read struct fields as pixels for the
 * first several dozen bytes - some of them pointer-valued, so genuinely
 * different address to address - and crashed or silently corrupted the
 * image depending on process's own memory layout: this tool's own
 * determinism proof failing on itself. `LODEPNG_NO_COMPILE_ALLOCATORS` plus
 * the plain wrappers above still matter for `decodeGeneric()`'s *internal*
 * working buffers (zlib window, Huffman tables), which are ordinary
 * lodepng_malloc()/free() pairs this tool's own allocator now owns
 * end to end. */
static bool load_image(const char *path, lv_image_dsc_t **out_dsc, void **out_data)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    rewind(f);
    unsigned char *filebuf = (fsize > 0) ? malloc((size_t) fsize) : NULL;
    bool read_ok = filebuf && fread(filebuf, 1, (size_t) fsize, f) == (size_t) fsize;
    fclose(f);
    if (!read_ok) { free(filebuf); return false; }

    unsigned char *raw = NULL;
    unsigned iw = 0, ih = 0;
    unsigned lerr = lodepng_decode32(&raw, &iw, &ih, filebuf, (size_t) fsize);
    free(filebuf);
    if (lerr != 0 || !raw || !iw || !ih) {
        fprintf(stderr, "render_harness: lodepng error %u on %s\n", lerr, path);
        if (raw) lv_draw_buf_destroy((lv_draw_buf_t *) raw);
        return false;
    }
    const lv_draw_buf_t *decoded = (const lv_draw_buf_t *) raw;
    /* Named ARGB8888 and typically lv_color32_t's B,G,R,A in memory - but
     * measured directly (a single-pixel-per-quadrant test PNG, decoded and
     * printed): byte 0 of pixel (0,0) is that pixel's *red*, not its blue.
     * This decoder's output is R,G,B,A regardless of the format name; see
     * this function's header for the rest of what does not match its own
     * naming. */
    const uint8_t *rgba = decoded->data;

    size_t npix = (size_t) iw * ih;
    uint8_t *data = malloc(npix * 3);          /* RGB565 (2B) + A8 (1B) per px */
    if (!data) { lv_draw_buf_destroy((lv_draw_buf_t *) raw); return false; }
    uint16_t *rgb565 = (uint16_t *) data;
    uint8_t *alpha = data + npix * 2;
    for (size_t i = 0; i < npix; i++) {
        uint8_t r = rgba[i * 4 + 0], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2];
        alpha[i] = rgba[i * 4 + 3];
        rgb565[i] = (uint16_t) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
    }
    lv_draw_buf_destroy((lv_draw_buf_t *) raw);

    lv_image_dsc_t *dsc = calloc(1, sizeof(*dsc));
    if (!dsc) { free(data); return false; }
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565A8;
    dsc->header.w = iw;
    dsc->header.h = ih;
    dsc->header.stride = (uint16_t) (iw * 2);
    dsc->data_size = (uint32_t) (npix * 3);
    dsc->data = data;

    *out_dsc = dsc;
    *out_data = data;
    return true;
}

static const char *s_assets_dir;

static void overlay_images(lv_obj_t *o)
{
    const char *id = lumilang_obj_id(o);
    if (id && *id && !strchr(id, '/') && s_assets_dir && s_n_images < MAX_IMAGES) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", s_assets_dir, id);
        struct stat st;
        if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
            lv_image_dsc_t *dsc;
            void *data;
            if (load_image(path, &dsc, &data)) {
                lv_obj_t *img = lv_image_create(o);
                lv_image_set_src(img, dsc);
                lv_obj_center(img);
                s_images[s_n_images].img = img;
                s_images[s_n_images].dsc = dsc;
                s_images[s_n_images].data = data;
                s_n_images++;
            } else {
                fprintf(stderr, "render_harness: could not decode %s (PNG only)\n", path);
            }
        }
    }
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) overlay_images(lv_obj_get_child(o, i));
}

/* --------------------------------------------------------------- render -- */

static char *slurp_file(FILE *f)
{
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    for (;;) {
        if (len == cap) {
            cap *= 2;
            char *n = realloc(buf, cap);
            if (!n) { free(buf); return NULL; }
            buf = n;
        }
        size_t r = fread(buf + len, 1, cap - len, f);
        len += r;
        if (r == 0) break;
    }
    buf[len < cap ? len : cap - 1] = '\0';
    if (len == cap) {
        char *n = realloc(buf, len + 1);
        if (n) { buf = n; buf[len] = '\0'; }
    }
    return buf;
}

/* png_write_rgb() only writes to a path - reused unmodified rather than
 * duplicated or edited to also return a buffer, so server mode spends one
 * temp file per request to get the same bytes into memory. A dev tool
 * answering one request at a time affords this; see this file's header for
 * why png_write_rgb() itself is out of bounds for this work. */
static bool png_to_memory(const uint8_t *rgb, int w, int h,
                          uint8_t **out, size_t *out_len)
{
    char tmpl[] = "/tmp/render_harnessXXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return false;
    close(fd);
    bool ok = png_write_rgb(tmpl, rgb, w, h);
    if (ok) {
        FILE *f = fopen(tmpl, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long n = ftell(f);
            rewind(f);
            uint8_t *buf = malloc((size_t) n);
            ok = buf && fread(buf, 1, (size_t) n, f) == (size_t) n;
            fclose(f);
            if (ok) { *out = buf; *out_len = (size_t) n; }
            else free(buf);
        } else ok = false;
    }
    unlink(tmpl);
    return ok;
}

/* LVGL's timers run every 16 ms of the clock from `from` to `to`; returns where it stopped. */
static int64_t pump_ms(int64_t from, int64_t to)
{
    int64_t t = from;
    while (t < to) {
        t = t + 16 < to ? t + 16 : to;
        host_clock_set_us(1000 * t);
        lv_timer_handler();
    }
    return t;
}

int lumilang_builds_debug(void);
static bool s_builds;   /* --builds: say on stderr how many times the screen was built */
size_t lumilang_looks_debug(int *nodes, int *moving, uint32_t *frames, uint32_t *visits, int *carried);
static bool s_looks;    /* --looks: the looks' heap and frame work on stderr */
static bool s_counters; /* --counters: @@COUNTERS, cost_probe.h's render cost, on stderr */
#if LUMILANG_RECORDS
void lumilang_tree_mode_debug(int mode);
void lumilang_tree_report_debug(FILE *out);
bool lumilang_tree_find_debug(const char *id, size_t len, lv_area_t *box);   /* POC: lumilang_tree_dump.inc */
bool lumilang_tree_press_debug(const char *id, size_t len, bool down);   /* POC: a record held or let go as --press holds an object */
static char *s_first_doc;   /* --first DOCUMENT: POC, loaded and drawn on the display before --doc replaces it */
static bool s_tree_report;   /* --tree MODE: POC, what picks records (0 objects, 1 id, 2 whole, 3 islands), and @@TREE on stderr */
#endif
static bool s_events;   /* --events: @@EVENT, what the document reports, on stderr */

/* @@EVENT <kind> <verb> <from> <value>: a tap's verb, or a change's number in the document's own unit. */
static void event_print(const lumilang_event_t *event)
{
    if (event->kind == LUMILANG_EVENT_VALUE) fprintf(stderr, "@@EVENT value %s %s %.9g\n", event->verb ? event->verb : "", event->from ? event->from : "", event->value);
    else fprintf(stderr, "@@EVENT verb %s %s\n", event->verb ? event->verb : "", event->from ? event->from : "");
}
bool lumilang_scale_text_debug(lv_obj_t *object, uint32_t index, char *text, size_t capacity);
static bool s_scale_text;   /* --scale-text: @@SCALE, each scale's numbers, on stderr */

/* @@SCALE <n> <number>,<number>...: the numbers each scale writes at its major ticks, in tree order. */
static void scale_text_report(lv_obj_t *object, int *seen)
{
    char text[32];
    if (lumilang_scale_text_debug(object, 0, text, sizeof text)) {
        fprintf(stderr, "@@SCALE %d", (*seen)++);
        for (uint32_t index = 0; lumilang_scale_text_debug(object, index, text, sizeof text); index++) fprintf(stderr, "%s%s", index ? "," : " ", text);
        fputc('\n', stderr);
    }
    for (uint32_t child = 0; child < lv_obj_get_child_count(object); child++) scale_text_report(lv_obj_get_child(object, child), seen);
}

/* @@LOOKS: the looks' heap and nodes, and what the frames since `mark` visited. @req UI-66 */
static void looks_report(uint32_t frames0, uint32_t visits0)
{
    int nodes, moving, carried;
    uint32_t frames, visits;
    size_t bytes = lumilang_looks_debug(&nodes, &moving, &frames, &visits, &carried);
    fprintf(stderr, "@@LOOKS nodes=%d bytes=%zu moving=%d frames=%u visits=%u\n", nodes, bytes, moving,
            frames - frames0, visits - visits0);
}

/* --counters, from the display's first frame of this document. @req MEA-8 */
static void counters_start(void)
{
    if (!s_counters) return;
    cost_probe_attach(s_disp);
    cost_probe_begin();
}

static void counters_report(int nodes)
{
    if (!s_counters) return;
    uint64_t counts[COST_COUNTERS];
    cost_probe_end(counts);
    counts[COST_NODES] = (uint64_t) nodes;
    fputs("@@COUNTERS ", stderr);
    cost_probe_print(stderr, counts);
    fputc('\n', stderr);
#if LUMILANG_PIXEL_METER   /* the pixel meter whole, for a caller to forward as it is (lumilang_debug.h, MEA-8) */
    static char px_json[4096];
    if (lumilang_pixel_meter_json(lumilang_pixel_meter(), px_json, sizeof px_json)) fprintf(stderr, "@@PIXEL_METER %s\n", px_json);
#endif
}

/* --press ID[,ID...] holds those nodes down from the first frame, the state
 * LVGL's indev gives a finger; --release MS lets go at that tick, so the
 * press_up easing can be looked at part-way. @req UI-54 */
static const char *s_press_ids;
static int64_t s_release_ms = -1;

static bool id_listed(const char *list, const char *id)
{
    size_t n = strlen(id);
    for (const char *p = list; p; p = strchr(p, ',')) {
        if (*p == ',') p++;
        if (!strncmp(p, id, n) && (p[n] == ',' || !p[n])) return true;
    }
    return false;
}

static void press_nodes(lv_obj_t *o, bool down)
{
    const char *id = lumilang_obj_id(o);
    if (id && *id && id_listed(s_press_ids, id)) lv_obj_set_state(o, LV_STATE_PRESSED, down);
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0; i < n; i++) press_nodes(lv_obj_get_child(o, i), down);
}

#if LUMILANG_RECORDS
/* POC: the records the list names, each held or let go as press_nodes() holds an object. */
static void press_records(bool down)
{
    for (const char *cursor = s_press_ids; cursor; cursor = strchr(cursor, ',')) {
        if (*cursor == ',') cursor++;
        size_t length = strcspn(cursor, ",");
        if (length) lumilang_tree_press_debug(cursor, length, down);
    }
}

#endif
/* Returns the clock where it leaves it. */
static int64_t press_and_release(int64_t now)
{
    if (!s_press_ids) return now;
    press_nodes(lv_screen_active(), true);
#if LUMILANG_RECORDS
    press_records(true);
#endif
    if (s_release_ms < 0 || s_release_ms >= s_tick_ms) return now;
    now = pump_ms(now, s_release_ms);
    press_nodes(lv_screen_active(), false);
#if LUMILANG_RECORDS
    press_records(false);
#endif
    return now;
}

/* --tap / --hold / --down / --up ID@MS[,ID@MS...]: a finger on that node's centre (X:Y: that point, display px) at that tick through a real pointer indev, LVGL's hit test picking what takes it - a tap's click at MS, a hold's long press LONG_PRESS later, a down's kept until an --up lifts it. @req UI-66 */
#define MAX_TOUCHES 16
static struct touch { const char *id; size_t len; int64_t ms; lv_event_code_t code; } s_touch[MAX_TOUCHES];
static int s_n_touch;

static bool s_keys;   /* a --key was asked for: focus starts before the build */

static void touch_parse(const char *spec, lv_event_code_t code)
{
    const char *rest = spec;
    for (; rest && *rest && s_n_touch < MAX_TOUCHES; ) {
        const char *at = strchr(rest, '@'), *comma = strchr(rest, ',');
        if (!at) break;
        s_touch[s_n_touch++] = (struct touch) { rest, (size_t) (at - rest), atoll(at + 1), code };
        rest = comma ? comma + 1 : NULL;
    }
    if (rest && *rest) fprintf(stderr, "render_harness: more than %d touches and keys; '%s' and after not sent\n", MAX_TOUCHES, rest);
    s_keys |= code == LV_EVENT_KEY;
}

static lv_obj_t *find_id(lv_obj_t *o, const char *id, size_t len)
{
    const char *have = lumilang_obj_id(o);
    if (have && strlen(have) == len && !strncmp(have, id, len)) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *f = find_id(lv_obj_get_child(o, i), id, len);
        if (f) return f;
    }
    return NULL;
}

#define LONG_PRESS (CONFIG_LV_INDEV_DEF_LONG_PRESS_TIME + 16)
static lv_point_t s_pointer_at;
static bool s_pointer_down, s_pointer_touched;

static void pointer_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void) indev;
    lumilang_touch_sample(s_pointer_at.x, s_pointer_at.y, s_pointer_down, lv_tick_get());   /* @req UI-113 */
    data->point = s_pointer_at;
    data->state = s_pointer_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

/* One for the process, as a board has: read when a touch says so, and by LVGL's timer only while pressed. */
static void pointer_open(void)
{
    if (!s_pointer) {
        s_pointer = lv_indev_create();
        lv_indev_set_type(s_pointer, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(s_pointer, pointer_read);
        lv_indev_set_mode(s_pointer, LV_INDEV_MODE_EVENT);
    }
    lv_indev_set_display(s_pointer, s_disp);
    s_pointer_touched = false;
}

/* --key ROLE@MS[,ROLE@MS...]: a keypad key by its role at that tick, in the touches' timeline; focus starts before the
 * build, as a keypad board's does. @req HW-33 */
static const char *const s_key_roles[] = {
    [LUMILANG_KEY_NEXT] = "next", [LUMILANG_KEY_PREV] = "prev", [LUMILANG_KEY_JUMP_NEXT] = "jump_next",
    [LUMILANG_KEY_JUMP_PREV] = "jump_prev", [LUMILANG_KEY_ACT] = "act", [LUMILANG_KEY_BACK] = "back", [LUMILANG_KEY_HOME] = "home",
    [LUMILANG_KEY_UP] = "up", [LUMILANG_KEY_DOWN] = "down", [LUMILANG_KEY_LEFT] = "left", [LUMILANG_KEY_RIGHT] = "right",
};
static lv_indev_t *s_keypad;

static bool s_key_down;   /* keypad_read() pressed a key: key_one() reads again to lift it */
static int s_key_pending = -1;   /* the role keypad_read() delivers on the next read, as a board's key driver does */

/* LVGL marks a focus move a key's (FOCUS_KEY, which the ring is styled on) only while an indev is reading. */
static void keypad_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void) indev;
    data->state = LV_INDEV_STATE_RELEASED;
    if (s_key_pending < 0) return;
    int role = s_key_pending;
    s_key_pending = -1;
    if (role == LUMILANG_KEY_BACK) {   /* as panel_keys.c does: edit mode, a group, a layer, a keyboard first, then the app's */
        if (lumilang_focus_back()) return;
        if (s_events) fprintf(stderr, "@@EVENT app back\n");
        return;
    }
    uint32_t out = lumilang_focus_key((lumilang_key_role_t) role);
    if (out) {   /* an act on a plain stop: the key LVGL presses on the focused node, lifted by the next read */
        data->key = out;
        data->state = LV_INDEV_STATE_PRESSED;
        s_key_down = true;
    }
}

static void keypad_open(void)
{
    if (!s_keypad) {
        s_keypad = lv_indev_create();
        lv_indev_set_type(s_keypad, LV_INDEV_TYPE_KEYPAD);
        lv_indev_set_read_cb(s_keypad, keypad_read);
        lumilang_focus_start(s_keypad, false, true);
    }
    lv_indev_set_display(s_keypad, s_disp);
}

static int64_t key_one(int64_t now, const struct touch *key)
{
    for (int role = LUMILANG_KEY_NEXT; role <= LUMILANG_KEY_RIGHT; role++) {
        if (strlen(s_key_roles[role]) == key->len && !strncmp(s_key_roles[role], key->id, key->len)) {
            s_key_pending = role;
            lv_indev_read(s_keypad);
            if (s_key_down) {
                s_key_down = false;
                lv_indev_read(s_keypad);
            }
            return now;
        }
    }
    fprintf(stderr, "render_harness: no key role '%.*s'\n", (int) key->len, key->id);
    return now;
}

/* Where a touch lands: X:Y as given, else its node's centre; false when there is no such node. */
static bool touch_point(const struct touch *touch, lv_point_t *at)
{
    int x, y;
    if (touch->len && touch->id[0] >= '0' && touch->id[0] <= '9' && sscanf(touch->id, "%d:%d", &x, &y) == 2) {
        *at = (lv_point_t) { x, y };
        return true;
    }
    lv_obj_t *node = find_id(lv_screen_active(), touch->id, touch->len);
    lv_area_t box;
#if LUMILANG_RECORDS
    if (!node && lumilang_tree_find_debug(touch->id, touch->len, &box)) {   /* POC: a record has no object to find */
        *at = (lv_point_t) { (box.x1 + box.x2) / 2, (box.y1 + box.y2) / 2 };
        return true;
    }
#endif
    if (node) lv_obj_get_coords(node, &box);
    else if (!lumilang_text_run_find(lv_screen_active(), touch->id, touch->len, &box)) return false;   /* a text its parent draws (#3183) */
    *at = (lv_point_t) { (box.x1 + box.x2) / 2, (box.y1 + box.y2) / 2 };
    return true;
}

static int64_t touch_one(int64_t now, const struct touch *t)
{
    if (t->code == LV_EVENT_KEY) return key_one(now, t);
    if (!touch_point(t, &s_pointer_at)) {
        fprintf(stderr, "render_harness: no node '%.*s' to touch\n", (int) t->len, t->id);
        return now;
    }
    if (!s_pointer_touched) lv_timer_reset(lv_indev_get_read_timer(s_pointer));   /* a held press's reads keep their phase from the first touch */
    s_pointer_touched = true;
    s_pointer_down = t->code != LV_EVENT_RELEASED;
    lv_indev_read(s_pointer);
    if (t->code == LV_EVENT_PRESSED || t->code == LV_EVENT_RELEASED) return now;   /* --down: the finger stays, the frame drawn under it; --up: lifted */
    if (t->code == LV_EVENT_LONG_PRESSED) {
        now = pump_ms(now, now + LONG_PRESS);
        lv_indev_read(s_pointer);
    }
    s_pointer_down = false;
    lv_indev_read(s_pointer);
    return now;
}

/* Every touch before --tick, in order; returns the clock where it leaves it. */
static int64_t touch_all(int64_t now)
{
    for (;;) {
        int k = -1;
        for (int i = 0; i < s_n_touch; i++)
            if (s_touch[i].ms >= 0 && s_touch[i].ms < s_tick_ms && (k < 0 || s_touch[i].ms < s_touch[k].ms)) k = i;
        if (k < 0) return now;
        now = touch_one(pump_ms(now, s_touch[k].ms), &s_touch[k]);
        s_touch[k].ms = -1;
    }
}

/* --split: --doc is a bundle `lumilangpack pack --screens` wrote, loaded through lumilazy.h (--lazy: a screen at a time,
 * --budget: bytes of screen text kept), read with the host port's sha256 and inflate. @req FMT-15 */
static bool s_split;
static lumilazy_config_t s_lazy_config;
static lumibundle_t s_bundle;

static bool split_open(const char *bytes, size_t len)
{
    const lumibundle_ops_t *ops = lumibundle_port_ops();   /* lumilang/ports/host/lumibundle_host.c */
    if (!ops || !ops->inflate) { fprintf(stderr, "render_harness: --split needs libcrypto and zlib\n"); return false; }
    lumibundle_err_t err = lumibundle_open(&s_bundle, bytes, len, ops, NULL);
    if (err) fprintf(stderr, "render_harness: --split: %s\n", lumibundle_err_name(err));
    return err == LUMIBUNDLE_OK;
}

static void split_report(void)
{
    lumilazy_stats_t st;
    lumilazy_stats(&st);
    fprintf(stderr, "@@LAZY joins=%u pieces=%u failed=%u evicted=%u text=%u resident=%u\n", (unsigned) st.joins,
            (unsigned) st.pieces, (unsigned) st.failed, (unsigned) st.evicted, (unsigned) st.text_bytes,
            (unsigned) st.resident);
}

/* --doc's bytes (stdin for "-"), opened as a bundle under --split; NULL and the exit status when it cannot be. */
static char *read_doc(const char *doc_path, int *status)
{
    FILE *f = (!doc_path || !strcmp(doc_path, "-")) ? stdin : fopen(doc_path, "rb");
    if (!f) { fprintf(stderr, "render_harness: cannot read %s\n", doc_path); *status = 2; return NULL; }
    char *doc = slurp_file(f);
    long len = f != stdin ? ftell(f) : 0;   /* a bundle holds NULs: its length, not strlen() */
    if (f != stdin) fclose(f);
    if (!doc) { fprintf(stderr, "render_harness: out of memory reading document\n"); *status = 1; return NULL; }
    if (s_split && (len <= 0 || !split_open(doc, (size_t) len))) { free(doc); *status = 2; return NULL; }
    return doc;
}

/* --state array step `i`, --step-ms after the one before it. */
static esp_err_t render_step(const char *doc_json, int i, lumilang_report_t *rep, int64_t *now)
{
    *now = pump_ms(*now, (i + 1) * s_step_ms);
    return s_split ? lumilang_patch(s_state_step[i], rep) : lumilang_load(doc_json, s_state_step[i], rep);
}

/* --verdict: what the renderer made of the document, one line on stderr for lumilang/fuzz/differential.py; its pointer
 * width picks the CAP-1 table lumilangcheck charges beside it. @req CI-34 @req CAP-1 */
static bool s_verdict;
static size_t s_pool_limit;   /* --pool: the LVGL pool another board has, held from a larger one */

/* `pool`: the pool before the load. pool_need is the engine's charge (lumilang_budget.inc, lumilangcheck's mirror), pool_used
 * what the load holds after it, both in the pool's free bytes: the charge is calibrated against it (CAP-1). */
static void verdict_print(esp_err_t result, const lumilang_report_t *report, const lumilang_guard_t *before, const lv_mem_monitor_t *pool)
{
    lumilang_guard_t after = lumilang_guard();
    lv_mem_monitor_t now;
    lv_mem_monitor(&now);
    size_t need = 0;
    int counted = 0;
    lumilang_budget_debug_estimate(&need, &counted);
    fprintf(stderr,
            "@@VERDICT {\"result\":\"%s\",\"parsed\":%s,\"nodes\":%d,\"unknown_types\":%d,\"ignored_props\":%d,"
            "\"truncated\":%d,\"percent_of_content\":%u,\"states_refused\":%u,\"duplicate_keys\":%u,"
            "\"sizes_clamped\":%u,\"numbers_held\":%u,\"kinds_refused\":%u,\"max_nodes\":%d,\"pool_free\":%zu,\"pool_need\":%zu,"
            "\"pool_used\":%zu,\"pointer_bytes\":%d}\n",
            esp_err_to_name(result), report->err_line || report->err_col ? "false" : "true", report->nodes,
            report->unknown_types, report->ignored_props, report->truncated,
            after.percent_of_content - before->percent_of_content, after.states_refused - before->states_refused,
            after.duplicate_keys - before->duplicate_keys, after.sizes_clamped - before->sizes_clamped,
            after.numbers_held - before->numbers_held, after.kinds_refused - before->kinds_refused, lumilang_max_nodes(), pool->free_size,
            need, pool->free_size > now.free_size ? pool->free_size - now.free_size : 0, (int) sizeof(void *));
}

/* The pool cut to `limit` bytes as a board with that pool has it: the rest held, the node ceiling scaled alike. */
static void pool_hold(size_t limit)
{
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    limit = limit ? (size_t) HOST_POOL_BYTES((uint64_t) limit) : 0;   /* a board's pool, grown as lv_host_pool.h grows it */
    if (!limit || limit >= monitor.total_size) return;
    int ceiling = lumilang_max_nodes();   /* derived from the whole pool, once */
    if (!lv_malloc(monitor.total_size - limit)) {
        fprintf(stderr, "render_harness: --pool %zu: could not hold the rest of the pool\n", limit);
        exit(2);
    }
    lumilang_set_max_nodes((int) ((uint64_t) ceiling * limit / monitor.total_size));
}

#if LUMILANG_RECORDS
uint32_t lumilang_records_debug(const char **reason);

/* @@RECORDS: the documents the records-only build refused since the start, by reason, one line on stderr for a script. @req UI-157 */
static void records_report(void)
{
    const char *reason = NULL;
    unsigned refused = (unsigned) lumilang_records_debug(&reason);
    fprintf(stderr, "@@RECORDS {\"refused\":%u,\"reasons\":[", refused);
    if (refused) fprintf(stderr, "[\"%s\",%u]", reason, refused);
    fputs("]}\n", stderr);
}
#endif

/* The document and its --state steps loaded; with --verdict, what the load made of it on stderr. */
static esp_err_t load_document(const char *doc_json, lumilang_report_t *report, int64_t *now)
{
    lumilang_guard_t guard_before = lumilang_guard();
    lv_mem_monitor_t pool_before;
    lv_mem_monitor(&pool_before);
    if (s_keys) keypad_open();
    esp_err_t result = s_split ? lumilazy_load(&s_bundle, s_state_json, &s_lazy_config, report)
                               : lumilang_load(doc_json, s_state_json, report);
    for (int step = 0; result == ESP_OK && step < s_n_state_steps; step++)
        result = render_step(doc_json, step, report, now);
    if (s_verdict) verdict_print(result, report, &guard_before, &pool_before);
#if LUMILANG_RECORDS
    records_report();
#endif
    return result;
}

/* One document, one PNG, deterministically: called by both modes so a proof
 * that they agree is a proof about this one function rather than about two
 * that might drift. Settles to tick 1000 ms - past the end of any
 * transition a document may declare (SPEC.md section 9 caps `ms` at 1000;
 * a binding's `ease` can run 2000 ms after a --state step) - with a fixed seed, exactly as host_render.c's own default does, so an
 * ambient `motion` draws the same frame every time. */
/* DEC-234/244: a fill-* or gradient-* or background-opacity key never binds to state; lumilangcheck refuses an object value
 * there, but this schema-less tool's lumiv_int() just falls back to the key's default with no warning - a brace scan
 * for the mistake, as split_state_array() above scans for its own shape, never a refusal (this tool's whole point
 * is to render what lumilangcheck would not let a device see). */
static bool is_paint_only_key(const char *key, size_t key_length)
{
    static const char *const PREFIX[] = { "fill_", "gradient_" };
    if (key_length == strlen("background-opacity") && !strncmp(key, "background-opacity", key_length)) return true;
    for (size_t prefix_index = 0; prefix_index < sizeof PREFIX / sizeof PREFIX[0]; prefix_index++) {
        size_t prefix_length = strlen(PREFIX[prefix_index]);
        if (key_length > prefix_length && !strncmp(key, PREFIX[prefix_index], prefix_length)) return true;
    }
    return false;
}

static void warn_unbindable_paint_keys(const char *json)
{
    for (const char *cursor = json; (cursor = strchr(cursor, '"')) != NULL; cursor = cursor + 1) {
        const char *key_start = cursor + 1;
        const char *key_end = strchr(key_start, '"');
        if (!key_end) break;
        size_t key_length = (size_t) (key_end - key_start);
        const char *after = key_end + 1;
        while (*after == ' ' || *after == '\t' || *after == '\n' || *after == '\r' || *after == ':') after++;
        if (*after == '{' && is_paint_only_key(key_start, key_length)) {
            fprintf(stderr, "render_harness: warning: \"%.*s\" is a fill-kernel paint key (fill-*/gradient-*/"
                            "background-opacity) and never binds to state (DEC-234/244); lumilangcheck refuses this "
                            "document, render_harness instead renders it with that key's plain default\n",
                            (int) key_length, key_start);
        }
        cursor = key_end;
    }
}

#if LUMILANG_RECORDS
/* POC: --first's document loaded and drawn on the display --doc is about to replace it on; the time it ends at. */
static int64_t first_document(lumilang_report_t *report, int64_t now)
{
    if (!s_first_doc || lumilang_load(s_first_doc, s_state_json, report) != ESP_OK) return now;
    return pump_ms(now, 200);
}

/* POC: --tree's @@TREE line. */
static void tree_report(void)
{
    if (s_tree_report) lumilang_tree_report_debug(stderr);
}

#endif
static bool render_document(const char *doc_json, int w, int h, int dpi,
                            const char *shape, const char *display,
                            const char *assets_dir, const char *out_path,
                            uint8_t **png_bytes, size_t *png_len)
{
    warn_unbindable_paint_keys(doc_json);

    /* Before display_open() deletes the previous display and screen (if
     * any) out from under them: see clear_images()'s own comment for why
     * this has to happen here and not after this call's own draw. */
    clear_images();

    display_open(w, h, dpi, shape);
    lumilang_set_seed(1);
    host_clock_set_us(0);

    lumilang_report_t rep;
    int64_t now = 0;
    if (s_events) lumilang_on_event(event_print);
    counters_start();
#if LUMILANG_RECORDS
    now = first_document(&rep, now);
#endif
    esp_err_t result = load_document(doc_json, &rep, &now);
    if (result != ESP_OK) {
        fprintf(stderr, "render_harness: lumilang_load: %s\n", esp_err_to_name(result));
        return false;
    }

    s_assets_dir = (assets_dir && *assets_dir) ? assets_dir : NULL;
    if (s_assets_dir) overlay_images(lv_screen_active());

    /* Settled is 1000 ms - past the end of every role in lumilang-tools/packages/lumilangcheck/motion.json.
     * The clock is ours, so the frame at a --tick is reproducible. @req UI-35 */
    int n0;
    uint32_t frames0, visits0;
    (void) lumilang_looks_debug(&n0, &n0, &frames0, &visits0, &n0);
    pump_ms(touch_all(press_and_release(now)), s_tick_ms);
    lv_refr_now(s_disp);
    if (s_builds) fprintf(stderr, "@@BUILDS %d\n", lumilang_builds_debug());
#if LUMILANG_RECORDS
    tree_report();
#endif
    if (s_split) split_report();
    if (s_looks) looks_report(frames0, visits0);
    counters_report(rep.nodes);
    if (s_scale_text) {
        int seen = 0;
        scale_text_report(lv_screen_active(), &seen);
    }

    dither_apply(s_rgb, w, h, display);

    if (out_path) {
        if (!png_write_rgb(out_path, s_rgb, w, h)) {
            fprintf(stderr, "render_harness: could not write %s\n", out_path);
            return false;
        }
    }
    if (png_bytes) {
        if (!png_to_memory(s_rgb, w, h, png_bytes, png_len)) return false;
    }
    return true;
}

/* ----------------------------------------------------------------- CLI -- */

static void usage(void)
{
#if LUMILANG_RECORDS
    fprintf(stderr,
        "usage: render_harness --doc FILE|- --size WxH --out FILE.png\n"
        "                      [--dpi N] [--shape rect|round]\n"
        "                      [--display colour|grey|mono|palette]\n"
        "                      [--color rgb565|i1|l8]  (the board's colour format, rgb565)\n"
        "                      [--theme DIRECTION-MODE]  (lumen-dark; the compiled default when unstated)\n"
        "                      [--theme-display colour|grey|mono|palette]  (the theme's display class: mono is an e-paper's)\n"
        "                      [--assets DIR] [--tick MS] [--state FILE]\n"
        "                      [--step-ms MS]  (a --state array's steps MS apart)\n"
        "                      [--press ID[,ID...]]  (held down from the first frame)\n"
        "                      [--builds]  (@@BUILDS n on stderr: screen builds, a patch is none)\n"
        "                      [--looks]  (@@LOOKS on stderr: the looks' heap, nodes, and the frames' visits)\n"
        "                      [--counters]  (@@COUNTERS on stderr: pixels, pool and engine counts, and @@PIXEL_METER: pixels rasterised by kind, MEA-8)\n"
        "                      [--scale-text]  (@@SCALE on stderr: the numbers each scale writes)\n"
        "                      [--events]  (@@EVENT on stderr: what the document reports, a change with its number)\n"
        "                      [--epoch MS]  (the ms tick starts at MS: 4294966296 is 1 s short of its wrap)\n"
        "                      [--partial]  (the board's two 40-line bands, RENDER_MODE_PARTIAL)\n"
        "                      [--band LINES]  (--partial with bands LINES tall)\n"
        "                      [--direct]  (one whole-frame buffer, RENDER_MODE_DIRECT, flushed area by area)\n"
        "                      [--fps]  (the panel's FPS chart on the system layer)\n"
        "                      [--release MS]  (the pressed ids let go at MS)\n"
        "                      [--tap ID@MS[,...]] [--hold ID@MS[,...]]  (a click / long press at MS; ID or X:Y in px)\n"
        "                      [--down ID@MS]  (a finger down at MS and kept there: a live press after the build)\n"
        "                      [--up ID@MS]  (the finger lifted off that node at MS: a press of a given length)\n"
        "                      [--key ROLE@MS[,...]]  (a keypad key at MS: next prev jump_next jump_prev act back home up down left right)\n"
        "                      [--dump FILE.json]  (the laid-out tree, flat, parent-linked)\n"
        "                      [--split [--lazy] [--budget BYTES]]  (--doc is a split bundle: lumilazy.h)\n"
        "                      [--verdict]  (@@VERDICT {...} on stderr: the load's result, report and guard counts)\n"
        "                      [--pool BYTES]  (an LVGL pool of BYTES, as a board with that pool has, e.g. 32768)\n"
        "       render_harness --serve PORT [--assets DIR]\n"
        "       render_harness --probe FILE [--size WxH]  (one document a line; @@PROBE hashes, ignored_props, reads)\n");
#else
    fprintf(stderr,
        "usage: render_harness --doc FILE|- --size WxH --out FILE.png\n"
        "                      [--dpi N] [--shape rect|round]\n"
        "                      [--display colour|grey|mono|palette]\n"
        "                      [--color rgb565|i1|l8]  (the board's colour format, rgb565)\n"
        "                      [--theme DIRECTION-MODE]  (lumen-dark; the compiled default when unstated)\n"
        "                      [--theme-display colour|grey|mono|palette]  (the theme's display class: mono is an e-paper's)\n"
        "                      [--assets DIR] [--tick MS] [--state FILE]\n"
        "                      [--step-ms MS]  (a --state array's steps MS apart)\n"
        "                      [--press ID[,ID...]]  (held down from the first frame)\n"
        "                      [--builds]  (@@BUILDS n on stderr: screen builds, a patch is none)\n"
        "                      [--looks]  (@@LOOKS on stderr: the looks' heap, nodes, and the frames' visits)\n"
        "                      [--counters]  (@@COUNTERS on stderr: pixels, pool and engine counts, and @@PIXEL_METER: pixels rasterised by kind, MEA-8)\n"
        "                      [--scale-text]  (@@SCALE on stderr: the numbers each scale writes)\n"
        "                      [--events]  (@@EVENT on stderr: what the document reports, a change with its number)\n"
        "                      [--epoch MS]  (the ms tick starts at MS: 4294966296 is 1 s short of its wrap)\n"
        "                      [--partial]  (the board's two 40-line bands, RENDER_MODE_PARTIAL)\n"
        "                      [--band LINES]  (--partial with bands LINES tall)\n"
        "                      [--release MS]  (the pressed ids let go at MS)\n"
        "                      [--tap ID@MS[,...]] [--hold ID@MS[,...]]  (a click / long press at MS; ID or X:Y in px)\n"
        "                      [--down ID@MS]  (a finger down at MS and kept there: a live press after the build)\n"
        "                      [--up ID@MS]  (the finger lifted off that node at MS: a press of a given length)\n"
        "                      [--key ROLE@MS[,...]]  (a keypad key at MS: next prev jump_next jump_prev act back home up down left right)\n"
        "                      [--dump FILE.json]  (the laid-out tree, flat, parent-linked)\n"
        "                      [--split [--lazy] [--budget BYTES]]  (--doc is a split bundle: lumilazy.h)\n"
        "                      [--verdict]  (@@VERDICT {...} on stderr: the load's result, report and guard counts)\n"
        "                      [--pool BYTES]  (an LVGL pool of BYTES, as a board with that pool has, e.g. 32768)\n"
        "       render_harness --serve PORT [--assets DIR]\n"
        "       render_harness --probe FILE [--size WxH]  (one document a line; @@PROBE hashes, ignored_props, reads)\n");
#endif
}

/* --dump's own write, kept out of run_cli() so a failure there (a bad path,
 * a full disk) is its own message rather than read as the render itself
 * having failed. Walks lv_screen_active() - render_document() just loaded
 * it there - not lumilang_dump_tree(): no top layer, no @@TEMPLATE blocks, the
 * one tree this tool ever has. */
static bool write_dump(const char *dump_path)
{
    FILE *f = fopen(dump_path, "wb");
    if (!f) { fprintf(stderr, "render_harness: cannot write %s\n", dump_path); return false; }
    lumilang_dump_json(lv_screen_active(), f);
    bool ok = fclose(f) == 0;
    if (!ok) fprintf(stderr, "render_harness: could not write %s\n", dump_path);
    return ok;
}

static int run_cli(const char *doc_path, const char *size, int dpi,
                   const char *shape, const char *display,
                   const char *assets, const char *out, const char *dump_path)
{
    if (!out) { fprintf(stderr, "render_harness: --out is required\n"); return 2; }
    int w = 0, h = 0;
    if (sscanf(size, "%dx%d", &w, &h) != 2 || w < 1 || h < 1) {
        fprintf(stderr, "render_harness: not a geometry: %s\n", size);
        return 2;
    }
    int status = 0;
    char *doc = read_doc(doc_path, &status);
    if (!doc) return status;

    bool ok = render_document(doc, w, h, dpi, shape, display, assets, out, NULL, NULL);
    free(doc);
    if (ok) fprintf(stderr, "render_harness: wrote %s\n", out);
    if (ok && dump_path) ok = write_dump(dump_path);
    return ok ? 0 : 3;
}

/* ---------------------------------------------------------------- probe -- */
/* --probe: per document line, the pixels' and tree's hashes, ignored_props and (-trace) each key's reads. @req FMT-24 */
#define PROBE_KEYS 512
static uint32_t s_reads[PROBE_KEYS];

#ifdef LUMILANG_KEY_TRACE
void lumilang_key_trace(int key)
{
    if (key >= 0 && key < PROBE_KEYS) s_reads[key]++;
}
#endif

static uint32_t dump_hash(void)
{
    char *text = NULL;
    size_t length = 0;
    FILE *stream = open_memstream(&text, &length);
    if (!stream) return 0;
    lumilang_dump_json(lv_screen_active(), stream);
    fclose(stream);
    uint32_t hash = lumim_fnv(LUMIM_FNV0, text, length);
    free(text);
    return hash;
}

static int run_probe(const char *probe_path, const char *size, int dpi, const char *shape)
{
    int width = 0, height = 0;
    if (sscanf(size, "%dx%d", &width, &height) != 2) { fprintf(stderr, "render_harness: --probe needs --size\n"); return 2; }
    FILE *probes = fopen(probe_path, "rb");
    if (!probes) { fprintf(stderr, "render_harness: cannot read %s\n", probe_path); return 2; }
    char *line = NULL;
    size_t cap = 0;
    ssize_t length;
    for (int index = 0; (length = getline(&line, &cap, probes)) > 0; index++) {
        if (line[length - 1] == '\n') line[length - 1] = '\0';
        memset(s_reads, 0, sizeof s_reads);
        bool ok = render_document(line, width, height, dpi, shape, NULL, NULL, NULL, NULL, NULL);
        const lumilang_report_t *report = lumilang_last_report();
        printf("@@PROBE %d %s %08x %08x %d", index, ok ? "ok" : "failed",
               (unsigned) (ok ? lumim_fnv(LUMIM_FNV0, s_rgb, (size_t) width * height * 3) : 0),
               (unsigned) (ok ? dump_hash() : 0), report ? report->ignored_props : -1);
        for (int key = 0; key < PROBE_KEYS; key++)
            if (s_reads[key]) printf(" %d:%u", key, (unsigned) s_reads[key]);
        printf("\n");
        fflush(stdout);
    }
    free(line);
    fclose(probes);
    return 0;
}

/* --------------------------------------------------------------- server -- */
/* A small blocking accept loop, one connection at a time - no framework for
 * one route, matching this project's preference for direct tools over
 * dependencies (see this file's header). Not a public HTTP server: no
 * keep-alive, no chunked transfer, no pipelining, and it binds loopback
 * only. */

static int find(const char *hay, size_t hay_len, const char *needle)
{
    size_t nlen = strlen(needle);
    if (nlen > hay_len) return -1;
    for (size_t i = 0; i + nlen <= hay_len; i++)
        if (!memcmp(hay + i, needle, nlen)) return (int) i;
    return -1;
}

/* application/x-www-form-urlencoded-style %XX decoding, for the one place a
 * query value might carry a character the query-string grammar reserves -
 * `assets=/some/dir` on a path with a space in it, say. */
static void url_decode(char *s)
{
    char *w = s;
    for (char *r = s; *r; ) {
        if (*r == '%' && r[1] && r[2]) {
            char hex[3] = {r[1], r[2], 0};
            *w++ = (char) strtol(hex, NULL, 16);
            r += 3;
        } else if (*r == '+') { *w++ = ' '; r++; }
        else *w++ = *r++;
    }
    *w = '\0';
}

static bool qget(const char *query, const char *key, char *out, size_t outsz)
{
    size_t klen = strlen(key);
    for (const char *p = query; p && *p; ) {
        const char *amp = strchr(p, '&');
        size_t seglen = amp ? (size_t) (amp - p) : strlen(p);
        if (seglen > klen && p[klen] == '=' && !memcmp(p, key, klen)) {
            size_t vlen = seglen - klen - 1;
            if (vlen >= outsz) vlen = outsz - 1;
            memcpy(out, p + klen + 1, vlen);
            out[vlen] = '\0';
            url_decode(out);
            return true;
        }
        p = amp ? amp + 1 : NULL;
    }
    return false;
}

static void send_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len) {
        ssize_t n = write(fd, p, len);
        if (n <= 0) return;
        p += n; len -= (size_t) n;
    }
}

static void reply_text(int fd, int code, const char *reason, const char *body)
{
    char head[256];
    int n = snprintf(head, sizeof(head),
                     "HTTP/1.1 %d %s\r\nContent-Type: text/plain\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                     code, reason, strlen(body));
    send_all(fd, head, (size_t) n);
    send_all(fd, body, strlen(body));
}

/* Reads into a growable buffer until the blank-line header terminator is
 * seen or the request is unreasonably large. Leaves `*buf_out` allocated
 * (the caller frees it) holding at least the full header - and, if the
 * client sent it in the same burst, some or all of the body too - or frees
 * it and returns false. */
static bool read_http_request(int fd, char **buf_out, size_t *cap_out,
                              size_t *len_out, size_t *header_end_out)
{
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    int header_end = -1;
    for (;;) {
        if (len + 4096 > cap) { cap *= 2; buf = realloc(buf, cap); }
        ssize_t n = recv(fd, buf + len, cap - len - 1, 0);
        if (n <= 0) { free(buf); return false; }
        len += (size_t) n;
        buf[len] = '\0';
        header_end = find(buf, len, "\r\n\r\n");
        if (header_end >= 0 || len > (16u << 20)) break;
    }
    if (header_end < 0) { free(buf); return false; }
    *buf_out = buf; *cap_out = cap; *len_out = len;
    *header_end_out = (size_t) header_end;
    return true;
}

static size_t content_length_of(const char *buf, size_t header_end)
{
    int p = find(buf, header_end, "Content-Length:");
    if (p < 0) p = find(buf, header_end, "content-length:");
    return p >= 0 ? (size_t) strtoul(buf + p + 15, NULL, 10) : 0;
}

/* Best-effort: pulls in whatever the connection still has to give, up to
 * `need` bytes total. A read that stops short of `need` is not an error
 * here - handle_conn checks the result against `need` itself, the same way
 * it always has. */
static void read_http_body(int fd, char **buf_io, size_t *cap_io,
                           size_t *len_io, size_t need)
{
    char *buf = *buf_io;
    size_t cap = *cap_io, len = *len_io;
    while (len < need) {
        if (len + 4096 > cap) { cap *= 2; buf = realloc(buf, cap); }
        ssize_t n = recv(fd, buf + len, cap - len - 1, 0);
        if (n <= 0) break;
        len += (size_t) n;
        buf[len] = '\0';
    }
    *buf_io = buf; *cap_io = cap; *len_io = len;
}

static bool is_render_post(const char *method, const char *path)
{
    return !strcmp(method, "POST") && !strcmp(path, "/render");
}

/* The one route's params: `?w=&h=&dpi=&shape=&display=&assets=`, `assets`
 * defaulting to the server's own `--assets`. False means `w`/`h` were
 * missing or not positive - the one thing worth refusing before rendering
 * anything. */
static bool parse_render_params(const char *query, const char *default_assets,
                                int *w, int *h, char *sdpi, size_t sdpi_sz,
                                char *sshape, size_t sshape_sz,
                                char *sdisplay, size_t sdisplay_sz,
                                char *sassets, size_t sassets_sz)
{
    char sw[32] = "0", sh[32] = "0";
    snprintf(sdpi, sdpi_sz, "150");
    snprintf(sshape, sshape_sz, "rect");
    sdisplay[0] = '\0';
    if (default_assets) snprintf(sassets, sassets_sz, "%s", default_assets);
    else sassets[0] = '\0';
    if (query) {
        qget(query, "w", sw, sizeof(sw));
        qget(query, "h", sh, sizeof(sh));
        qget(query, "dpi", sdpi, sdpi_sz);
        qget(query, "shape", sshape, sshape_sz);
        qget(query, "display", sdisplay, sdisplay_sz);
        qget(query, "assets", sassets, sassets_sz);
    }
    *w = atoi(sw);
    *h = atoi(sh);
    return *w >= 1 && *h >= 1;
}

static void handle_conn(int fd, const char *default_assets)
{
    char *buf;
    size_t cap, len, header_end;
    if (!read_http_request(fd, &buf, &cap, &len, &header_end)) {
        reply_text(fd, 400, "Bad Request", "no header\n");
        return;
    }
    size_t body_start = header_end + 4;
    size_t content_len = content_length_of(buf, header_end);
    read_http_body(fd, &buf, &cap, &len, body_start + content_len);

    char method[8] = {0}, path[512] = {0};
    sscanf(buf, "%7s %511s", method, path);
    char *query = strchr(path, '?');
    if (query) *query++ = '\0';

    if (!is_render_post(method, path)) {
        reply_text(fd, 404, "Not Found", "POST /render only\n");
        free(buf);
        return;
    }
    if (len < body_start + content_len) {
        reply_text(fd, 400, "Bad Request", "short body\n");
        free(buf);
        return;
    }

    int w, h;
    char sdpi[32], sshape[32], sdisplay[32], sassets[768];
    if (!parse_render_params(query, default_assets, &w, &h,
                             sdpi, sizeof(sdpi), sshape, sizeof(sshape),
                             sdisplay, sizeof(sdisplay), sassets, sizeof(sassets))) {
        reply_text(fd, 400, "Bad Request", "need ?w=&h=\n");
        free(buf);
        return;
    }

    char *doc = malloc(content_len + 1);
    memcpy(doc, buf + body_start, content_len);
    doc[content_len] = '\0';
    free(buf);

    uint8_t *png = NULL;
    size_t png_len = 0;
    bool ok = render_document(doc, w, h, atoi(sdpi), sshape,
                              sdisplay[0] ? sdisplay : NULL,
                              sassets[0] ? sassets : NULL,
                              NULL, &png, &png_len);
    free(doc);
    if (!ok) {
        reply_text(fd, 500, "Internal Server Error", "render failed\n");
        return;
    }
    char head[256];
    int n = snprintf(head, sizeof(head),
                     "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\n"
                     "Content-Length: %zu\r\nConnection: close\r\n\r\n", png_len);
    send_all(fd, head, (size_t) n);
    send_all(fd, png, png_len);
    free(png);
}

static int run_server(int port, const char *default_assets)
{
    signal(SIGPIPE, SIG_IGN);   /* a client gone before the reply would end the server */
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t) port);
    if (bind(srv, (struct sockaddr *) &addr, sizeof(addr)) < 0) { perror("bind"); return 1; }
    if (listen(srv, 8) < 0) { perror("listen"); return 1; }
    fprintf(stderr, "render_harness: listening on 127.0.0.1:%d (POST /render)\n", port);
    for (;;) {
        int c = accept(srv, NULL, NULL);
        if (c < 0) continue;
        handle_conn(c, default_assets);
        close(c);
    }
}

/* ------------------------------------------------------------------ main -- */

struct cli_args {
    const char *doc, *size, *shape, *display, *assets, *out, *dump, *probe;
    int dpi, serve_port, cycle;
};

/* Each group below returns the argv index `a` (at position `i`) was
 * resolved through - i.e. `i` itself for a bare flag, `i + 1` for one that
 * also consumed a value - or -1 if `a` matched none of these. Split in two
 * groups rather than one long chain so neither is the whole flag set (CI-8's
 * complexity gate); which flag lands in which group is not meaningful. */
static int parse_arg_group1(const char *a, int i, int argc, char **argv,
                            struct cli_args *o)
{
    if (!strcmp(a, "--doc") && i + 1 < argc)   { o->doc = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--size") && i + 1 < argc)  { o->size = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--dpi") && i + 1 < argc)   { o->dpi = atoi(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--step-ms") && i + 1 < argc) { s_step_ms = atoi(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--shape") && i + 1 < argc) { o->shape = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--press") && i + 1 < argc) { s_press_ids = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--release") && i + 1 < argc) { s_release_ms = atoi(argv[i + 1]); return i + 1; }
    return -1;
}

/* One element of a state array, as its own JSON text. cJSON is not linked
 * here and the shapes involved are flat objects, so the split is a brace
 * scan - deliberately small, and it refuses anything it cannot read. */
static void split_state_array(char *text)
{
    int depth = 0;
    char *start = NULL;
    for (char *p = text; *p; p++) {
        if (*p == '{') {
            if (depth++ == 0) start = p;
        } else if (*p == '}') {
            if (--depth == 0 && start) {
                char *one = strndup(start, (size_t) (p - start + 1));
                if (!one) break;
                if (!s_state_json) s_state_json = one;
                else if (s_n_state_steps < MAX_STATE_STEPS) s_state_step[s_n_state_steps++] = one;
                else free(one);
                start = NULL;
            }
        }
    }
    if (!s_state_json) {
        fprintf(stderr, "render_harness: --state array holds no state objects\n");
        exit(2);
    }
}

/* Read now, not at render time: a missing path is then a usage error
 * rather than a document that quietly renders empty. */
static char *read_state(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "render_harness: cannot read %s\n", path);
        exit(2);
    }
    char *text = slurp_file(f);
    fclose(f);
    if (!text) {
        fprintf(stderr, "render_harness: out of memory reading %s\n", path);
        exit(1);
    }
    const char *first = text;
    while (*first == ' ' || *first == '\n' || *first == '\t' || *first == '\r') first++;
    if (*first == '[') {
        split_state_array(text);
        free(text);
        return s_state_json;
    }
    return text;
}

static int parse_arg_group2(const char *a, int i, int argc, char **argv,
                            struct cli_args *o)
{
    if (!strcmp(a, "--display") && i + 1 < argc) { o->display = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--assets") && i + 1 < argc)  { o->assets = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--out") && i + 1 < argc)     { o->out = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--dump") && i + 1 < argc)    { o->dump = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--serve") && i + 1 < argc)   { o->serve_port = atoi(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--tick") && i + 1 < argc)    { s_tick_ms = atoi(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--state") && i + 1 < argc)   { s_state_json = read_state(argv[i + 1]); return i + 1; }
    return -1;
}

/* @req MEA-4
 * --cycle N --doc A,B,...: one display kept up, each document replaced by the next, then cleared
 * (a blank screen loaded, the tracked one deleted), N times; `@@MEM` per stage, the pools' bytes in use. */
static void mem_line(int cycle, const char *stage)
{
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    struct mallinfo2 mi = mallinfo2();
    printf("@@MEM cycle=%d stage=%s lv_used=%u lv_free_biggest=%u lv_frag=%u libc_used=%zu\n", cycle, stage,
           (unsigned) (m.total_size - m.free_size), (unsigned) m.free_biggest_size, (unsigned) m.frag_pct, mi.uordblks);
}

static int run_cycle(int n, const char *docs, const char *size, int dpi, const char *shape)
{
    int w = 0, h = 0;
    if (!docs || sscanf(size, "%dx%d", &w, &h) != 2) { fprintf(stderr, "render_harness: --cycle needs --doc A,B and --size\n"); return 2; }
    char *list = strdup(docs), *text[16];
    int k = 0;
    for (char *t = strtok(list, ","); t && k < 16; t = strtok(NULL, ",")) {
        FILE *f = fopen(t, "rb");
        if (!f || !(text[k] = slurp_file(f))) { fprintf(stderr, "render_harness: cannot read %s\n", t); return 2; }
        fclose(f);
        k++;
    }
    display_open(w, h, dpi, shape);
    mem_line(0, "boot");
    for (int c = 1; c <= n; c++) {
        lumilang_report_t rep;
        for (int i = 0; i < k; i++) {
            esp_err_t err = lumilang_load(text[i], NULL, &rep);
            char stage[16];
            snprintf(stage, sizeof(stage), err == ESP_OK ? "doc%d" : "doc%d-%s", i, esp_err_to_name(err));
            mem_line(c, stage);
        }
        lv_obj_t *old = lv_screen_active(), *blank = lv_obj_create(NULL);
        lv_screen_load(blank);
        lv_obj_delete(old);
        mem_line(c, "clear");
    }
    return 0;
}

/* @req UI-27 - the board's colour format: fb_format.h. */
static int parse_arg_probe(const char *a, int i, int argc, char **argv, struct cli_args *o)   // namecheck: ok the parse_arg_* signature
{
    if (!strcmp(a, "--probe") && i + 1 < argc) { o->probe = argv[i + 1]; return i + 1; }
    return -1;
}

static int parse_arg_color(const char *a, int i, int argc, char **argv)
{
#if LUMILANG_RECORDS
    if (!strcmp(a, "--fps"))    { s_fps = true; return i; }
    if (!strcmp(a, "--direct")) { s_direct = true; return i; }
#endif
    if (strcmp(a, "--color") || i + 1 >= argc) return -1;
    if (fb_format_from(argv[i + 1], &s_cf)) return i + 1;
    fprintf(stderr, "--color is rgb565, i1 or l8, not %s\n", argv[i + 1]);
    exit(2);
}

/* --theme DIRECTION-MODE: set after main()'s unsets; hearth plus that direction's theme message draws the same.
 * --theme-display CLASS derives the palette for that display class, as the e-paper board's own boot does. */
static int parse_arg_theme(const char *a, int i, int argc, char **argv)
#if LUMILANG_RECORDS
{
    if (i + 1 >= argc) return -1;
    if (!strcmp(a, "--theme")) setenv("LUMILANG_THEME", argv[i + 1], 1);
    else if (!strcmp(a, "--theme-display")) setenv("LUMILANG_THEME_DISPLAY", argv[i + 1], 1);
    else return -1;
    return i + 1;
}

/* POC: --first DOCUMENT and --tree MODE. */
static int parse_arg_tree(const char *a, int i, int argc, char **argv)
{
    if (i + 1 >= argc) return -1;
    if (!strcmp(a, "--first")) {
        FILE *file = fopen(argv[i + 1], "rb");
        s_first_doc = file ? slurp_file(file) : NULL;
    } else if (!strcmp(a, "--tree")) {
        s_tree_report = true;
        lumilang_tree_mode_debug(atoi(argv[i + 1]));
    } else return -1;
    return i + 1;
}
#else
{
    if (i + 1 >= argc) return -1;
    if (!strcmp(a, "--theme")) setenv("LUMILANG_THEME", argv[i + 1], 1);
    else if (!strcmp(a, "--theme-display")) setenv("LUMILANG_THEME_DISPLAY", argv[i + 1], 1);
    else return -1;
    return i + 1;
}
#endif

/* @req UI-66 */
static int parse_arg_touch(const char *a, int i, int argc, char **argv)
{
    if (!strcmp(a, "--builds"))                  { s_builds = true; return i; }
    if (!strcmp(a, "--partial"))                 { s_partial = true; return i; }
    if (!strcmp(a, "--band") && i + 1 < argc)    { s_partial = true; s_band = atoi(argv[i + 1]) > 0 ? atoi(argv[i + 1]) : 1; return i + 1; }
    if (!strcmp(a, "--looks"))                   { s_looks = true; return i; }
    if (!strcmp(a, "--counters"))                { s_counters = true; return i; }
    if (!strcmp(a, "--scale-text"))              { s_scale_text = true; return i; }
    if (!strcmp(a, "--events"))                  { s_events = true; return i; }
    if (!strcmp(a, "--epoch") && i + 1 < argc)   { s_epoch_ms = (uint32_t) strtoul(argv[i + 1], NULL, 0); return i + 1; }
    static const struct { const char *name; lv_event_code_t code; } touches[] = {
        { "--tap", LV_EVENT_CLICKED }, { "--hold", LV_EVENT_LONG_PRESSED }, { "--down", LV_EVENT_PRESSED },
        { "--up", LV_EVENT_RELEASED }, { "--key", LV_EVENT_KEY },
    };
    for (size_t flag = 0; flag < sizeof touches / sizeof touches[0]; flag++) {
        if (!strcmp(a, touches[flag].name) && i + 1 < argc) {
            touch_parse(argv[i + 1], touches[flag].code);
            return i + 1;
        }
    }
#if LUMILANG_RECORDS
    return parse_arg_tree(a, i, argc, argv);   /* POC */
#else
    return -1;
#endif
}

/* @req MEA-4 */
static int parse_arg_split(const char *a, int i, int argc, char **argv)
{
    if (!strcmp(a, "--split"))                  { s_split = true; return i; }
    if (!strcmp(a, "--lazy"))                   { s_lazy_config.lazy = true; return i; }
    if (!strcmp(a, "--budget") && i + 1 < argc) { s_lazy_config.budget = (uint32_t) atol(argv[i + 1]); return i + 1; }
    return -1;
}

/* @req CI-34 */
static int parse_arg_verdict(const char *a, int i, int argc, char **argv)   // namecheck: ok the parse_arg_* signature
{
    if (!strcmp(a, "--verdict"))              { s_verdict = true; return i; }
    if (!strcmp(a, "--pool") && i + 1 < argc) { s_pool_limit = (size_t) atol(argv[i + 1]); return i + 1; }
    return -1;
}

static int parse_arg_cycle(const char *a, int i, int argc, char **argv, struct cli_args *o)
{
    if (!strcmp(a, "--cycle") && i + 1 < argc)   { o->cycle = atoi(argv[i + 1]); return i + 1; }
    return -1;
}

int main(int argc, char **argv)
{
    /* Guarantee the compiled default theme regardless of the caller's shell:
     * this tool never selects a theme per display class (see this file's
     * header, "DISPLAY-CLASS POST-PROCESS"), and an inherited
     * LUMILANG_THEME_DISPLAY would otherwise quietly turn that into a branch
     * this tool does not mean to take. */
    unsetenv("LUMILANG_THEME");
    unsetenv("LUMILANG_THEME_SEED");
    unsetenv("LUMILANG_THEME_DISPLAY");
    unsetenv("LUMILANG_THEME_PALETTE");

    struct cli_args args = {
        .size = "320x240", .shape = "rect", .dpi = 150, .serve_port = -1,
    };

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        int j = parse_arg_group1(a, i, argc, argv, &args);
        if (j < 0) j = parse_arg_group2(a, i, argc, argv, &args);
        if (j < 0) j = parse_arg_probe(a, i, argc, argv, &args);
        if (j < 0) j = parse_arg_touch(a, i, argc, argv);
        if (j < 0) j = parse_arg_color(a, i, argc, argv);
        if (j < 0) j = parse_arg_theme(a, i, argc, argv);
        if (j < 0) j = parse_arg_cycle(a, i, argc, argv, &args);
        if (j < 0) j = parse_arg_split(a, i, argc, argv);
        if (j < 0) j = parse_arg_verdict(a, i, argc, argv);
        if (j < 0) { usage(); return 2; }
        i = j;
    }
    if (s_cf == LV_COLOR_FORMAT_I1) s_partial = false;   /* the e-paper board draws FULL */

    lv_init();
    lv_tick_set_cb(tick_cb);
    pool_hold(s_pool_limit);

    if (args.cycle > 0) return run_cycle(args.cycle, args.doc, args.size, args.dpi, args.shape);
    if (args.serve_port >= 0) return run_server(args.serve_port, args.assets);
    if (args.probe) return run_probe(args.probe, args.size, args.dpi, args.shape);
    return run_cli(args.doc, args.size, args.dpi, args.shape, args.display,
                   args.assets, args.out, args.dump);
}
