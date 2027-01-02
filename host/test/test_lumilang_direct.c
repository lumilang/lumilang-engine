/* A direct display with two buffers, each frame's areas copied into the other: a frame with no screen up draws the ground and
 * writes nothing into the constant empty tree (a panel keeps it in flash, where a write ends the program). @req UI-208 */
#include <stdlib.h>
#include <string.h>

#include "lumilang_records_rig.h"
#include "lvgl.h"

enum { /* world()'s */ WIDTH = 480, HEIGHT = 320, BYTES = WIDTH * HEIGHT * 2 };
static uint16_t first[WIDTH * HEIGHT], second[WIDTH * HEIGHT];

static const char red[] = "{\"lumilang\":1,\"id\":\"red\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"style\":{\"background-color\":\"#FF0000\"}}}";
static const char refused[] = "{\"lumilang\":1,\"id\":\"no\",\"root\":{\"type\":\"no-such-type\"}}";

static lumilang_err_t shown(const char *document)
{
    lumilang_report_t report = { 0 };
    return lumilang_load(document, NULL, &report);
}

static void two_buffers(void)
{
    world();
    lv_display_set_buffers(lv_display_get_default(), first, second, BYTES, LV_DISPLAY_RENDER_MODE_DIRECT);
}

static void marked_frame(void)
{
    lumilang_redraw();
    rig_run(rig_now() + 50);
}

static void a_closed_screen_leaves_the_ground(void)
{
    two_buffers();
    check("a red screen loads", shown(red) == ESP_OK, "");
    marked_frame();
    marked_frame();
    check("both buffers hold it", first[WIDTH * 20 + 30] == 0xF800 && !memcmp(first, second, BYTES), "");
    lumilang_unload();
    marked_frame();   /* ended the program */
    marked_frame();
    check("after it closes both hold the ground", first[WIDTH * 20 + 30] != 0xF800 && !memcmp(first, second, BYTES), "");
    lumilang_resume();
    check("and the next screen draws", shown(red) == ESP_OK, "");
    marked_frame();
    marked_frame();
    check("into both", first[WIDTH * 20 + 30] == 0xF800 && !memcmp(first, second, BYTES), "");
}

static void a_refused_first_screen_leaves_the_ground(void)
{
    rig_screen_replace();
    two_buffers();
    check("a document of an unknown type is refused", shown(refused) != ESP_OK, "");
    marked_frame();
    marked_frame();
    check("the frames after it draw", !memcmp(first, second, BYTES), "");
}

RUN_ALL(a_closed_screen_leaves_the_ground, a_refused_first_screen_leaves_the_ground)
