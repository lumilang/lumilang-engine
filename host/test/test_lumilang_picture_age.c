/* An image's `age`, the local key the engine writes its picture's age to, and its `pause`: what the host is asked to
 * fetch while the image is shown, hidden and paused, and what the key says. @req PLG-95 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_assets.h"
#include "lumilang_colors.h"
#include "lumilang_records_rig.h"

#define COL(children) "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"width\":\"fill\",\"height\":\"fill\",\"children\":[" children "]}}"
#define IMAGE(src, more) "{\"type\":\"image\",\"src\":\"" src "\",\"alt\":\"Door\",\"width\":40,\"height\":40" more "}"
#define AGE_LABEL "{\"type\":\"label\",\"id\":\"age\",\"text\":\"{cam_age}\"}"
#define HIDES ",\"id\":\"cam\",\"age\":\"cam_age\",\"hidden\":\"{cam_age > 30}\""
#define CAM "http://example.invalid/a"
#define OTHER "http://example.invalid/b"
static const uint8_t FRAME[] = { 0x19, 0x12, 0, 0, 2, 0, 2, 0, 4, 0, 0, 0, 0x00, 0xF8, 0x00, 0xF8, 0x00, 0xF8, 0x00, 0xF8 };

static lumilang_report_t report;
static lumilang_image_want_t want;
static char got[96];

static void later(uint32_t ms) { for (uint32_t end = rig_now() + ms; rig_now() < end;) rig_run(rig_now() + 100); }

static void boot(const char *doc, const char *state)
{
    world();
    rig_screen_replace();
    rig_load(doc, state, &report);
    later(100);
}

static void patch(const char *state)
{
    if (lumilang_patch(state, &report) != ESP_OK) broke("the patch %s was refused", state);
    later(100);
}

/* A theme builds the screen again. */
static void build_again(void)
{
    uint32_t from = 0x123456, to = 0x654321;
    int builds = lumilang_builds_debug();
    lumilang_retheme(&from, &to, 1);
    rig_run(rig_now() + 5);
    if (lumilang_builds_debug() == builds) broke("a theme built nothing");
}

static int wants(void)
{
    int count = 0;
    while (lumilang_image_want((size_t) count, &want)) count++;
    return count;
}

/* The first picture listed is `src` at `side` px. */
static bool asks(const char *src, int side)
{
    bool listed = lumilang_image_want(0, &want);
    snprintf(got, sizeof got, "%s, %dx%d", listed ? want.src : "nothing is listed", listed ? want.w : 0, listed ? want.h : 0);
    return listed && !strcmp(want.src, src) && want.w == side && want.h == side;
}

static bool put(uint32_t slot)
{
    void *room = lumilang_image_begin(sizeof FRAME);
    memcpy(room, FRAME, sizeof FRAME);
    bool shown = lumilang_image_put(slot, room, sizeof FRAME);
    later(50);
    return shown;
}

static void put_first(void) { if (!lumilang_image_want(0, &want) || !put(want.slot)) broke("no slot took the frame"); }

/* The slot that asks for `src`; 0 none. */
static uint32_t slot_for(const char *src)
{
    for (size_t index = 0; lumilang_image_want(index, &want); index++) if (!strcmp(want.src, src)) return want.slot;
    return 0;
}

static void reads(const char *what, const char *age)
{
    snprintf(got, sizeof got, "the age reads %s, not %s", rig_text("age"), age);
    expect(what, !strcmp(rig_text("age"), age));
}

static bool shown(void)
{
    lumilang_dump_record_t row;
    return rig_record("cam", &row);
}

static bool red(void) { return rig_pixel(20, 20) == 0xF800; }

/* The camera stops answering: the image hides by its age, stays hidden over failing fetches, and comes back once. */
static void an_image_that_hides_by_its_age(void)
{
    boot(COL(IMAGE("{cam}", HIDES) "," AGE_LABEL), "{\"cam\":\"" CAM "\"}");
    reads("-1 before the first answer", "-1");
    check("shown before it", shown(), "hidden");
    put_first();
    reads("0 after a frame", "0");
    later(7000);
    reads("counting with no answer", "7");
    lumilang_image_unchanged(want.slot);
    later(50);
    reads("0 after unchanged", "0");
    later(32000);
    check("hidden past the limit", !shown(), "shown");
    uint32_t slot = want.slot;
    int back = 0;
    for (int second = 0; second < 60; second++) {
        if (!asks(CAM, 40) || want.slot != slot) back = 1000;
        size_t bytes;
        void *lent = lumilang_image_lend(slot, &bytes);   /* a fetch that fails gives its frame back unwritten */
        lumilang_image_abandon(lent);
        later(1000);
        back += shown();
    }
    snprintf(got, sizeof got, "seen %d times (1000: not asked for at its own size)", back);
    expect("asked for at its own size and not shown, a minute of failing fetches long", !back);
    put_first();
    check("back with a frame", shown() && red(), "hidden, or without its picture");
    reads("its age 0", "0");
}

static void an_image_hidden_from_the_start(void)
{
    boot(COL(IMAGE("{cam}", ",\"id\":\"cam\",\"age\":\"cam_age\",\"hidden\":\"{open < 1}\"") "," AGE_LABEL), "{\"cam\":\"" CAM "\",\"open\":0}");
    expect("fetched at the size it states", asks(CAM, 40));
    put_first();
    reads("its age counts", "0");
    check("not drawn", !shown() && !red(), "drawn");
    patch("{\"cam\":\"" CAM "\",\"open\":1}");
    check("shown with the picture it has", shown() && red(), "without it");
    boot(COL("{\"type\":\"image\",\"src\":\"{cam}\",\"alt\":\"Door\",\"width\":\"fill\",\"height\":\"fill\",\"age\":\"cam_age\",\"hidden\":\"{open < 1}\"}"),
         "{\"cam\":\"" CAM "\",\"open\":0}");
    snprintf(got, sizeof got, "%d listed, %dx%d", wants(), want.w, want.h);
    expect("one that fills is fetched at the size of what holds it", want.w == 480 && want.h == 320 && want.full);
}

/* An image is let go of with what holds it, and its key says so: it is not hidden by an age from before. */
static void an_image_on_a_page_or_in_a_box(void)
{
#define PAGE(number, child) "{\"type\":\"col\",\"hidden\":\"{page != " number "}\",\"children\":[" child "]}"
#define PAGES COL(PAGE("1", IMAGE("{cam}", HIDES)) "," PAGE("2", AGE_LABEL))
#define AT(page) "{\"cam\":\"" CAM "\",\"page\":" page "}"
    boot(PAGES, AT("2"));
    check("the image of a page not opened yet is not fetched", !wants(), "it is");
    patch(AT("1"));
    check("it is once the page opens", shown() && asks(CAM, 40), "it is not");
    put_first();
    later(33000);
    patch(AT("2"));
    patch(AT("1"));
    check("hidden by its age it is asked for on, whatever page was open since", !shown() && asks(CAM, 40), "it is not");
    put_first();
    check("and comes back with a frame", shown() && red(), "it does not");
#define BOXED COL("{\"type\":\"col\",\"hidden\":\"{cam_age > 30}\",\"children\":[" IMAGE("{cam}", ",\"id\":\"cam\",\"age\":\"cam_age\"") "]}," AGE_LABEL)
    boot(BOXED, "{\"cam\":\"" CAM "\"}");
    put_first();
    later(33000);
    check("a box hides by the age of the image in it, which is asked for on", !red() && asks(CAM, 40), "shown, or not asked for");
    build_again();   /* the box is hidden and its image unread */
    later(1100);
    reads("the same screen built again says -1 for an image it left out", "-1");
    check("so the box shows and its image is fetched", shown() && asks(CAM, 40), "it stays away");
    boot(COL(IMAGE("{cam}", HIDES) "," AGE_LABEL), "{\"cam\":\"" CAM "\"}");
    put_first();
    later(33000);
    build_again();
    later(1100);
    reads("an image built again goes on from its age", "34");
    check("and stays hidden and asked for", !shown() && asks(CAM, 40), "shown, or not asked for");
    boot(COL(IMAGE("{cam}", ",\"id\":\"cam\",\"age\":\"cam_age\",\"hidden\":\"{page != 1}\"") "," AGE_LABEL), AT("1"));
    put_first();
    patch(AT("2"));
    check("an image hidden as a page is still fetched", !shown() && asks(CAM, 40), "it is not");
    patch(AT("1"));
    check("and shows its picture again", shown() && red(), "it does not");
}

static void a_paused_image(void)
{
#define PAUSES COL(IMAGE("{cam}", ",\"id\":\"cam\",\"age\":\"cam_age\",\"pause\":\"{off == 1}\"") "," IMAGE(OTHER, "") "," AGE_LABEL)
    boot(PAUSES, "{\"cam\":\"" CAM "\",\"off\":0}");
    check("both are fetched", wants() == 2, "not two");
    uint32_t slot = 0;
    for (size_t index = 0; lumilang_image_want(index, &want); index++) if (!strcmp(want.src, CAM)) slot = want.slot;
    put(slot);
    patch("{\"cam\":\"" CAM "\",\"off\":1}");
    expect("paused, the image after it is still fetched", asks(OTHER, 40) && wants() == 1);
    check("the last picture stays", red(), "it went");
    later(5000);
    reads("the age counts on", "5");
    patch("{\"cam\":\"" CAM "\",\"off\":0}");
    check("resumed, the same slot asks for the same link, with its picture", red() && slot_for(CAM) == slot, "it does not");
    size_t bytes = 0;
    void *lent = lumilang_image_lend(slot, &bytes);
    patch("{\"cam\":\"" CAM "\",\"off\":1}");
    check("paused under a fetch that writes into its frame, it is listed until that ends", wants() == 2, "it is not");
    check("which draws it", lumilang_image_put(slot, lent, bytes) && wants() == 1, "refused, or still listed");
    boot(COL(IMAGE("{cam}", ",\"pause\":true")), "{\"cam\":\"" CAM "\"}");
    check("paused from the start, nothing is fetched", !wants(), "it is");
}

#define LINK(link, off) "{\"cam\":\"" link "\",\"off\":" off "}"
/* The placeholder at age -1, nothing but the other image fetched. */
static void stands_for_nothing(const char *what)
{
    snprintf(got, sizeof got, "%s, %d fetched, age %s", red() ? "the old picture" : "no picture", wants(), rig_text("age"));
    expect(what, !red() && wants() == 1 && !strcmp(rig_text("age"), "-1"));
}

/* A link that changes during a pause may name another camera: the old picture goes, and only the end of the pause
 * brings the next. The panel cannot tell a renewed link from a switch, so both are one. */
static void a_link_that_changes_during_a_pause(void)
{
    static const char *const next[] = { LINK(CAM "?token=2", "1"), LINK("http://example.invalid/c", "1") };
    for (int at = 0; at < 2; at++) {
        boot(PAUSES, LINK(CAM, "0"));
        uint32_t slot = slot_for(CAM);
        put(slot);
        patch(LINK(CAM, "1"));
        later(3000);
        reads("paused, the age counts on", "3");
        check("with the picture", red(), "it went");
        size_t bytes = 0;
        void *lent = lumilang_image_lend(slot, &bytes);
        patch(next[at]);
        later(1100);
        stands_for_nothing(at ? "a switch during a pause leaves the placeholder" : "a renewed link during a pause leaves the placeholder");
        check("a fetch of the link before that ends now is refused", !lumilang_image_put(slot, lent, bytes) && !put(slot), "it is drawn");
        later(5000);
        stands_for_nothing("so it stays");
        build_again();
        later(1100);
        stands_for_nothing("also when the screen is built again");
    }
    patch(LINK(CAM "3", "1"));
    patch(LINK(CAM "3", "0"));
    uint32_t slot = slot_for(CAM "3");
    check("the end of the pause asks for the link it has now", slot && !red(), "it does not");
    reads("the age waits for it", "-1");
    put(slot);
    check("which is drawn", red(), "it is not");
    reads("at age 0", "0");
}

/* Not paused, the old picture stays until the next is there; paused before that, it goes. */
static void a_link_that_changes_without_a_pause(void)
{
    boot(PAUSES, LINK(CAM, "0"));
    uint32_t slot = slot_for(CAM);
    put(slot);
    later(3000);
    for (int renewal = 0; renewal < 3; renewal++) {
        patch(renewal & 1 ? LINK(CAM, "0") : LINK(CAM "2", "0"));
        check("a renewed link keeps the picture until the next is there", red() && slot_for(renewal & 1 ? CAM : CAM "2") == slot, "it flashes, or another slot asks");
    }
    reads("and the age of the picture shown", "3");
    lumilang_image_unchanged(slot);
    patch(LINK(CAM "2", "1"));
    check("answered, then paused, it keeps its picture", red() && wants() == 1, "it went");
    patch(LINK(CAM "2", "0"));
    patch(LINK("http://example.invalid/c", "0"));
    patch(LINK("http://example.invalid/c", "1"));
    later(1100);
    stands_for_nothing("a switch that no picture came for before the pause leaves the placeholder");
    boot(PAUSES, LINK(CAM, "0"));
    put(slot_for(CAM));
    patch(LINK("http://example.invalid/c", "1"));
    later(1100);
    stands_for_nothing("a switch and a pause in one patch do too");
    boot(COL(IMAGE("{cam}", ",\"pause\":\"{off == 1}\"")), LINK(CAM, "0"));
    put_first();
    patch(LINK(CAM, "1"));
    check("without an `age` a pause keeps the picture", red() && !wants(), "it went");
    patch(LINK(OTHER, "1"));
    check("and a switch takes it", !red() && !wants(), "it stays, or is fetched");
}

/* A build of the screen takes every frame. A paused image that had a picture asks for one again, and for no other. */
static void a_paused_image_built_again(void)
{
    boot(PAUSES, "{\"cam\":\"" CAM "\",\"off\":1}");
    build_again();
    later(100);
    check("one that never had a picture is still not fetched", wants() == 1 && asks(OTHER, 40), "it is");
    patch("{\"cam\":\"" CAM "\",\"off\":0}");
    uint32_t slot = 0;
    for (size_t index = 0; lumilang_image_want(index, &want); index++) if (!strcmp(want.src, CAM)) slot = want.slot;
    put(slot);
    patch("{\"cam\":\"" CAM "\",\"off\":1}");
    check("paused with its picture", red() && wants() == 1, "no picture, or fetched");
    build_again();
    later(100);
    check("built again it asks for its picture", !red() && wants() == 2, "it does not");
    for (size_t index = 0; lumilang_image_want(index, &want); index++) if (!strcmp(want.src, CAM)) slot = want.slot;
    put(slot);
    check("shows it, and asks for no other", red() && wants() == 1, "no picture, or fetched on");
}

/* The age's own repaint reads what reads the age: a trend beside it takes no sample from it. */
static void a_trend_beside_an_age(void)
{
#define TREND "{\"type\":\"line\",\"id\":\"tr\",\"width\":100,\"height\":100,\"poc-trend\":{\"value\":{\"$\":\"v\"},\"count\":4,\"min\":0,\"max\":100}}"
#define SAMPLE(v) "{\"cam\":\"" CAM "\",\"v\":" v "}"
    boot(COL(IMAGE("{cam}", HIDES) "," TREND "," AGE_LABEL), SAMPLE("0"));
    put_first();
    patch(SAMPLE("100"));
    patch(SAMPLE("0"));
    patch(SAMPLE("50"));
    later(1100);
    static uint16_t before[100 * 100];
    for (int y = 0; y < 100; y++) for (int x = 0; x < 100; x++) before[y * 100 + x] = (uint16_t) rig_pixel(x, 40 + y);
    later(5000);
    int moved = 0, drawn = 0;
    for (int y = 0; y < 100; y++) for (int x = 0; x < 100; x++) {
        moved += before[y * 100 + x] != (uint16_t) rig_pixel(x, 40 + y);
        drawn += before[y * 100 + x] != before[0];
    }
    snprintf(got, sizeof got, "%d px drawn, %d moved in 5 s", drawn, moved);
    expect("a trend stands still while an age counts", drawn > 20 && !moved);
    check("which it does", atoi(rig_text("age")) >= 5, "the age stands");
}

/* A layer's image writes no key, and is fetched as one without an `age`. */
static void an_image_on_a_layer(void)
{
    boot(COL("{\"type\":\"label\",\"text\":\"x\"}"), "{}");
    if (rig_sheet_load(COL(IMAGE("{cam}", ",\"age\":\"cam_age\",\"hidden\":\"{open < 1}\"")), "{\"cam\":\"" CAM "\",\"open\":0}", &report) != ESP_OK) broke("no layer");
    later(100);
    lumilang_image_want_t plain[1];
    bool aged = lumilang_image_want(0, &want);
    lumilang_layer_close(RIG_SHEET);
    if (rig_sheet_load(COL(IMAGE("{cam}", ",\"hidden\":\"{open < 1}\"")), "{\"cam\":\"" CAM "\",\"open\":0}", &report) != ESP_OK) broke("no layer");
    later(100);
    bool bare = lumilang_image_want(0, plain);
    snprintf(got, sizeof got, "with %d %dx%d, without %d %dx%d", aged, want.w, want.h, bare, bare ? plain->w : 0, bare ? plain->h : 0);
    expect("on a layer it is asked for as one without an age", aged == bare && (!aged || (want.w == plain->w && want.h == plain->h)));
    lumilang_layer_close(RIG_SHEET);
}

static void a_source_that_goes(void)
{
    boot(COL(IMAGE("{cam}", HIDES) "," AGE_LABEL), "{\"cam\":\"" CAM "\"}");
    put_first();
    uint32_t slot = want.slot;
    later(3000);
    patch("{\"cam\":\"\"}");
    check("no link, no fetch", !wants(), "one is listed");
    later(2000);
    reads("the age counts on", "5");
    patch("{\"cam\":\"" OTHER "\"}");
    expect("the next link is fetched into the same slot", asks(OTHER, 40) && want.slot == slot);
    reads("not paused, the age is the last answer's until it answers", "5");
    lumilang_image_unchanged(9999);
    reads("an answer for no slot is none", "5");
}

static void who_writes_the_key(void)
{
    boot(COL(IMAGE("{cam}", HIDES) "," IMAGE(OTHER, ",\"age\":\"cam_age\"") "," AGE_LABEL), "{\"cam\":\"" CAM "\",\"cam_age\":77}");
    reads("the panel's value stands before the server's", "-1");
    put_first();
    patch("{\"cam\":\"" CAM "\",\"cam_age\":78}");
    later(4000);
    reads("and stays; of two images the one answered last counts", "4");
    boot("{\"lumilang\":1,\"components\":{\"view\":{\"root\":{\"type\":\"col\",\"children\":["
         IMAGE("{/cam}", ",\"age\":\"age\"") ",{\"type\":\"label\",\"id\":\"age\",\"text\":\"{age}\"}]}}},"
         "\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"view\",\"id\":\"v1\"},{\"type\":\"view\",\"id\":\"v2\"}]}}", "{\"cam\":\"" CAM "\"}");
    put_first();
    later(3000);
    char first[16];
    snprintf(first, sizeof first, "%s", rig_text("v1.age"));
    snprintf(got, sizeof got, "%s and %s", first, rig_text("v2.age"));
    expect("each instance has its own", !strcmp(got, "3 and -1") || !strcmp(got, "-1 and 3"));
}

/* The age is written as a whole number: past six digits it still counts single seconds. */
static void an_age_of_eleven_days(void)
{
    boot(COL(IMAGE("{cam}", HIDES) "," AGE_LABEL), "{\"cam\":\"" CAM "\"}");
    put_first();
    rig_slow_draws(1000003000u);   /* the next frame, which draws the age, takes that long */
    rig_run(rig_now() + 1100);
    rig_slow_draws(0);
    later(1100);
    int before = atoi(rig_text("age"));
    later(3000);
    int after = atoi(rig_text("age"));
    snprintf(got, sizeof got, "%d, then %d after 3 s", before, after);
    expect("counted in whole seconds after 11 days", before > 1000000 && after == before + 3);
}

/* An image that states neither: listed as it was, hidden or not, and no timer runs for it. */
static void an_image_with_neither(void)
{
    boot(COL(IMAGE("{cam}", ",\"id\":\"cam\",\"hidden\":\"{open < 1}\"")), "{\"cam\":\"" CAM "\",\"open\":1}");
    put_first();
    patch("{\"cam\":\"" CAM "\",\"open\":0}");
    expect("built, it stays listed while hidden", asks(CAM, 40));
    int passes = rig_pump(rig_now() + 10000);
    boot(COL("{\"type\":\"label\",\"text\":\"x\"}"), "{}");
    int bare = rig_pump(rig_now() + 10000);
    snprintf(got, sizeof got, "%d timer passes in 10 s, %d without an image", passes, bare);
    expect("it costs no tick", passes <= bare + 1);
}

RUN_ALL(an_image_with_neither, an_age_of_eleven_days, an_image_that_hides_by_its_age, an_image_hidden_from_the_start, an_image_on_a_page_or_in_a_box, a_paused_image, a_link_that_changes_during_a_pause, a_link_that_changes_without_a_pause, a_paused_image_built_again, a_trend_beside_an_age, an_image_on_a_layer, a_source_that_goes,
        who_writes_the_key)
