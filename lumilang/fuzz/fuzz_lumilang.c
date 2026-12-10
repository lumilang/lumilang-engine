/* @req DEV-21
 * @req DEV-23
 *
 * libFuzzer targets: the real lumilang.c on the real host LVGL at 480x480 under ASan+UBSan, one per
 * -DFUZZ_TARGET_<NAME> (fuzz_lumilang.py); README.md's table says what each target's input is.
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
#include "lumilang_icons.h"

void host_clock_set_us(int64_t us);

#define WIDTH 480
#define HEIGHT 480
#define DPI 160   /* the 4848S040: 480 px across a 76 mm square */

static int64_t s_ms;
static lv_display_t *s_disp;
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
void cost_probe_flushed(const lv_area_t *area) __attribute__((weak));   /* cost_probe.c's, in the targets that link it */
static void flush_ready(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    (void) pixels;
    s_flushes++;
    if (cost_probe_flushed) cost_probe_flushed(area);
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

static void pointer_read(void)
{
    lumilang_input(s_at.x, s_at.y, s_down, lv_tick_get());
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
    size_t band = (size_t) WIDTH * 40 * 2;
    s_buf = malloc(band * 2);
    s_disp = lv_display_create(WIDTH, HEIGHT);
    lv_display_set_flush_cb(s_disp, flush_ready);
    lv_display_set_buffers(s_disp, s_buf, s_buf + band, (uint32_t) band, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_default(s_disp);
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
        lumilang_refresh_now();
    }
    stages_count(result, &report, flushes_before);
}

static __attribute__((unused)) void drag(int x0, int y0, int dx, int dy, int steps)
{
    s_at = (lv_point_t) { x0, y0 };
    s_down = true;
    pointer_read();
    for (int step = 1; step <= steps; step++) {
        s_at = (lv_point_t) { x0 + dx * step / steps, y0 + dy * step / steps };
        pointer_read();
        frames(1);
    }
    s_down = false;
    pointer_read();
    frames(1);
    lumilang_refresh_now();
}

#if defined(FUZZ_TARGET_DOC)
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)   // namecheck: ok libFuzzer's entry point
{
    setup();
    char *doc = text_of(data, size);
    size_t doc_length = strlen(doc);
    const char *state = doc_length + 1 < size ? doc + doc_length + 1 : NULL;
    render(doc, state);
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
        lumilang_refresh_now();
    }
    stages_count(result, &rep, flushes_before);
    free(all);
    return 0;
}

#elif defined(FUZZ_TARGET_SEQ)
/* @req CI-35
 *
 * A document loaded with its state, then a script, one step a part: `{...}` a patch, `values {...}`, `shared {...}`
 * (stamped), `echo`, `time MS`, `tap T`, `hold T MS`, `drag T DX DY MOVES [PATCH]` (T an id, `#N` the n-th touchable widget of the first rows,
 * `@X,Y` in thousandths), `key ROLE`, `turn N`, `type TEXT`, `back`, `keyback`, `swipe DIR`, `reload`, `unload`
 * (lumilang/fuzz/README.md). A rule a script must never break aborts as `lumilang-seq: RULE`.
 */
#include <math.h>
#include <stdarg.h>
#include <time.h>
#include "lumilang_doc.h"
#include "lumilang_input.h"
#include "luminode.h"

#define SCRIPT_STEPS     64
#define FRAMES_MAX       300    /* lv_timer_handler calls an input may spend */
#define SCRIPT_SECONDS   2.5    /* then the rest is skipped: a turning 3D scene costs 65 ms a frame under ASan */
#define TAP_EVENTS_MAX   16     /* a set's emit reports each key it wrote */
#define TAP_SETS_MAX     64
#define HOLD_STEPS_MAX   (50 + 3)   /* reads that emitted or set: LUMILANG_REPEAT_MAX repeats, the press and the hold */
#define PATCH_EVALUATIONS_MAX  200000u    /* state reads and points one patch and its frame evaluate */
#define FRAME_LAYOUTS    256u       /* boxes one frame lays out past four per widget */
#define TARGETS_MAX      256
#define TARGET_ROWS_MAX  512   /* hazard: lumilang_dump_row() walks from the first record, so a whole read is quadratic */

static int s_frames_left, s_widgets;
static struct timespec s_started;
static unsigned s_events;
static bool s_dragged;   /* a drag's fling may land, and report, steps later */
static struct { char from[LUMILANG_LOCAL_KEY]; double value; bool valued; unsigned stamp; } s_emitted;

static void violation(const char *rule, const char *format, ...) __attribute__((format(printf, 2, 3), noreturn));
static void violation(const char *rule, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    fprintf(stderr, "ERROR: lumilang-seq: %s: ", rule);
    vfprintf(stderr, format, arguments);
    fputc('\n', stderr);
    va_end(arguments);
    abort();
}

/* As the panel publishes an emit: a shared key's gets its stamp, kept for `echo`. */
static void event_seen(const lumilang_event_t *event)
{
    s_events++;
    s_emitted.valued = event->kind == LUMILANG_EVENT_VALUE && event->from;
    if (!s_emitted.valued) return;
    snprintf(s_emitted.from, sizeof s_emitted.from, "%s", event->from);
    s_emitted.value = event->value;
    char origin;
    s_emitted.stamp = lumilang_stamp_emit(event->from, &origin);
}

static void sequence_setup(void)
{
    static bool done;
    if (done) return;
    done = true;
    lumilang_focus_start(false, true);
    lumilang_on_event(event_seen);
    lv_timer_pause(lv_display_get_refr_timer(s_disp));   /* drawn once a step, by refresh(): a 3D scene is slow */
}

static void layouts_bounded(uint32_t before)
{
    uint32_t laid = lumilang_layout_debug_count() - before;
    if (laid > 4u * (uint32_t) s_widgets + FRAME_LAYOUTS)
        violation("layout-unsettled", "%u boxes laid out in one frame of %d widgets", laid, s_widgets);
}

static double seconds_spent(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double) (now.tv_sec - s_started.tv_sec) + (double) (now.tv_nsec - s_started.tv_nsec) / 1e9;
}

/* `count` frames `ms` apart, each laying out a bounded number of boxes; none once the input's time is spent. */
static void advance(int count, int ms)
{
    for (; count > 0 && s_frames_left > 0; count--, s_frames_left--) {
        if (seconds_spent() > SCRIPT_SECONDS) {
            s_frames_left = 0;
            return;
        }
        uint32_t before = lumilang_layout_debug_count();
        s_ms += ms;
        host_clock_set_us(s_ms * 1000);
        lv_timer_handler();
        layouts_bounded(before);
    }
}

static void refresh(void)
{
    uint32_t before = lumilang_layout_debug_count();
    lumilang_refresh_now();
    layouts_bounded(before);
}

static bool load(const char *doc, const char *state)
{
    lumilang_report_t report;
    unsigned flushes_before = s_flushes;
    lumilang_err_t result = lumilang_load(doc, state, &report);
    if (result == LUMILANG_OK) {
        s_widgets = report.nodes;
        if (report.depth > LUMILANG_MAX_DEPTH)
            violation("depth-unbounded", "a document nesting %d deep was built", report.depth);
        advance(2, 16);
        refresh();
    }
    stages_count(result, &report, flushes_before);
    return result == LUMILANG_OK;
}

typedef struct {
    lv_area_t areas[TARGETS_MAX];
    int count;
} targets_t;

/* Every shown clickable record row of the screen or the `top` plane, as the dump lists them: what `#N` counts. */
static void targets_collect(bool top, targets_t *targets)
{
    lumilang_dump_record_t row;
    /* @lv-obj-del FZ1 targets_collect.arm: lv_obj_has_flag*2 lv_obj_get_child_count lv_obj_get_child -> lumilang_dump_row */
    for (int index = 0; index < TARGET_ROWS_MAX && targets->count < TARGETS_MAX && lumilang_dump_row(top, index, &row); index++)
        if (row.clickable && !row.hidden) targets->areas[targets->count++] = row.area;
}

static int32_t clamped(int32_t value, int32_t limit) { return value < 0 ? 0 : value >= limit ? limit - 1 : value; }

static lv_point_t centre_of(const lv_area_t *area)
{
    return (lv_point_t) { clamped((area->x1 + area->x2) / 2, WIDTH), clamped((area->y1 + area->y2) / 2, HEIGHT) };
}

/* Where a target token points, read past it; false when it names nothing on the glass. */
static bool aim(const char **text, lv_point_t *point)
{
    const char *start = *text + strspn(*text, " ");
    size_t length = strcspn(start, " ");
    *text = start + length;
    if (*start == '@') {
        const char *comma = memchr(start, ',', length);
        long x = strtol(start + 1, NULL, 10) % 1000, y = comma ? strtol(comma + 1, NULL, 10) % 1000 : x;
        *point = (lv_point_t) { (int32_t) ((x + 1000) % 1000 * WIDTH / 1000), (int32_t) ((y + 1000) % 1000 * HEIGHT / 1000) };
        return true;
    }
    lv_area_t area = { 0 };
    bool found = false;
    if (*start == '#') {
        static targets_t targets;
        targets.count = 0;
        targets_collect(false, &targets);
        targets_collect(true, &targets);
        unsigned long index = (unsigned long) strtol(start + 1, NULL, 10);
        found = targets.count > 0;
        if (found) area = targets.areas[index % (unsigned) targets.count];
    } else if (length) {
        /* @lv-obj-del FZ1 widget_named,centre_of.arm: lv_obj_get_child_count lv_obj_get_child lv_obj_get_coords -> lumilang_tree_find_debug */
        found = lumilang_tree_find_debug(start, length, &area);
    }
    if (found) *point = centre_of(&area);
    return found;
}

static void finger(lv_point_t point, bool down)
{
    s_at = point;
    s_down = down;
    pointer_read();
}

static void tap_at(lv_point_t point)
{
    finger(point, true);
    advance(1, 16);
    finger(point, false);
    advance(2, 16);
}

static long number_after(const char **text, long low, long high)
{
    char *end;
    long value = strtol(*text, &end, 10);
    *text = end;
    return value < low ? low : value > high ? high : value;
}

static void tap(const char *text)
{
    lv_point_t point;
    if (!aim(&text, &point)) return;
    unsigned events = s_events;
    uint32_t sets = lumilang_set_debug_writes();
    tap_at(point);
    if (s_events - events > TAP_EVENTS_MAX || lumilang_set_debug_writes() - sets > TAP_SETS_MAX)
        violation("tap-flood", "one tap emitted %u events and set %u keys", s_events - events,
                  (unsigned) (lumilang_set_debug_writes() - sets));
}

/* A press held `ms`, read every 200 ms: once a repeat period (LUMILANG_REPEAT_MS), so a run can reach its cap. */
static void hold(const char *text)
{
    lv_point_t point;
    if (!aim(&text, &point)) return;
    long ms = number_after(&text, 100, 12000);
    int acted = 0;
    finger(point, true);
    for (long held = 0; held < ms && s_frames_left > 0; held += 200) {
        unsigned before = s_events + lumilang_set_debug_writes();
        advance(1, 200);
        pointer_read();
        acted += s_events + lumilang_set_debug_writes() != before;
    }
    finger(point, false);
    advance(2, 16);
    if (acted > HOLD_STEPS_MAX) violation("hold-flood", "one hold emitted or set on %d reads", acted);
}

static void patch(const char *json);

static void drag_by(const char *text)
{
    lv_point_t from;
    if (!aim(&text, &from)) return;
    long dx = number_after(&text, -WIDTH, WIDTH), dy = number_after(&text, -HEIGHT, HEIGHT), moves = number_after(&text, 1, 16);
    const char *midway = strchr(text, '{');   /* a patch the finger meets halfway, with the press down */
    s_dragged = true;
    finger(from, true);
    advance(1, 16);
    for (long move = 1; move <= moves; move++) {
        finger((lv_point_t) { clamped(from.x + (int32_t) (dx * move / moves), WIDTH),
                              clamped(from.y + (int32_t) (dy * move / moves), HEIGHT) }, true);
        advance(1, 16);
        if (midway && move == (moves + 1) / 2) patch(midway);
    }
    finger(s_at, false);
    advance(2, 16);
}

static const char *const ROLES[] = { "NONE", "NEXT", "PREV", "JUMP_NEXT", "JUMP_PREV", "ACT", "BACK", "HOME",
                                     "UP", "DOWN", "LEFT", "RIGHT" };

static void key_role(lumilang_key_role_t role)
{
    lumilang_focus_key(role);
    advance(1, 16);
}

static void key(const char *text)
{
    for (size_t role = 0; role < sizeof ROLES / sizeof ROLES[0]; role++)
        if (!strcmp(text, ROLES[role])) key_role((lumilang_key_role_t) role);
}

/* An encoder's notches, as the panel turns them into focus moves. */
static void turn(const char *text)
{
    long notches = number_after(&text, -24, 24);
    for (long notch = 0; notch < labs(notches); notch++) key_role(notches > 0 ? LUMILANG_KEY_NEXT : LUMILANG_KEY_PREV);
}

/* Each character a tap on the open keyboard's key of that name, else on the key it counts to. */
static void type(const char *text)
{
    for (size_t at = 0; text[at] && at < 32; at++) {
        int keys = lumilang_keyboard_keys(NULL);   /* the records' keyboard is no object: NULL asks for its keys */
        if (!keys) return;
        int chosen = (unsigned char) text[at] % keys;
        lv_area_t area;
        char name[32];
        for (int index = 0; index < keys; index++)
            if (lumilang_keyboard_key(NULL, index, &area, name) && name[0] == text[at] && !name[1]) chosen = index;
        if (!lumilang_keyboard_key(NULL, chosen, &area, name)) return;
        tap_at(centre_of(&area));
        refresh();   /* the next key's place: a page or a shift redraws the sheet */
    }
}

static void patch(const char *json)
{
    uint32_t reads, points, reads_after, points_after;
    lumilang_eval_debug_counts(&reads, &points);
    lumilang_report_t report;
    stage_add(STAGE_PATCHES, 1);
    if (lumilang_patch(json, &report) == LUMILANG_OK) stage_add(STAGE_PATCHED, 1);
    advance(1, 16);
    lumilang_eval_debug_counts(&reads_after, &points_after);
    uint32_t evaluated = (reads_after - reads) + (points_after - points);
    if (evaluated > PATCH_EVALUATIONS_MAX)
        violation("patch-unbounded", "one patch evaluated %u reads and points", evaluated);
}

/* A message the network task would admit or drop by its stamps, then the patch it is. */
static void message(const char *json)
{
    luminode_err_t error;
    luminode_doc_t *parsed = luminode_parse(json, strlen(json), &error);
    bool admitted = parsed && lumilang_stamp_admit(parsed);
    if (parsed) luminode_free(parsed);
    unsigned events = s_events;
    uint32_t sets = lumilang_set_debug_writes();
    if (admitted) patch(json);
    if (!s_dragged && (s_events != events || lumilang_set_debug_writes() != sets))
        violation("shared-echoed", "a shared message emitted %u events and set %u keys", s_events - events,
                  (unsigned) (lumilang_set_debug_writes() - sets));
}

/* The server sending the panel's own last emit back, stamped as it was sent. */
static void echo(const char *text)
{
    (void) text;
    if (!s_emitted.stamp || !isfinite(s_emitted.value)) return;
    char key[2 * LUMILANG_LOCAL_KEY], json[3 * LUMILANG_LOCAL_KEY + 64];
    lumilang_json_escape(key, sizeof key, s_emitted.from);
    snprintf(json, sizeof json, "{\"%s\":%.17g,\"~o\":\"p\",\"~n\":%u}", key, s_emitted.value, s_emitted.stamp);
    message(json);
}

static const char *s_doc, *s_state;

static void values(const char *json)
{
    lumilang_values_set_json(json);
    lumilang_values_apply();
    advance(1, 16);
}

static void elapse(const char *text)
{
    long ms = number_after(&text, 16, 10000), count = ms / 16 < 12 ? ms / 16 : 12;
    advance((int) count, (int) (ms / count));
}

static void reload(const char *text)
{
    (void) text;
    load(s_doc, s_state);
}

static void unload(const char *text)
{
    (void) text;
    lumilang_unload();
    lumilang_resume();
    advance(1, 16);
}

static void swiped(const char *direction)
{
    lumilang_swipe(direction);
    advance(2, 16);
}

static void backed(const char *text)
{
    (void) text;
    lumilang_back();
    advance(2, 16);
}

static void key_backed(const char *text)
{
    (void) text;
    lumilang_focus_back();
    advance(2, 16);
}

/* A gesture's step may begin what a later step reports: a fling lands, a field submits. */
static const struct {
    const char *word;
    void (*run)(const char *rest);
    bool gesture;
} STEPS[] = {
    { "values", values, false }, { "shared", message, false }, { "echo", echo, false }, { "time", elapse, false },
    { "reload", reload, false }, { "unload", unload, false }, { "tap", tap, true }, { "hold", hold, true },
    { "drag", drag_by, true }, { "key", key, true }, { "turn", turn, true }, { "type", type, true },
    { "swipe", swiped, true }, { "back", backed, true }, { "keyback", key_backed, true },
};

/* One step run; whether it was a gesture. */
static bool step(const char *text)
{
    if (*text == '{') {
        patch(text);
        return false;
    }
    for (size_t kind = 0; kind < sizeof STEPS / sizeof STEPS[0]; kind++) {
        size_t length = strlen(STEPS[kind].word);
        if (strncmp(text, STEPS[kind].word, length) || (text[length] && text[length] != ' ')) continue;
        STEPS[kind].run(text[length] ? text + length + 1 : text + length);
        return STEPS[kind].gesture;
    }
    return false;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)   // namecheck: ok libFuzzer's entry point
{
    setup();
    sequence_setup();
    char *all = text_of(data, size), *end = all + size;
    size_t doc_length = strlen(all);
    char *state = doc_length < size ? all + doc_length + 1 : end;
    char *script = state < end ? state + strlen(state) + 1 : end;
    s_doc = all;
    s_state = state < end && *state ? state : NULL;
    s_frames_left = FRAMES_MAX;
    clock_gettime(CLOCK_MONOTONIC, &s_started);
    s_events = 0;
    s_emitted.stamp = 0;
    s_dragged = false;
    lumilang_unload();   /* each input on a blank screen, as a fresh process would see it */
    lumilang_resume();
    lumilang_set_seed(1);
    uint32_t sets = lumilang_set_debug_writes();
    bool gestured = false;
    if (load(s_doc, s_state)) {
        for (int index = 0; script < end && index < SCRIPT_STEPS && s_frames_left; index++) {
            gestured |= step(script);
            refresh();
            if (getenv("FUZZ_LUMILANG_LOG")) fprintf(stderr, "seq: %.3f s after %.60s\n", seconds_spent(), script);
            if (!gestured && (s_events || lumilang_set_debug_writes() != sets))
                violation("emit-without-gesture", "%u events and %u keys set with no finger or key yet", s_events,
                          (unsigned) (lumilang_set_debug_writes() - sets));
            script += strlen(script) + 1;
        }
    }
    if (s_down) finger(s_at, false);
    lumilang_keyboard_back();
    free(all);
    return 0;
}

#elif defined(FUZZ_TARGET_IMAGE)
/* Byte 0: route (bit 0 inline, else lumilang_image_put()), fit (bits 1-2), second box (bit 3); bytes 1-2 the box. */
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
        lumilang_refresh_now();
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
        lumilang_refresh_now();
        drag(WIDTH / 2, HEIGHT / 2, 120, 30, 4);
    }
    free(doc);
    return 0;
}

#elif defined(FUZZ_TARGET_EXPR)
static bool lookup(const char *name, unsigned len, float *number, const char **text, unsigned *text_length)
{
    uint32_t hash = 2166136261u;
    for (unsigned at = 0; at < len; at++) hash = (hash ^ (uint8_t) name[at]) * 16777619u;
    static const float VALUES[] = { 0, 1, -1, 0.5f, 1e30f, -1e30f, 360, 2147483647.0f, -2147483648.0f, 1e-30f, 16777217.0f };
    if (len == 1) return false;   /* one-letter names absent, the rest present */
    if (hash % 13 == 0) {
        *text = "on", *text_length = 2;
        return true;
    }
    *number = VALUES[hash % (sizeof VALUES / sizeof VALUES[0])];
    return true;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t n)
{
    setup();
    char *src = text_of(data, n);
    static const int32_t RUNS[][2] = { { 0, 1 }, { 3, 10 }, { -1, 0 }, { INT32_MAX, INT32_MAX }, { INT32_MIN, -1 } };
    static const uint32_t CLOCKS[] = { 0, 1000, UINT32_MAX };
    static const float NAMED[8] = { 0, 1, -1, 1e30f, -1e30f, 0.5f, 360, 16777217.0f };
    for (size_t run = 0; run < sizeof RUNS / sizeof RUNS[0]; run++)
        for (size_t clock = 0; clock < sizeof CLOCKS / sizeof CLOCKS[0]; clock++) {
            lumilang_value_debug_in_t in = { RUNS[run][0], RUNS[run][1], CLOCKS[clock], clock ? lookup : NULL,
                                          clock ? NULL : NAMED, 1, 2 };
            lumilang_value_debug_t out;
            if (lumilang_value_debug_eval(src, n, &in, &out) != 0) break;   /* refused once is refused for every run */
        }
    char keys[256];
    (void) lumilang_value_debug_keys(src, keys, sizeof keys);
    free(src);
    return 0;
}

#elif defined(FUZZ_TARGET_PERF) || defined(FUZZ_TARGET_ESTIMATE)
/* @req CI-33
 *
 * perf keeps an input that raises a cost_probe.h counter per byte past every earlier input; estimate one that
 * raises the pool a load takes toward the fixed figure a load is admitted with, and aborts on a document taking more
 * (CAP-1). Feedback is
 * libFuzzer's extra counters: a row of LEVELS bytes a counter, every level up to the input's set, so a new
 * feature is a new maximum.
 */
#include <math.h>
#include <stdarg.h>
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

/* As in a fresh process: after WARM, the device's unload and the same blank screen, so what an earlier input left is
 * not counted against the next. In one long run an engine buffer kept at an earlier input's size can still move pool
 * and work by about 1 %; fuzz_lumilang.py --rank measures each input in a process of its own. */
static void reset_to_blank(void)
{
    static bool warmed;
    if (!warmed) {
        cost_probe_attach(s_disp);
        render(WARM, NULL);
        warmed = true;
    }
    lumilang_unload();   /* the device's own reset: icons, images and caches go */
    lumilang_resume();
    render("{\"lumilang\":1,\"root\":{\"type\":\"col\"}}", NULL);
}

static bool measure(const char *doc, uint64_t counts[COST_COUNTERS])
{
    reset_to_blank();
    cost_probe_begin();
    lumilang_report_t report;
    bool loaded = lumilang_load(doc, NULL, &report) == LUMILANG_OK;
    if (loaded) {
        frames(3);
        lumilang_refresh_now();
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
        if (counter != COST_POOL_ESTIMATE)
            raise_level(counter, (double) counts[counter] / (double) bytes, 8);
    print_counts(counts, size);
    abort_past_floor(counts, bytes);
    return 0;
}

#elif defined(FUZZ_TARGET_ESTIMATE)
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
    if (counts[COST_POOL_BUILT] > estimate) over_estimate("pool", counts[COST_POOL_BUILT], estimate, counts);
    if (counts[COST_POOL_PEAK] > drawing) over_estimate("peak", counts[COST_POOL_PEAK], drawing, counts);
    return 0;
}
#endif

#elif defined(FUZZ_TARGET_ALLOCFAIL)
/* @req DEV-24
 *
 * A document loaded once with each of its document allocations refused in turn (lumilang_port_realloc, linked with
 * --wrap): no sanitizer report, and a second sweep leaves the heap where the first left it. With a state and a patch
 * after it, NUL-separated, the patch and its frame are swept the same way over the document loaded whole. Replay only
 * (test_regress.py's .allocfail cases). */
#include <limits.h>
#include "lumilang_port.h"

size_t __sanitizer_get_current_allocated_bytes(void);
size_t __sanitizer_get_allocated_size(const volatile void *block);
void *__real_lumilang_port_realloc(void *block, size_t bytes, lumilang_mem_class_t memory_class);

static long s_allocations, s_refused_allocation = -1;

void *__wrap_lumilang_port_realloc(void *block, size_t bytes, lumilang_mem_class_t memory_class)
{
    const bool shrinks = block && bytes <= __sanitizer_get_allocated_size(block);   /* a heap never refuses one */
    if (bytes && !shrinks && s_refused_allocation > 0 && ++s_allocations == s_refused_allocation) return NULL;
    return __real_lumilang_port_realloc(block, bytes, memory_class);
}

static const char BLANK[] = "{\"lumilang\":1,\"root\":{\"type\":\"col\"}}";

/* `doc` drawn with its `refused`th allocation refused (LONG_MAX: none, counted), then the blank screen; its count. */
static long load_refusing(const char *doc, long refused)
{
    s_allocations = 0, s_refused_allocation = refused;
    render(doc, NULL);
    s_refused_allocation = -1;
    render(BLANK, NULL);
    return s_allocations;
}

/* `doc` loaded whole with `state`, then `patch` and its frame with their `refused`th allocation refused (LONG_MAX:
 * none, counted), then the blank screen; the patch's count. */
static long patch_refusing(const char *doc, const char *state, const char *patch, long refused)
{
    lumilang_report_t report;
    render(doc, state);
    s_allocations = 0, s_refused_allocation = refused;
    lumilang_patch(patch, &report);
    frames(1);
    s_refused_allocation = -1;
    render(BLANK, NULL);
    return s_allocations;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)   // namecheck: ok libFuzzer's entry point
{
    setup();
    char *doc = text_of(data, size), *end = doc + size;
    const char *state = doc + strlen(doc) + 1 < end ? doc + strlen(doc) + 1 : NULL;
    const char *patch = state && state + strlen(state) + 1 < end ? state + strlen(state) + 1 : NULL;
    const long allocations = load_refusing(doc, LONG_MAX);
    const long patch_allocations = patch ? patch_refusing(doc, state, patch, LONG_MAX) : 0;
    size_t heap_after[2];
    for (int sweep = 0; sweep < 2; sweep++) {
        for (long refused = 1; refused <= allocations; refused++) load_refusing(doc, refused);
        for (long refused = 1; refused <= patch_allocations; refused++) patch_refusing(doc, state, patch, refused);
        heap_after[sweep] = __sanitizer_get_current_allocated_bytes();
    }
    free(doc);
    if (heap_after[1] != heap_after[0]) {
        fprintf(stderr, "ERROR: lumilang-allocfail: %zu B -> %zu B over a second sweep of %ld load and %ld patch refusals\n",
                heap_after[0], heap_after[1], allocations, patch_allocations);
        abort();
    }
    fprintf(stderr, "allocfail: %ld load and %ld patch allocations refused in turn, twice, heap %zu B after each sweep\n",
            allocations, patch_allocations, heap_after[1]);
    return 0;
}

#else
#error "build with one -DFUZZ_TARGET_<DOC|STATE|SEQ|IMAGE|SCENE3D|EXPR|PERF|ESTIMATE|ALLOCFAIL>"
#endif

#if FUZZ_LUMILANG_REPLAY
/* Without libFuzzer, for a compiler that has none (test_regress.py's seq cases): each named file run once. */
int main(int argc, char **argv)
{
    for (int index = 1; index < argc; index++) {
        FILE *file = fopen(argv[index], "rb");
        if (!file) {
            perror(argv[index]);
            return 2;
        }
        uint8_t *data = NULL;
        size_t size = 0, read;
        char chunk[65536];
        while ((read = fread(chunk, 1, sizeof chunk, file)) > 0) {
            if (!(data = realloc(data, size + read))) abort();
            memcpy(data + size, chunk, read);
            size += read;
        }
        fclose(file);
        fprintf(stderr, "Running: %s\n", argv[index]);
        LLVMFuzzerTestOneInput(data, size);
        free(data);
    }
    return 0;
}
#endif
