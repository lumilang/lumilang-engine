/* @req UI-27
 *
 * A tiny render harness for static documents, built once by build.py.
 * One shot to a PNG, or --serve PORT answering POST /render on 127.0.0.1.
 *
 * Both modes call render_document(), which reads no clock and keeps no state,
 * so their PNGs are byte-identical.
 *
 * --display dithers the finished pixels only; it never selects a `when:
 * {display: ...}` branch or a theme. --assets puts files through the image slots
 * a link-sourced `image` node has. LV_USE_LODEPNG is a per-file -D (build.py):
 * lv_target_config.h must follow the target's sdkconfig (PLG-21). */
#define _POSIX_C_SOURCE 200809L
#define LV_USE_LODEPNG 1

#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
#include "lumilang_assets.h"   /* lumilang_image_want: --assets */
#include "lumilang_debug.h"
#include "lumilang_icons.h"
#include "lumilang_colors.h"   /* lumilang_retheme(): --theme-at */
#include "lumilang_input.h"
#include "lumilang_parts.h"   /* LUMILANG_THEME_DERIVE: --theme */
#include "lumilang_dump.h"
#include "lumilang_imath.h"   /* lumim_fnv(): the probe's hashes */
#include "lumibundle.h"
#include "lumilazy.h"
#include "luminode.h"   /* luminode_heap_free, LUMINODE_HEAP_RESERVE: --heap */
#include "lumilang_port_host.h"   /* lumilang_cache_psram: --psram-free */
#include "../../host/cmp_heap.h"   /* LumiLang's own heap, counted: --heap */
#include "png_write.h"
#include "fb_format.h"
#include "dither.h"
#include "cost_probe.h"
#if LUMILANG_FRAME_LIST
#include "frame_list_file.h"
#endif
#ifdef LABEL_CHECK
#include "label_check.h"
static bool s_label_check;   /* --label-check: label_check.c's three redraws, beside --out as OUT.labels.json */
#endif

/* ------------------------------------------------------------- display -- */
/* host_render.c's flush, through the same fb_format.h, in the board's colour format (--color). */

static uint8_t *s_rgb;
static int s_w, s_h;
static lv_color_format_t s_cf = LV_COLOR_FORMAT_NATIVE;

static bool s_direct;       /* --direct: two whole-screen buffers in RENDER_MODE_DIRECT, the native format only */

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
#ifdef LABEL_CHECK
    label_check_late();
#endif
    lv_color_format_t shown = s_cf;
    if (s_direct) {   /* the whole frame is in the buffer at the frame's last flush, the other buffer kept in step */
        lv_area_t whole = { 0, 0, s_w - 1, s_h - 1 };
        if (lv_display_flush_is_last(disp)) fb_flush(shown, &whole, px, s_rgb, s_w, 3);
        lv_display_flush_ready(disp);
        return;
    }
    if (s_cf == LV_COLOR_FORMAT_RGB565_SWAPPED) {   /* a swapped board's bytes back in order, then drawn as any RGB565; rows are contiguous at stride align 1 */
        uint16_t *pixel = (uint16_t *) px;
        for (int32_t left = lv_area_get_size(area); left > 0; left--, pixel++) *pixel = (uint16_t) (*pixel >> 8 | *pixel << 8);
        shown = LV_COLOR_FORMAT_NATIVE;
    }
    fb_flush(shown, area, px, s_rgb, s_w, 3);
    lv_display_flush_ready(disp);
}

static uint32_t s_epoch_ms;   /* --epoch: where the ms tick starts, to look across its 32-bit wrap */

static uint32_t tick_cb(void)
{
    return s_epoch_ms + (uint32_t) (esp_timer_get_time() / 1000);
}

static lv_display_t *s_disp;
static float s_text_scale = 1.0f;   /* --scale: the person's text size, as a board's setting gives it */
static lv_timer_t *s_pointer;   /* --tap/--hold's finger's clock, below */
static void pointer_open(void);
static void *s_buf, *s_buf2;
static bool s_partial;      /* --partial: the board's two 40-line bands (panel_display.c DRAW_BUFFER_LINES), not one full buffer */
static int s_band = 40;     /* --band LINES: partial, with bands this tall */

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
    s_buf2 = s_partial || s_direct ? malloc(bytes) : NULL;

    if (s_disp) lv_display_delete(s_disp);
    s_disp = lv_display_create(w, h);
    lv_display_set_color_format(s_disp, s_cf);
    lv_display_set_flush_cb(s_disp, flush_cb);
    lv_display_set_buffers(s_disp, s_buf, s_buf2, (uint32_t) bytes,
                           s_partial ? LV_DISPLAY_RENDER_MODE_PARTIAL : s_direct ? LV_DISPLAY_RENDER_MODE_DIRECT : LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_default(s_disp);
#if LUMILANG_FRAME_LIST   /* build.py --frame-list: every frame's list into $FRAME_LIST_OUT. @req CAP-15 */
    frame_list_recorded();
#endif
    lumilang_icons_set(&icons_compiled);
    lumilang_set_dpi(dpi);
    lumilang_set_shape(shape ? shape : "rect");
    lumilang_set_scale(s_text_scale);
    pointer_open();   /* before the load: LumiLang wraps the one pointer for grab areas, as a board's */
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
 * no reason this tool needs. */
void *lodepng_malloc(size_t size) { return malloc(size); }
void *lodepng_realloc(void *ptr, size_t new_size) { return realloc(ptr, new_size); }
void lodepng_free(void *ptr) { free(ptr); }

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

/* --assets DIR: each image node whose `src` is a link gets the LVGL binary image DIR/<the link's last path segment>, put through the slot a plugin's fetch uses (PLG-95). */
static void overlay_images(const char *assets_dir)
{
    if (!assets_dir || !*assets_dir) return;
    lumilang_image_want_t want;
    for (size_t index = 0; lumilang_image_want(index, &want); index++) {
        const char *name = strrchr(want.src, '/');
        char path[512];
        snprintf(path, sizeof path, "%s/%s", assets_dir, name ? name + 1 : want.src);
        FILE *file = fopen(path, "rb");
        if (!file) { fprintf(stderr, "render_harness: --assets: no file %s\n", path); continue; }
        fseek(file, 0, SEEK_END);
        long size = ftell(file);
        rewind(file);
        void *image = size > 0 ? lumilang_image_begin((size_t) size) : NULL;
        if (image && fread(image, 1, (size_t) size, file) == (size_t) size) lumilang_image_put(want.slot, image, (size_t) size);
        else if (image) lumilang_image_abandon(image);
        fclose(file);
    }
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
bool lumilang_tree_press_debug(const char *id, size_t len, bool down);   /* a record held or let go as --press holds an object */
bool lumilang_tree_pressed_debug(char *id, size_t id_room, char *verb, size_t verb_room);   /* what the finger holds: --probe */
static bool s_events;   /* --events: @@EVENT, what the document reports, on stderr */

/* @@EVENT <kind> <verb> <from> <value> [local]: a tap's verb, or a change's number in the document's own unit; `local`
 * when a document the host ships emitted it. */
static void event_print(const lumilang_event_t *event)
{
    const char *local = event->local ? " local" : "";
    if (event->kind == LUMILANG_EVENT_VALUE) fprintf(stderr, "@@EVENT value %s %s %.9g%s\n", event->verb ? event->verb : "", event->from ? event->from : "", event->value, local);
    else fprintf(stderr, "@@EVENT verb %s %s%s\n", event->verb ? event->verb : "", event->from ? event->from : "", local);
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



/* The records the list names, each held or let go as press_nodes() holds an object. */
static void press_records(bool down)
{
    for (const char *cursor = s_press_ids; cursor; cursor = strchr(cursor, ',')) {
        if (*cursor == ',') cursor++;
        size_t length = strcspn(cursor, ",");
        if (length) lumilang_tree_press_debug(cursor, length, down);
    }
}

/* Returns the clock where it leaves it. */
static int64_t press_and_release(int64_t now)
{
    if (!s_press_ids) return now;
    /* @lv-obj-del RD2 press_nodes: lv_obj_set_state lv_obj_get_child_count lv_obj_get_child -> press_records */
    press_records(true);
    if (s_release_ms < 0 || s_release_ms >= s_tick_ms) return now;
    now = pump_ms(now, s_release_ms);
    press_records(false);
    return now;
}

/* --tap / --hold / --down / --move / --up ID@MS[,ID@MS...]: a finger on that node's centre (X:Y: that point, display px) at that tick through a real pointer indev, LVGL's hit test picking what takes it - a tap's click at MS, a hold's long press LONG_PRESS later, a down's kept until an --up lifts it.
 * --theme-at NAME@MS and --rebuild-at DPI@MS ride the same timeline: a theme message and a size-class change while something moves. @req UI-66 */
#define MAX_TOUCHES 24   /* input2's longest case: a long press, 23 touches */
static struct touch { const char *id; size_t len; int64_t ms; lv_event_code_t code; } s_touch[MAX_TOUCHES];
static int s_n_touch;

static bool s_keys;   /* a --key or --focus was asked for: focus starts before the build */
static bool s_knob;   /* a --key turn was asked for: the board has a knob */
static int s_state_keyed;   /* a --key state was asked for: 1 + the --state array's step the next one gives */
static bool s_focus_animated;   /* a --focus was asked for: focus starts animated, as on a keypad board's LCD */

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
    s_keys |= code == LV_EVENT_KEY || code == LV_EVENT_FOCUSED;
    s_focus_animated |= code == LV_EVENT_FOCUSED;
    s_knob |= code == LV_EVENT_KEY && strstr(spec, "turn");
    if (code == LV_EVENT_KEY && strstr(spec, "state")) s_state_keyed = 1;
}


#define LONG_PRESS (CONFIG_LV_INDEV_DEF_LONG_PRESS_TIME + 16)
static lv_point_t s_pointer_at;
static bool s_pointer_down, s_pointer_touched;

/* The finger read now; its clock repeats the read only while it is down. */
static void pointer_read(void)
{
    lumilang_input(s_pointer_at.x, s_pointer_at.y, s_pointer_down, lv_tick_get());   /* @req UI-113 */
    if (s_pointer_down) lv_timer_resume(s_pointer);
    else lv_timer_pause(s_pointer);
}

static void pointer_tick(lv_timer_t *timer)
{
    (void) timer;
    pointer_read();
}

/* One for the process, as a board has: read when a touch says so, and by its clock only while pressed. */
static void pointer_open(void)
{
    if (!s_pointer) {
        s_pointer = lv_timer_create(pointer_tick, LV_DEF_REFR_PERIOD, NULL);
        lv_timer_pause(s_pointer);
    }
    s_pointer_touched = false;
}

/* --key ROLE@MS[,ROLE@MS...]: a keypad key by its role at that tick, in the touches' timeline; focus starts before the
 * build, as a keypad board's does. @req HW-33 */
static const char *const s_key_roles[] = {
    [LUMILANG_KEY_NEXT] = "next", [LUMILANG_KEY_PREV] = "prev", [LUMILANG_KEY_JUMP_NEXT] = "jump_next",
    [LUMILANG_KEY_JUMP_PREV] = "jump_prev", [LUMILANG_KEY_ACT] = "act", [LUMILANG_KEY_BACK] = "back", [LUMILANG_KEY_HOME] = "home",
    [LUMILANG_KEY_UP] = "up", [LUMILANG_KEY_DOWN] = "down", [LUMILANG_KEY_LEFT] = "left", [LUMILANG_KEY_RIGHT] = "right",
};
static int s_turn_pending;   /* the clicks keypad_read() hands a knob: `--key turn+3@MS` */
static int s_key_pending = -1;   /* the role keypad_read() delivers on the next read, as a board's key driver does */

/* LumiLang marks a focus move a key's (the ring shows) only inside its key read. */
static void keypad_read(void)
{
    if (s_turn_pending) {
        int clicks = s_turn_pending;
        s_turn_pending = 0;
        lumilang_focus_turn(clicks);
        return;
    }
    if (s_key_pending < 0) return;
    int role = s_key_pending;
    s_key_pending = -1;
    if (role == LUMILANG_KEY_BACK) {   /* as panel_keys.c does: edit mode, a group, a layer, a keyboard first, then the app's */
        if (lumilang_focus_back()) return;
        if (s_events) fprintf(stderr, "@@EVENT app back\n");
        return;
    }
    lumilang_focus_key((lumilang_key_role_t) role);
}

static void keypad_open(void)
{
    static bool started;
    if (!started && lumilang_keys_start(keypad_read)) {
        started = true;
        lumilang_focus_start(s_focus_animated, true);
        if (s_knob) lumilang_focus_knob();
    }
}

static bool touch_named(const struct touch *touch, const char *name)
{
    return strlen(name) == touch->len && !strncmp(name, touch->id, touch->len);
}

static int64_t key_one(int64_t now, const struct touch *key)
{
    if (touch_named(key, "state")) {   /* the host's next state, between two keys */
        lumilang_report_t report;
        if (s_state_keyed <= s_n_state_steps) lumilang_patch(s_state_step[s_state_keyed++ - 1], &report);
        return now;
    }
    if (key->len > 4 && !strncmp(key->id, "turn", 4)) {
        s_turn_pending = atoi(key->id + 4);
        lumilang_keys_read();
        return now;
    }
    for (int role = LUMILANG_KEY_NEXT; role <= LUMILANG_KEY_RIGHT; role++) {
        if (touch_named(key, s_key_roles[role])) {
            s_key_pending = role;
            lumilang_keys_read();
            return now;
        }
    }
    fprintf(stderr, "render_harness: no key role '%.*s'\n", (int) key->len, key->id);
    return now;
}

/* --focus ACTION@MS[,...]: what the panel's own code asks of the focus ring at that tick: show and hide (a key, a touch),
 * hold and release (a key held), idles (a touch screen's ten idle seconds), off (the screen goes dark). */
static int64_t focus_one(int64_t now, const struct touch *action)
{
    if (touch_named(action, "show") || touch_named(action, "hide")) lumilang_focus_ring(touch_named(action, "show"));
    else if (touch_named(action, "hold") || touch_named(action, "release")) lumilang_focus_hold(touch_named(action, "hold"));
    else if (touch_named(action, "off")) lumilang_focus_cancel_edit();
    else if (touch_named(action, "idles")) lumilang_focus_ring_idles(true);
    else fprintf(stderr, "render_harness: no focus action '%.*s'\n", (int) action->len, action->id);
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
    lv_area_t box;
    /* @lv-obj-del RD2 find_id,touch_point.arm: lv_obj_get_child_count lv_obj_get_child lv_obj_get_coords -> lumilang_tree_find_debug */
    if (lumilang_tree_find_debug(touch->id, touch->len, &box)) {
        *at = (lv_point_t) { (box.x1 + box.x2) / 2, (box.y1 + box.y2) / 2 };
        return true;
    }
    return false;
}

/* --theme-at NAME@MS: the theme NAME (--theme's DIRECTION or DIRECTION-MODE) derived at MS and the live screen recoloured, as a server's theme message does (plug_view.c). @req UI-165 */
static int64_t theme_one(int64_t now, const struct touch *theme)
{
    char name[32];
    snprintf(name, sizeof name, "%.*s", (int) theme->len, theme->id);
    char *dash = strrchr(name, '-');
    lumilang_mode_t mode = LUMILANG_MODE_DARK;
    if (dash && lumilang_theme_mode_from(dash + 1, &mode)) *dash = '\0';
    uint32_t before[LUMILANG_THEME_MAX], after[LUMILANG_THEME_MAX];
    int count = lumilang_theme_count();
    for (int token = 0; token < count; token++) before[token] = lumilang_theme_rgb_at(token);
    if (!lumilang_theme_set(name, LUMILANG_SEED_DEFAULT, mode, lumilang_theme_cfg()->display, NULL)) {
        fprintf(stderr, "render_harness: --theme-at: no theme '%s'\n", name);
        return now;
    }
    for (int token = 0; token < count; token++) after[token] = lumilang_theme_rgb_at(token);
    lumilang_retheme(before, after, count);
    return now;
}

static const char *s_loaded_doc, *s_loaded_state;   /* what --rebuild-at loads again: the document and the last state it was given */

/* --rebuild-at DPI@MS: the dpi becomes DPI and the document is loaded again; the keys `when` reads moved, so the same document is built again with its looks carried. */
static int64_t rebuild_one(int64_t now, const struct touch *rebuild)
{
    lumilang_report_t report;
    lumilang_set_dpi(atoi(rebuild->id));
    if (lumilang_load(s_loaded_doc, s_loaded_state, &report) != ESP_OK) fprintf(stderr, "render_harness: --rebuild-at: the document was refused\n");
    return now;
}

static int64_t touch_one(int64_t now, const struct touch *t)
{
    if (t->code == LV_EVENT_KEY) return key_one(now, t);
    if (t->code == LV_EVENT_FOCUSED) return focus_one(now, t);
    if (t->code == LV_EVENT_STYLE_CHANGED) return theme_one(now, t);
    if (t->code == LV_EVENT_SIZE_CHANGED) return rebuild_one(now, t);
    if (!touch_point(t, &s_pointer_at)) {
        fprintf(stderr, "render_harness: no node '%.*s' to touch\n", (int) t->len, t->id);
        return now;
    }
    if (!s_pointer_touched) lv_timer_reset(s_pointer);   /* a held press's reads keep their phase from the first touch */
    s_pointer_touched = true;
    s_pointer_down = t->code != LV_EVENT_RELEASED;
    pointer_read();
    if (t->code != LV_EVENT_CLICKED && t->code != LV_EVENT_LONG_PRESSED) return now;   /* --down, --move: the finger stays; --up: lifted */
    if (t->code == LV_EVENT_LONG_PRESSED) {
        now = pump_ms(now, now + LONG_PRESS);
        pointer_read();
    }
    s_pointer_down = false;
    pointer_read();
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

/* --layer: the document up as a host layer, no document on the screen, so a --theme-at recolours it in place. @req UI-162 */
static bool s_layer;

/* --state array step `i`, --step-ms after the one before it. */
static esp_err_t render_step(const char *doc_json, int i, lumilang_report_t *rep, int64_t *now)
{
    *now = pump_ms(*now, (i + 1) * s_step_ms);
    return s_split ? lumilang_patch(s_state_step[i], rep)
         : s_layer ? lumilang_layer_load("host", doc_json, s_state_step[i], rep)
                   : lumilang_load(doc_json, s_state_step[i], rep);
}

/* --verdict: what the renderer made of the document, one line on stderr for lumilang/fuzz/differential.py; its pointer
 * width picks the CAP-1 table lumilangcheck charges beside it. @req CI-34 @req CAP-1 */
static bool s_verdict;
static size_t s_pool_limit;   /* --pool: the LVGL pool another board has, held from a larger one */

/* `pool`: the pool before the load. pool_need is the pool a load's own blocks may take (lumilang_budget.inc), the same for
 * every document, pool_used what the load holds after it, both in the pool's free bytes (CAP-1). */
static void verdict_print(esp_err_t result, const lumilang_report_t *report, const lumilang_guard_t *before, const lv_mem_monitor_t *pool)
{
    lumilang_guard_t after = lumilang_guard();
    lv_mem_monitor_t now;
    lv_mem_monitor(&now);
    size_t need = lumilang_pool_debug_load_bytes();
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

/* The pool cut to `limit` bytes as a board with that pool has it: the rest held. The node ceiling is the records' own
 * (lumilang_max_nodes()), the same whatever the pool. */
static void pool_hold(size_t limit)
{
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    limit = limit ? (size_t) HOST_POOL_BYTES((uint64_t) limit) : 0;   /* a board's pool, grown as lv_host_pool.h grows it */
    if (!limit || limit >= monitor.total_size) return;
    if (!lv_malloc(monitor.total_size - limit)) {
        fprintf(stderr, "render_harness: --pool %zu: could not hold the rest of the pool\n", limit);
        exit(2);
    }
}

/* --heap: LumiLang's heap with BYTES of room above LUMINODE_HEAP_RESERVE, as a board with that much free for documents has
 * it. A records build keeps its records there, not in the pool, so that is where it refuses a document past its room
 * (F110). LumiLang's own bytes are cmp_heap.c's count; a --sanitize build links none and counts every allocation since the
 * load began, a little more than LumiLang's. @req CAP-1 @req CAP-6 */
static size_t s_heap_room;
#if !defined(__SANITIZE_ADDRESS__) && defined(__has_feature)
#if __has_feature(address_sanitizer)
#define __SANITIZE_ADDRESS__ 1   /* clang names ASan here only */
#endif
#endif
#if defined(__SANITIZE_ADDRESS__)
size_t __sanitizer_get_current_allocated_bytes(void);   /* ASan's allocator, which gcc ships no header for */
static size_t s_heap_base;

static size_t heap_live(void)
{
    size_t now = __sanitizer_get_current_allocated_bytes();
    return now > s_heap_base ? now - s_heap_base : 0;
}

static void heap_mark(void)
{
    s_heap_base = __sanitizer_get_current_allocated_bytes();
}

static bool heap_counted(void) { return true; }
#else
#pragma weak cmp_heap_read_lumilang

static size_t heap_live(void)
{
    cmp_heap_t lumilang;
    cmp_heap_read_lumilang(&lumilang);
    return lumilang.live;
}

static void heap_mark(void) {}

static bool heap_counted(void) { return cmp_heap_read_lumilang != NULL; }
#endif

static size_t heap_held_free(void)
{
    size_t cap = s_heap_room + LUMINODE_HEAP_RESERVE, live = heap_live();
    return cap > live ? cap - live : 0;
}

static void heap_hold(size_t room)
{
    if (!room) return;
    if (!heap_counted()) {
        fprintf(stderr, "render_harness: --heap %zu: this build counts no heap\n", room);
        exit(2);
    }
    s_heap_room = (size_t) HOST_HEAP_BYTES((uint64_t) room);   /* a board's room, grown as lv_host_pool.h grows it */
    luminode_heap_free = heap_held_free;
}

bool lumilang_records_reason_debug(unsigned index, const char **name, unsigned *nodes);

/* @@RECORDS, one line on stderr for a script after every load: the documents the records-only build refused since the
 * start and, when this load was one of them, its reasons, each with the nodes that have it. @req UI-157 */
static void records_report(unsigned refused_before)
{
    unsigned refused = lumilang_records_refused(NULL), nodes = 0;
    const char *name = NULL;
    fprintf(stderr, "@@RECORDS {\"refused\":%u,\"reasons\":[", refused);
    for (unsigned index = 0; refused > refused_before && lumilang_records_reason_debug(index, &name, &nodes); index++)
        fprintf(stderr, "%s[\"%s\",%u]", index ? "," : "", name, nodes);
    fputs("]}\n", stderr);
}

/* The document and its --state steps loaded; with --verdict, what the load made of it on stderr. */
static esp_err_t load_document(const char *doc_json, lumilang_report_t *report, int64_t *now)
{
    lumilang_guard_t guard_before = lumilang_guard();
    lv_mem_monitor_t pool_before;
    lv_mem_monitor(&pool_before);
    unsigned refused_before = lumilang_records_refused(NULL);
    heap_mark();
    if (s_keys) keypad_open();
    static const char *const host_layer[] = { "host" };
    if (s_layer) lumilang_layers_name(host_layer, 1);
    esp_err_t result = s_split ? lumilazy_load(&s_bundle, s_state_json, &s_lazy_config, report)
                     : s_layer ? lumilang_layer_load("host", doc_json, s_state_json, report)
                               : lumilang_load(doc_json, s_state_json, report);
    for (int step = 0; result == ESP_OK && !s_state_keyed && step < s_n_state_steps; step++)
        result = render_step(doc_json, step, report, now);
    s_loaded_doc = doc_json;
    s_loaded_state = s_n_state_steps && !s_state_keyed ? s_state_step[s_n_state_steps - 1] : s_state_json;
    if (s_verdict) verdict_print(result, report, &guard_before, &pool_before);
    records_report(refused_before);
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

static bool render_document(const char *doc_json, int w, int h, int dpi,
                            const char *shape, const char *display,
                            const char *assets_dir, const char *out_path,
                            uint8_t **png_bytes, size_t *png_len)
{
    warn_unbindable_paint_keys(doc_json);

    /* @lv-obj-del RD2 clear_images: lv_obj_delete -> display_open */
    display_open(w, h, dpi, shape);
    lumilang_set_seed(1);
    host_clock_set_us(0);

    lumilang_report_t rep;
    int64_t now = 0;
    if (s_events) lumilang_on_event(event_print);
    counters_start();
    esp_err_t result = load_document(doc_json, &rep, &now);
    if (result != ESP_OK) {
        fprintf(stderr, "render_harness: lumilang_load: %s\n", esp_err_to_name(result));
        return false;
    }

    overlay_images(assets_dir);

    /* Settled is 1000 ms - past the end of every role in lumilang-tools/packages/lumilangcheck/motion.json.
     * The clock is ours, so the frame at a --tick is reproducible. @req UI-35 */
    int n0;
    uint32_t frames0, visits0;
    (void) lumilang_looks_debug(&n0, &n0, &frames0, &visits0, &n0);
    pump_ms(touch_all(press_and_release(now)), s_tick_ms);
    lumilang_refresh_now();
    if (s_builds) fprintf(stderr, "@@BUILDS %d\n", lumilang_builds_debug());
    if (s_split) split_report();
    if (s_looks) looks_report(frames0, visits0);
    counters_report(rep.nodes);

#ifdef LABEL_CHECK
    if (s_label_check && out_path && !label_check_to_file(s_rgb, w, h, out_path)) {
        fprintf(stderr, "render_harness: the label check could not run\n");
        return false;
    }
#endif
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
    fprintf(stderr,
        "usage: render_harness --doc FILE|- --size WxH --out FILE.png\n"
        "                      [--dpi N] [--shape rect|round] [--scale F]  (F: the text size setting, 0.5 to 2)\n"
        "                      [--display colour|grey|mono|palette]\n"
        "                      [--color rgb565|rgb565s|i1|l8]  (the board's colour format, rgb565)\n"
        "                      [--theme DIRECTION-MODE]  (lumen-dark; the compiled default when unstated)\n"
        "                      [--theme-display colour|grey|mono|palette]  (the theme's display class: mono is an e-paper's)\n"
        "                      [--assets DIR] [--tick MS] [--state FILE]\n"
        "                      [--step-ms MS]  (a --state array's steps MS apart)\n"
        "                      [--press ID[,ID...]]  (held down from the first frame)\n"
        "                      [--builds]  (@@BUILDS n on stderr: screen builds, a patch is none)\n"
        "                      [--looks]  (@@LOOKS on stderr: the looks' heap, nodes, and the frames' visits)\n"
        "                      [--counters]  (@@COUNTERS on stderr: pixels, pool and engine counts, and @@PIXEL_METER: pixels rasterised by kind, MEA-8)\n"
        "                      [--events]  (@@EVENT on stderr: what the document reports, a change with its number)\n"
        "                      [--epoch MS]  (the ms tick starts at MS: 4294966296 is 1 s short of its wrap)\n"
        "                      [--partial]  (the board's two 40-line bands, RENDER_MODE_PARTIAL)\n"
        "                      [--band LINES]  (--partial with bands LINES tall)\n"
        "                      [--direct]  (two whole-screen buffers, RENDER_MODE_DIRECT, kept in step by LUMILANG_DIRECT_DISPLAY)\n"
        "                      [--release MS]  (the pressed ids let go at MS)\n"
        "                      [--tap ID@MS[,...]] [--hold ID@MS[,...]]  (a click / long press at MS; ID or X:Y in px)\n"
        "                      [--down ID@MS]  (a finger down at MS and kept there: a live press after the build)\n"
        "                      [--move ID@MS[,...]]  (the finger, still down, moves there at MS: a drag, swipe or scroll)\n"
        "                      [--up ID@MS]  (the finger lifted off that node at MS: a press of a given length)\n"
        "                      [--theme-at NAME@MS[,...]]  (the theme NAME, as --theme says it, derived at MS and the live screen recoloured)\n"
        "                      [--rebuild-at DPI@MS[,...]]  (the dpi becomes DPI and the document is loaded again at MS: a size-class change, its looks carried)\n"
        "                      [--key ROLE@MS[,...]]  (a keypad key at MS: next prev jump_next jump_prev act back home up down left right; turn+N or turn-N: N clicks of a knob; state: the --state array's next step)\n"
        "                      [--focus ACTION@MS[,...]]  (the panel's ring calls at MS: show hide hold release idles off group; focus starts animated)\n"
        "                      [--dump FILE.json]  (the laid-out tree, flat, parent-linked)\n"
        "                      [--label-check]  (OUT.labels.json beside --out: each text's contrast and covered ink; only in build.py --label-check's render_harness-labels)\n"
        "                      [--split [--lazy] [--budget BYTES]]  (--doc is a split bundle: lumilazy.h)\n"
        "                      [--layer]  (--doc up as a host layer over an empty screen: --theme-at recolours it in place)\n"
        "                      [--verdict]  (@@VERDICT {...} on stderr: the load's result, report and guard counts)\n"
        "                      [--pool BYTES]  (an LVGL pool of BYTES, as a board with that pool has, e.g. 32768)\n"
        "                      [--heap BYTES]  (LumiLang's heap with a board's BYTES of room above its reserve, where records live)\n"
        "                      [--psram-free BYTES]  (PSRAM free for `cache` copies; 0 as a board with none, which keeps none)\n"
        "       render_harness --phases --doc FILE [--size WxH] [--state FILE]  (@@PHASES: build, draw, intro, patch to the second\n"
        "                      reading, settle, each a ph_ symbol for callgrind; no picture)\n"
        "       render_harness --serve PORT [--assets DIR]\n"
        "       render_harness --probe FILE [--size WxH]  (one document a line; @@PROBE pixel, tree and touch hashes, ignored_props, reads)\n");
}

/* --dump's own write, kept out of run_cli() so a failure there (a bad path,
 * a full disk) is its own message rather than read as the render itself
 * having failed. The screen's plane - render_document() just loaded it
 * there - not lumilang_dump_tree(): no top layer, no @@TEMPLATE blocks, the
 * one tree this tool ever has. */
static bool write_dump(const char *dump_path)
{
    FILE *f = fopen(dump_path, "wb");
    if (!f) { fprintf(stderr, "render_harness: cannot write %s\n", dump_path); return false; }
    lumilang_dump_json(f);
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
/* --probe: per document line, the pixels', tree's and touch's hashes, ignored_props and (-trace) each key's reads. @req FMT-24 */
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
    lumilang_dump_json(stream);
    fclose(stream);
    uint32_t hash = lumim_fnv(LUMIM_FNV0, text, length);
    free(text);
    return hash;
}

/* --probe's touch reading: a key a renderer reads only when a finger is down (`hit`, `zone`, `drag`, `touch-action`)
 * changes no build, so a press on a grid over the screen, a drag and a hold from the probe's centre are hashed: what
 * took each press, what claims it, what the document reported, and the tree the gestures leave. */
#define PROBE_TOUCH_STEP 20   /* px; a hit shape under 20 px across can fall between two points */
static uint32_t s_probe_touch;

static void probe_mix(const void *bytes, size_t length) { s_probe_touch = lumim_fnv(s_probe_touch, bytes, length); }

static void probe_event(const lumilang_event_t *event)
{
    char line[160];
    int length = snprintf(line, sizeof line, "%d %s %s %.6g %s", (int) event->kind, event->verb ? event->verb : "",
                          event->from ? event->from : "", event->value, event->text && !event->secret ? event->text : "");
    probe_mix(line, length > 0 ? (size_t) length : 0);
}

/* One finger down at (x, y) for `hold_ms`, moved by (dx, dy) in 8 px steps, then lifted; the clock where it leaves it. */
static int64_t probe_gesture(int64_t now, int32_t x, int32_t y, int32_t dx, int32_t dy, int64_t hold_ms)
{
    char id[64], verb[64];
    lumilang_input(x, y, true, (uint32_t) now);
    bool held = lumilang_tree_pressed_debug(id, sizeof id, verb, sizeof verb);
    unsigned claims = lumilang_claims_at(x, y);
    probe_mix(&claims, sizeof claims);
    probe_mix(held ? id : "-", held ? strlen(id) : 1);
    probe_mix(held ? verb : "", held ? strlen(verb) : 0);
    if (hold_ms) now = pump_ms(now, now + hold_ms);
    int steps = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / 8;
    for (int step = 1; step <= steps; step++) {
        now = pump_ms(now, now + 16);
        lumilang_input(x + dx * step / steps, y + dy * step / steps, true, (uint32_t) now);
    }
    lumilang_input(x + dx, y + dy, false, (uint32_t) now);
    lumilang_keyboard_back();   /* a field's keyboard would take every press after it */
    return now;
}

static uint32_t probe_touch(int width, int height)
{
    s_probe_touch = LUMIM_FNV0;
    lumilang_on_event(probe_event);
    int64_t now = s_tick_ms;
    for (int32_t y = PROBE_TOUCH_STEP / 2; y < height; y += PROBE_TOUCH_STEP)
        for (int32_t x = PROBE_TOUCH_STEP / 2; x < width; x += PROBE_TOUCH_STEP) now = probe_gesture(now, x, y, 0, 0, 0);
    lv_area_t box = { 0, 0, width - 1, height - 1 };
    (void) lumilang_tree_find_debug("probe", 5, &box);
    int32_t x = (box.x1 + box.x2) / 2, y = (box.y1 + box.y2) / 2;
    now = probe_gesture(now, x, y, 40, 24, 0);
    now = probe_gesture(now, x, y, 0, 160, 0);   /* down the screen: a pull, read only at its lift (UI-207) */
    now = probe_gesture(now, x, y, 0, 0, LONG_PRESS);
    lumilang_on_event(NULL);
    uint32_t tree = dump_hash();
    probe_mix(&tree, sizeof tree);
    return s_probe_touch;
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
        int ignored = report ? report->ignored_props : -1;
        uint32_t pixels = ok ? lumim_fnv(LUMIM_FNV0, s_rgb, (size_t) width * height * 3) : 0, tree = ok ? dump_hash() : 0;
        printf("@@PROBE %d %s %08x %08x %08x %d", index, ok ? "ok" : "failed", (unsigned) pixels, (unsigned) tree,
               (unsigned) (ok ? probe_touch(width, height) : 0), ignored);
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

/* --------------------------------------------------------------- phases -- */
/* --phases: each phase a noinline ph_ symbol whose inclusive Ir tools/enginegate.py reads; the flush only counts. @req CI-64 */
static uint64_t s_phase_pixels;
static int64_t s_phase_ms;
static volatile int s_phase_tag;

static void flush_counted(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    (void) px;
    s_phase_pixels += (uint64_t) lv_area_get_size(area);
    lv_display_flush_ready(disp);
}

static __attribute__((noinline)) esp_err_t ph_build(const char *doc, lumilang_report_t *report)   // namecheck: ok ph_ is the phase prefix callgrind readers match
{
    return lumilang_load(doc, s_state_json, report);
}

static __attribute__((noinline)) void ph_draw(void)   // namecheck: ok ph_ is the phase prefix callgrind readers match
{
    lumilang_refresh_now();
}

static __attribute__((noinline)) esp_err_t ph_patch(lumilang_report_t *report)   // namecheck: ok ph_ is the phase prefix callgrind readers match
{
    return s_n_state_steps ? lumilang_patch(s_state_step[0], report) : ESP_OK;
}

/* @cost O(frames) frame passes; bounded: 30 */
static void phase_frames(int frames)
{
    for (int frame = 0; frame < frames; frame++) {
        s_phase_ms += 33;
        host_clock_set_us(1000 * s_phase_ms);
        lv_timer_handler();
    }
}

/* Distinct tags, or identical-code folding merges the two into one symbol. */
static __attribute__((noinline)) void ph_intro(void) { s_phase_tag = 1; phase_frames(30); }   // namecheck: ok ph_ is the phase prefix callgrind readers match
static __attribute__((noinline)) void ph_settle(void) { s_phase_tag = 2; phase_frames(30); }   // namecheck: ok ph_ is the phase prefix callgrind readers match

static int run_phases(const char *doc_path, const char *size, int dpi, const char *shape)
{
    int w = 0, h = 0;
    if (sscanf(size, "%dx%d", &w, &h) != 2 || w < 1 || h < 1) {
        fprintf(stderr, "render_harness: not a geometry: %s\n", size);
        return 2;
    }
#if defined(__SANITIZE_ADDRESS__)
    (void) dpi; (void) shape;
    fprintf(stderr, "render_harness: --phases: a sanitiser build measures nothing a board runs\n");
    return 2;
#else
    if (!heap_counted()) { fprintf(stderr, "render_harness: --phases: this build counts no heap\n"); return 2; }
    int status = 0;
    char *doc = read_doc(doc_path, &status);
    if (!doc) return status;
    display_open(w, h, dpi, shape);
    lv_display_set_flush_cb(s_disp, flush_counted);
    lumilang_set_seed(1);
    host_clock_set_us(0);
    (void) lumilang_theme_cfg();   /* derived before the build, as a panel's boot does */
    lumilang_report_t report = { 0 };
    esp_err_t result = ph_build(doc, &report);
    size_t heap_after_build = heap_live();
    if (result == ESP_OK) {
        ph_draw();
        uint64_t draw_pixels = s_phase_pixels;
        ph_intro();
        result = ph_patch(&report);
        uint64_t before_patch = s_phase_pixels;
        ph_settle();
        cmp_heap_t lumilang;
        cmp_heap_read_lumilang(&lumilang);
        printf("@@PHASES {\"ok\":%s,\"nodes\":%d,\"heap_after_build\":%zu,\"heap_peak\":%zu,\"draw_px\":%llu,\"settle_px\":%llu}\n",
               result == ESP_OK ? "true" : "false", report.nodes, heap_after_build, lumilang.peak,
               (unsigned long long) draw_pixels, (unsigned long long) (s_phase_pixels - before_patch));
    } else {
        printf("@@PHASES {\"ok\":false,\"err\":\"%s\"}\n", esp_err_to_name(result));
    }
    free(doc);
    return result == ESP_OK ? 0 : 3;
#endif
}

/* ------------------------------------------------------------------ main -- */

struct cli_args {
    const char *doc, *size, *shape, *display, *assets, *out, *dump, *probe;
    bool phases;
    int dpi, serve_port, cycle;
    const char *script;   /* --cycle's steps: run_script() */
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
    if (!strcmp(a, "--scale") && i + 1 < argc) {   /* lumilang_set_scale() keeps 1 past 0.5..2: say so, not draw at 1 */
        s_text_scale = (float) atof(argv[i + 1]);
        if (!(s_text_scale >= 0.5f && s_text_scale <= 2.0f)) { fprintf(stderr, "--scale is 0.5 to 2, not %s\n", argv[i + 1]); exit(2); }
        return i + 1;
    }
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
    if (!strcmp(a, "--phases"))                  { o->phases = true; return i; }
    return -1;
}

/* LVGL's timers and running animations: what a cycle must hand back (the host's LVGL builds no objects). */
static void lvgl_counts(unsigned *timers, unsigned *animations)
{
    *timers = 0;
    for (lv_timer_t *timer = lv_timer_get_next(NULL); timer; timer = lv_timer_get_next(timer)) ++*timers;
    *animations = lv_anim_count_running();
}

/* @req MEA-4
 * --cycle N --doc A,B,...: one display kept up, each document replaced by the next, then cleared
 * (a blank screen loaded, the tracked one deleted), N times; `@@MEM` per stage, the pools' bytes in use.
 * --cycle-draw also draws each document and runs 600 ms of its clock before the next. */
static bool s_cycle_draw;
static void mem_line(int cycle, const char *stage)
{
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    struct mallinfo2 mi = mallinfo2();
    unsigned timers, animations;
    lvgl_counts(&timers, &animations);
    printf("@@MEM cycle=%d stage=%s lv_used=%u lv_free_biggest=%u lv_frag=%u libc_used=%zu heap_live=%zu timers=%u anims=%u\n",
           cycle, stage, (unsigned) (m.total_size - m.free_size), (unsigned) m.free_biggest_size, (unsigned) m.frag_pct,
           mi.uordblks, heap_counted() ? heap_live() : 0, timers, animations);
}

static int run_script(int cycles, const char *path, const char *size, int dpi, const char *shape);

static int run_cycle(int cycles, const char *docs, const char *size, int dpi, const char *shape, const char *script)
{
    if (script) return run_script(cycles, script, size, dpi, shape);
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
    free(list);
    display_open(w, h, dpi, shape);
    mem_line(0, "boot");
    int64_t clock_ms = 0;
    for (int cycle = 1; cycle <= cycles; cycle++) {
        lumilang_report_t rep;
        for (int i = 0; i < k; i++) {
            esp_err_t err = lumilang_load(text[i], NULL, &rep);
            if (s_cycle_draw) {
                lumilang_refresh_now();
                clock_ms = pump_ms(clock_ms, clock_ms + 600);
                lumilang_refresh_now();
            }
            char stage[16];
            snprintf(stage, sizeof(stage), err == ESP_OK ? "doc%d" : "doc%d-%s", i, esp_err_to_name(err));
            mem_line(cycle, stage);
        }
        /* @lv-obj-del SW1 run_cycle.arm: lv_obj_create lv_obj_delete -> lumilang_unload */
        lumilang_unload();   /* the document and its trees dropped, as an update clears the glass */
        lumilang_resume();
        mem_line(cycle, "clear");
    }
    for (int text_index = 0; text_index < k; text_index++) free(text[text_index]);   /* left held, LeakSanitizer reports them and hides an engine leak */
    return 0;
}

/* --cycle N --script FILE: each cycle runs FILE's steps, one a line, `@@MEM` after each, named by the step (`mem NAME`
 * names one); every document is read once, before the first cycle. Steps: load PATH [STATE], patch STATE, theme NAME,
 * dpi N and turn (width and height swapped, as panel_rotation.c turns) each loading the document again, tap, down, move
 * and up at ID or X:Y, key NAME, wait MS, overlay PATH [STATE], overlay-patch STATE, overlay-close, layer leak PATH,
 * layer-close leak, unload, local PATH [STATE] (a document the host ships), held TEXT (the glass held for an update,
 * TEXT said on it, `\n` a new line, as ota_screen.c holds it), resume, shot PATH (the glass as a PNG), and leftovers NAME [PATH]
 * (with --partial: `@@LEFTOVERS NAME PIXELS X1 Y1 X2 Y2`, where the glass differs from a whole redraw of the same instant,
 * and that redraw as a PNG).
 * @req MEA-4 */
enum { SCRIPT_STEPS = 512, SCRIPT_TEXTS = 16, SCRIPT_LINE = 4096 };
static struct { char path[256]; char *text; } s_script_text[SCRIPT_TEXTS];
static int s_script_texts;

static const char *script_text(const char *path)
{
    for (int text_index = 0; text_index < s_script_texts; text_index++)
        if (!strcmp(s_script_text[text_index].path, path)) return s_script_text[text_index].text;
    FILE *file = s_script_texts < SCRIPT_TEXTS ? fopen(path, "rb") : NULL;
    char *text = file ? slurp_file(file) : NULL;
    if (file) fclose(file);
    if (!text) { fprintf(stderr, "render_harness: --script cannot read %s, or names more than %d documents\n", path, SCRIPT_TEXTS); exit(2); }
    snprintf(s_script_text[s_script_texts].path, sizeof s_script_text[0].path, "%s", path);
    s_script_text[s_script_texts].text = text;
    return s_script_text[s_script_texts++].text;
}

/* A step that feeds the glass: a finger, a key, time passing, a theme or a dpi; false when `verb` is none of them. */
static bool script_input(const char *verb, const char *first, int64_t *now)
{
    static const struct { const char *verb; lv_event_code_t code; } INPUTS[] = {
        { "tap", LV_EVENT_CLICKED }, { "down", LV_EVENT_PRESSED }, { "move", LV_EVENT_PRESSING }, { "up", LV_EVENT_RELEASED },
        { "key", LV_EVENT_KEY }, { "theme", LV_EVENT_STYLE_CHANGED }, { "dpi", LV_EVENT_SIZE_CHANGED },
    };
    if (!strcmp(verb, "wait")) {
        *now = pump_ms(*now, *now + atoi(first));
        return true;
    }
    for (size_t input = 0; input < sizeof INPUTS / sizeof INPUTS[0]; input++) {
        if (strcmp(verb, INPUTS[input].verb)) continue;
        struct touch touch = { first, strlen(first), *now, INPUTS[input].code };
        *now = touch_one(*now, &touch);
        return true;
    }
    return false;
}

/* `held TEXT`: the document unloaded once, then TEXT said on the ground, as ota_screen.c says an update's progress. */
static void script_held(const char *text)
{
    char said[SCRIPT_LINE];
    size_t length = 0;
    for (const char *at = text; *at && length + 1 < sizeof said; at++)
        said[length++] = at[0] == '\\' && at[1] == 'n' ? (at++, '\n') : *at;
    said[length] = '\0';
    if (!lumilang_unloaded()) lumilang_unload();
    lumilang_unload_notice(said);
}

/* `shot PATH`: what the glass shows now, as a PNG. */
static esp_err_t script_shot(const char *path)
{
    lumilang_refresh_now();
    return png_write_rgb(path, s_rgb, s_w, s_h) ? ESP_OK : ESP_FAIL;
}

/* `leftovers NAME`: a repaint's areas against a whole redraw at the same instant; the glass then keeps what it showed. */
static esp_err_t script_leftovers(const char *name, const char *redraw_path)
{
    lumilang_refresh_now();
    size_t bytes = (size_t) s_w * s_h * 3, pixels = 0;
    uint8_t *shown = malloc(bytes);
    if (!shown) return ESP_ERR_NO_MEM;
    memcpy(shown, s_rgb, bytes);
    lumilang_redraw();
    lumilang_refresh_now();
    lv_area_t differs = { s_w, s_h, -1, -1 };
    for (int y = 0; y < s_h; y++)
        for (int x = 0; x < s_w; x++) {
            size_t at = ((size_t) y * s_w + x) * 3;
            if (!memcmp(shown + at, s_rgb + at, 3)) continue;
            pixels++;
            differs = (lv_area_t) { LV_MIN(differs.x1, x), LV_MIN(differs.y1, y), LV_MAX(differs.x2, x), LV_MAX(differs.y2, y) };
        }
    bool written = !redraw_path || png_write_rgb(redraw_path, s_rgb, s_w, s_h);
    memcpy(s_rgb, shown, bytes);
    free(shown);
    printf("@@LEFTOVERS %s %zu %d %d %d %d\n", name, pixels, (int) differs.x1, (int) differs.y1, (int) differs.x2, (int) differs.y2);
    return written ? ESP_OK : ESP_FAIL;
}

/* A step that loads, patches or drops a document, or turns the glass; ESP_ERR_NOT_FOUND when `verb` is none of them. */
static esp_err_t script_document(const char *verb, const char *first, const char *word, const char *rest)
{
    lumilang_report_t report;
    if (!strcmp(verb, "load")) {
        static char state[SCRIPT_LINE];   /* `dpi` and `turn` load it again, after the step's line holds another */
        snprintf(state, sizeof state, "%s", rest ? rest : "");
        s_loaded_doc = script_text(word);
        s_loaded_state = rest ? state : NULL;
        return lumilang_load(s_loaded_doc, s_loaded_state, &report);
    }
    if (!strcmp(verb, "turn")) {   /* the resolution, a redraw, then the app laid out again */
        int turned_width = s_h;
        s_h = s_w;
        s_w = turned_width;
        lv_display_set_resolution(s_disp, s_w, s_h);
        lumilang_redraw();
        return s_loaded_doc ? lumilang_load(s_loaded_doc, s_loaded_state, &report) : ESP_OK;
    }
    if (!strcmp(verb, "patch")) return lumilang_patch(first, &report);
    if (!strcmp(verb, "local")) return lumilang_load_local(script_text(word), rest, &report);
    if (!strcmp(verb, "overlay")) return lumilang_overlay_load("leak", script_text(word), rest, &report);
    if (!strcmp(verb, "layer")) return lumilang_layer_load(word, script_text(rest ? rest : ""), NULL, &report);
    if (!strcmp(verb, "overlay-patch")) return lumilang_overlay_patch(first);
    if (!strcmp(verb, "overlay-close")) lumilang_overlay_close();
    else if (!strcmp(verb, "layer-close")) lumilang_layer_close(first);
    else if (!strcmp(verb, "unload")) { lumilang_unload(); lumilang_resume(); }
    else if (!strcmp(verb, "resume")) lumilang_resume();
    else if (!strcmp(verb, "held")) script_held(first);
    else if (!strcmp(verb, "shot")) return script_shot(first);
    else if (!strcmp(verb, "leftovers")) return script_leftovers(word, rest);
    else return ESP_ERR_NOT_FOUND;
    return ESP_OK;
}

/* One step; returns the clock where it leaves it. */
static int64_t script_step(int64_t now, char *line, char *stage, size_t stage_room)
{
    char *verb = line, *first = line + strcspn(line, " \t"), *rest;   /* `first`: all after the verb; `rest`: after its first word */
    if (*first) *first++ = '\0';
    rest = first + strcspn(first, " \t");
    char word[256];
    snprintf(word, sizeof word, "%.*s", (int) (rest - first), first);
    rest = *rest && rest[1] ? rest + 1 : NULL;
    snprintf(stage, stage_room, "%.40s", verb);
    if (!strcmp(verb, "mem")) snprintf(stage, stage_room, "%s", word);
    else if (!script_input(verb, first, &now)) {
        esp_err_t result = script_document(verb, first, word, rest);
        if (result == ESP_ERR_NOT_FOUND) { fprintf(stderr, "render_harness: --script has no step '%s'\n", verb); exit(2); }
        if (result != ESP_OK) snprintf(stage + strlen(stage), stage_room - strlen(stage), "-%s", esp_err_to_name(result));
    }
    return pump_ms(now, now + 16);
}

/* `script`'s steps, one a line, `#` lines and blank ones skipped; every document they name read now, and keys
 * switched on when one is pressed (focus starts before the build, as with --key). -1 past the limits. */
static int script_read(char *script, char **steps)
{
    int count = 0;
    for (char *line = strtok(script, "\n"); line; line = strtok(NULL, "\n")) {
        if (!*line || *line == '#') continue;
        if (count == SCRIPT_STEPS || strlen(line) >= SCRIPT_LINE) return -1;
        steps[count++] = line;
    }
    for (int step = 0; step < count; step++) {
        char *copy = strdup(steps[step]), *verb = strtok(copy, " \t"), *first = strtok(NULL, " \t");
        if (first && (!strcmp(verb, "load") || !strcmp(verb, "overlay") || !strcmp(verb, "local"))) script_text(first);
        char *layer_path = first && !strcmp(verb, "layer") ? strtok(NULL, " \t") : NULL;
        if (layer_path) script_text(layer_path);
        s_keys |= !strcmp(verb, "key");
        free(copy);
    }
    return count;
}

static int run_script(int cycles, const char *path, const char *size, int dpi, const char *shape)
{
    int width = 0, height = 0;
    FILE *file = fopen(path, "rb");
    static char *script, *steps[SCRIPT_STEPS];   /* held for the run: LeakSanitizer reads the harness too */
    script = file ? slurp_file(file) : NULL;
    if (file) fclose(file);
    int count = script && sscanf(size, "%dx%d", &width, &height) == 2 ? script_read(script, steps) : -1;
    if (count < 0) {
        fprintf(stderr, "render_harness: --script needs a file of at most %d steps, each under %d bytes, and --size\n",
                SCRIPT_STEPS, SCRIPT_LINE);
        return 2;
    }
    display_open(width, height, dpi, shape);
    static const char *const layers[] = { "leak", "sys_overlay" };   /* a `layer` step's NAME is "leak" */
    lumilang_layers_name(layers, 2);
    if (s_keys) keypad_open();
    if (s_events) lumilang_on_event(event_print);
    mem_line(0, "boot");
    int64_t now = 0;
    char line[SCRIPT_LINE], stage[300], named[320];
    for (int cycle = 1; cycle <= cycles; cycle++)
        for (int step = 0; step < count; step++) {
            snprintf(line, sizeof line, "%s", steps[step]);
            now = script_step(now, line, stage, sizeof stage);
            snprintf(named, sizeof named, "s%d.%s", step, stage);
            mem_line(cycle, named);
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
    if (strcmp(a, "--color") || i + 1 >= argc) return -1;
    if (!strcmp(argv[i + 1], "rgb565s")) s_cf = LV_COLOR_FORMAT_RGB565_SWAPPED;   /* fb_format.h knows no swapped board: another tool's flush would draw it wrong */
    else if (!fb_format_from(argv[i + 1], &s_cf)) {
        fprintf(stderr, "--color is rgb565, rgb565s, i1 or l8, not %s\n", argv[i + 1]);
        exit(2);
    }
    return i + 1;
}

/* --theme DIRECTION-MODE: set after main()'s unsets; hearth plus that direction's theme message draws the same.
 * --theme-display CLASS derives the palette for that display class, as the e-paper board's own boot does. */
static int parse_arg_theme(const char *a, int i, int argc, char **argv)
{
    if (i + 1 >= argc) return -1;
    if (!strcmp(a, "--theme")) setenv("LUMILANG_THEME", argv[i + 1], 1);
    else if (!strcmp(a, "--theme-display")) setenv("LUMILANG_THEME_DISPLAY", argv[i + 1], 1);
    else return -1;
    return i + 1;
}

#if !LUMILANG_THEME_DERIVE
/* A build that draws its baked default theme alone takes --theme and --theme-display for that theme and refuses any
 * other by its part's name, rather than draw the default in its place. @req UI-208 */
static bool theme_refused(void)
{
    const char *asked = getenv("LUMILANG_THEME"), *display_name = getenv("LUMILANG_THEME_DISPLAY");
    if (!asked && !display_name) return false;
    char name[32];
    snprintf(name, sizeof name, "%s", asked ? asked : lumilang_theme_cfg()->direction);
    char *dash = strrchr(name, '-');
    lumilang_mode_t mode = LUMILANG_MODE_DARK;
    if (dash && lumilang_theme_mode_from(dash + 1, &mode)) *dash = '\0';
    lumilang_display_t display = LUMILANG_DISPLAY_COLOUR;
    if (display_name) lumilang_theme_display_from(display_name, &display);
    if (lumilang_theme_set(name, LUMILANG_SEED_DEFAULT, mode, display, NULL)) return false;
    fprintf(stderr, "render_harness: --theme %s --theme-display %s: %s\n", asked ? asked : "-", display_name ? display_name : "-",
            lumilang_theme_error());
    return true;
}
#endif

/* @req UI-66 */
static int parse_arg_touch(const char *a, int i, int argc, char **argv)
{
    if (!strcmp(a, "--builds"))                  { s_builds = true; return i; }
    if (!strcmp(a, "--partial"))                 { s_partial = true; return i; }
    if (!strcmp(a, "--direct"))                  { s_direct = true; s_partial = false; return i; }
    if (!strcmp(a, "--band") && i + 1 < argc)    { s_partial = true; s_band = atoi(argv[i + 1]) > 0 ? atoi(argv[i + 1]) : 1; return i + 1; }
    if (!strcmp(a, "--looks"))                   { s_looks = true; return i; }
    if (!strcmp(a, "--counters"))                { s_counters = true; return i; }
    if (!strcmp(a, "--events"))                  { s_events = true; return i; }
    if (!strcmp(a, "--epoch") && i + 1 < argc)   { s_epoch_ms = (uint32_t) strtoul(argv[i + 1], NULL, 0); return i + 1; }
    static const struct { const char *name; lv_event_code_t code; } touches[] = {
        { "--tap", LV_EVENT_CLICKED }, { "--hold", LV_EVENT_LONG_PRESSED }, { "--down", LV_EVENT_PRESSED },
        { "--move", LV_EVENT_PRESSING }, { "--up", LV_EVENT_RELEASED }, { "--key", LV_EVENT_KEY }, { "--focus", LV_EVENT_FOCUSED },
        { "--theme-at", LV_EVENT_STYLE_CHANGED }, { "--rebuild-at", LV_EVENT_SIZE_CHANGED },
    };
    for (size_t flag = 0; flag < sizeof touches / sizeof touches[0]; flag++) {
        if (!strcmp(a, touches[flag].name) && i + 1 < argc) {
            touch_parse(argv[i + 1], touches[flag].code);
            return i + 1;
        }
    }
    return -1;
}

/* @req MEA-4 */
static int parse_arg_split(const char *a, int i, int argc, char **argv)
{
    if (!strcmp(a, "--split"))                  { s_split = true; return i; }
    if (!strcmp(a, "--layer"))                  { s_layer = true; return i; }
    if (!strcmp(a, "--lazy"))                   { s_lazy_config.lazy = true; return i; }
    if (!strcmp(a, "--budget") && i + 1 < argc) { s_lazy_config.budget = (uint32_t) atol(argv[i + 1]); return i + 1; }
    return -1;
}

/* @req DES-4 */
/* In a build without the check the flag is refused as an unknown one, never ignored. */
static int parse_argument_label_check(const char *argument, int position)
{
#ifdef LABEL_CHECK
    if (!strcmp(argument, "--label-check")) { s_label_check = true; return position; }
#endif
    return -1;
}

/* @req CI-34 */
static int parse_arg_verdict(const char *a, int i, int argc, char **argv)   // namecheck: ok the parse_arg_* signature
{
    if (!strcmp(a, "--verdict"))              { s_verdict = true; return i; }
    if (!strcmp(a, "--pool") && i + 1 < argc) { s_pool_limit = (size_t) atol(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--heap") && i + 1 < argc) { s_heap_room = (size_t) atol(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--psram-free") && i + 1 < argc) { lumilang_cache_psram = strtoull(argv[i + 1], NULL, 10); return i + 1; }
    return parse_argument_label_check(a, i);
}

static int parse_arg_cycle(const char *a, int i, int argc, char **argv, struct cli_args *o)
{
    if (!strcmp(a, "--cycle") && i + 1 < argc)   { o->cycle = atoi(argv[i + 1]); return i + 1; }
    if (!strcmp(a, "--script") && i + 1 < argc)  { o->script = argv[i + 1]; return i + 1; }
    if (!strcmp(a, "--cycle-draw"))               { s_cycle_draw = true; return i; }
    return -1;
}

/* @req UI-205 build.py --exact-motion 1 draws moving edges as a phone's wallpaper does; every other build as a panel. */
static void motion_edges_set(void)
{
#if LUMILANG_EXACT_MOTION
    lumilang_set_exact_motion(true);
#endif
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
    if (s_cf == LV_COLOR_FORMAT_I1) s_partial = s_direct = false;   /* the e-paper board draws FULL */
    if (s_direct && s_cf != LV_COLOR_FORMAT_NATIVE) {
        fprintf(stderr, "render_harness: --direct draws the native format only\n");
        return 2;
    }
#if !LUMILANG_THEME_DERIVE
    if (theme_refused()) return 2;
#endif

    lv_init();
    motion_edges_set();
    lv_tick_set_cb(tick_cb);
    pool_hold(s_pool_limit);
    heap_hold(s_heap_room);

    if (args.cycle > 0) return run_cycle(args.cycle, args.doc, args.size, args.dpi, args.shape, args.script);
    if (args.serve_port >= 0) return run_server(args.serve_port, args.assets);
    if (args.probe) return run_probe(args.probe, args.size, args.dpi, args.shape);
    if (args.phases) return run_phases(args.doc, args.size, args.dpi, args.shape);
    return run_cli(args.doc, args.size, args.dpi, args.shape, args.display,
                   args.assets, args.out, args.dump);
}
