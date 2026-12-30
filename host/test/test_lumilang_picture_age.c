/* A linked picture's age is the device key `<key>.secondsSinceUpdate`: -1 before the first answer, then the seconds
 * since a host reported a frame (lumilang_image_put()) or "unchanged" (lumilang_image_unchanged()); any link, read
 * anywhere in the document; a link no node shows is listed for a 16 x 16 check. @req PLG-95 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_assets.h"
#include "lumilang_records_rig.h"

#define AGE "{\"type\":\"label\",\"id\":\"age\",\"text\":\"{art.secondsSinceUpdate}\"}"
#define IMAGE "{\"type\":\"image\",\"src\":{\"$\":\"art\"},\"width\":40,\"height\":40,\"alt\":\"Waiting\""
static const char *const SHOWN = "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[" IMAGE "}," AGE "]}}";
/* No node shows the link: a page that has not been opened. */
static const char *const AWAY = "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":["
    "{\"type\":\"label\",\"id\":\"age\",\"text\":\"{cam.secondsSinceUpdate}\"},"
    "{\"type\":\"label\",\"id\":\"old\",\"text\":\"Old\",\"hidden\":\"{cam.secondsSinceUpdate < 30}\"}]}}";
static const char *const UNREAD = "{\"lumilang\":1,\"root\":{\"type\":\"col\",\"children\":[" IMAGE ",\"hidden\":\"{open < 1}\"}]}}";
#define LINK "{\"art\":\"http://example.invalid/a.png\",\"cam\":\"http://example.invalid/b.png\",\"open\":%d}"
static const uint8_t FRAME[] = { 0x19, 0x12, 0, 0, 2, 0, 2, 0, 4, 0, 0, 0, 0x00, 0xF8, 0x00, 0xF8, 0x00, 0xF8, 0x00, 0xF8 };

static lumilang_report_t report;

static void later(uint32_t ms) { for (uint32_t end = rig_now() + ms; rig_now() < end;) rig_run(rig_now() + 100); }

static void boot(const char *doc, int open)
{
    char state[96];
    snprintf(state, sizeof state, LINK, open);
    world();
    rig_screen_replace();
    rig_load(doc, state, &report);
    later(500);
}

static void reads(const char *what, const char *want)
{
    static char got[64];
    snprintf(got, sizeof got, "the age reads %s, not %s", rig_text("age"), want);
    check(what, !strcmp(rig_text("age"), want), got);
}

static bool want_of(lumilang_image_want_t *want) { return lumilang_image_want(0, want); }

static bool put(uint32_t slot)
{
    void *room = lumilang_image_begin(sizeof FRAME);
    memcpy(room, FRAME, sizeof FRAME);
    return lumilang_image_put(slot, room, sizeof FRAME);
}

static void a_shown_picture(void)
{
    lumilang_image_want_t want = { 0 };
    boot(SHOWN, 1);
    reads("-1 before the first answer", "-1");
    check("the shown node is the one want", want_of(&want) && want.w == 40, "not the node's width");
    check("no check beside it", !lumilang_image_want(1, &want), "a second want");
    want_of(&want);
    put(want.slot);
    later(400);
    reads("0 after a frame", "0");
    later(7000);
    reads("counting with no answer", "7");
    lumilang_image_unchanged(want.slot);
    later(400);
    reads("0 after unchanged", "0");
    later(8000);
    check("a shown link is never checked beside its node", !lumilang_image_want(1, &want), "a check");
}

static void a_picture_no_node_shows(void)
{
    lumilang_image_want_t want = { 0 };
    boot(AWAY, 0);
    reads("-1 before the first answer", "-1");
    check("a check is listed for a link no node shows", want_of(&want) && want.w == 16 && want.h == 16
          && !strcmp(want.src, "http://example.invalid/b.png"), "none, or another box");
    size_t bytes = 0;
    check("a check lends no frame", !lumilang_image_lend(want.slot, &bytes), "one was lent");
    uint32_t slot = want.slot;
    void *junk = lumilang_image_begin(sizeof FRAME);
    memset(junk, '<', sizeof FRAME);
    lumilang_image_put(slot, junk, sizeof FRAME);
    later(400);
    reads("an answer that is no picture confirms nothing", "-1");
    check("a check takes its frame", put(slot), "refused");
    later(400);
    reads("0 after the check", "0");
    check("no check just after an answer", !want_of(&want), "one is listed");
    later(5100);
    check("a check again 5 s later", want_of(&want) && want.slot == slot, "none");
    lumilang_image_unchanged(slot);
    later(400);
    reads("0 after an unchanged check", "0");
    later(31000);
    reads("counting past a limit", "31");
    lumilang_dump_record_t row;
    check("a condition on the age is redrawn", rig_record("old", &row), "the warning stays hidden");
    check("the state taken away keeps the count", lumilang_patch("{\"cam\":\"\"}", &report) == ESP_OK, "refused");
    later(2000);
    reads("counting with the link gone", "33");
}

static void only_what_is_read(void)
{
    lumilang_image_want_t want = { 0 };
    boot(UNREAD, 0);
    later(6000);
    check("a hidden node's picture is still wanted, so its host fetches it", want_of(&want), "no want");
    check("a document that reads no age asks for no check", !lumilang_image_want(1, &want), "one is listed");
}

int main(void)
{
    only_what_is_read();
    a_shown_picture();
    a_picture_no_node_shows();
    return tally();
}
