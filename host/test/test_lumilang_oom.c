/* @req DEV-24 @req CAP-6 @req CAP-1
 *
 * A document whose parse fits and whose build does not is refused whole: every
 * byte back, the screen before it up, and LUMINODE_HEAP_RESERVE never touched. The RAM icon store frees the oldest
 * icon let go of first and never a pinned one; a frame short of the reserve on another task is refused. @req UI-71
 * On main the build was unchecked: Lichtenstein left lab-board 3,339 B
 * and no network until a power cycle (2026-10-03).
 *
 *     python3 host/test/test_lumilang_oom.py
 *
 * Internal RAM is lvglcmp's counting allocator against a capacity set here; LVGL's pool is off it.
 */
#include "esp_log.h"
#include "esp_err.h"
#include "lumilang_records_rig.h"
#include "lumilang_assets.h"
#include "lumilang_icons.h"
#include "luminode.h"

#include <pthread.h>
#include <unistd.h>
#include "cmp_heap.c"

static cmp_heap_t s_heap;
static size_t s_cap = SIZE_MAX;   /* what luminode_heap_free() reads against */
static char got[160];

static const cmp_heap_t *heap(void)
{
    cmp_heap_read(&s_heap);
    return &s_heap;
}

static size_t modelled_free(void)
{
    size_t l = heap()->live;
    return s_cap > l ? s_cap - l : 0;
}

static const char *SMALL =
    "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"label\",\"id\":\"before\",\"text\":\"before\"}]}}";

/* A kilobyte of text that builds eight groups of 16 bound cells, each a repeat: a cheap
 * parse and an expensive build, the incident's shape. */
static const char *big_doc(void)
{
    static char doc[4096];
    int at = snprintf(doc, sizeof doc, "{\"lumilang\":1,\"classes\":{\"lit\":{\"background-color\":\"ok\"}},"
                                       "\"root\":{\"type\":\"col\",\"children\":[");
    for (int g = 0; g < 8; g++) {
        at += snprintf(doc + at, sizeof doc - (size_t) at,
                       "%s{\"type\":\"shapes\",\"id\":\"g%d\",\"width\":40,\"height\":160,\"children\":["
                       "{\"type\":\"repeat\",\"count\":16,\"children\":[{\"type\":\"box\",\"width\":6,\"height\":3,"
                       "\"at\":{\"x\": \"{(i * 7 + v%d) %% 100}\", \"y\": \"{100 - i * 6}\"},"
                       "\"class\":\"{v%d > i ? 'lit' : ''}\"}]}]}",
                       g ? "," : "", g, g, g);
    }
    snprintf(doc + at, sizeof doc - (size_t) at, "]}}");
    return doc;
}

static uint64_t show(const char *doc, esp_err_t *err)
{
    lumilang_report_t rep;
    *err = lumilang_load(doc, "{}", &rep);
    return lumilang_doc_id();
}

static esp_err_t err;
static uint64_t small_id, big_id;

/* @req CAP-1 - a widget is a record in LumiLang's heap, not an object in LVGL's pool: the stated ceiling is the most records
 * one tree indexes whatever the pool holds, and 300 spacers, past the 256 the host pool's 98,304 B gave at 384 B a widget,
 * build where the heap has room. */
static void the_widget_ceiling_is_the_records_not_the_pool(void)
{
    static char doc[8192];
    int at = snprintf(doc, sizeof doc, "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[");
    for (int n = 0; n < 300; n++)
        at += snprintf(doc + at, sizeof doc - (size_t) at, "%s{\"type\":\"spacer\"}", n ? "," : "");
    snprintf(doc + at, sizeof doc - (size_t) at, "]}}");
    lv_mem_monitor_t pool;
    lv_mem_monitor(&pool);
    show(doc, &err);
    snprintf(got, sizeof got, "ceiling %d, pool %u B, %s", lumilang_max_nodes(), (unsigned) pool.total_size, esp_err_to_name(err));
    expect("the widget ceiling is the records' own, and 300 widgets past the pool's old one build",
           lumilang_max_nodes() == LUMILANG_RECORDS_MAX_NODES && err == ESP_OK);
}
static size_t parse_cost, build_cost;

static void the_big_document_costs_its_build(void)
{
    small_id = show(SMALL, &err);
    size_t base = heap()->live;
    luminode_doc_t *t = luminode_parse(big_doc(), strlen(big_doc()), NULL);
    parse_cost = heap()->live - base;
    luminode_free(t);
    cmp_heap_mark();
    big_id = show(big_doc(), &err);
    build_cost = heap()->peak - base;
    snprintf(got, sizeof got, "parse %u B, parse and build %u B, %s", (unsigned) parse_cost,
             (unsigned) build_cost, esp_err_to_name(err));
    expect("with room, the big document builds, and its build costs far more than its parse",
           err == ESP_OK && big_id && big_id != small_id && build_cost > 4 * parse_cost);
}

/* Room for the parse above the reserve, not for the build. */
static size_t short_of_the_build(void)
{
    show(SMALL, &err);
    size_t base = heap()->live;
    s_cap = base + LUMINODE_HEAP_RESERVE + parse_cost + (build_cost - parse_cost) / 2;
    cmp_heap_mark();
    return base;
}

static void a_build_that_would_cut_into_the_reserve_is_refused(void)
{
    size_t base = short_of_the_build();
    uint64_t up = show(big_doc(), &err);
    size_t lowest = s_cap - heap()->peak;
    s_cap = SIZE_MAX;
    snprintf(got, sizeof got, "%s, lowest free %u B against %u, %u B held after", esp_err_to_name(err),
             (unsigned) lowest, (unsigned) LUMINODE_HEAP_RESERVE, (unsigned) (heap()->live - base));
    expect("refused for memory, the reserve never touched, the screen before it up, every byte back",
           err == ESP_ERR_NO_MEM && lowest >= LUMINODE_HEAP_RESERVE && up == small_id && heap()->live == base);
    up = show(big_doc(), &err);
    expect("with the memory back, the same document builds with no restart", err == ESP_OK && up == big_id);
}

static void any_allocation_failing_refuses_the_document(void)
{
    show(SMALL, &err);
    cmp_heap_fail_nth(0);
    show(big_doc(), &err);
    long asked = cmp_heap_fail_nth(0), whole = 0, unnamed = 0;
    show(SMALL, &err);
    size_t base = heap()->live;
    for (long n = 1; n <= asked; n++) {
        const char *why;
        unsigned refusals = lumilang_records_refused(NULL);
        cmp_heap_fail_nth(n);
        uint64_t up = show(big_doc(), &err);
        cmp_heap_fail_nth(0);
        whole += err == ESP_ERR_NO_MEM && up == small_id && heap()->live == base;
        unnamed += lumilang_records_refused(&why) != refusals && strstr(why, "unnamed");
        if (up != small_id) show(SMALL, &err);
        base = heap()->live;
    }
    snprintf(got, sizeof got, "%ld of %ld refused whole for memory, %ld unnamed", whole, asked, unnamed);
    expect("each allocation of parse and build, failed in turn, refuses the document whole for memory, by name",
           asked && whole == asked && !unnamed);
}

static void a_layer_that_would_cut_into_it_is_refused(void)
{
    lumilang_report_t rep;
    rig_sheet_load(SMALL, NULL, &rep);   /* once first: the layers' plane takes its handler, kept for every later layer */
    lumilang_layer_close(RIG_SHEET);
    rig_run(rig_now() + 5);
    size_t base = short_of_the_build();
    err = rig_sheet_load(big_doc(), "{}", &rep);
    s_cap = SIZE_MAX;
    rig_run(rig_now() + 5);   /* the refused load's deferred free */
    snprintf(got, sizeof got, "%s, %u rows, %u B held", esp_err_to_name(err),
             (unsigned) rig_rows_in(true), (unsigned) (heap()->live - base));
    expect("a layer is refused the same, none up and nothing held",
           err == ESP_ERR_NO_MEM && rig_rows_in(true) == 0 && heap()->live == base);
}

/* A 4 x 4 A8 icon streamed into lumilang's RAM store in two writes; 0 when refused. */
static lumilang_icon_t put_icon(const char *key, unsigned flags)
{
    uint8_t img[12 + 16] = { 0x19, 0x0e, 0, 0, 4, 0, 4, 0, 4, 0, 0, 0 };
    lumilang_icon_t h = lumilang_icons_ram.put_begin(key, strlen(key), sizeof img, flags);
    bool whole = h && lumilang_icons_ram.put_write(h, img, 5) && lumilang_icons_ram.put_write(h, img + 5, sizeof img - 5)
                 && lumilang_icons_ram.put_end(h);
    return whole ? h : 0;
}

static bool ram_has(const char *key)
{
    lumilang_icon_t h = 0;
    bool found = lumilang_icons_ram.get(key, strlen(key), &h) != NULL;
    lumilang_icons_ram.release(h);
    return found;
}

static void the_ram_store_reclaims_oldest_first_never_a_pinned_icon(void)
{
    static const uint8_t zeros[12 + 17];   /* no LVGL image header */
    size_t before = heap()->live;
    lumilang_icon_t a = put_icon("a", LUMILANG_ICON_PINNED), b = put_icon("b", 0), c = put_icon("c", 0);
    check("three icons are put", a && b && c, "a put was refused");
    lumilang_icons_ram.release(c);
    lumilang_icons_ram.release(b);
    check("reclaim frees the one let go of first", lumilang_icons_ram.reclaim(1) > 0 && !ram_has("c") && ram_has("b"),
          "c was not freed first");
    check("and all it may, but the pinned", lumilang_icons_ram.reclaim(SIZE_MAX) > 0 && !ram_has("b") && ram_has("a"),
          "b kept or a freed");
    check("which no reclaim takes", lumilang_icons_ram.reclaim(SIZE_MAX) == 0, "a reclaim freed bytes of the pinned icon");
    lumilang_icons_ram.release(a);
    check("its holder gone, it goes too", !ram_has("a"), "the pinned icon outlived its holder");
    lumilang_icon_t icon = lumilang_icons_ram.put_begin("icon", 1, sizeof zeros - 1, 0);
    check("a put short of its length is refused and never found",
          icon && lumilang_icons_ram.put_write(icon, zeros, 10) && !lumilang_icons_ram.put_end(icon) && !ram_has("icon"), "it was kept");
    icon = lumilang_icons_ram.put_begin("icon", 1, sizeof zeros - 1, 0);
    check("a write past its length is refused", !lumilang_icons_ram.put_write(icon, zeros, sizeof zeros), "it was taken");
    lumilang_icons_ram.put_abort(icon);
    icon = lumilang_icons_ram.put_begin("icon", 1, sizeof zeros - 1, 0);
    check("bytes whose header is not an LVGL image's are refused whole",
          icon && lumilang_icons_ram.put_write(icon, zeros, sizeof zeros - 1) && !lumilang_icons_ram.put_end(icon) && !ram_has("icon"), "they were kept");
    snprintf(got, sizeof got, "%zu B held after, %zu before", heap()->live, before);
    check("and every byte is given back", heap()->live == before, got);
}

static int s_reclaims;
static size_t s_free_told;
static size_t free_told(void) { return s_free_told; }
static size_t counted_reclaim(size_t need)
{
    (void) need;
    s_reclaims++;
    s_free_told += 4096;
    return 4096;
}
static lumilang_icon_store_t s_counted;

static void *worker_begin(void *out)
{
    *(void **) out = lumilang_image_begin(12 + 64);
    return NULL;
}

/* A frame short of the reserve: another task is refused and reclaims nothing (reclaim runs on the UI task only). */
static void a_worker_is_refused_never_reclaimed_for(void)
{
    s_counted = (lumilang_icon_store_t) { .get = lumilang_icons_ram.get, .release = lumilang_icons_ram.release, .reclaim = counted_reclaim };
    lumilang_icons_set(&s_counted);
    luminode_heap_free = free_told;
    s_free_told = LUMINODE_HEAP_RESERVE + 10;
    s_reclaims = 0;
    void *image = &image;
    pthread_t worker;
    check("a worker asks for a frame", !pthread_create(&worker, NULL, worker_begin, &image) && !pthread_join(worker, NULL), "no thread");
    check("is refused, and nothing is reclaimed for it", image == NULL && s_reclaims == 0, "it was given room or reclaimed for");
    s_free_told = LUMINODE_HEAP_RESERVE + 10;
    image = lumilang_image_begin(12 + 64);
    check("the UI task, as short, reclaims once and gets the room", image != NULL && s_reclaims == 1, "refused or asked again");
    lumilang_image_abandon(image);
}

/* @req UI-43 - a polygon past 32 points takes its fill's scratch from the heap as it draws: refused, it is not drawn,
 * counted in lumilang_guard() and logged with its id and the bytes asked, in a shapes group and as a record alike. */
static void a_long_outline_refused_its_scratch_is_counted_and_logged(void)
{
    static char doc[6144];
    char points[2048];
    int used = 0;
    for (int corner = 0; corner < 64; corner++)
        used += snprintf(points + used, sizeof points - (size_t) used, "%s[%d,%d]", corner ? "," : "", 5 + corner * 90 / 63,
                         corner % 2 ? 90 : 60);
    snprintf(doc, sizeof doc, "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":["
             "{\"type\":\"shapes\",\"width\":100,\"height\":100,\"children\":[{\"type\":\"polygon\",\"id\":\"grouped\","
             "\"width\":\"100%%\",\"height\":\"100%%\",\"points\":[%s]}]},"
             "{\"type\":\"polygon\",\"id\":\"alone\",\"width\":100,\"height\":100,\"points\":[%s]}]}}", points, points);
    unsigned before = lumilang_guard().outlines_refused;
    FILE *log = tmpfile();
    check("a file keeps the log", log != NULL, "no file");
    if (!log) return;
    fflush(stderr);
    int console = dup(STDERR_FILENO);
    dup2(fileno(log), STDERR_FILENO);
    esp_log_level_set(NULL, ESP_LOG_WARN);
    show(doc, &err);
    cmp_heap_fail_at_least(64 * 40);   /* a fill's edges and points, 64 x (40 B or more); no other block of these draws */
    rig_run(rig_now() + 50);
    cmp_heap_fail_at_least(0);
    esp_log_level_set(NULL, ESP_LOG_NONE);
    fflush(stderr);
    dup2(console, STDERR_FILENO);
    close(console);
    rewind(log);
    char line[256];
    bool grouped = false, alone = false;
    while (fgets(line, sizeof line, log)) {
        bool refused = strstr(line, "no memory for the") != NULL;
        grouped |= refused && strstr(line, "'grouped'");
        alone |= refused && strstr(line, "'alone'");
    }
    fclose(log);
    unsigned counted = lumilang_guard().outlines_refused - before;
    snprintf(got, sizeof got, "%s, %u counted, logged grouped %d alone %d", esp_err_to_name(err), counted, grouped, alone);
    expect("both outlines are counted at each refused draw and logged with their ids", err == ESP_OK && counted >= 2 && grouped && alone);
    rig_run(rig_now() + 50);
    expect("and with the memory back they draw, counted no more", lumilang_guard().outlines_refused - before == counted);
}

/* @req UI-59 - a path's draw asks the heap for the edges in the rows it paints, not for the whole path's: a figure drawn
 * large on a board without PSRAM has no 16 KB to spare. The ring below is 256 edges of 52 B or more. */
static void a_path_drawn_in_rows_holds_those_rows_edges(void)
{
    show("{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"shapes\",\"width\":110,\"height\":110,\"children\":["
         "{\"type\":\"path\",\"width\":\"100%\",\"height\":\"100%\",\"view\":[0,0,100,100],\"fill-rule\":\"evenodd\","
         "\"d\":\"M100 50C100 78 78 100 50 100 22 100 0 78 0 50 0 22 22 0 50 0 78 0 100 22 100 50Z"
         "M80 50C80 33 67 20 50 20 33 20 20 33 20 50 20 67 33 80 50 80 67 80 80 67 80 50Z\"}]}]}}", &err);
    static uint8_t rows[LV_DRAW_BUF_SIZE(480, 10, LV_COLOR_FORMAT_XRGB8888)] __attribute__((aligned(LV_DRAW_BUF_ALIGN)));   /* ten rows a pass, as such a board draws */
    lv_display_set_buffers(lv_display_get_default(), rows, NULL, sizeof rows, LV_DISPLAY_RENDER_MODE_PARTIAL);
    cmp_heap_mark();
    size_t base = heap()->live;
    rig_run(rig_now() + 50);
    size_t scratch = heap()->peak - base;
    snprintf(got, sizeof got, "%s, %u B asked while drawing", esp_err_to_name(err), (unsigned) scratch);
    expect("a ring of 256 edges is drawn with less than half of them held", err == ESP_OK && scratch && scratch < 128 * 52);
}

/* @req CAP-1 - no document is costed: the pool is asked for one fixed figure before a load, whatever the document. */
static void a_load_waits_for_the_pools_fixed_room(void)
{
    uint64_t before = show(SMALL, &err);
    lv_mem_monitor_t pool;
    lv_mem_monitor(&pool);
    size_t room = lumilang_pool_debug_load_bytes() + LUMILANG_POOL_RESERVE;
    void *held = lv_malloc(pool.free_size - room + 256);   /* 256 B short of a load's room */
    uint64_t up = show(big_doc(), &err);
    esp_err_t again;
    uint64_t still = show(big_doc(), &again);
    size_t builds = lumilang_fit_nodes();
    lv_free(held);
    snprintf(got, sizeof got, "%s then %s, %d nodes fit, a load's room %u B", esp_err_to_name(err), esp_err_to_name(again),
             (int) builds, (unsigned) room);
    expect("a pool short of a load's fixed room refuses the load before a build, again when asked again, the screen before it up",
           held && err == ESP_ERR_NO_MEM && again == ESP_ERR_NO_MEM && up == before && still == before && builds == 0);
    up = show(big_doc(), &err);
    expect("with the pool's room back, the same document builds with no restart", err == ESP_OK && up == big_id);
}

static void setup(void)
{
    esp_log_level_set(NULL, ESP_LOG_NONE);
    world();
    luminode_heap_free = modelled_free;
}

RUN_ALL(setup, the_widget_ceiling_is_the_records_not_the_pool, the_big_document_costs_its_build, a_build_that_would_cut_into_the_reserve_is_refused,
        any_allocation_failing_refuses_the_document, a_layer_that_would_cut_into_it_is_refused,
        the_ram_store_reclaims_oldest_first_never_a_pinned_icon, a_worker_is_refused_never_reclaimed_for,
        a_long_outline_refused_its_scratch_is_counted_and_logged, a_path_drawn_in_rows_holds_those_rows_edges,
        a_load_waits_for_the_pools_fixed_room)
