/* An `arc`: a ring with no object, its value, range, track and look (arc_shape_t), drawn into a layer a row of cover at a time by its own code
 * and turned by a finger on its ring (LumiLang's drag polar part) or a key; its records are lumilang_tree_kinds.inc's.
 * A part of lumilang.c. @req UI-124 @req UI-26 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"

enum { ARC_NORMAL, ARC_SYMMETRICAL, ARC_REVERSE };   /* lv_arc_mode_t's order */
#define ARC_UNSET INT32_MIN   /* lv_arc's VALUE_UNSET: until a value, the swept part is 135 to 270 */

/* The ring: its value and range, its track and its look. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    int32_t value, min, max;        /* in steps of 2^-shift of the document's unit (lumilang_layout.inc) */
    int16_t start, end, rotation;   /* the track, degrees clockwise from three o'clock, and the turn of all of it */
    int16_t width;                  /* the track's and the swept part's stroke */
    uint8_t mode;                   /* ARC_NORMAL, ARC_REVERSE or ARC_SYMMETRICAL */
    bool knob;
    uint8_t unused[2];
} arc_shape_t;
LUMILANG_UNPADDED_END

/* lv_arc's defaults: 0..100 with no value yet, a track from 135 to 45, lv_theme_default's arc_indic width, a knob. */
/* @lv-obj-del FA1 arc_init: lv_obj_set_clickable lv_obj_set_scroll_chain lv_obj_set_scrollable lv_obj_set_ext_click_area -> arc_shape_init */
static void arc_shape_init(arc_shape_t *arc)
{
    arc->min = 0;
    arc->max = 100;
    arc->value = ARC_UNSET;
    arc->start = 135;
    arc->end = 45;
    arc->width = (int16_t) lv_dpx(15);
    arc->knob = true;
}

/* As lv_arc keeps an angle: in 0..360, where 360 stays 360. */
static int32_t arc_angle_norm(int32_t angle)
{
    return angle > 0 ? (angle - 1) % 360 + 1 : (angle % 360 + 360) % 360;
}

/* The swept part's ends as lv_arc's value_update() places them, before the rotation. */
static void arc_sweep_of(const arc_shape_t *arc, int32_t *from, int32_t *to)
{
    if (arc->value == ARC_UNSET) {
        *from = 135;
        *to = 270;
        return;
    }
    int32_t end = arc->end < arc->start ? arc->end + 360 : arc->end;
    int32_t low = arc->min, high = arc->max, first = arc->start, last = end, stays = arc->start;
    int32_t *moves = to, *held = from;   /* the end the value moves and the one that stays */
    if (arc->mode == ARC_SYMMETRICAL) {
        int32_t middle = (arc->start + end) / 2, value_middle = (arc->min + arc->max) / 2;
        stays = middle;
        if (arc->value < value_middle) high = value_middle, last = middle, moves = from, held = to;
        else low = value_middle, first = middle;
    } else if (arc->mode == ARC_REVERSE) {
        first = end, last = arc->start, stays = arc->end, moves = from, held = to;
    }
    *held = arc_angle_norm(stays);   /* before the map: only one pointer lives across its call */
    *moves = arc_angle_norm(native_value_map(arc->value, low, high, first, last));
}

/* lv_arc's get_angle(): where the knob sits, rotation included. */
static int32_t arc_knob_angle(const arc_shape_t *arc, int32_t from, int32_t to)
{
    if (arc->mode == ARC_NORMAL) return arc->rotation + to;
    if (arc->mode == ARC_REVERSE) return arc->rotation + from;
    int32_t end = arc->end < arc->start ? arc->end + 360 : arc->end, to_unwrapped = to < from ? to + 360 : to;
    int32_t middle = (arc->start + end) / 2;
    return arc->rotation + (from < middle ? from : to_unwrapped > middle ? to : middle);
}

/* The ring's centre and outer radius in `box` inside its padding: lv_arc's get_center(), the content box's top-left square. */
/* @lv-obj-del FA1 arc_centre: lv_obj_get_style_pad_left lv_obj_get_style_pad_right lv_obj_get_style_pad_top lv_obj_get_style_pad_bottom -> arc_centre_in */
/* @lv-obj-del FA1 arc_event: lv_obj_get_style_pad_left lv_obj_get_style_pad_right lv_obj_get_style_pad_top lv_obj_get_style_pad_bottom -> arc_centre_in */
static int32_t arc_centre_in(const lv_area_t *box, int32_t left, int32_t right, int32_t top, int32_t bottom, lv_point_t *centre)
{
    int32_t radius = LV_MIN(lv_area_get_width(box) - left - right, lv_area_get_height(box) - top - bottom) / 2;
    centre->x = box->x1 + radius + left;
    centre->y = box->y1 + radius + top;
    return radius;
}

/* The knob's box at `angle`: a disc as wide as the stroke on its middle, as lv_arc's get_knob_area() puts it. */
static lv_area_t arc_knob_area(const arc_shape_t *arc, lv_point_t centre, int32_t radius, int32_t angle)
{
    int32_t half = arc->width / 2, middle = radius - half;
    int32_t x = centre.x + ((middle * lv_trigo_sin((int16_t) (angle + 90))) >> LV_TRIGO_SHIFT);
    int32_t y = centre.y + ((middle * lv_trigo_sin((int16_t) angle)) >> LV_TRIGO_SHIFT);
    return (lv_area_t) { x - half, y - half, x + half, y + half };
}

/* A stroke is drawn a row at a time: the outer circle less the inner, cut by the lines through the centre at its ends,
 * with a disc at each end for the round caps. Edges are ramps a pixel wide, linear in the squared distance (no root).
 * Lengths are in eighths of a pixel (q); a pixel's centre is 8 x column + 4 from the centre. @req UI-124 */
#define ARC_SUBPIXELS 8

typedef struct {
    rast_target_t *target;
    uint8_t *cover;                 /* a row's cover from column -radius - 1: 2 x radius + 2 bytes */
    lv_point_t centre;
    int32_t radius;                 /* px */
    int32_t outer, hole, cap;       /* q: the circles' radii, the hole's 0 when there is none, a cap's */
    int32_t outer_gain, hole_gain, cap_gain;   /* 255 x 2^16 / (16 x radius): cover per squared distance */
    int32_t sweep;                  /* degrees; 360: no lines and no caps */
    int32_t line[2][2];             /* the lines' directions (cos, sin), Q15: from the start, to the end */
    int32_t tip[2][2];              /* the caps' centres from the ring's, q */
    int32_t span[2];                /* how far along a row each line's ramp runs, q: where its cover goes from 0 to 255 */
    int32_t root[4][2];             /* the last row's roots for each disc: the ring's, the hole's, the caps' */
    int32_t scan[2][2];             /* the columns of cover a row set: one run, or two round the hole */
} arc_rows_t;

/* sin and cos of `degrees` (any whole angle) in Q15. */
static void arc_sine_cosine(int32_t degrees, int32_t *sine, int32_t *cosine)
{
    int32_t turn = (degrees % 360 + 360) % 360;
    *sine = fx_sin_deg(turn);
    *cosine = fx_sin_deg(turn < 270 ? turn + 90 : turn - 270);
}

/* A disc of `radius` at `across`, `down` from a pixel's centre: its cover, 128 on the edge and a pixel across the ramp. */
static int32_t arc_cover(int32_t radius, int32_t gain, int32_t across, int32_t down)
{
    int32_t cover = 128 + (((radius * radius - across * across - down * down) * gain + 32768) >> 16);
    return cover < 0 ? 0 : cover > 255 ? 255 : cover;
}

/* floor(sqrt(value)) for the row after one that had `*root`: a step or two of Newton's from it, as a row changes a
 * column or two; lumim_isqrt() for the first, and near the disc's top where the roots are short. */
static int32_t arc_root(int32_t value, int32_t *root)
{
    int32_t guess = *root;
    if (guess < 16) guess = (int32_t) lumim_isqrt((uint32_t) value);
    else {
        guess = (guess + value / guess) >> 1;
        guess = (guess + value / guess) >> 1;
        if (guess * guess > value) guess--;
        else if ((guess + 1) * (guess + 1) <= value) guess++;
    }
    return *root = guess;
}

/* The row `down` from a disc of `radius` whose centre is `across` along: the columns (from the ring's centre) where it
 * covers in part from [0] to [1] and again from [2] to [3], and wholly between; false when it covers nowhere. `root`
 * is the last row's two roots of this disc. */
static bool arc_disc_row(int32_t radius, int32_t across, int32_t down, int32_t column[4], int32_t root[2])
{
    int32_t outside = radius * radius + ARC_SUBPIXELS * radius - down * down, inside = radius * radius - ARC_SUBPIXELS * radius - down * down;
    if (outside <= 0) return false;
    int32_t reach = arc_root(outside, &root[0]);
    column[0] = (across - reach + 4) >> 3;
    column[3] = (across + reach + 3) >> 3;
    if (inside > 0) {
        int32_t whole = arc_root(inside, &root[1]);
        column[1] = (across - whole + 3) >> 3;
        column[2] = (across + whole + 4) >> 3;
    } else {
        root[1] = 0;
        column[1] = column[2] = (column[0] + column[3]) >> 1;
    }
    column[1] = LV_MAX(column[1], column[0]);
    column[2] = LV_MIN(LV_MAX(column[2], column[1]), column[3]);
    return true;
}

/* The two lines' share of the row: the cover of the half planes they bound, clamped to 0..255 (128 on the line). */
static int32_t arc_line_cover(int32_t slope, int32_t base, int32_t column)
{
    int32_t cover = 128 + ((base + slope * (ARC_SUBPIXELS * column + ARC_SUBPIXELS / 2)) >> 10);
    return cover < 0 ? 0 : cover > 255 ? 255 : cover;
}

/* The lines at row `down`. Each line's cover is linear along the row: 0 or 255 but in the columns about where it crosses
 * (its `window`), where it is the ramp. */
typedef struct {
    int32_t slope[2], offset[2];    /* cover = 128 + (offset + slope x u) / 1024 */
    int32_t window[2][2];           /* the columns about the crossing, from the cover's 0 to its 255 */
    int32_t outside[2][2];          /* the cover left and right of the window */
} arc_wedge_t;

static void arc_wedge(const arc_rows_t *arc, int32_t down, arc_wedge_t *wedge)
{
    for (int line = 0; line < 2; line++) {   /* start: cos x down - sin x across; end: sin x across - cos x down */
        int32_t slope = line ? arc->line[1][1] : -arc->line[0][1], offset = (line ? -arc->line[1][0] : arc->line[0][0]) * down;
        wedge->slope[line] = slope;
        wedge->offset[line] = offset;
        wedge->window[line][0] = wedge->window[line][1] = 0;
        wedge->outside[line][0] = wedge->outside[line][1] = arc_line_cover(0, offset, 0);
        if (!slope) {   /* level: the same all along the row */
            if (wedge->outside[line][0] > 0 && wedge->outside[line][0] < 255) wedge->window[line][0] = -ARC_SUBPIXELS * 512, wedge->window[line][1] = ARC_SUBPIXELS * 512;
            continue;
        }
        int32_t low = ((slope < 0 ? 131072 : -131072) - offset) / slope, high = low + arc->span[line];   /* where it is 0 and 255 */
        wedge->window[line][0] = ((low - 4) >> 3) - 1 + arc->radius + 1;
        wedge->window[line][1] = ((high - 4) >> 3) + 3 + arc->radius + 1;
        wedge->outside[line][0] = slope > 0 ? 0 : 255;
        wedge->outside[line][1] = 255 - wedge->outside[line][0];
    }
}

/* The wedge's cover of two lines' covers: the lesser up to a half turn, the greater beyond. */
static int32_t arc_wedge_join(const arc_rows_t *arc, int32_t start, int32_t end)
{
    return arc->sweep > 180 ? LV_MAX(start, end) : LV_MIN(start, end);
}

enum { ARC_BAND_OUT, ARC_BAND_IN, ARC_BAND_CUT };

/* Where the lines leave the columns [from, to) of a row: all of them, none, or cut by a window. */
static int arc_band(const arc_rows_t *arc, const arc_wedge_t *wedge, int32_t from, int32_t to)
{
    int32_t side[2];
    for (int line = 0; line < 2; line++) {
        if (wedge->window[line][0] < to && wedge->window[line][1] > from) return ARC_BAND_CUT;
        side[line] = wedge->outside[line][from >= wedge->window[line][1]];
    }
    return arc_wedge_join(arc, side[0], side[1]) ? ARC_BAND_IN : ARC_BAND_OUT;
}

/* @cost O(bounds) per cut; bounds = 6 */
static void arc_sort6(int32_t bound[6])
{
    for (int pass = 1; pass < 6; pass++)
        for (int at = pass; at > 0 && bound[at - 1] > bound[at]; at--) { int32_t swap = bound[at]; bound[at] = bound[at - 1]; bound[at - 1] = swap; }
}

/* One part of a cut: its cover scaled by the wedge, or cleared where the wedge has none. */
/* @cost O(columns) per band; columns <= 2 x radius + 2 */
static void arc_cut_part(const arc_rows_t *arc, const arc_wedge_t *wedge, const int32_t window[2][2], int32_t first, int32_t end)
{
    int32_t base = arc->radius + 1, cover[2];
    bool ramp = false;
    for (int line = 0; line < 2; line++) ramp |= window[line][0] <= first && end <= window[line][1];
    for (int32_t at = first; at < (ramp ? end : first + 1); at++) {   /* clear of the windows, one column says it all */
        for (int line = 0; line < 2; line++)
            cover[line] = ramp ? arc_line_cover(wedge->slope[line], wedge->offset[line], at - base) : wedge->outside[line][at >= window[line][1]];
        int32_t kept = arc_wedge_join(arc, cover[0], cover[1]), scaled = arc->cover[at] * kept + 128;
        if (ramp) arc->cover[at] = (uint8_t) ((scaled + (scaled >> 8)) >> 8);
        else if (!kept) memset(arc->cover + first, 0, (size_t) (end - first));
    }
}

/* Cuts the columns [from, to) of the ring's row (cover) to the wedge, by the ramps in the lines' windows and 0 or 255
 * between them. */
/* @cost O(columns) per row; columns <= 2 x radius + 2, a part cut once */
static void arc_cut(const arc_rows_t *arc, const arc_wedge_t *wedge, int32_t from, int32_t to)
{
    int32_t window[2][2], bound[6] = { from, 0, 0, 0, 0, to };
    for (int line = 0; line < 2; line++)
        for (int end = 0; end < 2; end++) {
            window[line][end] = LV_MIN(LV_MAX(wedge->window[line][end], from), to);
            bound[1 + 2 * line + end] = window[line][end];
        }
    arc_sort6(bound);
    for (int part = 0; part < 5; part++)
        if (bound[part] < bound[part + 1]) arc_cut_part(arc, wedge, window, bound[part], bound[part + 1]);
}

/* The ring's row `down` into the cover: the outer circle's, less the hole's where `inner` has one. */
/* @cost O(columns) per row; columns <= 2 x radius + 2 */
static void arc_ring_row(const arc_rows_t *arc, int32_t down, const int32_t outer[4], const int32_t *inner)
{
    int32_t base = arc->radius + 1;
    uint8_t *cover = arc->cover;
    for (int32_t at = outer[0]; at < outer[1]; at++)   /* the ramps are the same in both halves */
        cover[at + base] = cover[base - 1 - at] = (uint8_t) arc_cover(arc->outer, arc->outer_gain, ARC_SUBPIXELS * at + ARC_SUBPIXELS / 2, down);
    memset(cover + outer[1] + base, 255, (size_t) (outer[2] - outer[1]));
    if (!inner) return;
    for (int32_t at = inner[0]; at < inner[1]; at++) {
        uint8_t open = (uint8_t) (255 - arc_cover(arc->hole, arc->hole_gain, ARC_SUBPIXELS * at + ARC_SUBPIXELS / 2, down));
        cover[at + base] = cover[base - 1 - at] = LV_MIN(cover[at + base], open);
    }
    memset(cover + inner[1] + base, 0, (size_t) (inner[2] - inner[1]));
}

/* The round caps' discs at row `down` joined into the cover by the greater; the columns to scan widen to hold them. */
/* @cost O(columns) per row; columns <= 2 x width, two discs */
static bool arc_caps_row(arc_rows_t *arc, int32_t down, int32_t *from, int32_t *to)
{
    int32_t base = arc->radius + 1, column[4];
    for (int tip = 0; tip < 2; tip++) {
        int32_t across = arc->tip[tip][0], height = down - arc->tip[tip][1];
        if (!arc_disc_row(arc->cap, across, height, column, arc->root[2 + tip])) continue;
        for (int32_t at = column[0]; at < column[3]; at++) {
            int32_t into = at + base;
            if (into < 0 || into >= 2 * base) continue;
            int32_t covered = at >= column[1] && at < column[2] ? 255 : arc_cover(arc->cap, arc->cap_gain, ARC_SUBPIXELS * at + ARC_SUBPIXELS / 2 - across, height);
            arc->cover[into] = LV_MAX(arc->cover[into], (uint8_t) covered);
        }
        *from = LV_MIN(*from, LV_MAX(column[0] + base, 0));
        *to = LV_MAX(*to, LV_MIN(column[3] + base, 2 * base));
    }
    return *to > *from;
}

/* The part of the ring's row in `band`: cut by the wedge's lines, or cleared where it leaves none of it. */
/* @cost O(columns) per row; columns <= 2 x radius + 2 */
static void arc_trim(const arc_rows_t *arc, const arc_wedge_t *wedge, int kind, const int32_t band[2])
{
    if (kind == ARC_BAND_CUT) arc_cut(arc, wedge, band[0], band[1]);
    else if (kind == ARC_BAND_OUT && band[0] < band[1]) memset(arc->cover + band[0], 0, (size_t) (band[1] - band[0]));
}

/* How the wedge's lines meet row `down`: sets `kind` for the two `band`s of the ring, and says whether a cap is near; false
 * when the lines leave no ring and no cap. */
static bool arc_row_wedge(const arc_rows_t *arc, int32_t down, arc_wedge_t *wedge, const int32_t band[2][2], int kind[2], bool *tips)
{
    arc_wedge(arc, down, wedge);
    for (int part = 0; part < 2; part++) kind[part] = band[part][0] < band[part][1] ? arc_band(arc, wedge, band[part][0], band[part][1]) : ARC_BAND_OUT;
    for (int tip = 0; tip < 2; tip++) *tips |= LV_ABS(down - arc->tip[tip][1]) <= arc->cap + ARC_SUBPIXELS;
    return *tips || kind[0] != ARC_BAND_OUT || kind[1] != ARC_BAND_OUT;
}

/* Row `y` of the stroke into `arc->cover`, which is all 0 between rows, over the runs in `arc->scan`; false when the row
 * holds none of it. */
/* @cost O(columns) per row; columns <= 2 x radius + 2 */
static bool arc_row_cover(arc_rows_t *arc, int32_t y)
{
    int32_t down = ARC_SUBPIXELS * (y - arc->centre.y) + ARC_SUBPIXELS / 2, base = arc->radius + 1, outer[4], inner[4] = { 0, 0, 0, 0 };
    if (!arc_disc_row(arc->outer, 0, down, outer, arc->root[0])) return false;
    int32_t from = outer[0] + base, to = outer[3] + base;
    bool hole = arc->hole && arc_disc_row(arc->hole, 0, down, inner, arc->root[1]), tips = false;
    int32_t gap[2] = { to, to };
    if (hole) gap[0] = inner[1] + base, gap[1] = inner[2] + base;
    int32_t band[2][2] = { { from, gap[0] }, { gap[1], to } };
    int kind[2] = { ARC_BAND_IN, ARC_BAND_IN };
    arc_wedge_t wedge;
    if (arc->sweep < 360 && !arc_row_wedge(arc, down, &wedge, band, kind, &tips)) return false;
    if (kind[0] != ARC_BAND_OUT || kind[1] != ARC_BAND_OUT) {
        arc_ring_row(arc, down, outer, hole ? inner : NULL);
        for (int part = 0; part < 2; part++) arc_trim(arc, &wedge, kind[part], band[part]);
    } else {
        from = to = base;   /* only the caps are here */
    }
    if (tips && !arc_caps_row(arc, down, &from, &to)) return false;
    arc->scan[0][0] = from;
    arc->scan[0][1] = gap[0];
    arc->scan[1][0] = gap[1];
    arc->scan[1][1] = to;
    return true;
}

/* The end of the run of `level` that starts at cover[at], by words where it is long. */
/* @cost O(columns) per run; columns <= 2 x radius + 2 */
static int32_t arc_run_end(const uint8_t *cover, int32_t at, int32_t to, uint8_t level)
{
    for (; at < to && (at & 3); at++)
        if (cover[at] != level) return at;
    for (uint32_t word = level * 0x01010101u; at + 4 <= to && *(const rast_u32_t *) (cover + at) == word;) at += 4;
    while (at < to && cover[at] == level) at++;
    return at;
}

/* The runs of row `y`'s cover into the layer, the columns left of the clip and right of it dropped, and the cover cleared. */
/* @cost O(columns) per row; columns <= 2 x radius + 2, bounded: each run's scan starts where the last ended, so a row is scanned once */
static void arc_row_draw(const arc_rows_t *arc, int32_t y)
{
    const rast_target_t *target = arc->target;
    int32_t first = arc->centre.x - arc->radius - 1;   /* the column of cover[0] */
    for (int part = 0; part < 2; part++) {
        int32_t from = arc->scan[part][0], to = arc->scan[part][1], end;
        for (int32_t at = LV_MAX(from, target->clip.x1 - first), stop = LV_MIN(to, target->clip.x2 + 1 - first); at < stop; at = end) {
            lv_opa_t level = arc->cover[at];
            end = arc_run_end(arc->cover, at + 1, stop, level);
            if (target->whole) level = level >= LV_OPA_50 ? LV_OPA_COVER : LV_OPA_TRANSP;
            if (level) rast_span(target, first + at, y, end - at, level);
        }
        if (to > from) memset(arc->cover + from, 0, (size_t) (to - from));
    }
}

/* The pixels the stroke can reach, a pixel over: a disc at each end for its cap, and the ring's four extremes the sweep passes. */
static void arc_bounds(lv_point_t centre, int32_t radius, int32_t width, int32_t start, int32_t sweep, lv_area_t *area)
{
    int32_t outer = ARC_SUBPIXELS * radius, cap = ARC_SUBPIXELS * LV_MIN(width, radius) / 2;
    lv_point_t low = { INT32_MAX, INT32_MAX }, high = { INT32_MIN, INT32_MIN };
    int32_t first = (start % 360 + 360) % 360;
    for (int32_t turn = 0; turn < 6; turn++) {   /* the two ends, then the four extremes of the ring */
        int32_t sine = 0, cosine = 0, margin = turn < 2 ? cap : 0, reach = turn < 2 ? outer - cap : outer;
        if (turn < 2) {
            arc_sine_cosine(first + turn * sweep, &sine, &cosine);
        } else {
            int32_t into = 90 * (turn - 2) - first;
            if (into < 0) into += 360;
            if (into > sweep) continue;
            cosine = (turn == 2) - (turn == 4);
            sine = (turn == 3) - (turn == 5);
        }
        int32_t x = ARC_SUBPIXELS * centre.x + (turn < 2 ? scale_by_fraction(cosine, reach) : cosine * reach);
        int32_t y = ARC_SUBPIXELS * centre.y + (turn < 2 ? scale_by_fraction(sine, reach) : sine * reach);
        low = (lv_point_t) { LV_MIN(low.x, x - margin), LV_MIN(low.y, y - margin) };
        high = (lv_point_t) { LV_MAX(high.x, x + margin), LV_MAX(high.y, y + margin) };
    }
    *area = (lv_area_t) { (low.x >> 3) - 1, (low.y >> 3) - 1, (high.x >> 3) + 1, (high.y >> 3) + 1 };
}

/* The lines through the centre where the stroke starts and ends, their ramps' widths, and the caps' centres. */
static void arc_lines(arc_rows_t *arc, int32_t start)
{
    int32_t sine, cosine, tip = arc->outer - arc->cap;
    for (int side = 0; side < 2; side++) {
        arc_sine_cosine(start + side * arc->sweep, &sine, &cosine);
        arc->line[side][0] = cosine;
        arc->line[side][1] = sine;
        arc->tip[side][0] = scale_by_fraction(cosine, tip);
        arc->tip[side][1] = scale_by_fraction(sine, tip);
        arc->span[side] = sine ? 262144 / LV_ABS(sine) : 0;
    }
}

/* One stroke of the ring, `start` to `end` degrees, `width` wide, its ends round. */
/* @cost O(rows x columns) per stroke; rows, columns <= 2 x radius + 2, bounded: a row's runs are scanned once */
static void arc_stroke(lv_layer_t *layer, lv_point_t centre, int32_t radius, int32_t width, lv_color_t color, lv_opa_t opacity,
                       int32_t start, int32_t end)
{
    int32_t turn = end - start, sweep = turn == 360 || turn == -360 ? 360 : (turn % 360 + 360) % 360;
    width = LV_MIN(width, radius);
    if (opacity <= LV_OPA_MIN || width <= 0 || !sweep) return;
    lv_area_t box;
    arc_bounds(centre, radius, width, start, sweep, &box);
    rast_target_t target;
    struct rast_pend pending = { 0 };
    if (!rast_target(layer, &box, color, opacity, NULL, &target)) return;
    arc_rows_t arc = { .target = &target, .cover = malloc((size_t) (2 * radius + 2)), .centre = centre, .radius = radius,
                       .outer = ARC_SUBPIXELS * radius, .hole = ARC_SUBPIXELS * (radius - width), .cap = ARC_SUBPIXELS * width / 2, .sweep = sweep };
    if (!arc.cover) return;   /* out of memory: not drawn */
    memset(arc.cover, 0, (size_t) (2 * radius + 2));
    arc.outer_gain = (255 << 12) / arc.outer;
    arc.hole_gain = arc.hole ? (255 << 12) / arc.hole : 0;
    arc.cap_gain = (255 << 12) / arc.cap;
    arc_lines(&arc, start);
    PIXEL_METER_CALL(s_pixel_meter_kind);
    target.pend = &pending;
    bool plain = rast_plain(&target);
    for (int32_t y = target.clip.y1; y <= target.clip.y2; y++) {
        if (!arc_row_cover(&arc, y)) continue;
        if (plain) rast_row_at(&target, y);
        arc_row_draw(&arc, y);
    }
    if (!target.bpp) rast_pend_flush(&target);
    free(arc.cover);
}

enum { ARC_TRACK, ARC_SWEEP, ARC_KNOB };   /* the parts of a ring, in the order its colours and opacities are given */

/* The ring into `layer` about `centre`: its track, its swept part and its knob; `radius` above 0 is the caller's test. */
/* @lv-obj-del FA1 arc_part_opacity,arc_draw: lv_obj_get_style_arc_opa lv_obj_get_style_opa_recursive*2 lv_obj_get_style_arc_color_filtered*2 -> arc_draw_in */
/* @cost O(rows x columns) per ring; rows, columns <= 2 x radius + 2 */
static void arc_draw_in(const arc_shape_t *arc, lv_layer_t *layer, lv_point_t centre, int32_t radius, const lv_color_t color[3],
                        const lv_opa_t opacity[3])
{
    int32_t from, to;
    arc_stroke(layer, centre, radius, arc->width, color[ARC_TRACK], opacity[ARC_TRACK], arc->start + arc->rotation, arc->end + arc->rotation);
    arc_sweep_of(arc, &from, &to);
    arc_stroke(layer, centre, radius, arc->width, color[ARC_SWEEP], opacity[ARC_SWEEP], from + arc->rotation, to + arc->rotation);
    if (!arc->knob) return;
    lv_area_t knob = arc_knob_area(arc, centre, radius, arc_knob_angle(arc, from, to));
    lv_draw_rect_dsc_t disc;
    lv_draw_rect_dsc_init(&disc);
    disc.base.layer = layer;
    disc.bg_color = color[ARC_KNOB];
    disc.bg_opa = opacity[ARC_KNOB];
    disc.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &disc, &knob);
}

/* Degrees from `from` clockwise to `to`, 0..359. */
static int32_t arc_spread(int32_t from, int32_t to)
{
    return ((to - from) % 360 + 360) % 360;
}

/* The ring's track on `axis`: its angles, rotation included; reversed where the value runs back. */
static void arc_track_in(const arc_shape_t *arc, drag_axis_t *axis)
{
    axis->reverse = arc->mode == ARC_REVERSE;
    axis->min_angle = drag_wrap360((float) (arc->start + arc->rotation));
    axis->max_angle = drag_wrap360((float) (arc->end + arc->rotation));
}

/* A finger `dx`, `dy` px from the centre of a ring of `radius`: not `landed` yet, it lands on its angle once past
 * lv_arc's dead centre, then turns by each move, an end holding; `*run` and `*angle` keep the value running past an
 * end and the last angle between moves. False: nothing lands or turns; else `*value` is what it asks. */
/* @lv-obj-del FA1 arc_turn: lv_obj_has_flag lv_obj_send_event -> arc_turn_in */
static bool arc_turn_in(const arc_shape_t *arc, int32_t radius, int32_t dx, int32_t dy, bool landed, float *run, float *angle, int32_t *value)
{
    int32_t dead = LV_MAX(radius - arc->width - LV_MAX((radius - arc->width) / 4, arc->width), 1);
    if ((!landed && dx * dx + dy * dy <= dead * dead) || (dx == 0 && dy == 0)) return false;
    float at = drag_angle(dx, dy);
    drag_axis_t axis = { .min = (float) arc->min, .max = (float) arc->max, .kind = DRAG_ANGLE };
    arc_track_in(arc, &axis);
    *run = landed ? drag_step(&axis, *run, drag_frac(&axis, drag_turn(*angle, at))) : drag_land(&axis, at);
    *angle = at;
    *value = (int32_t) lroundf(drag_written(&axis, false, *run));
    return true;
}
