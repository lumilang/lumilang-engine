/* @req CI-33
 *
 * patchperf, a part of fuzz_lumilang.c: a document, its state and a patch setting one top-level key, NUL-separated,
 * measured as the 2026-10-22 over-work survey measured a patch: widgets built against those that changed, pixels
 * invalidated against pixels changed, work units, then work as unrelated widgets are added. Past a bound, one
 * signature per root cause: one patchperf.known names passes, any other aborts as `lumilang-patchperf: SIGNATURE`.
 */
#include <execinfo.h>
#include "lumilang_dump.h"
#include "luminode.h"

#define SETTLE_FRAMES_MAX      60    /* the survey's: frames until four in a row draw nothing, at most 60 */
#define QUIET_FRAMES           4
#define LOAD_FRAMES_MAX        30    /* a load's own fades, before the patch */
#define BUILT_PAST_CHANGED     4     /* widgets built past those changed: 88 % of the survey's rebuilding picks */
#define EXCESS_SCREEN_PERCENT  10    /* excess pixels a finding needs, of the screen... */
#define EXCESS_TIMES_CHANGED   16    /* ...and over this many times the changed ones: repaints stay under */
#define PADDING_STEP           16    /* unrelated widgets added a step of the growth check */
#define GROWTH_RATIO           2     /* a later step's added work over the first's: linear is 1, quadratic 3 and 5 */
#define GROWTH_FLOOR_DIVISOR   4     /* and each adds a quarter of the unpadded patch's work or more */
#define GROWTH_LEAST           64    /* counts a later step adds, at least: one widget's own */
#define GROWTH_WORK_FLOOR      250000u   /* work units a patch needs to be checked: four more loads otherwise */
#define STACK_DEPTH            48
#define STACKS                 32
#define SMALL_AREA_SHARE       1024  /* invalidations under 1/1024 of the screen keep no stack: a label's */
#define SIGNATURE_BYTES        160
#define NAME_BYTES             128

/* ------------------------------------------------------------- pixels -- */

_Static_assert(LV_COLOR_DEPTH == 16 && LV_DRAW_BUF_STRIDE_ALIGN == 1,
               "tracked_flush() reads RGB565 bands, a stride their width");
static uint16_t *s_shadow;   /* the panel as last flushed */
static uint8_t *s_marked;    /* this refresh's flushed pixels */
static bool s_tracking;
static uint64_t s_union_pixels, s_changed_pixels;

static void tracked_flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    const uint16_t *band = (const uint16_t *) pixels;
    int32_t width = lv_area_get_width(area);
    for (int32_t y = area->y1; y <= area->y2; y++)
        for (int32_t x = area->x1; x <= area->x2; x++) {
            size_t at = (size_t) y * WIDTH + (size_t) x;
            uint16_t pixel = band[(size_t) (y - area->y1) * (size_t) width + (size_t) (x - area->x1)];
            if (s_tracking) {
                s_union_pixels += !s_marked[at];
                s_changed_pixels += s_shadow[at] != pixel;
            }
            s_marked[at] = 1;
            s_shadow[at] = pixel;
        }
    s_flushes++;
    lv_display_flush_ready(display);
}

/* ------------------------------------------------------- call stacks -- */

typedef struct {
    void *frames[STACK_DEPTH];
    int depth;
    uint64_t pixels;
} call_stack_t;

static call_stack_t s_invalidations[STACKS], s_first_built;
static int s_invalidation_count;
static unsigned s_built;

static void stack_keep(uint64_t pixels)
{
    void *frames[STACK_DEPTH];
    int depth = backtrace(frames, STACK_DEPTH);
    for (int index = 0; index < s_invalidation_count; index++) {
        call_stack_t *kept = &s_invalidations[index];
        if (kept->depth == depth && !memcmp(kept->frames, frames, sizeof(void *) * (size_t) depth)) {
            kept->pixels += pixels;
            return;
        }
    }
    if (s_invalidation_count == STACKS) return;
    call_stack_t *kept = &s_invalidations[s_invalidation_count++];
    memcpy(kept->frames, frames, sizeof(void *) * (size_t) depth);
    kept->depth = depth;
    kept->pixels = pixels;
}

/* Hazard: shapes and routes invalidate at REFR_START, so a refresh's asks count too; pixels come from flushes. */
static void display_seen(lv_event_t *event)
{
    if (!s_tracking) return;
    if (lv_event_get_code(event) == LV_EVENT_REFR_START) {
        memset(s_marked, 0, (size_t) WIDTH * HEIGHT);
        return;
    }
    const lv_area_t *area = lv_event_get_param(event);
    uint64_t pixels = (uint64_t) lv_area_get_width(area) * (uint64_t) lv_area_get_height(area);
    if (pixels * SMALL_AREA_SHARE >= (uint64_t) WIDTH * HEIGHT) stack_keep(pixels);
}

lv_obj_t *__real_lv_obj_class_create_obj(const lv_obj_class_t *object_class, lv_obj_t *parent);   // namecheck: ok the linker's --wrap name

/* Every widget LVGL creates, through -Wl,--wrap (fuzz_lumilang.py): counted, and the first one's stack kept. */
lv_obj_t *__wrap_lv_obj_class_create_obj(const lv_obj_class_t *object_class, lv_obj_t *parent)   // namecheck: ok the linker's --wrap name
{
    if (s_tracking && !s_built++) s_first_built.depth = backtrace(s_first_built.frames, STACK_DEPTH);
    return __real_lv_obj_class_create_obj(object_class, parent);
}

void __sanitizer_symbolize_pc(void *address, const char *format, char *out, size_t size);   // namecheck: ok the sanitizer runtime's name

typedef struct {
    char names[STACK_DEPTH * 4][NAME_BYTES];
    int count;
} function_names_t;

static function_names_t s_names;   /* the stack a finding was signed by, printed when it aborts */

/* Every function on `stack`, innermost first, an inlined one each as a frame of its own. */
static void names_of(const call_stack_t *stack, function_names_t *out)
{
    out->count = 0;
    for (int index = 0; index < stack->depth; index++) {
        char symbolised[4 * NAME_BYTES] = "";
        __sanitizer_symbolize_pc((char *) stack->frames[index] - 1, "%f", symbolised, sizeof symbolised);
        for (const char *name = symbolised; *name && out->count < STACK_DEPTH * 4; name += strlen(name) + 1)
            snprintf(out->names[out->count++], NAME_BYTES, "%s", name);   /* NUL-separated, an inlined frame each */
    }
}

/* LVGL's invalidation and event plumbing, and this file's, as tools/invalscan.py's PLUMBING. */
static bool plumbing(const char *name)
{
    static const char *const PREFIXES[] = { "lv_event", "event_send", "lv_obj_send_event", "lv_display_send_event",
                                            "lv_inv_area", "invalidate_area_core", "lv_obj_invalidate",
                                            "obj_invalidate", "display_seen", "stack_keep", "__wrap_", "backtrace",
                                            "lv_obj_class_create_obj", "__real_" };
    for (size_t index = 0; index < sizeof PREFIXES / sizeof PREFIXES[0]; index++)
        if (!strncmp(name, PREFIXES[index], strlen(PREFIXES[index]))) return true;
    return false;
}

/* The engine's own function: what invalscan.py's cause() calls the LumiLang caller. */
static bool engine_function(const char *name)
{
    return strncmp(name, "lv_", 3) && strncmp(name, "_lv_", 4) && strcmp(name, "??");
}

/* `CALLER<ENGINE>`: the first function past the plumbing and the nearest engine function from there out. */
static void cause_of(const call_stack_t *stack, char *cause, size_t size)
{
    names_of(stack, &s_names);
    const char *caller = NULL, *engine = "?";
    for (int index = 0; index < s_names.count; index++) {
        if (plumbing(s_names.names[index])) continue;
        if (!caller) caller = s_names.names[index];
        if (engine_function(s_names.names[index])) {
            engine = s_names.names[index];
            break;
        }
    }
    snprintf(cause, size, "%s<%s", caller ? caller : "?", engine);
}

/* The patch's handler the first build hangs from (list_patch, gate_flip ...): the outermost engine function under
 * lumilang_patch() that is not its shared dispatch, so one handler is one signature whatever it built. */
static void builder_of(const call_stack_t *stack, char *builder, size_t size)
{
    static const char *const DISPATCH[] = { "patch_or_skip", "patch_screen", "fast_patch", "lumip_patch", "patch_keyed",
                                            "patch_one", "patch_other", "settled", "frames", "patch_measured" };
    names_of(stack, &s_names);
    const char *handler = "?";
    for (int index = 0; index < s_names.count; index++) {
        const char *name = s_names.names[index];
        if (!strcmp(name, "lumilang_patch") || !strcmp(name, "LLVMFuzzerTestOneInput")) break;
        bool dispatch = false;
        for (size_t entry = 0; entry < sizeof DISPATCH / sizeof DISPATCH[0]; entry++)
            dispatch |= !strcmp(name, DISPATCH[entry]);
        if (!dispatch && !plumbing(name) && engine_function(name)) handler = name;
    }
    snprintf(builder, size, "%s", handler);
}

/* ------------------------------------------------------------ widgets -- */

typedef struct {
    uint64_t *hashes;
    size_t count, capacity;
} descriptions_t;

static uint64_t mixed(uint64_t hash, uint64_t value) { return (hash ^ value) * 1099511628211ULL; }

/* Each widget as its class, box and text: what a patch has to build anew when it changes. */
static void describe(lv_obj_t *widget, descriptions_t *out)
{
    lv_area_t box;
    lv_obj_get_coords(widget, &box);
    uint64_t hash = mixed(14695981039346656037ULL, (uint64_t) (uintptr_t) lv_obj_get_class(widget));
    hash = mixed(mixed(mixed(mixed(hash, (uint64_t) box.x1), (uint64_t) box.y1), (uint64_t) box.x2), (uint64_t) box.y2);
    if (lumilang_text_is(widget))
        for (const char *character = lumilang_text_get(widget); character && *character; character++)
            hash = mixed(hash, (uint8_t) *character);
    if (out->count == out->capacity) {
        out->capacity = out->capacity ? out->capacity * 2 : 256;
        if (!(out->hashes = realloc(out->hashes, out->capacity * sizeof *out->hashes))) abort();
    }
    out->hashes[out->count++] = hash;
    for (uint32_t child = 0; child < lv_obj_get_child_count(widget); child++)
        describe(lv_obj_get_child(widget, (int32_t) child), out);
}

static int by_value(const void *left, const void *right)
{
    uint64_t first = *(const uint64_t *) left, second = *(const uint64_t *) right;
    return first < second ? -1 : first > second;
}

static void screen_described(descriptions_t *out)
{
    out->count = 0;
    describe(lv_screen_active(), out);
    describe(lv_layer_top(), out);
    qsort(out->hashes, out->count, sizeof *out->hashes, by_value);
}

/* Widgets in `after` that `before` has not, each counted as often as it is missing. */
static unsigned described_anew(const descriptions_t *before, const descriptions_t *after)
{
    unsigned fresh = 0;
    for (size_t old = 0, now = 0; now < after->count;) {
        if (old < before->count && before->hashes[old] < after->hashes[now]) old++;
        else if (old < before->count && before->hashes[old] == after->hashes[now]) old++, now++;
        else fresh++, now++;
    }
    return fresh;
}

/* ------------------------------------------------------------- documents -- */

static const char *spaces_skipped(const char *text)
{
    while (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') text++;
    return text;
}

static const char *string_skipped(const char *text)
{
    for (text++; *text && *text != '"'; text++)
        if (*text == '\\' && !*++text) return NULL;
    return *text ? text + 1 : NULL;
}

static const char *container_skipped(const char *text)
{
    for (int depth = 0; *text; text++) {
        if (*text == '"') {
            const char *past = string_skipped(text);
            if (!past) return NULL;
            text = past - 1;   /* the loop's step lands past the closing quote */
        } else if (*text == '{' || *text == '[') {
            depth++;
        } else if ((*text == '}' || *text == ']') && !--depth) {
            return text + 1;
        }
    }
    return NULL;
}

/* Past the JSON value at `text`; NULL when the text ends first. */
static const char *value_skipped(const char *text)
{
    text = spaces_skipped(text);
    if (*text == '"') return string_skipped(text);
    if (*text == '{' || *text == '[') return container_skipped(text);
    while (*text && !strchr(",}] \t\n\r", *text)) text++;
    return text;
}

/* The top-level `root` member's value in a document: false when there is none to find. */
static bool root_found(const char *doc, const char **start, const char **end)
{
    const char *at = spaces_skipped(doc);
    if (*at++ != '{') return false;
    for (;;) {
        at = spaces_skipped(at);
        if (*at != '"') return false;
        const char *name = at, *name_end = value_skipped(at);
        if (!name_end) return false;
        at = spaces_skipped(name_end);
        if (*at++ != ':') return false;
        const char *value = spaces_skipped(at);
        if (!(at = value_skipped(value))) return false;
        if (name_end - name == 6 && !strncmp(name, "\"root\"", 6)) {
            *start = value;
            *end = at;
            return true;
        }
        at = spaces_skipped(at);
        if (*at++ != ',') return false;
    }
}

/* The document with its root in a full-size box, behind it a 1-pixel box of `padding` labels nothing reads. */
static char *padded(const char *doc, const char *root, const char *root_end, int padding)
{
    static const char HEAD[] = "{\"type\":\"box\",\"width\":\"100%\",\"height\":\"100%\",\"children\":"
                               "[{\"type\":\"box\",\"width\":1,\"height\":1,\"children\":[";
    static const char LABEL[] = "{\"type\":\"label\",\"text\":\"p\"},";
    size_t before = (size_t) (root - doc), root_length = (size_t) (root_end - root);
    char *out = malloc(strlen(doc) + sizeof HEAD + (size_t) padding * (sizeof LABEL - 1) + 8);
    char *at = out;
    memcpy(at, doc, before), at += before;
    memcpy(at, HEAD, sizeof HEAD - 1), at += sizeof HEAD - 1;
    for (int label = 0; label < padding; label++) memcpy(at, LABEL, sizeof LABEL - 1), at += sizeof LABEL - 1;
    if (padding) at--;   /* the last comma */
    memcpy(at, "]},", 3), at += 3;
    memcpy(at, root, root_length), at += root_length;
    memcpy(at, "]}", 2), at += 2;
    strcpy(at, root_end);
    return out;
}

typedef struct {
    char *text;
    size_t length, capacity;
} text_t;

static bool text_sink(void *context, const char *piece, size_t length)
{
    text_t *out = context;
    if (out->length + length + 1 > out->capacity) {
        out->capacity = (out->length + length + 1) * 2;
        if (!(out->text = realloc(out->text, out->capacity))) abort();
    }
    memcpy(out->text + out->length, piece, length);
    out->length += length;
    out->text[out->length] = 0;
    return true;
}

/* ------------------------------------------------------------- measuring -- */

typedef struct {
    uint64_t counts[COST_COUNTERS];
    uint64_t union_pixels, changed_pixels, idle_excess;
    unsigned built, needed, frames;
    bool screen_rebuilt, layer_moved, tree_moved;
    const char *why_screen, *why_gate;   /* the engine's (LUMILANG_PATCH_WHY) */
} patch_cost_t;

extern const char *lumilang_patch_why_screen, *lumilang_patch_why_gate;

/* Frames until QUIET_FRAMES in a row flush nothing, at most `most`; the frames run. */
static unsigned settled(unsigned most)
{
    unsigned frame = 0;
    for (int quiet = 0; frame < most && quiet < QUIET_FRAMES; frame++) {
        unsigned flushes = s_flushes;
        frames(1);
        quiet = s_flushes == flushes ? quiet + 1 : 0;
    }
    return frame;
}

static void patch_setup(void)
{
    static bool done;
    if (done) return;
    done = true;
    s_shadow = calloc((size_t) WIDTH * HEIGHT, sizeof *s_shadow);
    s_marked = calloc((size_t) WIDTH * HEIGHT, 1);
    lv_display_set_flush_cb(s_disp, tracked_flush);
    lv_display_add_event_cb(s_disp, display_seen, LV_EVENT_REFR_START, NULL);
    lv_display_add_event_cb(s_disp, display_seen, LV_EVENT_INVALIDATE_AREA, NULL);
}

/* `doc` loaded fresh with `state` and settled, with `shadowed` the whole panel flushed once so the shadow is the
 * glass; false when it does not load. */
static bool loaded_fresh(const char *doc, const char *state, bool shadowed)
{
    reset_to_blank();
    lumilang_report_t report;
    if (lumilang_load(doc, state, &report) != LUMILANG_OK) return false;
    settled(LOAD_FRAMES_MAX);
    if (shadowed) {
        lv_obj_invalidate(lv_screen_active());
        lv_refr_now(s_disp);
    }
    return true;
}

/* `doc` with `before` loaded fresh, then `after` patched and settled; false when it does not load. */
static bool patch_measured(const char *doc, const char *before, const char *after, patch_cost_t *cost, bool full)
{
    static descriptions_t was, now;
    memset(cost, 0, sizeof *cost);
    if (!loaded_fresh(doc, before, full)) return false;
    lv_obj_t *screen = lv_screen_active();
    uint32_t layer_children = lv_obj_get_child_count(lv_layer_top());
    if (full) screen_described(&was);
    s_union_pixels = s_changed_pixels = 0;
    s_built = 0;
    s_invalidation_count = 0;
    s_tracking = true;
    cost_probe_begin();
    lumilang_report_t report;
    lumilang_patch(after, &report);
    cost->why_screen = lumilang_patch_why_screen;
    cost->why_gate = lumilang_patch_why_gate;
    if (full) cost->frames = settled(SETTLE_FRAMES_MAX);
    else lv_obj_update_layout(lv_screen_active());   /* no frame: a frame's work follows the clock, not padding */
    cost_probe_end(cost->counts);
    s_tracking = false;
    cost->union_pixels = s_union_pixels;
    cost->changed_pixels = s_changed_pixels;
    cost->built = s_built;
    cost->screen_rebuilt = lv_screen_active() != screen;
    cost->layer_moved = lv_obj_get_child_count(lv_layer_top()) != layer_children;
    if (!full) return true;
    screen_described(&now);
    cost->needed = described_anew(&was, &now);
    cost->tree_moved = now.count != was.count;
    call_stack_t kept[STACKS];   /* the patch's: the idle frames below must not take its place */
    int kept_count = s_invalidation_count;
    memcpy(kept, s_invalidations, sizeof kept);
    unsigned built = s_built;
    s_union_pixels = s_changed_pixels = 0;
    s_tracking = true;
    frames((int) cost->frames);
    s_tracking = false;
    cost->idle_excess = s_union_pixels > s_changed_pixels ? s_union_pixels - s_changed_pixels : 0;
    memcpy(s_invalidations, kept, sizeof kept);
    s_invalidation_count = kept_count;
    s_built = built;
    return true;
}

static uint64_t excess_of(const patch_cost_t *cost)
{
    uint64_t excess = cost->union_pixels > cost->changed_pixels ? cost->union_pixels - cost->changed_pixels : 0;
    return excess > cost->idle_excess ? excess - cost->idle_excess : 0;
}

/* -------------------------------------------------------------- findings -- */

static bool signature_listed(const char *signature)
{
    static char *listed;
    static bool read;
    if (!read) {
        read = true;
        const char *path = getenv("FUZZ_LUMILANG_KNOWN");
        FILE *file = path ? fopen(path, "r") : NULL;
        if (path && !file) {
            perror("FUZZ_LUMILANG_KNOWN");   /* a known list that cannot be read would file every known cause */
            exit(2);
        }
        if (file) {
            char line[512];
            size_t length = 0;
            while (fgets(line, sizeof line, file)) {
                if (line[0] == '#' || line[0] == '\n') continue;
                size_t word = strcspn(line, " \t\n");
                if (!(listed = realloc(listed, length + word + 2))) abort();
                memcpy(listed + length, line, word);
                length += word;
                listed[length++] = '\n';
                listed[length] = 0;
            }
            fclose(file);
        }
    }
    if (!listed) return false;
    size_t size = strlen(signature);
    for (const char *line = listed; *line; line = strchr(line, '\n') + 1)
        if (!strncmp(line, signature, size) && line[size] == '\n') return true;
    return false;
}

/* Each signature logged as known or new to FUZZ_LUMILANG_KNOWN_LOG; a known one passes and any other aborts, or only
 * the one FUZZ_LUMILANG_PATCHPERF_ONLY names (a minimisation's; a name no finding has measures without stopping). */
static void found(const char *signature, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void found(const char *signature, const char *format, ...)
{
    const char *only = getenv("FUZZ_LUMILANG_PATCHPERF_ONLY"), *path = getenv("FUZZ_LUMILANG_KNOWN_LOG");
    bool known = signature_listed(signature);
    FILE *log = path ? fopen(path, "a") : NULL;
    if (log) fprintf(log, "%s %s\n", known ? "known" : "new", signature), fclose(log);
    if (only ? strcmp(only, signature) != 0 : known) return;
    va_list arguments;
    va_start(arguments, format);
    fprintf(stderr, "ERROR: lumilang-patchperf: %s: ", signature);
    vfprintf(stderr, format, arguments);
    fputc('\n', stderr);
    va_end(arguments);
    for (int index = 0; index < s_names.count; index++)
        fprintf(stderr, "    signed by #%d %s\n", index, s_names.names[index]);
    abort();
}

static const char *why_or_unnamed(const char *why) { return why ? why : "unnamed"; }

static void built_judged(const patch_cost_t *cost, bool keys_moved)
{
    s_names.count = 0;
    if (cost->built < cost->needed + BUILT_PAST_CHANGED) return;
    char signature[SIGNATURE_BYTES], builder[NAME_BYTES];
    if (cost->screen_rebuilt) {   /* unseen: no widget's class, box or text moved */
        snprintf(signature, sizeof signature, "screen-rebuilt:%s%s%s",
                 cost->layer_moved ? "layer" : keys_moved ? "keys" : cost->needed ? "value" : "unseen",
                 cost->layer_moved || keys_moved ? "" : ":",
                 cost->layer_moved || keys_moved ? "" : why_or_unnamed(cost->why_screen));
    } else {   /* a class pick rebuilds the tree it had; a visibility or repeat change moves the widget count */
        builder_of(&s_first_built, builder, sizeof builder);
        bool named = cost->tree_moved && !strcmp(builder, "gate_flip");   /* a hide, a show or a pick: one cause each */
        snprintf(signature, sizeof signature, "built-past-change:%s:%s%s%s", builder,
                 cost->tree_moved ? "tree-moved" : "same-tree", named ? ":" : "",
                 named ? why_or_unnamed(cost->why_gate) : "");
    }
    found(signature, "%u widgets built, %u changed", cost->built, cost->needed);
}

static void pixels_judged(const patch_cost_t *cost)
{
    uint64_t excess = excess_of(cost);
    s_names.count = 0;
    if (cost->built || excess * 100 < (uint64_t) WIDTH * HEIGHT * EXCESS_SCREEN_PERCENT
        || excess <= EXCESS_TIMES_CHANGED * cost->changed_pixels)
        return;
    const call_stack_t *largest = NULL;   /* the stack that asked for the most pixels in all */
    for (int index = 0; index < s_invalidation_count; index++)
        if (!largest || s_invalidations[index].pixels > largest->pixels) largest = &s_invalidations[index];
    char signature[SIGNATURE_BYTES], cause[2 * NAME_BYTES + 2] = "(small areas)";
    if (largest) cause_of(largest, cause, sizeof cause);
    snprintf(signature, sizeof signature, "invalidated-past-change:%s", cause);
    found(signature, "%llu px invalidated, %llu changed, %llu idle excess", (unsigned long long) cost->union_pixels,
          (unsigned long long) cost->changed_pixels, (unsigned long long) cost->idle_excess);
}

/* Whether `counter` grew super-linearly over the four paddings; `*ratio` the later steps' least over the first. */
static bool counter_grew(const patch_cost_t cost[4], int counter, double *ratio)
{
    double first = (double) cost[1].counts[counter] - (double) cost[0].counts[counter];
    double second = (double) cost[2].counts[counter] - (double) cost[1].counts[counter];
    double third = (double) cost[3].counts[counter] - (double) cost[2].counts[counter];
    double later = second < third ? second : third;
    *ratio = later / (first > 1 ? first : 1);
    return later > GROWTH_RATIO * (first > 0 ? first : 0)
           && later * GROWTH_FLOOR_DIVISOR >= (double) cost[0].counts[counter] && later >= GROWTH_LEAST;
}

/* The patch's work and layout with 0 to 3 x PADDING_STEP unrelated widgets: super-linear when the second and the
 * third step each add over GROWTH_RATIO times the first's (a one-time resize adds once); signed by the engine counter
 * that grew the most so. */
static double growth_judged(const char *doc, const char *before, const char *after)
{
    const char *root, *root_end;
    if (!root_found(doc, &root, &root_end)) return 0;
    patch_cost_t cost[4];
    for (int step = 0; step < 4; step++) {
        char *text = padded(doc, root, root_end, step * PADDING_STEP);
        bool measured = patch_measured(text, before, after, &cost[step], false);
        free(text);
        if (!measured) return 0;
    }
    int worst = -1;
    double worst_ratio = 0, work_ratio = 0;
    for (int counter = 0; counter < COST_COUNTERS; counter++) {
        if (counter != COST_WORK_UNITS && counter < COST_LAYOUTS) continue;
        double ratio;
        bool grew = counter_grew(cost, counter, &ratio);
        if (counter == COST_WORK_UNITS) work_ratio = ratio;
        if (grew && (worst < 0 || ratio > worst_ratio)) worst = counter, worst_ratio = ratio;
    }
    if (worst < 0 || !(work_ratio > GROWTH_RATIO)) return work_ratio;
    s_names.count = 0;
    char signature[SIGNATURE_BYTES];
    snprintf(signature, sizeof signature, "super-linear:%s", cost_counter_names[worst]);
    found(signature, "work units %llu, %llu, %llu, %llu at 0, %d, %d and %d added widgets",
          (unsigned long long) cost[0].counts[COST_WORK_UNITS], (unsigned long long) cost[1].counts[COST_WORK_UNITS],
          (unsigned long long) cost[2].counts[COST_WORK_UNITS], (unsigned long long) cost[3].counts[COST_WORK_UNITS],
          PADDING_STEP, 2 * PADDING_STEP, 3 * PADDING_STEP);
    return work_ratio;
}

/* FUZZ_LUMILANG_COUNTERS=1: one @@PATCHPERF line an input, the survey's fields. */
static void patch_printed(const patch_cost_t *cost, double growth)
{
    if (!getenv("FUZZ_LUMILANG_COUNTERS")) return;
    fprintf(stderr, "@@PATCHPERF {\"built\":%u,\"changed_widgets\":%u,\"screen_rebuilt\":%d,\"layer_moved\":%d,"
            "\"union_px\":%llu,\"changed_px\":%llu,\"idle_excess_px\":%llu,\"frames\":%u,\"work_units\":%llu,"
            "\"growth\":%.3f,\"why\":\"%s/%s\"}\n", cost->built, cost->needed, cost->screen_rebuilt, cost->layer_moved,
            (unsigned long long) cost->union_pixels, (unsigned long long) cost->changed_pixels,
            (unsigned long long) cost->idle_excess, cost->frames,
            (unsigned long long) cost->counts[COST_WORK_UNITS], growth,
            why_or_unnamed(cost->why_screen), why_or_unnamed(cost->why_gate));
}

/* Every bound judged, libFuzzer's levels raised: excess widgets, excess pixels over changed, work, growth. */
static void judged(const patch_cost_t *cost, const char *doc, const char *before, const char *after, bool keys_moved)
{
    uint64_t excess = excess_of(cost);
    raise_level(COST_NODES, cost->built > cost->needed ? cost->built - cost->needed : 0, 8);   /* perf's rows, reused */
    double over_changed = (double) excess / (double) (cost->changed_pixels ? cost->changed_pixels : 1);
    raise_level(COST_INVALIDATED_PIXELS, over_changed, 8);
    raise_level(COST_WORK_UNITS, (double) cost->counts[COST_WORK_UNITS] / 1024.0, 8);
    built_judged(cost, keys_moved);
    pixels_judged(cost);
    double growth = cost->counts[COST_WORK_UNITS] >= GROWTH_WORK_FLOOR ? growth_judged(doc, before, after) : 0;
    raise_level(COST_LAYOUTS, growth > 0 ? growth : 0, 32);
    patch_printed(cost, growth);
}

/* The input's state and its one-key patch merged over it: false, nothing kept, when the input is not that. */
static bool one_key_patch(const char *all, size_t size, luminode_doc_t **before, luminode_doc_t **after, text_t *after_text)
{
    const char *state = all + strlen(all) + 1;
    const char *patch = state < all + size ? state + strlen(state) + 1 : NULL;
    if (!patch || patch > all + size) return false;
    luminode_doc_t *change = luminode_parse(patch, strlen(patch), NULL);
    bool one_key = change && luminode_type(change, luminode_root(change)) == LUMIN_OBJECT
                   && luminode_len(change, luminode_root(change)) == 1;
    *before = one_key ? luminode_parse(state, strlen(state), NULL) : NULL;
    *after = *before ? luminode_merge(*before, change, false, NULL) : NULL;
    luminode_free(change);
    return *after && !luminode_same(*before, *after) && luminode_write(*after, text_sink, after_text);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)   // namecheck: ok libFuzzer's entry point
{
    setup();
    patch_setup();
    char *all = text_of(data, size);
    luminode_doc_t *before = NULL, *after = NULL;
    text_t after_text = { 0 };
    patch_cost_t cost;
    int verdict = -1;   /* not a one-key patch of a state: kept out of the corpus */
    if (one_key_patch(all, size, &before, &after, &after_text)) {
        verdict = 0;
        const char *state = all + strlen(all) + 1;
        bool keys_moved = luminode_len(before, luminode_root(before)) != luminode_len(after, luminode_root(after));
        if (patch_measured(all, state, after_text.text, &cost, true))
            judged(&cost, all, state, after_text.text, keys_moved);
    }
    luminode_free(before);
    luminode_free(after);
    free(after_text.text);
    free(all);
    return verdict;
}
