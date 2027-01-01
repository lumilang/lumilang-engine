/* UI-92: a rounded box with no border is filled straight into an RGB565 band of either byte order, pixel for pixel as LVGL's fill task fills it.
 * The same document is drawn twice: with a blend handler registered the engine leaves every box to LVGL. @req UI-92 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "draw/sw/blend/lv_draw_sw_blend.h"
#include "draw/sw/lv_draw_sw.h"
#include "lumilang_records_rig.h"
#include "lvgl.h"

enum { WIDTH = 480, HEIGHT = 320, SCREENS = 24, BOXES = 24 };

static uint16_t direct[HEIGHT][WIDTH], task[HEIGHT][WIDTH];
static char document[16384];
static long blends;
static lv_color_format_t format;
static bool antialiased = true;

static void blend_as_lvgl(lv_draw_task_t *draw_task, const lv_draw_sw_blend_dsc_t *blend);
static lv_draw_sw_custom_blend_handler_t handler = { .handler = blend_as_lvgl };

static void blend_as_lvgl(lv_draw_task_t *draw_task, const lv_draw_sw_blend_dsc_t *blend)
{
    blends++;
    lv_draw_sw_unregister_blend_handler(format);
    lv_draw_sw_blend(draw_task, blend);
    lv_draw_sw_register_blend_handler(&handler);
}

static int between(int least, int most) { return least + rand() % (most - least + 1); }

/* Boxes of random size, place (some past the glass), rounding, colour and opacity: half shapes of a group, half records. */
static void write_document(void)
{
    size_t used = 0;
#define ADD(...) (used += (size_t) snprintf(document + used, sizeof document - used, __VA_ARGS__))
    ADD("{\"lumilang\":1,\"id\":\"round\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"children\":[");
    for (int half = 0; half < 2; half++) {
        if (!half) ADD("{\"type\":\"shapes\",\"width\":\"100%%\",\"height\":\"100%%\",\"children\":[");
        for (int box = 0; box < BOXES; box++) {
            ADD("%s{\"type\":\"box\",\"width\":\"%d.%d%%\",\"height\":\"%d.%d%%\",\"at\":[%d.%d,%d.%d],", box ? "," : "", between(0, 60), between(1, 9),
                between(0, 60), between(1, 9), between(0, 100), between(0, 9), between(0, 100), between(0, 9));
            ADD("\"style\":{\"background-color\":\"#%06X\",\"background-opacity\":%d,\"border-radius\":%d}}", (unsigned) (rand() & 0xFFFFFF),
                rand() % 3 ? 100 : between(1, 99), rand() % 3 ? between(1, 60) : 400);
        }
        ADD(half ? "]}}" : "]},");
    }
}

static void draw(uint16_t pixels[HEIGHT][WIDTH])
{
    lumilang_report_t report;
    world();
    lv_display_set_color_format(lv_display_get_default(), format);
    lv_display_set_antialiasing(lv_display_get_default(), antialiased);
    rig_load(document, "{}", &report);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) pixels[y][x] = rig_pixel(x, y);
}

static void rounded_boxes(void)
{
    long different = 0, coloured = 0, direct_blends = 0, task_blends = 0;
    char first[80] = "";
    srand(92);
    for (int screen = 0; screen < SCREENS; screen++) {
        write_document();
        handler.dest_cf = format = screen % 2 ? LV_COLOR_FORMAT_RGB565_SWAPPED : LV_COLOR_FORMAT_RGB565;
        blends = 0;
        draw(direct);
        direct_blends += blends;
        lv_draw_sw_register_blend_handler(&handler);
        draw(task);
        lv_draw_sw_unregister_blend_handler(format);
        task_blends += blends;
        for (int y = 0; y < HEIGHT; y++)
            for (int x = 0; x < WIDTH; x++) {
                coloured += direct[y][x] != direct[0][0];
                if (direct[y][x] == task[y][x]) continue;
                if (!different++) snprintf(first, sizeof first, "screen %d at %d,%d: %04x, LVGL %04x", screen, x, y, direct[y][x], task[y][x]);
            }
    }
    char counted[120];
    snprintf(counted, sizeof counted, "%ld pixels differ; %s", different, first);
    check("a rounded box is LVGL's, pixel for pixel", different == 0, counted);
    snprintf(counted, sizeof counted, "%ld pixels coloured, %ld blends by LVGL with the handler, %ld without", coloured, task_blends, direct_blends);
    check("setup: the boxes are drawn, by LVGL only while the handler is there", coloured > 100000 && task_blends > SCREENS * BOXES && !direct_blends, counted);
}

/* A box over the part of a scaled-up one that lies outside its own box: the scaled one's layer goes in first. */
static void over_a_scaled_box(void)
{
    long different = 0;
    handler.dest_cf = format = LV_COLOR_FORMAT_RGB565;
    for (int radius = 0; radius < 10; radius += 9) {
        snprintf(document, sizeof document, "{\"lumilang\":1,\"id\":\"scaled\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"children\":["
                 "{\"type\":\"box\",\"width\":\"20%%\",\"height\":\"20%%\",\"at\":[30,50],\"style\":{\"background-color\":\"#C03020\",\"while\":[{\"state\":\"{1 == 1}\",\"scale\":160}]}},"
                 "{\"type\":\"box\",\"width\":\"10%%\",\"height\":\"20%%\",\"at\":[46,50],\"style\":{\"background-color\":\"#30C060\",\"border-radius\":%d}}]}}", radius);
        draw(direct);
        lv_draw_sw_register_blend_handler(&handler);
        draw(task);
        lv_draw_sw_unregister_blend_handler(format);
        for (int y = 0; y < HEIGHT; y++)
            for (int x = 0; x < WIDTH; x++) different += direct[y][x] != task[y][x];
    }
    char counted[80];
    snprintf(counted, sizeof counted, "%ld pixels differ", different);
    check("a box covers the scaled one under it", different == 0, counted);
}

#if LUMILANG_PIXEL_METER
static uint64_t metered(int size, int radius, lumilang_pixel_kind_t kind)
{
    snprintf(document, sizeof document, "{\"lumilang\":1,\"id\":\"metered\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"children\":["
             "{\"type\":\"box\",\"width\":%d,\"height\":%d,\"at\":[50,50],\"style\":{\"background-color\":\"#C03020\",\"border-radius\":%d}}]}}", size, size, radius);
    draw(direct);
    const lumilang_pixel_meter_draw_t *first = &lumilang_pixel_meter()->first;
    return kind == LUMILANG_PX_KINDS ? first->raster_px : first->px[kind];
}
#endif

/* The meter files a rounded box's corners as masked, so its pixels are its box's however it is drawn. @req UI-92 */
static void corners_are_metered(void)
{
#if LUMILANG_PIXEL_METER
    format = LV_COLOR_FORMAT_RGB565;
    long square = (long) metered(80, 0, LUMILANG_PX_KINDS), round = (long) metered(80, 12, LUMILANG_PX_KINDS), circle = (long) metered(80, 400, LUMILANG_PX_KINDS);
    long corners = (long) metered(80, 12, LUMILANG_PX_MASKED), none = (long) metered(80, 0, LUMILANG_PX_MASKED);
    char counted[120];
    snprintf(counted, sizeof counted, "square %ld, rounded %ld, circle %ld; masked %ld and %ld", square, round, circle, none, corners);
    check("a rounded box is metered as its box, the corners masked", square == round && square == circle && !none && corners > 0, counted);
#endif
}

/* Pixels of a rounded box's screen that hold neither its colour nor the page's. */
static long blended_pixels(void)
{
    long blended = 0;
    snprintf(document, sizeof document, "{\"lumilang\":1,\"id\":\"inks\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"children\":["
             "{\"type\":\"box\",\"width\":80,\"height\":28,\"at\":[50,50],\"style\":{\"background-color\":\"#D8B020\",\"border-radius\":400}}]}}");
    draw(direct);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) blended += direct[y][x] != direct[0][0] && direct[y][x] != direct[HEIGHT / 2][WIDTH / 2];
    return blended;
}

/* A display without antialiasing (e-paper in three inks) has no colour between a rounded box's and the page's. @req UI-96 */
static void inks_stay_whole(void)
{
    format = LV_COLOR_FORMAT_RGB565;
    long smooth = blended_pixels();
    antialiased = false;
    long whole = blended_pixels();
    antialiased = true;
    char counted[80];
    snprintf(counted, sizeof counted, "%ld pixels blended with antialiasing, %ld without", smooth, whole);
    check("a rounded box has whole pixels on a display without antialiasing", smooth > 0 && !whole, counted);
}

/* The share of a pixel a circle covers, from 32 x 32 points of it. */
static double circle_cover(double centre_x, double centre_y, double radius, int x, int y)
{
    enum { POINTS = 32 };
    const double far = hypot(x + 0.5 - centre_x, y + 0.5 - centre_y);
    if (fabs(far - radius) > 1) return far < radius;
    int inside = 0;
    for (int down = 0; down < POINTS; down++)
        for (int across = 0; across < POINTS; across++)
            inside += hypot(x + (across + 0.5) / POINTS - centre_x, y + (down + 0.5) / POINTS - centre_y) <= radius;
    return inside / (double) (POINTS * POINTS);
}

/* A white disc on black against its circle: the largest distance of a pixel's cover from the exact one, and the mean of the edge's. */
static double worst_cover(int size, int opacity, double *mean)
{
    snprintf(document, sizeof document, "{\"lumilang\":1,\"id\":\"disc\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"style\":{\"background-color\":\"#000000\"},"
             "\"children\":[{\"type\":\"box\",\"width\":%d,\"height\":%d,\"at\":[50,50],\"style\":{\"background-color\":\"#FFFFFF\",\"background-opacity\":%d,\"border-radius\":4096}}]}}",
             size, size, opacity);
    draw(direct);
    const double full = direct[HEIGHT / 2][WIDTH / 2] >> 5 & 63;
    double worst = 0, sum = 0;
    long edge = 0;
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) {
            const double exact = circle_cover(WIDTH / 2.0, HEIGHT / 2.0, size / 2.0, x, y);
            const double off = fabs((direct[y][x] >> 5 & 63) / full - exact);
            if (off > worst) worst = off;
            if (exact > 0 && exact < 1) sum += off, edge++;
        }
    *mean = edge ? sum / edge : 1;
    return worst;
}

/* A corner past 128 pixels is drawn from its circle, without a table in the pool; one of 128 stays LVGL's. @req UI-92 @req CAP-1 */
static void a_large_corner_is_its_circle(void)
{
    char counted[120];
    antialiased = true;
    format = LV_COLOR_FORMAT_RGB565;
    for (int size = 258; size <= 318; size += 12) {
        double mean, half_mean, worst = worst_cover(size, 100, &mean), half = worst_cover(size, 50, &half_mean);
        snprintf(counted, sizeof counted, "%d px: worst %.3f, edge mean %.3f; at half opacity %.3f, %.3f", size, worst, mean, half, half_mean);
        check("a large disc's edge covers what its circle covers", worst < 0.1 && mean < 0.04 && half < 0.13 && half_mean < 0.05, counted);
    }
    long different = 0;
    handler.dest_cf = format;
    snprintf(document, sizeof document, "{\"lumilang\":1,\"id\":\"pill\",\"root\":{\"type\":\"box\",\"width\":\"fill\",\"height\":\"fill\",\"children\":["
             "{\"type\":\"box\",\"width\":400,\"height\":256,\"at\":[50,50],\"style\":{\"background-color\":\"#C03020\",\"border-radius\":4096}}]}}");
    draw(direct);
    lv_draw_sw_register_blend_handler(&handler);
    draw(task);
    lv_draw_sw_unregister_blend_handler(format);
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) different += direct[y][x] != task[y][x];
    snprintf(counted, sizeof counted, "%ld pixels differ", different);
    check("a pill 256 pixels high is LVGL's, pixel for pixel", different == 0, counted);
}

RUN_ALL(rounded_boxes, over_a_scaled_box, a_large_corner_is_its_circle, corners_are_metered, inks_stay_whole)
