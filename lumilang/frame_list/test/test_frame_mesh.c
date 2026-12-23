/* @req CAP-15 lumilang_frame_mesh_cut() against the fill rules: random contours (crossing, nested, touching, repeated points),
 * each rule; at every sample point of a grid exactly one triangle holds the point where the rule fills and none elsewhere.
 * Built and run by test_frame_mesh.py. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "lumilang_frame_mesh.h"

enum { POINTS_MAX = 400, CONTOURS_MAX = 8, GRID = 40 };

static unsigned s_seed = 12345;
static int next_random(int below)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return (int) ((s_seed >> 8) % (unsigned) below);
}

/* The winding at (x, y): edges crossing its row left of it, +1 each that rises. */
static int winding_at(const float *points, const uint32_t *ends, uint32_t contours, double x, double y)
{
    int winding = 0;
    uint32_t start = 0;
    for (uint32_t contour = 0; contour < contours; start = ends[contour++])
        for (uint32_t point = start; point < ends[contour]; point++) {
            const uint32_t next = point + 1 < ends[contour] ? point + 1 : start;
            const double x0 = points[2 * point], y0 = points[2 * point + 1], x1 = points[2 * next], y1 = points[2 * next + 1];
            if ((y0 <= y) == (y1 <= y)) continue;
            const double cross_x = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
            if (cross_x < x) winding += y0 > y1 ? 1 : -1;
        }
    return winding;
}

static bool fills(int winding, int rule)
{
    return rule == FRAME_FILL_EVEN_ODD ? (winding & 1) : winding != 0;
}

static double distance_to_side(const float *from, const float *to, double x, double y)
{
    const double across = to[0] - from[0], down = to[1] - from[1], length = across * across + down * down;
    double along = length > 0 ? ((x - from[0]) * across + (y - from[1]) * down) / length : 0;
    along = along < 0 ? 0 : along > 1 ? 1 : along;
    return hypot(x - from[0] - along * across, y - from[1] - along * down);
}

/* Triangles holding (x, y); -1 when it lies within a hair of a side (no verdict there). */
static int triangles_at(const lumilang_frame_mesh_t *mesh, double x, double y)
{
    int holding = 0;
    for (uint32_t corner = 0; corner < mesh->corner_count; corner += 3) {
        const float *three[3] = { mesh->points + 2 * mesh->corners[corner], mesh->points + 2 * mesh->corners[corner + 1], mesh->points + 2 * mesh->corners[corner + 2] };
        int positive = 0, negative = 0;
        for (int side = 0; side < 3; side++) {
            const float *from = three[side], *to = three[(side + 1) % 3];
            if (distance_to_side(from, to, x, y) < 1e-4 * (1 + fabs(x) + fabs(y))) return -1;
            const double turn = (to[0] - from[0]) * (y - from[1]) - (to[1] - from[1]) * (x - from[0]);
            positive += turn > 0, negative += turn < 0;
        }
        holding += positive == 3 || negative == 3;
    }
    return holding;
}

/* One shape of `contours` contours on a grid of `span`, its points snapped to whole steps so edges cross, touch and repeat. */
static uint32_t shape_made(float *points, uint32_t *ends, int contours, int span, int kind)
{
    uint32_t count = 0;
    for (int contour = 0; contour < contours; contour++) {
        const int corners = 3 + next_random(kind == 2 ? 40 : 9);
        const double centre_x = next_random(span), centre_y = next_random(span), radius = 2 + next_random(span / 2);
        for (int corner = 0; corner < corners; corner++) {
            double x, y;
            if (kind == 0) x = next_random(span), y = next_random(span);   /* a scribble: crosses itself */
            else {
                const double turn = 6.2831853 * corner / corners * (kind == 3 ? 2 : 1), reach = radius * (kind == 1 ? 0.5 + next_random(100) / 100.0 : 1);
                x = centre_x + reach * cos(turn), y = centre_y + reach * sin(turn);   /* a star, a circle, a doubled loop */
            }
            points[2 * count] = (float) floor(x), points[2 * count + 1] = (float) floor(y);
            if (kind == 2 && corner % 7 == 3) points[2 * count] = points[2 * count - 2], points[2 * count + 1] = points[2 * count - 1];   /* a repeated point */
            count++;
        }
        ends[contour] = count;
    }
    return count;
}

/* `mesh` against the rule at every sample of the shape's grid of `span` x `scale`; the failures, the first few printed. */
static int samples_checked(const lumilang_frame_mesh_t *mesh, const float *points, const uint32_t *ends, int contours, int rule, double reach, int *samples)
{
    int failures = 0;
    for (int row = 0; row < GRID; row++)
        for (int column = 0; column < GRID; column++) {
            const double x = (column + 0.3719) * reach / GRID, y = (row + 0.6173) * reach / GRID;
            const int held = triangles_at(mesh, x, y);
            if (held < 0) continue;
            ++*samples;
            const int wanted = fills(winding_at(points, ends, (uint32_t) contours, x, y), rule);
            if (held != wanted && failures++ < 5) printf("rule %d: at %.3f %.3f %d triangles, wanted %d\n", rule, x, y, held, wanted);
        }
    return failures;
}

/* The lists a small cut sized grow for a larger one after it. */
static int growth_checked(lumilang_frame_mesh_t *mesh)
{
    static const float tiny[6] = { 0, 0, 4, 0, 0, 4 };
    static float round[120];
    const uint32_t tiny_end[1] = { 3 }, round_end[1] = { 60 };
    for (int corner = 0; corner < 60; corner++) round[2 * corner] = (float) (50 + 40 * cos(corner * 0.10472)), round[2 * corner + 1] = (float) (50 + 40 * sin(corner * 0.10472));
    return !lumilang_frame_mesh_cut(mesh, tiny, tiny_end, 1, FRAME_FILL_NONZERO) || !lumilang_frame_mesh_cut(mesh, round, round_end, 1, FRAME_FILL_NONZERO);
}

int main(void)
{
    static float points[2 * POINTS_MAX];
    uint32_t ends[CONTOURS_MAX];
    lumilang_frame_mesh_t mesh = { 0 };
    int failures = growth_checked(&mesh), shapes = 0, samples = 0;
    for (int trial = 0; trial < 800; trial++) {
        const int contours = 1 + next_random(4), kind = trial % 4, rule = (trial / 4) % 2, span = 8 + next_random(56);
        const uint32_t count = shape_made(points, ends, contours, span, kind);
        const double scale = trial % 16 < 8 ? 1 : 137.17;   /* off the grid: view steps of a path, far from whole numbers */
        for (uint32_t at = 0; scale != 1 && at < 2 * count; at++) points[at] = (float) (points[at] * scale + 0.31);
        if (!lumilang_frame_mesh_cut(&mesh, points, ends, (uint32_t) contours, rule)) { printf("trial %d: no cut\n", trial); failures++; continue; }
        shapes++;
        const int failed = samples_checked(&mesh, points, ends, contours, rule, span * scale, &samples);
        if (failed) printf("trial %d kind %d: %d samples wrong\n", trial, kind, failed);
        failures += failed;
    }
    lumilang_frame_mesh_free(&mesh);
    printf("frame mesh: %d shapes, %d samples, %d failures\n", shapes, samples, failures);
    return failures != 0;
}
