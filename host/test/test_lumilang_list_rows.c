/* UI-15: a list holds every item of its array unless its `limit` caps it, and a row past the 64th scrolls, reads, taps
 * and patches as the first did; a list that does not fit is refused whole. @req UI-15 @req CAP-1 */
#include "lumilang_records_rig.h"
#include "luminode.h"
#include "cmp_heap.c"
#include <time.h>

static cmp_heap_t s_heap;
static size_t s_cap = SIZE_MAX;

static size_t live(void)
{
    cmp_heap_read(&s_heap);
    return s_heap.live;
}

static size_t modelled_free(void)
{
    size_t used = live();
    return s_cap > used ? s_cap - used : 0;
}

static char got[200];
static char s_from[64], s_verb[64];
static lumilang_report_t report;

/* check() with the reason as printf writes it. */
#define holds_true(ok, what, ...) do { snprintf(why, sizeof why, __VA_ARGS__); check(what, ok, why); } while (0)
static char why[200];

static void on_event(const lumilang_event_t *event)
{
    snprintf(s_verb, sizeof s_verb, "%s", event->verb ? event->verb : "");
    snprintf(s_from, sizeof s_from, "%s", event->from ? event->from : "");
}

/* A row as wide as the glass, so a wrapping list puts one on a line. */
#define ROW "{\"type\":\"row\",\"id\":\"row\",\"width\":480,\"height\":60,\"padding\":0,\"align\":\"center\","        \
            "\"on\":{\"tap\":{\"emit\":{\"$\":\".v\"}}},\"children\":[{\"type\":\"label\",\"id\":\"name\",\"text\":\"{.n}\"}]}"
#define LIST(flow, keys, each) "{\"lumilang\":1,\"id\":\"rows\",\"root\":{\"type\":\"" flow "\",\"id\":\"list\",\"width\":\"fill\"," \
    "\"height\":\"fill\",\"padding\":0,\"gap\":0,\"scroll\":\"y\"," keys "\"each\":{\"$\":\"items\"" each "},\"children\":[" ROW "]}}"

static const char *items(int count)
{
    static char state[1 << 17];
    size_t at = (size_t) snprintf(state, sizeof state, "{\"items\":[");
    for (int index = 0; index < count; index++)
        at += (size_t) snprintf(state + at, sizeof state - at, "%s{\"n\":\"i%d\",\"v\":\"t%d\"}", index ? "," : "", index, index);
    snprintf(state + at, sizeof state - at, "]}");
    return state;
}

static const lumilang_virt_t *window(int32_t offset)
{
    const lumilang_virt_t *view = NULL;
    void *scroller = lumilang_tree_scroller_debug("list", 4);
    if (!scroller) broke("the list is no scroller");
    lumilang_tree_scroll_debug(scroller, offset, &view);
    if (!view) broke("the list is not virtualised");
    rig_run(rig_now() + 20);
    return view;
}

/* Row `index` scrolled to: its text, its verb and the id its tap reports. */
static void row_is_itself(const char *what, int index)
{
    window(index * 60);
    char id[32], name[32], want[32], verb[32];
    snprintf(id, sizeof id, "row_%d", index);
    snprintf(name, sizeof name, "name_%d", index);
    snprintf(want, sizeof want, "i%d", index);
    snprintf(verb, sizeof verb, "t%d", index);
    lumilang_dump_record_t row;
    if (!rig_record(id, &row)) {
        holds_true(false, what, "%s is not shown", id);
        return;
    }
    s_verb[0] = s_from[0] = '\0';
    rig_tap((row.area.x1 + row.area.x2) / 2, (row.area.y1 + row.area.y2) / 2);
    rig_run(rig_now() + 50);
    snprintf(got, sizeof got, "text %s, tap %s from %s", rig_text(name), s_verb, s_from);
    holds_true(!strcmp(rig_text(name), want) && !strcmp(s_verb, verb) && !strcmp(s_from, id), what, "%s", got);
}

static void boot(void)
{
    world();
    lumilang_on_event(on_event);
}

/* `doc` with `count` items: it holds `held` of them, the first, the 64th and 65th and the last as themselves. */
static void holds(const char *what, const char *doc, int count, int held)
{
    boot();
    rig_load(doc, items(count), &report);
    if (!held) {
        holds_true(!rig_record("row_0", &(lumilang_dump_record_t) { 0 }), what, "an empty list shows a row");
        return;
    }
    const lumilang_virt_t *view = window(0);
    holds_true(view->items == held && (int) report.truncated == count - held, what, "%d items held, %u dropped", view->items,
          report.truncated);
    const int rows[] = { 0, 63, 64, 150, held - 1 };
    for (size_t row = 0; row < sizeof rows / sizeof rows[0]; row++)
        if (rows[row] < held) row_is_itself(what, rows[row]);
}

static void patched(void)
{
    boot();
    rig_load(LIST("col", "", ""), items(10), &report);
    holds_true(lumilang_patch(items(300), &report) == ESP_OK, "a list grows to 300 by a patch", "refused");
    row_is_itself("its 300th row", 299);
    holds_true(window(0)->items == 300, "it holds 300", "%d", window(0)->items);
    window(299 * 60);
    holds_true(lumilang_patch(items(3), &report) == ESP_OK, "and shrinks to 3", "refused");
    holds_true(window(0)->items == 3, "it holds 3", "%d", window(0)->items);
    row_is_itself("the third of 3", 2);
}

/* A wrapping list keeps every item as a row of records: past the 255th too. */
static void wrapping(void)
{
    boot();
    rig_load(LIST("row", "\"wrap\":true,", ""), items(300), &report);
    const lumilang_virt_t *view = window(0);
    holds_true(view->items == 300 && view->offset_max == 300 * 60 - 320, "a wrapping list holds 300, a line each", "%d items, %d px", view->items,
               view->offset_max);
    const int rows[] = { 0, 254, 255, 299 };
    for (size_t row = 0; row < sizeof rows / sizeof rows[0]; row++) row_is_itself("a wrapping list's row", rows[row]);
}

/* A patch of a list scrolled to its end shows no parked row: the rows have rotated through the slots by then. */
static const char *unhidden(int count, int turn)
{
    static char state[1 << 14];
    size_t at = (size_t) snprintf(state, sizeof state, "{\"items\":[");
    for (int index = 0; index < count; index++)
        at += (size_t) snprintf(state + at, sizeof state - at, "%s{\"n\":\"%d.%d\",\"h\":false}", index ? "," : "", turn, index);
    snprintf(state + at, sizeof state - at, "]}");
    return state;
}

static void parked_stay(void)
{
    static const char *const doc = "{\"lumilang\":1,\"id\":\"rows\",\"root\":{\"type\":\"col\",\"id\":\"list\",\"width\":\"fill\",\"height\":\"fill\","
        "\"padding\":0,\"gap\":0,\"scroll\":\"y\",\"each\":{\"$\":\"items\"},\"children\":[{\"type\":\"row\",\"id\":\"row\",\"width\":480,"
        "\"height\":60,\"padding\":0,\"hidden\":\"{.h}\",\"children\":[{\"type\":\"label\",\"id\":\"name\",\"text\":\"{.n}\"}]}]}}";
    for (int count = 100; count <= 104; count++) {
        boot();
        rig_load(doc, unhidden(count, 0), &report);
        for (int px = 0; px < count * 60; px += 97) window(px);
        window(count * 60);
        int shown[2] = { 0, 0 };
        for (int pass = 0; pass < 2; pass++) {
            if (pass) holds_true(lumilang_patch(unhidden(count, 1), &report) == ESP_OK, "a patch at the list's end", "refused");
            rig_run(rig_now() + 40);
            for (int index = 0; index < count; index++) {
                char id[32];
                snprintf(id, sizeof id, "row_%d", index);
                shown[pass] += rig_record(id, &(lumilang_dump_record_t) { 0 });
            }
        }
        holds_true(shown[0] && shown[1] == shown[0], "a patch shows no parked row", "%d items: %d rows before, %d after", count, shown[0],
              shown[1]);
    }
}

/* 600 rows of 60 px are 36,000 px: the list scrolls 32,767 px, said, and nothing wraps round. */
static void far(void)
{
    boot();
    rig_load(LIST("col", "", ""), items(600), &report);
    const lumilang_virt_t *view = window(INT32_MAX);
    snprintf(got, sizeof got, "%d items, offset %d, view from %d", view->items, view->offset, view->view_first);
    printf("600 rows of 60 px: %s\n", got);
    holds_true(view->offset > 30000 && view->offset <= INT16_MAX && view->view_first > 500, "the far end stops at the scroll range", "%s", got);
    row_is_itself("a row near the range's end", 540);
}

static const char *const SMALL = "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"label\",\"id\":\"before\",\"text\":\"before\"}]}}";

/* A wrapping list builds every row: with no room for them the document is refused whole and the screen stays. */
static void no_room(void)
{
    boot();
    rig_load(SMALL, NULL, &report);
    size_t before = live();
    s_cap = before + 120 * 1024;
    lumilang_err_t err = lumilang_load(LIST("row", "\"wrap\":true,", ""), items(600), &report);
    holds_true(err == ESP_ERR_NO_MEM, "600 wrapped rows in 120 KB are refused", "%s", esp_err_to_name(err));
    rig_run(rig_now() + 20);
    holds_true(rig_record("before", &(lumilang_dump_record_t) { 0 }), "and the screen before stays", "it is gone");
    s_cap = SIZE_MAX;
}

/* A wrapping list's patch reads each row's item onward from the one before: items that move, or a row's own binding
 * that parks, must still read their own. */
static void repatched(void)
{
    static char reversed[1 << 14];
    size_t at = (size_t) snprintf(reversed, sizeof reversed, "{\"items\":[");
    for (int index = 299; index >= 0; index--)
        at += (size_t) snprintf(reversed + at, sizeof reversed - at, "{\"n\":\"i%d\",\"v\":\"t%d\"}%s", index, index, index ? "," : "]}");
    boot();
    rig_load(LIST("row", "\"wrap\":true,", ""), items(300), &report);
    holds_true(lumilang_patch(reversed, &report) == ESP_OK, "a wrapping list takes its items reversed", "refused");
    static const int slots[] = { 0, 1, 150, 299 };
    for (size_t n = 0; n < sizeof slots / sizeof slots[0]; n++) {
        window(slots[n] * 60);
        char name[32], want[32];
        snprintf(name, sizeof name, "name_%d", slots[n]);
        snprintf(want, sizeof want, "i%d", 299 - slots[n]);
        holds_true(!strcmp(rig_text(name), want), "each row shows its own item", "%s shows %s, not %s", name, rig_text(name), want);
    }
}

/* CPU time of one patch of a wrapping list of `count` rows whose row reads `hidden`, the fastest of 5. */
static double patch_ms(int count)
{
    static const char *const doc = "{\"lumilang\":1,\"root\":{\"type\":\"row\",\"wrap\":true,\"width\":\"fill\",\"height\":\"fill\",\"scroll\":\"y\","
        "\"each\":{\"$\":\"items\"},\"children\":[{\"type\":\"row\",\"width\":60,\"height\":30,\"hidden\":\"{.h > 0}\","
        "\"children\":[{\"type\":\"label\",\"text\":\"{.h}\"}]}]}}";
    static char state[2][1 << 16];
    for (int which = 0; which < 2; which++) {
        size_t at = (size_t) snprintf(state[which], sizeof state[which], "{\"items\":[");
        for (int index = 0; index < count; index++)
            at += (size_t) snprintf(state[which] + at, sizeof state[which] - at, "%s{\"h\":%d}", index ? "," : "", which && !index);
        snprintf(state[which] + at, sizeof state[which] - at, "]}");
    }
    boot();
    rig_load(doc, state[0], &report);
    double best = 1e9;
    for (int run = 1; run <= 5; run++) {
        struct timespec from, to;
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &from);
        holds_true(lumilang_patch(state[run % 2], &report) == ESP_OK, "a wrapping list is patched", "refused");
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &to);
        double ms = 1e3 * (double) (to.tv_sec - from.tv_sec) + 1e-6 * (double) (to.tv_nsec - from.tv_nsec);
        if (ms < best) best = ms;
    }
    return best;
}

/* 4 times the rows: a linear patch takes 4 times as long, a quadratic one 16. */
static void linear(void)
{
    double small = patch_ms(1000), large = patch_ms(4000);
    printf("@@PATCH 1000 rows %.2f ms, 4000 rows %.2f ms\n", small, large);
    holds_true(large < 8 * small, "a wrapping list's patch grows as its rows do", "%.2f ms at 1000 rows, %.2f ms at 4000", small, large);
}

/* Growing past the room there is: the patch is refused and the rows that were up stay. */
static void no_room_to_grow(void)
{
    boot();
    rig_load(LIST("row", "\"wrap\":true,", ""), items(100), &report);
    s_cap = live() + 40 * 1024;
    lumilang_err_t err = lumilang_patch(items(900), &report);
    holds_true(err == ESP_ERR_NO_MEM, "a patch to 900 wrapped rows in 40 KB more is refused", "%s", esp_err_to_name(err));
    s_cap = SIZE_MAX;
    rig_run(rig_now() + 20);
    row_is_itself("and a row that was up stays", 99);
    holds_true(window(0)->items == 100, "with the 100 rows it had", "%d", window(0)->items);
}

/* RAM a screen holds, by the rows of its list: the figures for a row. */
static void measured(const char *what, const char *keys, const char *flow)
{
    static const int counts[] = { 16, 64, 200 };
    for (size_t at = 0; at < sizeof counts / sizeof counts[0]; at++) {
        boot();
        rig_load(SMALL, NULL, &report);
        char doc[1024];
        snprintf(doc, sizeof doc, "{\"lumilang\":1,\"id\":\"rows\",\"root\":{\"type\":\"%s\",\"id\":\"list\",\"width\":\"fill\",\"height\":\"fill\","
                                  "\"padding\":0,\"gap\":0,\"scroll\":\"y\",%s\"each\":{\"$\":\"items\"},\"children\":[" ROW "]}}", flow, keys);
        const char *state = items(counts[at]);
        size_t before = live();
        rig_load(doc, state, &report);
        printf("@@ROWS %s %d items: %zu B\n", what, counts[at], live() - before);
    }
}

int main(void)
{
    luminode_heap_free = modelled_free;
    for (int count = 0; count <= 200; count = count == 0 ? 64 : count == 64 ? 200 : 201) {
        char what[64];
        snprintf(what, sizeof what, "no limit, %d items", count);
        holds(what, LIST("col", "", ""), count, count);
        snprintf(what, sizeof what, "limit 0, %d items", count);
        holds(what, LIST("col", "", ",\"limit\":0"), count, count);
    }
    holds("limit 64, 200 items", LIST("col", "", ",\"limit\":64"), 200, 64);
    holds("limit 200, 200 items", LIST("col", "", ",\"limit\":200"), 200, 200);
    patched();
    parked_stay();
    wrapping();
    far();
    repatched();
    linear();
    no_room();
    no_room_to_grow();
    measured("scrolling", "", "col");
    measured("wrapping", "\"wrap\":true,", "row");
    return tally();
}
