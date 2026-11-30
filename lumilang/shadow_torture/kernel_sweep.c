/* The shadow kernel held to its properties over thousands of seeded shapes, host-compiled, LVGL-free and sanitized: what
 * lumilang_shadow_math.h draws is bounded, the same cut any way, mirrored where the shape is, within a distance error of the
 * exact shape, and its spans hold every pixel it paints. A violation prints as `VIOLATION property shape parameters detail`.
 * @req UI-137 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef SHADOW_MATH_HEADER
#define SHADOW_MATH_HEADER "engine/lumilang_shadow_math.h"
#endif
#include SHADOW_MATH_HEADER

#define COUNT(list) ((int) (sizeof(list) / sizeof((list)[0])))
#define WINDOW 288   /* the widest layer a shape is read over, pixels */

typedef struct { const char *name; long checked, violations; double worst; } property_t;
enum { BOUND, SPAN, CHUNK, LEVEL, MIRROR, TRANSPOSE, OUTWARD, MODEL, ORDER, EXTRA, AGAINST_BOX, PROPERTIES };
static property_t PROPERTY[PROPERTIES] = {
    { "BOUND", 0, 0, 0 }, { "SPAN", 0, 0, 0 }, { "CHUNK", 0, 0, 0 }, { "LEVEL", 0, 0, 0 }, { "MIRROR", 0, 0, 0 }, { "TRANSPOSE", 0, 0, 0 }, { "OUTWARD", 0, 0, 0 },
    { "MODEL", 0, 0, 0 }, { "ORDER", 0, 0, 0 }, { "EXTRA", 0, 0, 0 }, { "AGAINST_BOX", 0, 0, 0 } };
static uint64_t seed_state = 137;
static double model_headroom;   /* the largest share of its allowed error any pixel used */

static uint32_t draw_random(void)
{
    seed_state ^= seed_state << 13;
    seed_state ^= seed_state >> 7;
    seed_state ^= seed_state << 17;
    return (uint32_t) (seed_state >> 16);
}

static int pick(const int *list, int count) { return list[draw_random() % (unsigned) count]; }

static void violate(int property, double size, const char *shape, const char *parameters, const char *detail)
{
    PROPERTY[property].violations++;
    if (size > PROPERTY[property].worst) PROPERTY[property].worst = size;
    if (PROPERTY[property].violations <= 4) printf("VIOLATION %s %s %s %s\n", PROPERTY[property].name, shape, parameters, detail);
}

/* The model: an alpha from a distance in units, in doubles, the same smoothstep. */
static double model_alpha(const shadow_fall_t *fall, double distance)
{
    double fraction = (fall->reach - distance) / (2.0 * fall->half);
    fraction = fraction < 0 ? 0 : fraction > 1 ? 1 : fraction;
    return fall->opacity * (3 * fraction * fraction - 2 * fraction * fraction * fraction);
}

typedef struct { int x1, y1, width, height, radius, blur, spread, opacity, offset_x, offset_y; } box_t;

static void describe_box(const box_t *box, char *out, size_t size)
{
    snprintf(out, size, "box=%dx%d@%d,%d radius=%d blur=%d spread=%d opacity=%d offset=%d,%d", box->width, box->height, box->x1, box->y1, box->radius,
             box->blur, box->spread, box->opacity, box->offset_x, box->offset_y);
}

/* The shape the engine's shadow_draw_box() makes of a box. */
static void make_box(shadow_round_t *shape, shadow_fall_t *fall, const box_t *box)
{
    int radius = box->radius < 0 ? 0 : box->radius;
    int half = (box->width < box->height ? box->width : box->height) / 2;
    radius = radius > half ? half : radius;
    shadow_fall_make(fall, box->blur, box->spread, box->opacity);
    shadow_round_make(shape, (2 * box->x1 + box->width) * (SHADOW_UNIT / 2) + box->offset_x * SHADOW_UNIT,
                      (2 * box->y1 + box->height) * (SHADOW_UNIT / 2) + box->offset_y * SHADOW_UNIT, box->width * (SHADOW_UNIT / 2),
                      box->height * (SHADOW_UNIT / 2), radius * SHADOW_UNIT, SHADOW_TURN_ONE, 0, fall);
}

/* The window over a shadow: its draw area clipped to WINDOW pixels from the corner `corner` of 0 (top left) or 1 (bottom right). */
static void window_of(const box_t *box, int corner, int *x0, int *y0, int *width, int *height)
{
    int grow = (box->spread > 0 ? box->spread : 0) + box->blur + 1;
    int left = box->x1 + box->offset_x - grow, top = box->y1 + box->offset_y - grow;
    int right = box->x1 + box->width - 1 + box->offset_x + grow, bottom = box->y1 + box->height - 1 + box->offset_y + grow;
    *width = right - left + 1 > WINDOW ? WINDOW : right - left + 1;
    *height = bottom - top + 1 > WINDOW ? WINDOW : bottom - top + 1;
    *x0 = corner ? right - *width + 1 : left;
    *y0 = corner ? bottom - *height + 1 : top;
}

/* What one box's sweep reads: its shape, its window and the alpha plane the general path drew over it. */
typedef struct {
    const box_t *box;
    char parameters[160];
    shadow_round_t shape;
    shadow_fall_t fall;
    int x0, y0, width, height;
    uint8_t plane[WINDOW][WINDOW];
} box_run_t;
static box_run_t RUN;   /* one box at a time: the plane is large */

/* The columns of row `row` the span function reads, and whether it found any. */
static bool row_span(int row, int *first, int *last)
{
    *first = 0;
    *last = -1;
    return shadow_round_span(&RUN.shape, RUN.x0, RUN.y0 + row, RUN.width, first, last);
}

/* BOUND and SPAN: no alpha past the opacity, and no painted pixel outside the span. */
static void check_row_bounds(int row)
{
    int first, last;
    bool spanned = row_span(row, &first, &last);
    PROPERTY[BOUND].checked++;
    PROPERTY[SPAN].checked++;
    for (int index = 0; index < RUN.width; index++) {
        if (RUN.plane[row][index] > RUN.fall.opacity) violate(BOUND, RUN.plane[row][index] - RUN.fall.opacity, "box", RUN.parameters, "alpha past the opacity");
        if (RUN.plane[row][index] && (!spanned || index < first || index > last)) {
            violate(SPAN, RUN.plane[row][index], "box", RUN.parameters, "a painted pixel outside the span");
            return;
        }
    }
}

/* LEVEL: the level path over the span is the general one, and the columns it takes as one span hold the row's alpha. */
static void check_row_level(int row, const shadow_level_t *columns)
{
    int first, last;
    int32_t flat_from, flat_to;
    uint8_t level[WINDOW];
    if (!row_span(row, &first, &last) || RUN.shape.sine != 0) return;
    int count = last - first + 1, y = RUN.y0 + row;
    int32_t alpha = shadow_level_row(&RUN.shape, columns, y, &flat_from, &flat_to);
    shadow_level_pixels(&RUN.shape, columns, y, alpha, RUN.x0 + first, count, level);
    PROPERTY[LEVEL].checked++;
    for (int index = 0; index < count; index++) {
        int gap = abs((int) level[index] - (int) RUN.plane[row][first + index]), column = RUN.x0 + first + index;
        bool off_flat = column >= flat_from && column <= flat_to && level[index] != alpha;
        if (gap || off_flat || (!alpha && RUN.plane[row][first + index])) {
            violate(LEVEL, gap ? gap : 255, "box", RUN.parameters, gap ? "the level path is off the general one" : "a flat run that is not the row's alpha");
            return;
        }
    }
}

/* CHUNK: a run from another column is the same alpha. */
static void check_row_cut(int row)
{
    int first, last;
    uint8_t cut[WINDOW];
    if (!row_span(row, &first, &last) || RUN.width <= 40) return;
    int start = first + (int) (draw_random() % (unsigned) (last - first + 1)), count = last - start + 1;
    shadow_round_row(&RUN.shape, RUN.x0 + start, RUN.y0 + row, count, cut);
    PROPERTY[CHUNK].checked++;
    if (memcmp(cut, RUN.plane[row] + start, (size_t) count)) violate(CHUNK, 1, "box", RUN.parameters, "a row from another column differs");
}

/* The general path over every row of the window, each checked as it is drawn. */
static void check_rows(void)
{
    shadow_level_t columns;
    const bool use_level = shadow_level_holds(&RUN.shape) && shadow_level_make(&RUN.shape, &columns);
    for (int row = 0; row < RUN.height; row++) {
        shadow_round_row(&RUN.shape, RUN.x0, RUN.y0 + row, RUN.width, RUN.plane[row]);
        check_row_bounds(row);
        if (use_level) check_row_level(row, &columns);
        check_row_cut(row);
    }
}

/* MODEL: one row against the exact rounded rectangle's distance in doubles; true after the first pixel past its allowance. */
static bool model_row(int row, double centre_x, double centre_y)
{
    for (int index = 0; index < RUN.width; index++) {
        double across = fabs((RUN.x0 + index) * (double) SHADOW_UNIT + SHADOW_UNIT / 2.0 - centre_x) - RUN.shape.straight_x;
        double down = fabs((RUN.y0 + row) * (double) SHADOW_UNIT + SHADOW_UNIT / 2.0 - centre_y) - RUN.shape.straight_y;
        double distance = (across > 0 && down > 0) ? hypot(across, down) - RUN.shape.radius : (across > down ? across : down) - RUN.shape.radius;
        double expect = model_alpha(&RUN.fall, distance);
        double allowed = 2 + RUN.fall.opacity / 128.0 + RUN.fall.opacity * 1.5 / (2.0 * RUN.fall.half) * (0.0025 * fabs(distance + RUN.shape.radius) + 1.0);
        double gap = fabs(expect - RUN.plane[row][index]);
        PROPERTY[MODEL].checked++;
        if (gap / allowed > model_headroom) model_headroom = gap / allowed;
        if (gap > allowed) {
            char detail[96];
            snprintf(detail, sizeof detail, "at %d,%d alpha %d, model %.1f", RUN.x0 + index, RUN.y0 + row, RUN.plane[row][index], expect);
            violate(MODEL, gap - allowed, "box", RUN.parameters, detail);
            return true;
        }
    }
    return false;
}

static void check_model(void)
{
    const double centre_x = (2 * RUN.box->x1 + RUN.box->width) * (SHADOW_UNIT / 2.0) + RUN.box->offset_x * (double) SHADOW_UNIT;
    const double centre_y = (2 * RUN.box->y1 + RUN.box->height) * (SHADOW_UNIT / 2.0) + RUN.box->offset_y * (double) SHADOW_UNIT;
    for (int row = 0; row < RUN.height; row += 1 + (RUN.height > 96))
        if (model_row(row, centre_x, centre_y)) return;
}

/* MIRROR: a centred shape with no offset mirrors across and down. */
static void check_mirror(void)
{
    for (int row = 0; row < RUN.height; row++)
        for (int index = 0; index < RUN.width; index++) {
            PROPERTY[MIRROR].checked++;
            if (RUN.plane[row][index] != RUN.plane[row][RUN.width - 1 - index] || RUN.plane[row][index] != RUN.plane[RUN.height - 1 - row][index]) {
                violate(MIRROR, 1, "box", RUN.parameters, "not mirrored");
                return;
            }
        }
}

/* TRANSPOSE: a square on a square layer is its own transpose. */
static void check_transpose(void)
{
    if (RUN.width != RUN.height || RUN.box->width != RUN.box->height) return;
    for (int row = 0; row < RUN.height; row++)
        for (int index = 0; index < RUN.width; index++) {
            PROPERTY[TRANSPOSE].checked++;
            if (RUN.plane[row][index] != RUN.plane[index][row]) {
                violate(TRANSPOSE, 1, "box", RUN.parameters, "a square is not its own transpose");
                return;
            }
        }
}

/* OUTWARD: along the centre row and column, alpha never rises moving away from the middle. */
static void check_outward(void)
{
    PROPERTY[OUTWARD].checked++;
    for (int index = RUN.width / 2; index + 1 < RUN.width; index++)
        if (RUN.plane[RUN.height / 2][index + 1] > RUN.plane[RUN.height / 2][index]) {
            violate(OUTWARD, 1, "box", RUN.parameters, "alpha rises outward along the row");
            break;
        }
    for (int row = RUN.height / 2; row + 1 < RUN.height; row++)
        if (RUN.plane[row + 1][RUN.width / 2] > RUN.plane[row][RUN.width / 2]) {
            violate(OUTWARD, 1, "box", RUN.parameters, "alpha rises outward along the column");
            break;
        }
}

static void check_box(const box_t *box, int corner, int symmetric)
{
    RUN.box = box;
    describe_box(box, RUN.parameters, sizeof RUN.parameters);
    make_box(&RUN.shape, &RUN.fall, box);
    window_of(box, corner, &RUN.x0, &RUN.y0, &RUN.width, &RUN.height);
    check_rows();
    check_model();
    if (symmetric) {
        check_mirror();
        check_transpose();
        check_outward();
    }
}

/* ---------------------------------------------------------------- polygons --- */

typedef struct { shadow_point_t point[SHADOW_POINTS_MAX]; int count; int blur, spread, opacity; } polygon_points_t;

static void describe_polygon(const polygon_points_t *outline, char *out, size_t size)
{
    int used = snprintf(out, size, "points=%d blur=%d spread=%d opacity=%d [", outline->count, outline->blur, outline->spread, outline->opacity);
    for (int index = 0; index < outline->count && used < (int) size - 24; index++)
        used += snprintf(out + used, size - (size_t) used, "%d,%d ", outline->point[index].x, outline->point[index].y);
    snprintf(out + used, size - (size_t) used, "]");
}

static void polygon_plane(const polygon_points_t *outline, int x0, int y0, int width, int height, uint8_t plane[WINDOW][WINDOW], shadow_fall_t *fall, int *made, int *spans_ok)
{
    shadow_point_t points[SHADOW_POINTS_MAX];
    memcpy(points, outline->point, sizeof points);
    shadow_fall_make(fall, outline->blur, outline->spread, outline->opacity);
    shadow_polygon_t polygon;
    *made = shadow_polygon_make(&polygon, points, outline->count, fall);
    *spans_ok = 1;
    memset(plane, 0, (size_t) WINDOW * WINDOW);
    if (!*made) return;
    for (int row = 0; row < height; row++) {
        int first = 0, last = -1;
        shadow_polygon_row(&polygon, x0, y0 + row, width, plane[row]);
        bool spanned = shadow_polygon_span(&polygon, x0, y0 + row, width, &first, &last);
        for (int index = 0; index < width; index++)
            if (plane[row][index] && (!spanned || index < first || index > last)) *spans_ok = 0;
    }
}

static int random_polygon(polygon_points_t *outline, int convex_count, int extra)
{
    /* a convex polygon: points on an ellipse by sorted angles, in integer units, then `extra` collinear or repeated points */
    const int radius_x = 8 * (3 + (int) (draw_random() % 60)), radius_y = 8 * (3 + (int) (draw_random() % 60));
    const int centre_x = 8 * 90 + 2 * (int) (draw_random() % 32), centre_y = 8 * 90 + 2 * (int) (draw_random() % 32);
    double angle[SHADOW_POINTS_MAX];
    for (int index = 0; index < convex_count; index++) angle[index] = 6.2831853 * (index + 0.2 + 0.6 * (draw_random() % 100) / 100.0) / convex_count;
    outline->count = 0;
    for (int index = 0; index < convex_count; index++)
        outline->point[outline->count++] = (shadow_point_t) { centre_x + 2 * (int) lround(radius_x * cos(angle[index]) / 2), centre_y + 2 * (int) lround(radius_y * sin(angle[index]) / 2) };
    for (int index = 0; index < extra && outline->count < SHADOW_POINTS_MAX; index++) {   /* a midpoint of an edge, or a repeated vertex */
        int at = (int) (draw_random() % (unsigned) convex_count);
        shadow_point_t first = outline->point[at], second = outline->point[(at + 1) % convex_count];
        outline->point[outline->count++] = (draw_random() & 1) ? (shadow_point_t) { (first.x + second.x) / 2, (first.y + second.y) / 2 } : first;
    }
    outline->blur = (int) (draw_random() % 40);
    outline->spread = (int) (draw_random() % 21) - 10;
    outline->opacity = 40 + (int) (draw_random() % 216);
    return 1;
}

/* What one polygon's sweep reads: the polygon, its words, the fall and the alpha plane the first draw made over the window. */
#define POLYGON_WINDOW 192
typedef struct {
    polygon_points_t outline;
    char parameters[400];
    shadow_fall_t fall;
    uint8_t first[WINDOW][WINDOW], second[WINDOW][WINDOW];
} polygon_run_t;
static polygon_run_t POLYGON_RUN;

/* SPAN and BOUND over the first plane. */
static void check_polygon_bounds(int spans_ok)
{
    PROPERTY[SPAN].checked++;
    if (!spans_ok) violate(SPAN, 1, "polygon", POLYGON_RUN.parameters, "a painted pixel outside the span");
    PROPERTY[BOUND].checked++;
    for (int row = 0; row < POLYGON_WINDOW; row++)
        for (int index = 0; index < POLYGON_WINDOW; index++)
            if (POLYGON_RUN.first[row][index] > POLYGON_RUN.fall.opacity) violate(BOUND, 1, "polygon", POLYGON_RUN.parameters, "alpha past the opacity");
}

/* ORDER: the same points in another order are the same pixels. */
static void check_polygon_order(void)
{
    polygon_points_t shuffled = POLYGON_RUN.outline;
    int made, spans_ok;
    for (int index = shuffled.count - 1; index > 0; index--) {
        int other = (int) (draw_random() % (unsigned) (index + 1));
        shadow_point_t held = shuffled.point[index];
        shuffled.point[index] = shuffled.point[other];
        shuffled.point[other] = held;
    }
    polygon_plane(&shuffled, 0, 0, POLYGON_WINDOW, POLYGON_WINDOW, POLYGON_RUN.second, &POLYGON_RUN.fall, &made, &spans_ok);
    PROPERTY[ORDER].checked++;
    if (!made || memcmp(POLYGON_RUN.first, POLYGON_RUN.second, sizeof POLYGON_RUN.first)) violate(ORDER, 1, "polygon", POLYGON_RUN.parameters, "another order of the points draws other pixels");
}

/* EXTRA: a repeated vertex and a point on an edge change nothing. */
static void check_polygon_extra(void)
{
    polygon_points_t extra = POLYGON_RUN.outline;
    int made, spans_ok;
    if (extra.count + 2 > SHADOW_POINTS_MAX) return;
    extra.point[extra.count++] = extra.point[0];
    extra.point[extra.count++] = (shadow_point_t) { (extra.point[0].x + extra.point[1].x) / 2, (extra.point[0].y + extra.point[1].y) / 2 };
    polygon_plane(&extra, 0, 0, POLYGON_WINDOW, POLYGON_WINDOW, POLYGON_RUN.second, &POLYGON_RUN.fall, &made, &spans_ok);
    PROPERTY[EXTRA].checked++;
    if (!made || memcmp(POLYGON_RUN.first, POLYGON_RUN.second, sizeof POLYGON_RUN.first)) violate(EXTRA, 1, "polygon", POLYGON_RUN.parameters, "a repeated vertex or a point on an edge changes the pixels");
}

/* The exact distance from (point_x, point_y) to the convex hull: the least distance to an edge outside it, the greatest signed side inside. */
static double hull_distance(const shadow_point_t *hull, int size, double point_x, double point_y)
{
    double nearest = 1e18, inside = -1e18;
    for (int edge = 0; edge < size; edge++) {
        shadow_point_t start = hull[edge], end = hull[(edge + 1) % size];
        double edge_x = end.x - start.x, edge_y = end.y - start.y, length = sqrt(edge_x * edge_x + edge_y * edge_y);
        double side = (edge_y * (point_x - start.x) - edge_x * (point_y - start.y)) / length;   /* outward positive on the screen: right of the edge */
        if (side > inside) inside = side;
        double along = ((point_x - start.x) * edge_x + (point_y - start.y) * edge_y) / (length * length);
        along = along < 0 ? 0 : along > 1 ? 1 : along;
        double offset_x = point_x - (start.x + along * edge_x), offset_y = point_y - (start.y + along * edge_y), distance = sqrt(offset_x * offset_x + offset_y * offset_y);
        if (distance < nearest) nearest = distance;
    }
    return inside > 0 ? nearest : inside;
}

/* MODEL: the first plane, its corner at pixel (x0, y0), against the exact hull in doubles, every third pixel. */
static void check_polygon_model(int x0, int y0)
{
    shadow_point_t hull[SHADOW_POINTS_MAX], points[SHADOW_POINTS_MAX];
    memcpy(points, POLYGON_RUN.outline.point, sizeof points);
    int size = shadow_hull(points, POLYGON_RUN.outline.count, hull);
    PROPERTY[MODEL].checked++;
    for (int row = 0; row < POLYGON_WINDOW; row += 3)
        for (int index = 0; index < POLYGON_WINDOW; index += 3) {
            double distance = hull_distance(hull, size, (x0 + index) * 8.0 + 4, (y0 + row) * 8.0 + 4);
            double expect = model_alpha(&POLYGON_RUN.fall, distance);
            double allowed = 3 + POLYGON_RUN.fall.opacity / 128.0 + POLYGON_RUN.fall.opacity * 1.5 / (2.0 * POLYGON_RUN.fall.half) * (0.0025 * fabs(distance) + 1.5);
            double gap = fabs(expect - POLYGON_RUN.first[row][index]);
            if (gap / allowed > model_headroom) model_headroom = gap / allowed;
            if (gap > allowed) {
                char detail[96];
                snprintf(detail, sizeof detail, "at %d,%d alpha %d, model %.1f", x0 + index, y0 + row, POLYGON_RUN.first[row][index], expect);
                violate(MODEL, gap - allowed, "polygon", POLYGON_RUN.parameters, detail);
                return;
            }
        }
}

static void check_polygon(void)
{
    int made, spans_ok;
    random_polygon(&POLYGON_RUN.outline, 3 + (int) (draw_random() % 8), 0);
    describe_polygon(&POLYGON_RUN.outline, POLYGON_RUN.parameters, sizeof POLYGON_RUN.parameters);
    polygon_plane(&POLYGON_RUN.outline, 0, 0, POLYGON_WINDOW, POLYGON_WINDOW, POLYGON_RUN.first, &POLYGON_RUN.fall, &made, &spans_ok);
    if (!made) return;   /* a sliver or a line: no hull, drawn as nothing */
    check_polygon_bounds(spans_ok);
    check_polygon_order();
    check_polygon_extra();
    check_polygon_model(0, 0);
}

/* Triangles with an edge as long as a 4096 px box holds, each read where a pixel is longest from a vertex; the last is a sliver whose short edge runs along its long ones. */
static const struct { shadow_point_t point[3]; int blur, spread, x0, y0; } LONG_EDGES[] = {
    { { { 0, 0 }, { 4096 * 8, 4096 * 8 }, { 4096 * 8, 4014 * 8 } }, 20, 0, 1000, 1000 },
    { { { 0, 0 }, { 4096 * 8, 4096 * 8 }, { 4096 * 8, 4014 * 8 } }, 20, 0, 3950, 3950 },
    { { { -848 * 8, 2048 * 8 }, { 4944 * 8, 2048 * 8 }, { 2048 * 8, 4944 * 8 } }, 20, 0, 4900, 1950 },
    { { { -848 * 8, 2048 * 8 }, { 4944 * 8, 2048 * 8 }, { 2048 * 8, 4944 * 8 } }, 20, 0, -1040, 1950 },
    { { { 37689, 25484 }, { -4991, 7583 }, { -4401, 7833 } }, 64, 32, 4712, 3186 },
};

static void check_long_edges(void)
{
    for (int run = 0; run < COUNT(LONG_EDGES); run++) {
        int made, spans_ok;
        POLYGON_RUN.outline = (polygon_points_t) { .count = 3, .blur = LONG_EDGES[run].blur, .spread = LONG_EDGES[run].spread, .opacity = 255 };
        memcpy(POLYGON_RUN.outline.point, LONG_EDGES[run].point, sizeof LONG_EDGES[run].point);
        describe_polygon(&POLYGON_RUN.outline, POLYGON_RUN.parameters, sizeof POLYGON_RUN.parameters);
        polygon_plane(&POLYGON_RUN.outline, LONG_EDGES[run].x0, LONG_EDGES[run].y0, POLYGON_WINDOW, POLYGON_WINDOW, POLYGON_RUN.first, &POLYGON_RUN.fall, &made, &spans_ok);
        PROPERTY[MODEL].checked++;
        if (!made) violate(MODEL, 1, "polygon", POLYGON_RUN.parameters, "a triangle of a box's diagonal has no hull");
        else check_polygon_model(LONG_EDGES[run].x0, LONG_EDGES[run].y0);
    }
}

/* A rectangle as a polygon and as a box of radius 0: the same shadow within a few levels. */
static void check_rectangle(void)
{
    static uint8_t first[WINDOW][WINDOW], second[WINDOW][WINDOW];
    box_t box = { 0 };   /* drawn one field at a time: an initializer list has no evaluation order */
    box.x1 = 40 + (int) (draw_random() % 30);
    box.y1 = 40 + (int) (draw_random() % 30);
    box.width = 8 + (int) (draw_random() % 60);
    box.height = 8 + (int) (draw_random() % 60);
    box.blur = (int) (draw_random() % 30);
    box.spread = (int) (draw_random() % 9) - 4;
    box.opacity = 60 + (int) (draw_random() % 196);
    polygon_points_t outline = { .count = 4, .blur = box.blur, .spread = box.spread, .opacity = box.opacity };
    outline.point[0] = (shadow_point_t) { box.x1 * 8, box.y1 * 8 };
    outline.point[1] = (shadow_point_t) { (box.x1 + box.width) * 8, box.y1 * 8 };
    outline.point[2] = (shadow_point_t) { (box.x1 + box.width) * 8, (box.y1 + box.height) * 8 };
    outline.point[3] = (shadow_point_t) { box.x1 * 8, (box.y1 + box.height) * 8 };
    shadow_fall_t fall;
    int made, spans_ok;
    polygon_plane(&outline, 0, 0, 192, 192, first, &fall, &made, &spans_ok);
    shadow_round_t shape;
    make_box(&shape, &fall, &box);
    char parameters[200];
    describe_box(&box, parameters, sizeof parameters);
    int worst = 0;
    for (int row = 0; row < 192; row++) {
        shadow_round_row(&shape, 0, row, 192, second[row]);
        for (int index = 0; index < 192; index++) worst = abs((int) first[row][index] - (int) second[row][index]) > worst ? abs((int) first[row][index] - (int) second[row][index]) : worst;
    }
    PROPERTY[AGAINST_BOX].checked++;
    if (worst > PROPERTY[AGAINST_BOX].worst) PROPERTY[AGAINST_BOX].worst = worst;
    if (!made || worst > 4) violate(AGAINST_BOX, worst, "rectangle", parameters, "a rectangle's polygon shadow is not its box's");
}

/* The `run`th box: sizes, radii, blurs and spreads at the edges that matter, every seventh with odd sides. */
static box_t random_box(int run)
{
    static const int SIDES[] = { 0, 1, 2, 3, 4, 5, 7, 8, 15, 16, 17, 31, 32, 33, 60, 61, 63, 64, 65, 100, 119, 120, 121, 200, 255, 256, 257, 400, 800, 1000, 2000, 4096 };
    static const int ODD_SIDES[] = { 1, 3, 5, 7, 15, 17, 33, 61, 119, 121, 257 };
    static const int RADII[] = { 0, 1, 2, 3, 4, 6, 8, 10, 14, 20, 30, 31, 60, 100, 255, 512, 4096 };
    static const int BLURS[] = { 0, 0, 1, 1, 2, 3, 4, 5, 8, 10, 16, 31, 32, 33, 48, 63, 64 };
    static const int SPREADS[] = { -32, -31, -20, -10, -4, -2, -1, 0, 0, 0, 1, 2, 4, 10, 20, 31, 32 };
    static const int OPACITIES[] = { 1, 2, 64, 100, 102, 128, 200, 254, 255 };
    static const int OFFSETS[] = { -64, -33, -8, -1, 0, 0, 0, 1, 3, 20, 63, 64 };
    box_t box = { 0 };   /* drawn one field at a time: an initializer list has no evaluation order */
    box.x1 = (int) (draw_random() % 400) - 100;
    box.y1 = (int) (draw_random() % 300) - 100;
    box.width = pick(SIDES, COUNT(SIDES));
    box.height = pick(SIDES, COUNT(SIDES));
    box.radius = pick(RADII, COUNT(RADII));
    box.blur = pick(BLURS, COUNT(BLURS));
    box.spread = pick(SPREADS, COUNT(SPREADS));
    box.opacity = pick(OPACITIES, COUNT(OPACITIES));
    box.offset_x = pick(OFFSETS, COUNT(OFFSETS));
    box.offset_y = pick(OFFSETS, COUNT(OFFSETS));
    if (run % 7 == 0) {
        box.width = pick(ODD_SIDES, COUNT(ODD_SIDES));
        box.height = pick(ODD_SIDES, COUNT(ODD_SIDES));
    }
    return box;
}

/* A centred shape with no offset in an even layer, every tenth a square: the mirrored cases. */
static void check_centred(box_t box, int run)
{
    int grow = (box.spread > 0 ? box.spread : 0) + box.blur + 1;
    box.width &= ~1;
    box.height = run % 10 == 0 ? box.width : box.height & ~1;
    box.offset_x = box.offset_y = 0;
    box.x1 = 300 - box.width / 2;
    box.y1 = 300 - box.height / 2;
    if (box.width + 2 * grow <= WINDOW && box.height + 2 * grow <= WINDOW) check_box(&box, 0, 1);
}

/* The quick root: the worst error of shadow_root_pair() by the size of the offset, in units (8 to the pixel). */
static void check_root(void)
{
    for (int limit = 500; limit <= 20000; limit *= 2) {
        double worst = 0;
        for (int across = 0; across <= limit; across += 1 + limit / 400)
            for (int down = 0; down <= limit; down += 1 + limit / 400) {
                int square = across * across + down * down;
                double gap = fabs(shadow_root_pair(across, down, square) - sqrt((double) square));
                if (gap > worst) worst = gap;
            }
        printf("ROOT offsets to %d units (%d px): worst error %.2f units\n", limit, limit / 8, worst);
        PROPERTY[MODEL].checked++;
        if (worst > 1 + 0.0025 * limit * 1.42) violate(MODEL, worst, "root", "shadow_root_pair", "the quick root is off by more than 0.25 % and a unit");
    }
}

int main(int argc, char **argv)
{
    const int full = argc > 1 && !strcmp(argv[1], "full");
    for (int run = 0; run < (full ? 40000 : 700); run++) {
        box_t box = random_box(run);
        if (run % 5 == 0) check_centred(box, run);
        else check_box(&box, run & 1, 0);
    }
    for (int run = 0; run < (full ? 6000 : 150); run++) check_polygon();
    check_long_edges();
    for (int run = 0; run < (full ? 2000 : 150); run++) check_rectangle();
    check_root();
    printf("MODEL headroom: the worst pixel used %.0f %% of the error it was allowed\n", model_headroom * 100);
    int bad = 0;
    for (int index = 0; index < PROPERTIES; index++) {
        printf("PROPERTY %s checked %ld violations %ld worst %.2f\n", PROPERTY[index].name, PROPERTY[index].checked, PROPERTY[index].violations, PROPERTY[index].worst);
        bad += PROPERTY[index].violations != 0;
    }
    return bad != 0;
}
