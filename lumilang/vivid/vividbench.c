/*
 * What a vivid direction is actually allowed to draw, measured.
 *
 * Not a mockup: this is LVGL 9.4 configured exactly as the panel is
 * (plugin/host/lv_target_config.h, copied out of a composed set's sdkconfig),
 * rendering into an RGB565 framebuffer through the same 5/6/5 expansion the
 * glass does. Two questions it answers and one it settles:
 *
 *   gradients    - how wide a band is left after 565 snapping, per gradient
 *                  kind, and what an ordered dither would buy.
 *   translucency - what alpha costs, split into the two cases that behave
 *                  nothing like each other: alpha on a leaf (blended straight
 *                  into the framebuffer) and alpha on a container with
 *                  children (LVGL has to build the subtree in an off-screen
 *                  layer first).
 *   blur         - settled by grep, not by this file: LVGL 9.4's software
 *                  renderer has no blur and no backdrop read-back.
 */
#include "lvgl.h"
#include "png_write.h"
#include "fb_format.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define W 240
#define H 320

static uint8_t *s_rgb;
static void *s_buf;
static lv_display_t *s_disp;

static uint32_t tick_cb(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px)
{
    fb_flush(LV_COLOR_FORMAT_NATIVE, area, px, s_rgb, W, 3);
    lv_display_flush_ready(disp);
}

/* partial_rows > 0 mirrors a device: LVGL renders the screen in strips out of
 * a small buffer, which is what makes an off-screen layer expensive there and
 * cheap on a desktop that could have held the whole frame. */
static void display_open(int partial_rows)
{
    size_t bytes = partial_rows > 0 ? (size_t)W * partial_rows * 2 : (size_t)W * H * 2;
    free(s_buf);
    s_buf = malloc(bytes);
    if (s_disp) lv_display_delete(s_disp);
    s_disp = lv_display_create(W, H);
    lv_display_set_flush_cb(s_disp, flush_cb);
    lv_display_set_buffers(s_disp, s_buf, NULL, bytes,
                           partial_rows > 0 ? LV_DISPLAY_RENDER_MODE_PARTIAL
                                            : LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_default(s_disp);
}

static lv_color_t hexc(const char *s)
{
    unsigned v = (unsigned)strtoul(s[0] == '#' ? s + 1 : s, NULL, 16);
    return lv_color_hex(v);
}

/* ---------------------------------------------------------------- gradients */

static lv_obj_t *plain_screen(lv_color_t bg)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, bg, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(scr, LV_SCROLLBAR_MODE_OFF);
    return scr;
}

static void grad_box(lv_obj_t *par, const char *kind, lv_color_t c1, lv_color_t c2,
                     int x, int y, int w, int h)
{
    static lv_grad_dsc_t g[8];
    static int gi;
    lv_grad_dsc_t *d = &g[gi++ & 7];
    lv_memzero(d, sizeof(*d));
    lv_color_t cols[2] = {c1, c2};
    lv_opa_t opas[2] = {LV_OPA_COVER, LV_OPA_COVER};
    lv_grad_init_stops(d, cols, opas, NULL, 2);

    if (!strcmp(kind, "ver")) d->dir = LV_GRAD_DIR_VER;
    else if (!strcmp(kind, "hor")) d->dir = LV_GRAD_DIR_HOR;
#if LV_USE_DRAW_SW_COMPLEX_GRADIENTS
    else if (!strcmp(kind, "linear")) lv_grad_linear_init(d, 0, 0, 0, lv_pct(100), LV_GRAD_EXTEND_PAD);
    else if (!strcmp(kind, "radial")) lv_grad_radial_init(d, lv_pct(50), lv_pct(50), lv_pct(50), lv_pct(0), LV_GRAD_EXTEND_PAD);
    else if (!strcmp(kind, "conical")) lv_grad_conical_init(d, lv_pct(50), lv_pct(50), 0, 3600, LV_GRAD_EXTEND_PAD);
#endif
    else {
        fprintf(stderr, "gradient kind '%s' is not compiled in "
                        "(LV_USE_DRAW_SW_COMPLEX_GRADIENTS=%d)\n",
                kind, LV_USE_DRAW_SW_COMPLEX_GRADIENTS);
        exit(3);
    }

    lv_obj_t *o = lv_obj_create(par);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_grad(o, d, 0);
}

/* An ordered-dithered ramp, drawn by hand into a canvas.
 *
 * LVGL 9.4's software renderer has no dithering at all - the only `dither` in
 * the tree belongs to the vg_lite GPU driver, which no ESP32 has - so this is
 * not a flag being turned on, it is the alternative implementation, priced.
 * 4x4 Bayer on the 3/2/3 bits 565 throws away. */
static const uint8_t BAYER4[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

static void dither_ramp(uint8_t *rgb, lv_color_t c1, lv_color_t c2, int h, int on)
{
    for (int j = 0; j < h; j++) {
        double f = h > 1 ? (double)j / (h - 1) : 0;
        double ch[3] = {c1.red + (c2.red - c1.red) * f,
                        c1.green + (c2.green - c1.green) * f,
                        c1.blue + (c2.blue - c1.blue) * f};
        for (int i = 0; i < W; i++) {
            int t = BAYER4[(j & 3) * 4 + (i & 3)];
            uint8_t *o = rgb + ((size_t)j * W + i) * 3;
            for (int k = 0; k < 3; k++) {
                int bits = (k == 1) ? 6 : 5;              /* 565 */
                double step = 255.0 / ((1 << bits) - 1);
                double d = on ? (t / 16.0 - 0.5) * step : 0.0;
                double q = ch[k] + d;
                int v = (int)lround(q);
                if (v < 0) v = 0;
                if (v > 255) v = 255;
                /* quantise to 565 and expand back, exactly as the flush does */
                int m = (k == 1) ? 0xfc : 0xf8;
                int qq = v & m;
                o[k] = (uint8_t)(qq | (qq >> bits));
            }
        }
    }
}

/* ------------------------------------------------------------- translucency */

/* A text drawn by lv_draw_label on a plain object, its string static: no image links lv_label (CAP-1). */
static void text_draw(lv_event_t *event)
{
    lv_obj_t *object = lv_event_get_current_target(event);
    lv_draw_label_dsc_t text;
    lv_draw_label_dsc_init(&text);
    lv_obj_init_draw_label_dsc(object, LV_PART_MAIN, &text);
    text.text = lv_obj_get_user_data(object);   /* label() hangs the string there */
    text.text_static = 1;
    lv_area_t area;
    lv_obj_get_coords(object, &area);
    lv_draw_label(lv_event_get_layer(event), &text, &area);
}

static void label(lv_obj_t *parent, int x, int y, lv_color_t color, const char *string)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_style_text_color(object, color, 0);
    lv_point_t size;
    lv_text_get_size(&size, string, lv_obj_get_style_text_font(object, 0), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, size.x, size.y);
    lv_obj_set_user_data(object, (void *) string);
    lv_obj_add_event_cb(object, text_draw, LV_EVENT_DRAW_MAIN, NULL);
}

static void alpha_case(lv_obj_t *par, const char *how, lv_color_t bgc,
                       lv_color_t pane, int opa)
{
    lv_obj_t *card = lv_obj_create(par);
    lv_obj_remove_style_all(card);
    lv_obj_set_pos(card, 20, 60);
    lv_obj_set_size(card, 200, 200);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_bg_color(card, pane, 0);
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);

    if (!strcmp(how, "opaque")) {
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    } else if (!strcmp(how, "leaf")) {
        /* alpha on the fill only: LVGL blends it straight into the frame */
        lv_obj_set_style_bg_opa(card, opa, 0);
    } else if (!strcmp(how, "container")) {
        /* `opacity` on a container. LVGL 9.4 does NOT build a layer for this: it
         * pushes the value down as a multiplier on every child's own opacity
         * (lv_refr.c, "Normal `opacity` (not layered) will just scale down
         * bg_opa, text_opa, etc"). Cheap - and the text goes translucent too. */
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_opa(card, opa, 0);
    } else if (!strcmp(how, "layered")) {
        /* The one that really does allocate: opa_layered is the only opacity
         * property in calculate_layer_type()'s list, so this is the case that
         * renders the subtree off-screen and blends the result. */
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_opa_layered(card, opa, 0);
    }
    (void)bgc;

    /* children, so the container case really is a container */
    for (int row = 0; row < 4; row++) label(card, 16, 16 + row * 44, lv_color_hex(0xffffff), "21.5\xc2\xb0");
}


/* ------------------------------------------------------------ effects card */
/* One screen per direction and mode, drawn from that theme's own tokens, so
 * the three techniques can be judged side by side on the glass they will be
 * shown on rather than argued about. Top to bottom: the surface ladder as a
 * gradient (the thing that bands), a 24 px accent edge (the thing that does
 * not), two translucent panes over the ground, and a lit tile. */
static lv_obj_t *box(lv_obj_t *par, int x, int y, int w, int h, lv_color_t c,
                     int opa, int radius)
{
    lv_obj_t *o = lv_obj_create(par);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_OFF);
    return o;
}

static void effects_card(char **t)
{
    /* t: bg s1 s3 outline fg muted accent acc_container on_acc_container */
    lv_color_t bg = hexc(t[0]), s1 = hexc(t[1]), s3 = hexc(t[2]);
    lv_color_t fg = hexc(t[4]), muted = hexc(t[5]);
    lv_color_t acc = hexc(t[6]), accc = hexc(t[7]), onaccc = hexc(t[8]);
    lv_obj_t *scr = plain_screen(bg);

    label(scr, 8, 4, muted, "ladder ramp bg->surface-3");
    grad_box(scr, "ver", bg, s3, 8, 20, 224, 56);

    label(scr, 8, 82, muted, "accent edge, 24 px");
    box(scr, 8, 98, 224, 44, s1, LV_OPA_COVER, 10);
    grad_box(scr, "ver", accc, acc, 8, 118, 224, 24);

    label(scr, 8, 150, muted, "panes over the ground");
    box(scr, 8, 166, 106, 60, accc, 255, 12);
    box(scr, 126, 166, 106, 60, accc, 102, 12);   /* 40% */
    label(scr, 18, 188, onaccc, "opaque");
    label(scr, 136, 188, fg, "40% alpha");

    lv_color_t onacc = hexc(t[9]);
    label(scr, 8, 234, muted, "lit tile: accent | accent-container");
    box(scr, 8, 250, 110, 56, acc, LV_OPA_COVER, 14);
    label(scr, 18, 270, onacc, "ON");
    box(scr, 122, 250, 110, 56, accc, LV_OPA_COVER, 14);
    label(scr, 132, 270, onaccc, "ON");
}

/* --------------------------------------------------------------------- main */

static void mem(const char *tag)
{
    lv_mem_monitor_t m;
    lv_mem_monitor(&m);
    printf("@@MEM {\"tag\":\"%s\",\"used_pct\":%u,\"max_used\":%u,\"free_biggest\":%u,\"total\":%u}\n",
           tag, m.used_pct, (unsigned)m.max_used, (unsigned)m.free_biggest_size,
           (unsigned)m.total_size);
}

static void bench_gradient(char **argv, int argc)
{
    display_open(0);
    int height = argc > 6 ? atoi(argv[6]) : H;
    lv_obj_t *screen = plain_screen(hexc(argv[4]));
    grad_box(screen, argv[3], hexc(argv[4]), hexc(argv[5]), 0, 0, W, height);
    lumilang_refresh_now();
    png_write_rgb(argv[2], s_rgb, W, H);
    printf("@@OK {\"complex\":%d}\n", LV_USE_DRAW_SW_COMPLEX_GRADIENTS);
}

static void bench_dither(char **argv, int argc)
{
    display_open(0);
    int height = argc > 6 ? atoi(argv[6]) : H;
    /* No LVGL here on purpose: its software renderer cannot dither, so
     * what is being priced is the alternative - compute the ramp into a
     * buffer and blit it - and the cost of that is the arithmetic, not
     * anything LVGL does with the result. */
    double start_ms = now_ms();
    for (int pass = 0; pass < 100; pass++)
        dither_ramp(s_rgb, hexc(argv[3]), hexc(argv[4]), height, !strcmp(argv[5], "on"));
    double end_ms = now_ms();
    png_write_rgb(argv[2], s_rgb, W, H);
    printf("@@DITH {\"fill_ms\":%.4f,\"buffer_bytes\":%d,\"dither\":\"%s\"}\n", (end_ms - start_ms) / 100.0, W * height * 2, argv[5]);
    mem("dither");
}

static void bench_alpha(char **argv)
{
    display_open(0);
    lv_obj_t *screen = plain_screen(hexc(argv[4]));
    alpha_case(screen, argv[3], hexc(argv[4]), hexc(argv[5]), atoi(argv[6]));
    lumilang_refresh_now();
    png_write_rgb(argv[2], s_rgb, W, H);
}

static void bench_card(char **argv)
{
    display_open(0);
    effects_card(&argv[3]);
    lumilang_refresh_now();
    png_write_rgb(argv[2], s_rgb, W, H);
}

static void bench_time(char **argv)
{
    int iterations = atoi(argv[3]), rows = atoi(argv[4]);
    display_open(rows);
    lv_obj_t *screen = plain_screen(lv_color_hex(0x101418));
    if (!strcmp(argv[2], "grad"))
        grad_box(screen, "ver", lv_color_hex(0x18555a), lv_color_hex(0x52e3ef), 20, 60, 200, 200);
    else if (strcmp(argv[2], "flat"))
        alpha_case(screen, argv[2], lv_color_hex(0x101418), lv_color_hex(0x52e3ef), 140);
    lumilang_refresh_now();
    lv_mem_monitor_t before;
    lv_mem_monitor(&before);
    double start_ms = now_ms();
    for (int iteration = 0; iteration < iterations; iteration++) {
        lv_obj_invalidate(lv_screen_active());
        lumilang_refresh_now();
    }
    double end_ms = now_ms();
    lv_mem_monitor_t after;
    lv_mem_monitor(&after);
    printf("@@TIME {\"case\":\"%s\",\"iters\":%d,\"partial_rows\":%d,"
           "\"ms_total\":%.3f,\"ms_frame\":%.4f,"
           "\"max_used_before\":%u,\"max_used_after\":%u,\"lv_total\":%u}\n",
           argv[2], iterations, rows, end_ms - start_ms, (end_ms - start_ms) / iterations,
           (unsigned)before.max_used, (unsigned)after.max_used,
           (unsigned)after.total_size);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr,
                "vividbench grad  <out.png> <kind> <c1> <c2> [h]\n"
                "vividbench dith  <out.png> <c1> <c2> <on|off> [h]\n"
                "vividbench card  <out.png> <bg s1 s3 outline fg muted accent acc_c on_acc_c>\n"
                "vividbench alpha <out.png> <opaque|leaf|container> <bg> <pane> <opa>\n"
                "vividbench time  <opaque|leaf|container|layered|grad|flat> <iters> <partial_rows>\n");
        return 2;
    }
    lv_init();
    lv_tick_set_cb(tick_cb);
    s_rgb = calloc((size_t)W * H, 3);

    const char *cmd = argv[1];

    if (!strcmp(cmd, "grad") && argc >= 6)
        bench_gradient(argv, argc);
    else if (!strcmp(cmd, "dith") && argc >= 6)
        bench_dither(argv, argc);
    else if (!strcmp(cmd, "alpha") && argc >= 7)
        bench_alpha(argv);
    else if (!strcmp(cmd, "card") && argc >= 13)
        bench_card(argv);
    else if (!strcmp(cmd, "time") && argc >= 5)
        bench_time(argv);
    else {
        fprintf(stderr, "bad arguments\n");
        return 2;
    }
    return 0;
}
