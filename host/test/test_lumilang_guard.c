/*
 * A hostile document against real lumilang.c on the records build: each case is a document from
 * host/test/hardening/, from the 2026-10 hardening corpus (LUMILANG_CORPUS), and what the renderer must refuse of it. Fingers reach the
 * glass through the rig; sizes are the drawn records' boxes.
 * @req SEC-20
 * @req SEC-22
 *
 *     python3 host/test/test_lumilang_guard.py
 */
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>

#include "lumilang_doc.h"
#include "lumilang_imath.h"
#include "lumilang_records_rig.h"

static char got[256];
static int s_builds;

static void built(void) { s_builds++; }

/* `path`'s text, NUL-terminated; NULL when it is missing. */
static char *text_of(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    char *text = calloc(1, (size_t) size + 1);
    if (!text || fread(text, 1, (size_t) size, file) != (size_t) size) exit(1);
    fclose(file);
    return text;
}

/* A corpus file's text; exits when it is missing, since every check below rests on it. */
static char *corpus(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", getenv("LUMILANG_CORPUS") ? getenv("LUMILANG_CORPUS") : ".", name);
    char *text = text_of(path);
    if (!text) {
        printf("  FAIL  the corpus document %s is missing\n", path);
        exit(1);
    }
    return text;
}

/* ac_sys_verbs with a 200 px slider: it states no width, so no finger reaches it (the original fired its change). */
static char *verbs_document(void)
{
    static const char anchor[] = "\"id\": \"change\",";
    char *text = corpus("ac_sys_verbs.lumi.json"), *slider = strstr(text, anchor);
    if (!slider) {
        printf("  FAIL  ac_sys_verbs.lumi.json has no slider \"change\"\n");
        exit(1);
    }
    size_t head = (size_t) (slider - text) + sizeof anchor - 1, size = strlen(text) + 32;
    char *wide = malloc(size);
    if (!wide) exit(1);
    snprintf(wide, size, "%.*s \"width\": 200,%s", (int) head, text, text + head);
    free(text);
    return wide;
}

static int s_heard, s_heard_local;
static char s_last[64];

static void on_event(const lumilang_event_t *event)
{
    s_heard++;
    s_heard_local += event->local;
    snprintf(s_last, sizeof s_last, "%s", event->verb);
}

/* The finger down on record `id` of `pane` at `along` thousandths of its width, held `ms`, then lifted. */
static void press(void *pane, const char *id, int along, uint32_t ms)
{
    lumilang_dump_record_t row;
    if (!rig_record_in(pane, id, &row)) return;
    int32_t x = row.area.x1 + (row.area.x2 - row.area.x1) * along / 1000, y = (row.area.y1 + row.area.y2) / 2;
    uint32_t down = rig_now() + 20;
    for (uint32_t sample = down; sample <= down + ms; sample += 20) rig_finger(x, y, true, sample);
    rig_finger(x, y, false, rig_now() + 20);
    rig_run(rig_now() + 500);
}

/* Every trigger of ac_sys_verbs used once in `pane` (NULL: the screen): a tap on each button, a hold, a press on the
 * slider; how many reached the listener (all of them: LumiLang filters no verb), and how many said they came from a local
 * document. */
static int use_all(void *pane)
{
    s_heard = s_heard_local = 0;
    lumilang_on_event(on_event);
    press(pane, "tap", 500, 40);
    press(pane, "short", 500, 40);
    press(pane, "hold", 500, 700);
    press(pane, "change", 800, 40);   /* one value: a drag's every step is a change */
    press(pane, "bound", 500, 40);
    lumilang_on_event(NULL);
    return s_heard;
}

static void every_event_says_where_its_document_came_from(void)
{
    char *doc = verbs_document(), *state = corpus("ac_sys_verbs.state.json");
    lumilang_report_t report;
    world();
    rig_load(doc, state, &report);
    int reached = use_all(NULL);
    snprintf(got, sizeof got, "%d reached, %d local", reached, s_heard_local);
    expect("tap, shorthand tap, hold, change and a state-bound emit reach the host, none marked local",
           reached == 5 && s_heard_local == 0);

    lumilang_load_local(doc, state, &report);
    rig_run(rig_now() + 5);
    reached = use_all(NULL);
    snprintf(got, sizeof got, "%d reached, %d local", reached, s_heard_local);
    expect("the same text loaded as the host's own: all five marked local", reached == 5 && s_heard_local == 5);

    lumilang_err_t patched = lumilang_patch("{\"verb\":\"sys.factory_reset\"}", &report);
    snprintf(got, sizeof got, "lumilang_patch answered %d", patched);
    expect("an app's state cannot patch a local screen, whose bound verbs its host trusts",
           patched == LUMILANG_ERR_INVALID_STATE);

    int before = s_builds;
    rig_load(doc, state, &report);
    use_all(NULL);
    snprintf(got, sizeof got, "%d local, built %d times", s_heard_local, s_builds - before);
    expect("an app sending a local document's text verbatim is rebuilt as its own, not patched into the local one",
           s_heard_local == 0 && s_builds == before + 1);
    free(doc);
    free(state);
}

/* A text read in pieces of seven bytes, counted, and cut short with `s_cut`. */
static const char *s_pieces;
static int s_reads;
static luminode_err_t s_cut;
static luminode_err_t in_pieces(const lumilang_poured_t *document, luminode_stream_t *stream)
{
    s_reads++;
    size_t length = s_cut ? document->length / 2 : document->length;
    for (size_t at = 0; at < length; at += 7)
        if (!luminode_stream_feed(stream, s_pieces + at, length - at < 7 ? length - at : 7)) return LUMINODE_OK;
    return s_cut;
}

/* The host's own document poured: screen and layer, a state for the one up, and a source that fails. @req FMT-31 */
static void a_poured_document_answers_as_its_text_does(void)
{
    char *doc = verbs_document(), *state = corpus("ac_sys_verbs.state.json");
    lumilang_poured_t poured = { lumilang_fnv64(LUMILANG_FNV64_BASIS, doc, strlen(doc)), strlen(doc), in_pieces };
    lumilang_report_t report;
    world();
    s_pieces = doc;
    rig_load(doc, state, &report);
    s_reads = 0;
    lumilang_err_t loaded = lumilang_load_local(lumilang_document_pour(&poured), state, &report);
    rig_run(rig_now() + 5);
    use_all(NULL);
    snprintf(got, sizeof got, "answered %d, read %d times, %d local", loaded, s_reads, s_heard_local);
    expect("over an app's document of the same text it is read and loaded as the host's own: all five marked local",
           loaded == LUMILANG_OK && s_reads == 1 && s_heard_local == 5);

    int before = s_builds;
    loaded = lumilang_load_local(lumilang_document_pour(&poured), "{\"verb\":\"own\"}", &report);
    use_all(NULL);
    snprintf(got, sizeof got, "answered %d, read %d times, last '%s', built %d times", loaded, s_reads, s_last, s_builds - before);
    expect("up, it takes a new state and is neither read nor built", loaded == LUMILANG_OK && s_reads == 1 && !strcmp(s_last, "own") && s_builds == before);

    const luminode_err_t cuts[] = { LUMINODE_E_NOMEM, LUMINODE_E_SYNTAX };
    const lumilang_err_t answers[] = { LUMILANG_ERR_NO_MEM, LUMILANG_ERR_INVALID_ARG };
    poured.fingerprint++;
    for (int at = 0; at < 2; at++) {
        s_cut = cuts[at];
        lumilang_err_t screen = lumilang_load_local(lumilang_document_pour(&poured), state, &report);
        lumilang_err_t layer = rig_sheet_load(lumilang_document_pour(&poured), state, &report);
        use_all(NULL);
        snprintf(got, sizeof got, "cut by %d: answered %d and %d, built %d times, %d local", cuts[at], screen, layer, s_builds - before, s_heard_local);
        expect("cut short, its reason is the answer and the screen up stays", screen == answers[at] && layer == answers[at] && s_builds == before && s_heard_local == s_heard && s_heard);
    }
    s_cut = LUMINODE_OK;
    loaded = rig_sheet_load(lumilang_document_pour(&poured), state, &report);
    snprintf(got, sizeof got, "answered %d", loaded);
    expect("whole again, a layer takes it", loaded == LUMILANG_OK);
    lumilang_dump_record_t row;
    s_cut = LUMINODE_E_NOMEM;
    loaded = rig_sheet_load(lumilang_document_pour(&poured), state, &report);
    rig_run(rig_now() + 5);
    bool stays = lumilang_dump_row(true, 0, &row);
    snprintf(got, sizeof got, "answered %d, the layer has records %d", loaded, stays);
    expect("cut short over a layer that is up, that layer stays", loaded == LUMILANG_ERR_NO_MEM && stays);
    s_cut = LUMINODE_OK;
    lumilang_layer_close(RIG_SHEET);
    lumilang_document_pour(NULL);
    free(doc);
    free(state);
}

static void a_layer_answers_for_its_own_document(void)
{
    char *doc = verbs_document(), *state = corpus("ac_sys_verbs.state.json");
    lumilang_report_t report;
    world();
    lumilang_load(doc, state, &report);
    rig_sheet_load(doc, state, &report);
    rig_run(rig_now() + 5);
    use_all(rig_overlay());
    snprintf(got, sizeof got, "local from the layer %d of %d", s_heard_local, s_heard);
    expect("a layer over an app marks its events local", s_heard_local == 5 && s_heard == 5);
    free(doc);
    free(state);
}

static void a_swipe_says_where_its_screen_came_from(void)
{
    lumilang_report_t report;
    world();
    lumilang_load("{\"lumilang\":1,\"on\":{\"swipe\":{\"left\":{\"emit\":\"sys.back\"}}},"
               "\"root\":{\"type\":\"label\",\"text\":\"x\"}}", NULL, &report);
    s_heard = s_heard_local = 0;
    lumilang_on_event(on_event);
    lumilang_swipe("left");
    lumilang_on_event(NULL);
    snprintf(got, sizeof got, "%d reached, %d local", s_heard, s_heard_local);
    expect("a document swipe reaches the host, not marked local", s_heard == 1 && s_heard_local == 0);
}

static void a_verb_reaches_the_host_unchanged(void)
{
    char *doc = corpus("ac_emit_topic.lumi.json");
    lumilang_report_t report;
    world();
    rig_load(doc, NULL, &report);
    s_heard = 0;
    lumilang_on_event(on_event);
    press(NULL, "b", 500, 40);
    lumilang_on_event(NULL);
    snprintf(got, sizeof got, "%d reached, last '%s'", s_heard, s_last);
    expect("a verb, however it is spelled, reaches the host unchanged: LumiLang gives none a meaning",
           s_heard == 1 && !strcmp(s_last, "../../etc/system.reboot"));
    free(doc);
}

/* The record `id`, or else the root's first child (a corpus document names none); its drawn width and height. */
static bool box_size(const char *id, int32_t *width, int32_t *height)
{
    lumilang_dump_record_t row;
    bool found = id && rig_record(id, &row);
    for (int index = 1; !found && rig_row(index, &row); index++) found = row.parent == 0;
    *width = found ? row.area.x2 - row.area.x1 + 1 : -1;
    *height = found ? row.area.y2 - row.area.y1 + 1 : -1;
    return found;
}

/* @req SEC-22 - two 50% boxes in a col sized by its content asked LVGL for a layout that never settles, and its
 * assert restarted the panel (fuzz finding B-F03): the col is measured without them, 0 here, and they are 50% of
 * that in pixels, counted. */
static void a_percent_of_a_hugging_parent_is_content(void)
{
    char *doc = corpus("bf03_percent_loop.lumi.json");
    lumilang_report_t report;
    world();
    unsigned before = lumilang_guard().percent_of_content;
    lumilang_err_t outcome = lumilang_load(doc, NULL, &report);
    rig_run(rig_now() + 5);
    int32_t width, height;
    box_size(NULL, &width, &height);
    snprintf(got, sizeof got, "%s, height %d, %u counted", lumilang_err_name(outcome), (int) height,
             lumilang_guard().percent_of_content - before);
    expect("a 50% height in a hugging col is a fixed share of the col measured without it (0), counted, twice",
           outcome == LUMILANG_OK && height == 0 && lumilang_guard().percent_of_content == before + 2);
    free(doc);
}

/* @req SEC-22 - a bound or computed size past the schema's 0..4096 used to overflow int32 at the density multiply
 * (A-crafted finding F2: -2e9 x 2 drew a 294,967,296 px box, 2e9 x 2 none at all); held at the edge, counted. */
static void a_size_out_of_range_is_held_at_its_edge(void)
{
    static const struct { const char *doc, *state; int32_t want; } cases[] = {
        { "n_width_state_huge.lumi.json", "n_width_state_huge.state.json", 4096 },
        { "n_width_state_neg.lumi.json", "n_width_state_neg.state.json", 0 },
        { "n_width_expr_huge.lumi.json", NULL, 4096 },
    };
    for (size_t case_index = 0; case_index < sizeof cases / sizeof cases[0]; case_index++) {
        char *doc = corpus(cases[case_index].doc), *state = cases[case_index].state ? corpus(cases[case_index].state) : NULL;
        lumilang_report_t report;
        world();
        unsigned before = lumilang_guard().sizes_clamped;
        lumilang_err_t outcome = lumilang_load(doc, state, &report);
        rig_run(rig_now() + 5);
        int32_t width, height;
        box_size("b", &width, &height);
        unsigned held = lumilang_guard().sizes_clamped - before;
        snprintf(got, sizeof got, "%s, %d x %d, %u held", lumilang_err_name(outcome), (int) width, (int) height, held);
        char what[160];
        snprintf(what, sizeof what, "%s: its size is %d px, not wrapped, and counted", cases[case_index].doc,
                 (int) cases[case_index].want);
        expect(what, outcome == LUMILANG_OK && width == cases[case_index].want && height == cases[case_index].want && held >= 2);
        free(doc);
        free(state);
    }
}

/* @req SEC-22 - 4096 px is the edge and is kept; 4097 px and 1000 mm (5906 px at 150 dpi) are held at it, counted. */
static void a_size_is_held_only_past_the_edge(void)
{
    static const struct { const char *what, *width; int32_t want; bool held; } cases[] = {
        { "4096 px is the edge itself: kept, not counted", "4096", 4096, false },
        { "4097 px is held at 4096 and counted", "4097", 4096, true },
        { "an expression of 4096 is the edge too: kept, not counted", "\"{4096}\"", 4096, false },
        { "an expression of 4097 is held at 4096 and counted", "\"{4097}\"", 4096, true },
        { "100mm is 591 px at 150 dpi: kept, not counted", "\"100mm\"", 591, false },
        { "1000mm is 5906 px: held at 4096 and counted", "\"1000mm\"", 4096, true },
    };
    for (size_t case_index = 0; case_index < sizeof cases / sizeof cases[0]; case_index++) {
        char doc[256];
        snprintf(doc, sizeof doc, "{\"lumilang\":1,\"root\":{\"type\":\"box\",\"children\":[{\"type\":\"box\",\"id\":\"b\",\"width\":%s,\"height\":10}]}}",
                 cases[case_index].width);
        lumilang_report_t report;
        world();
        unsigned before = lumilang_guard().sizes_clamped;
        lumilang_err_t outcome = lumilang_load(doc, NULL, &report);
        rig_run(rig_now() + 5);
        int32_t width = rig_width("b");
        unsigned held = lumilang_guard().sizes_clamped - before;
        snprintf(got, sizeof got, "%s, %d px, %u held", lumilang_err_name(outcome), (int) width, held);
        expect(cases[case_index].what, outcome == LUMILANG_OK && width == cases[case_index].want && (held > 0) == cases[case_index].held);
    }
}

/* @req SEC-22 - `max-lines` 1e30 times a line height, and a shape's `hug` read as LVGL's content code (2^30 - 1 px),
 * overflowed int32 (fuzz #2078, #2095); each is held, counted and the document still builds; so is a repeat count past 255. */
static void a_line_count_and_a_shape_hug_are_held(void)
{
    static const struct { const char *what, *doc; } cases[] = {
        { "max-lines 1e30 is held at 16", "{\"lumilang\":1,\"root\":{\"type\":\"label\",\"text\":0,\"max-lines\":1e30}}" },
        { "a line's height 'hug' is its group's",
          "{\"lumilang\":1,\"root\":{\"type\":\"shapes\",\"width\":100,\"height\":1,\"children\":[{\"type\":\"line\","
          "\"points\":[[5,0],[8,1]],\"height\":\"hug\"}]}}" },
        { "a repeat's count 1000 is held at 255 (CAP-1)",
          "{\"lumilang\":1,\"root\":{\"type\":\"box\",\"children\":[{\"type\":\"repeat\",\"count\":1000,\"children\":[]}]}}" },
        { "a shapes group's repeat count 1000 is held at 255 (CAP-1)",
          "{\"lumilang\":1,\"root\":{\"type\":\"shapes\",\"height\":1,\"children\":[{\"type\":\"repeat\",\"count\":1000,\"children\":[]}]}}" },
    };
    for (size_t case_index = 0; case_index < sizeof cases / sizeof cases[0]; case_index++) {
        lumilang_report_t report;
        world();
        unsigned before = lumilang_guard().sizes_clamped;
        lumilang_err_t result = lumilang_load(cases[case_index].doc, NULL, &report);
        rig_run(rig_now() + 5);   /* records hold a shape's hug at its group's first layout, a draw: the group has an area */
        unsigned held = lumilang_guard().sizes_clamped - before;
        snprintf(got, sizeof got, "%s, %u held", lumilang_err_name(result), held);
        expect(cases[case_index].what, result == LUMILANG_OK && held >= 1);
    }
}

/* @req SEC-7 - a member name twice is refused whole, document or state, and counted: the panel and lumilangcheck
 * used to read the first and the last of them. */
static void a_repeated_name_is_refused_not_resolved(void)
{
    static const char *const twice[] = { "dup_type.lumi.json", "dup_width.lumi.json", "dup_count.lumi.json" };
    lumilang_report_t report;
    world();
    for (size_t name_index = 0; name_index < sizeof twice / sizeof *twice; name_index++) {
        char *doc = corpus(twice[name_index]);
        unsigned before = lumilang_guard().duplicate_keys;
        lumilang_err_t outcome = lumilang_load(doc, NULL, &report);
        snprintf(got, sizeof got, "%s: %s, line %d, %u counted", twice[name_index], lumilang_err_name(outcome), report.err_line,
                 lumilang_guard().duplicate_keys - before);
        expect("a corpus document with a repeated member name is refused, where, and counted",
               outcome != LUMILANG_OK && report.err_line == 1 && lumilang_guard().duplicate_keys == before + 1);
        free(doc);
    }
    unsigned before = lumilang_guard().duplicate_keys;
    lumilang_err_t outcome = lumilang_load("{\"lumilang\": 1, \"root\": {\"type\": \"label\", \"id\": \"l\", \"text\": \"{t}\"}}",
                                 "{\"t\":\"first\",\"t\":\"last\"}", &report);
    rig_run(rig_now() + 5);
    const char *text = rig_text("l");
    snprintf(got, sizeof got, "%s, text '%s', %u counted", lumilang_err_name(outcome), text,
             lumilang_guard().duplicate_keys - before);
    expect("a state with a repeated key is not read - neither value shows - and is counted",
           outcome == LUMILANG_OK && !strstr(text, "first") && !strstr(text, "last") &&
           lumilang_guard().duplicate_keys == before + 1);
}

/* @req SEC-22 - a pushed state was parsed into the heap a board without PSRAM draws everything else from, counted by
 * nobody (A-crafted finding F4: 5,000 keys); over LUMILANG_STATE_MAX_BYTES it is refused whole, once, and counted, as a
 * load and as a patch, and the screen up keeps its state. The largest states the examples push still go through. */
static char *example(const char *path)
{
    char full[512];
    snprintf(full, sizeof full, "%s/../../../lumilang/examples/%s", getenv("LUMILANG_CORPUS") ? getenv("LUMILANG_CORPUS") : ".", path);
    return text_of(full);
}

static void a_state_over_its_budget_is_refused_whole(void)
{
    char *doc = corpus("st_manykeys.lumi.json"), *big = corpus("st_manykeys.state.json");
    lumilang_report_t report;
    world();
    unsigned before = lumilang_guard().states_refused;
    lumilang_err_t load = lumilang_load(doc, big, &report);
    lumilang_err_t up = lumilang_load(doc, "{\"k0\":\"kept\"}", &report);
    lumilang_err_t patch = lumilang_patch(big, &report);
    rig_run(rig_now() + 5);
    const char *text = rig_text("l");
    snprintf(got, sizeof got, "load %s, patch %s, label '%s', %u refused", lumilang_err_name(load), lumilang_err_name(patch),
             text, lumilang_guard().states_refused - before);
    expect("a 72 KB state is refused as a load and as a patch, each counted once, and the screen keeps 'kept'",
           load == LUMILANG_ERR_NO_MEM && up == LUMILANG_OK && patch == LUMILANG_ERR_NO_MEM && !strcmp(text, "kept")
               && lumilang_guard().states_refused == before + 2);
    free(doc);
    free(big);
    static const char *const fits[][2] = {
        { "ha_widgets_readings/ha_widgets_readings.lumi.json", "ha_widgets_readings/ha_widgets_readings.state.json" },
        { "ha_widgets_camera/ha_widgets_camera.lumi.json", "ha_widgets_camera/ha_widgets_camera.state.json" },
    };
    for (size_t fit_index = 0; fit_index < sizeof fits / sizeof fits[0]; fit_index++) {
        char *document = example(fits[fit_index][0]), *pushed = example(fits[fit_index][1]);
        world();
        before = lumilang_guard().states_refused;
        lumilang_err_t outcome = document && pushed ? lumilang_load(document, pushed, &report) : LUMILANG_ERR_INVALID_ARG;
        snprintf(got, sizeof got, "%s, %u refused", lumilang_err_name(outcome), lumilang_guard().states_refused - before);
        char what[160];
        snprintf(what, sizeof what, "the example state %s goes through", fits[fit_index][1]);
        expect(what, document && pushed && lumilang_guard().states_refused == before);
        free(document);
        free(pushed);
    }
}

/* @req SEC-22 - a camera's scale of 2e9 overflowed the 3D layout's fixed point (A-crafted finding F6); its scale and
 * at are held to SPEC.md's range, each counted, and the scene still builds. */
static void a_camera_past_its_range_is_held(void)
{
    char *doc = corpus("d3_camera_extreme.lumi.json");
    lumilang_report_t report;
    world();
    unsigned before = lumilang_guard().camera_held;
    lumilang_err_t outcome = lumilang_load(doc, NULL, &report);
    snprintf(got, sizeof got, "%s, %u held", lumilang_err_name(outcome), lumilang_guard().camera_held - before);
    expect("scale [2e9, 2e9] and at [2e6, 2e6] are held at 1000 and 1000, four counted, and the scene builds",
           outcome == LUMILANG_OK && lumilang_guard().camera_held - before >= 4);
    free(doc);
}

/* FNV-1a over the last frame's pixels: two frames drew the same where their sums agree. */
static uint32_t frame_sum(void)
{
    uint32_t sum = 2166136261u;
    for (int32_t y = 0; y < 320; y++)
        for (int32_t x = 0; x < 480; x++) sum = (sum ^ rig_pixel(x, y)) * 16777619u;
    return sum;
}

/* @req UI-15 - a patch dirtied a text on the page shown last and a second one before the refresh hid that page: the
 * cut left the dirty record's index behind, and the next repaint climbed the records from it past the ones the cut kept
 * (#4224). Two patches before one refresh draw what a fresh build of their state draws. */
#define DOC_PAGE_TEXT \
    "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"label\",\"id\":\"title\",\"text\":\"{tab}\"}," \
    "{\"type\":\"box\",\"id\":\"p0\",\"hidden\":\"{tab != 0}\",\"children\":[{\"type\":\"label\",\"text\":\"{msg}\"}]}," \
    "{\"type\":\"box\",\"id\":\"p1\",\"hidden\":\"{tab != 1}\",\"children\":[{\"type\":\"label\",\"text\":\"one\"}]}]}}"

static void a_page_cut_between_two_patches_leaves_no_dirty_record(void)
{
    lumilang_report_t report;
    lumilang_dump_record_t row;
    rig_direct(true);   /* the areas kept record by record, as a partial display keeps them */
    world();
    rig_load(DOC_PAGE_TEXT, "{\"tab\":1,\"msg\":\"a\"}", &report);
    lumilang_patch("{\"tab\":0,\"msg\":\"a\"}", &report);   /* p0 shows: its records at the end, the page shown last */
    rig_run(rig_now() + 5);
    lumilang_err_t dirtied = lumilang_patch("{\"tab\":0,\"msg\":\"b\"}", &report);
    lumilang_err_t hid = lumilang_patch("{\"tab\":1,\"msg\":\"b\"}", &report);   /* before any refresh */
    rig_run(rig_now() + 5);
    bool page_gone = !rig_record("p0", &row);
    uint32_t patched = frame_sum();
    world();
    rig_load(DOC_PAGE_TEXT, "{\"tab\":1,\"msg\":\"b\"}", &report);
    uint32_t fresh = frame_sum();
    rig_direct(false);
    snprintf(got, sizeof got, "%s then %s, p0 %s, frame %08x, a fresh build's %08x", lumilang_err_name(dirtied),
             lumilang_err_name(hid), page_gone ? "gone" : "shown", (unsigned) patched, (unsigned) fresh);
    expect("a text patched on the page shown last, then the page hidden before the refresh: it draws as a fresh build",
           dirtied == LUMILANG_OK && hid == LUMILANG_OK && page_gone && patched == fresh);
}

/* A document or a part of one that a test writes: `used` bytes of `text`. */
typedef struct { char text[1 << 18]; size_t used; } written_t;

static void put(written_t *out, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    out->used += (size_t) vsnprintf(out->text + out->used, sizeof out->text - out->used, format, arguments);
    va_end(arguments);
    if (out->used >= sizeof out->text) broke("a written document is cut at %zu bytes", sizeof out->text);
}

/* `leaf` inside one repeat of each of `counts`, outermost first; `binding` makes the outermost one no template. */
static void put_repeated(written_t *out, const int *counts, int levels, const char *leaf, bool binding)
{
    for (int level = 0; level < levels; level++)
        put(out, "{\"type\":\"repeat\",\"count\":%d,%s\"children\":[", counts[level], binding && !level ? "\"binding\":{}," : "");
    put(out, "%s", leaf);
    for (int level = 0; level < levels; level++) put(out, "]}");
}

/* `text` loaded and drawn once, within a minute or the test dies of it. */
static lumilang_err_t loaded_in_time(const char *text, lumilang_report_t *report)
{
    world();
    alarm(60);
    lumilang_err_t outcome = lumilang_load(text, NULL, report);
    rig_run(rig_now() + 5);
    alarm(0);
    return outcome;
}

/* @req SEC-27 - repeats multiply past 32 bits: a group's shapes are counted held, so it is refused as too large. */
static void a_shapes_group_counted_past_32_bits_is_refused(void)
{
    static const char box[] = "{\"type\":\"box\",\"width\":1,\"height\":1}";
    static const struct { const char *what; int grid[2], boxes; bool no_template; int chain[8], levels, more; } cases[] = {
        { "130,050 shapes whose sum with a deeper chain is 834 in 32 bits: refused, the rest drawn",
          { 255, 255 }, 2, true, { 90, 85, 252, 189, 136, 109, 63, 69 }, 8, 0 },
        { "1,024 templated shapes whose sum with a deeper chain is one under them in 32 bits: refused, the rest drawn",
          { 32, 32 }, 1, false, { 240, 29, 43, 113, 127 }, 5, 14 },
    };
    static written_t doc;
    for (size_t case_index = 0; case_index < sizeof cases / sizeof *cases; case_index++) {
        doc.used = 0;
        put(&doc, "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"shapes\",\"width\":100,\"height\":100,\"children\":[");
        char boxes[128];
        snprintf(boxes, sizeof boxes, cases[case_index].boxes == 2 ? "%s,%s" : "%s", box, box);
        put_repeated(&doc, cases[case_index].grid, 2, boxes, cases[case_index].no_template);
        put(&doc, ",");
        put_repeated(&doc, cases[case_index].chain, cases[case_index].levels, box, false);
        for (int index = 0; index < cases[case_index].more; index++) put(&doc, ",%s", box);
        put(&doc, "]},{\"type\":\"label\",\"id\":\"ok\",\"text\":\"ok\"}]}}");
        lumilang_report_t report;
        lumilang_err_t outcome = loaded_in_time(doc.text, &report);
        snprintf(got, sizeof got, "%s, %d ignored, '%s'", lumilang_err_name(outcome), report.ignored_props, rig_text("ok"));
        expect(cases[case_index].what, outcome == ESP_OK && report.ignored_props >= 1 && !strcmp(rig_text("ok"), "ok"));
    }
}

/* `params` and the body `root` of component `c`, used once as "x" beside a label "ok". */
static void put_component(written_t *out, const char *params, const char *root)
{
    out->used = 0;
    put(out, "{\"lumilang\":1,\"components\":{\"c\":{\"params\":%s,\"root\":%s}},\"root\":{\"type\":\"col\",\"children\":["
             "{\"type\":\"c\",\"id\":\"x\"},{\"type\":\"label\",\"id\":\"ok\",\"text\":\"ok\"}]}}", params, root);
}

/* @req SEC-27 @req UI-58 - a param that names itself ends: a value string reads as absent, a {"param"} refuses the document. */
static void a_parameter_that_names_itself_ends(void)
{
    static const char label[] = "{\"type\":\"label\",\"text\":\"{a}\"}";
    static const struct { const char *what, *params, *root, *text; bool refused; } cases[] = {
        { "a value string naming its own param reads as nothing", "{\"a\":\"{a}\"}", label, "", false },
        { "two value strings naming each other read as nothing", "{\"a\":\"{b}\",\"b\":\"{a}\"}", label, "", false },
        { "a number naming its own param ends", "{\"a\":\"{a + 1}\"}",
          "{\"type\":\"box\",\"width\":\"{a}\",\"height\":10}", NULL, false },
        { "params through params still read", "{\"a\":\"{b}\",\"b\":\"{c}\",\"c\":\"seven\"}", label, "seven", false },
        { "a {\"param\"} naming itself refuses the document", "{\"a\":{\"param\":\"a\"}}",
          "{\"type\":\"label\",\"text\":{\"param\":\"a\"}}", NULL, true },
    };
    static written_t doc;
    lumilang_report_t report;
    for (size_t case_index = 0; case_index < sizeof cases / sizeof *cases; case_index++) {
        put_component(&doc, cases[case_index].params, cases[case_index].root);
        lumilang_err_t outcome = loaded_in_time(doc.text, &report);
        char read[64];   /* rig_text() answers in one buffer */
        snprintf(read, sizeof read, "%s", rig_text("x"));
        snprintf(got, sizeof got, "%s, '%s'", lumilang_err_name(outcome), read);
        expect(cases[case_index].what, cases[case_index].refused ? outcome != ESP_OK
               : outcome == ESP_OK && !strcmp(rig_text("ok"), "ok") && (!cases[case_index].text || !strcmp(read, cases[case_index].text)));
    }
}

/* @req SEC-27 - twenty params each naming the next four times write one value out 4^20 times, within the depth a document may nest. */
static void params_that_write_each_other_out_are_refused(void)
{
    static written_t params, doc;
    params.used = 0;
    put(&params, "{");
    for (int level = 0; level < 20; level++) {
        put(&params, "\"p%d\":[", level);
        for (int copy = 0; copy < 4; copy++) put(&params, "%s{\"param\":\"p%d\"}", copy ? "," : "", level + 1);
        put(&params, "],");
    }
    put(&params, "\"p20\":\"x\"}");
    put_component(&doc, params.text, "{\"type\":\"label\",\"text\":\"t\",\"class\":{\"param\":\"p0\"}}");
    lumilang_report_t report;
    lumilang_err_t outcome = loaded_in_time(doc.text, &report);
    snprintf(got, sizeof got, "%s", lumilang_err_name(outcome));
    expect("a document its params write out without end is refused whole", outcome != ESP_OK);
}

/* @req SEC-27 - eight params each naming the next level's eight are 8^8 reads of one value: it reads a bounded number. */
static void a_fan_of_params_reads_a_bounded_number(void)
{
    static written_t params, doc;
    params.used = 0;
    put(&params, "{");
    for (int level = 0; level < 8; level++) {
        for (int name = 0; name < 8; name++) {
            put(&params, "\"p%d%d\":\"{", level, name);
            for (int next = 0; next < 8; next++)
                if (level < 7) put(&params, "%sp%d%d", next ? "+" : "", level + 1, next);
            put(&params, level < 7 ? "}\"," : "g}\",");
        }
    }
    put(&params, "\"a\":\"{p00}\"}");
    put_component(&doc, params.text, "{\"type\":\"label\",\"text\":\"{a}\"}");
    lumilang_report_t report;
    lumilang_err_t outcome = loaded_in_time(doc.text, &report);
    snprintf(got, sizeof got, "%s", lumilang_err_name(outcome));
    expect("a value that fans out through params loads and draws the rest", outcome == ESP_OK && !strcmp(rig_text("ok"), "ok"));
}

/* @req SEC-27 - a group's shape limit does not bound a repeat holding no shape, so such a repeat is not walked. */
static void a_shapes_repeat_of_no_shape_is_not_walked(void)
{
    static written_t empties, doc;
    static const int counts[] = { 255, 255 };
    empties.used = 0;
    for (int index = 0; index < 3000; index++) put(&empties, "%s{\"type\":\"repeat\",\"count\":0,\"children\":[]}", index ? "," : "");
    doc.used = 0;
    put(&doc, "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"shapes\",\"width\":100,\"height\":100,\"children\":[");
    put_repeated(&doc, counts, 2, empties.text, false);
    put(&doc, "]},{\"type\":\"label\",\"id\":\"ok\",\"text\":\"ok\"}]}}");
    lumilang_report_t report;
    lumilang_err_t outcome = loaded_in_time(doc.text, &report);
    snprintf(got, sizeof got, "%s, '%s'", lumilang_err_name(outcome), rig_text("ok"));
    expect("a shapes group of nested repeats of no shape loads at once", outcome == ESP_OK && !strcmp(rig_text("ok"), "ok"));
}

/* @req SEC-27 - a repeat too deep is met again for every instance of the one around it: 57 KB of them, 765,000 times. */
static void a_repeat_too_deep_is_logged_once(void)
{
    static written_t middle, doc;
    static const int counts[] = { 255, 1 };
    middle.used = 0;
    put(&middle, "{\"type\":\"box\",\"width\":1,\"height\":1}");
    for (int index = 0; index < 3000; index++) put(&middle, ",{\"type\":\"repeat\"}");
    doc.used = 0;
    put(&doc, "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"shapes\",\"width\":100,\"height\":100,\"children\":[");
    put_repeated(&doc, counts, 2, middle.text, true);
    put(&doc, "]}]}}");
    FILE *log = tmpfile();
    if (!log) {
        broke("no file to keep the log in");
        return;
    }
    fflush(stderr);
    int console = dup(STDERR_FILENO);
    dup2(fileno(log), STDERR_FILENO);
    lumilang_report_t report;
    lumilang_err_t outcome = loaded_in_time(doc.text, &report);
    fflush(stderr);
    dup2(console, STDERR_FILENO);
    close(console);
    rewind(log);
    char line[256];
    int lines = 0;
    while (fgets(line, sizeof line, log)) lines += strstr(line, "nests one level") != NULL;
    fclose(log);
    snprintf(got, sizeof got, "%s, %d lines", lumilang_err_name(outcome), lines);
    expect("a repeat nested too deep is logged once, however often it is met", outcome == ESP_OK && lines == 1);
}

/* @req SEC-20 - the five numbers of a map() over a full value stack: the evaluator writes none past it. */
static void a_map_over_a_full_stack_stays_inside_it(void)
{
    static written_t value;
    lumilang_value_debug_in_t input = { .total = 1 };
    lumilang_value_debug_t result;
    value.used = 0;
    put(&value, "{");
    for (int pick = 0; pick < 21; pick++) put(&value, "0?1:");
    put(&value, "2+map(5,0,10,0,8)}");   /* 42 slots wait, then 2 and the five: VALUE_STACK (48) */
    int status = lumilang_value_debug_eval(value.text, strlen(value.text), &input, &result);
    snprintf(got, sizeof got, "status %d, %g", status, (double) result.number);
    expect("a map over a full value stack reads its five numbers", !status && result.number == 6.0f);
    value.used = 0;
    put(&value, "{");
    for (int pick = 0; pick < 21; pick++) put(&value, "0?1:");
    put(&value, "2+(3+map(5,0,10,0,8))}");
    status = lumilang_value_debug_eval(value.text, strlen(value.text), &input, &result);
    snprintf(got, sizeof got, "status %d", status);
    expect("a value one slot deeper is refused", status != 0);
}

static void builds_counted(void) { lumilang_built_hook = built; }

RUN_ALL(builds_counted, every_event_says_where_its_document_came_from, a_poured_document_answers_as_its_text_does, a_layer_answers_for_its_own_document,
        a_swipe_says_where_its_screen_came_from, a_verb_reaches_the_host_unchanged,
        a_percent_of_a_hugging_parent_is_content,
        a_size_out_of_range_is_held_at_its_edge, a_size_is_held_only_past_the_edge,
        a_line_count_and_a_shape_hug_are_held,
        a_repeated_name_is_refused_not_resolved,
        a_state_over_its_budget_is_refused_whole, a_camera_past_its_range_is_held,
        a_page_cut_between_two_patches_leaves_no_dirty_record, a_shapes_group_counted_past_32_bits_is_refused,
        a_parameter_that_names_itself_ends, params_that_write_each_other_out_are_refused,
        a_fan_of_params_reads_a_bounded_number, a_shapes_repeat_of_no_shape_is_not_walked, a_repeat_too_deep_is_logged_once,
        a_map_over_a_full_stack_stays_inside_it)
