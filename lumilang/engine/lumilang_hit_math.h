#pragma once
/* A node's hit shape's arithmetic, LVGL-free: integers only, no heap. Units are 1/100 % of the node's box. @req UI-88 */
#include <stdbool.h>
#include <stdint.h>

#include "lumilang_imath.h"

#define HIT_ONE 10000          /* the box's whole side */
#define HIT_MIN (-HIT_ONE)     /* a vertex or centre may lie this far outside the box (the box clips it) */
#define HIT_MAX (2 * HIT_ONE)
#define HIT_MAX_PIECES 8
#define HIT_MAX_VERTS 8

enum { HIT_POLY = 1, HIT_ELLIPSE = 2, HIT_CIRCLE = 3 };
typedef struct { int32_t x, y; } hit_pt_t;

/* The blob: int16 words. [0] the piece count, then per piece a header (kind | n << 4) and its data -
 * poly: n x,y pairs of a convex ring in either winding (lumilangcheck is the gate); ellipse: cx, cy, rx, ry; circle: cx, cy, r (of the shorter side). */

/* The pixel (px, py) of a w x h box, by its centre, in box units; 32 bits hold it for any box a panel has. */
static inline hit_pt_t hit_unit(int32_t px, int32_t py, int32_t w, int32_t h)
{
    hit_pt_t u = { (2 * px + 1) * (HIT_ONE / 2) / w, (2 * py + 1) * (HIT_ONE / 2) / h };
    return u;
}

/* Which side of the edge a-b the point u is on (the sign of a cross product), box units: each product is under 6e8, so 32 bits hold the difference. */
static inline int32_t hit_side(hit_pt_t a, hit_pt_t b, hit_pt_t u)
{
    return (b.x - a.x) * (u.y - a.y) - (b.y - a.y) * (u.x - a.x);
}

/* A square pixel's height over its width, the unit of hit_test_aspect()'s `aspect`. @req HW-95 */
#define HIT_ASPECT_ONE 4096

/* Whether the pixel (px, py) of a w x h box (from its top left) lies in the blob's union, edges inclusive; a circle is of the side shorter in mm at `aspect`. */
static inline bool hit_test_aspect(const int16_t *blob, int32_t w, int32_t h, int32_t px, int32_t py, int32_t aspect)
{
    if (w < 1 || h < 1) return false;
    hit_pt_t u = hit_unit(px, py, w, h);
    const int16_t *q = blob + 1;
    for (int k = 0; k < blob[0]; k++) {
        int kind = q[0] & 15, n = q[0] >> 4;
        q++;
        if (kind == HIT_POLY) {
            bool pos = false, neg = false;   /* inside a convex ring is on one side of every edge, whichever way it winds */
            for (int i = 0; i < n; i++) {
                int j = i + 1 == n ? 0 : i + 1;
                int32_t side = hit_side((hit_pt_t) { q[2 * i], q[2 * i + 1] }, (hit_pt_t) { q[2 * j], q[2 * j + 1] }, u);
                pos |= side > 0;
                neg |= side < 0;
            }
            if (!(pos && neg)) return true;
            q += 2 * n;
        } else {
            int64_t cx = q[0], cy = q[1], rx, ry;
            if (kind == HIT_CIRCLE) {
                int64_t across = (int64_t) w * HIT_ASPECT_ONE, down = (int64_t) h * aspect, side = across < down ? across : down;
                rx = (q[2] * side + across / 2) / across;
                ry = (q[2] * side + down / 2) / down;
                q += 3;
            } else {
                rx = q[2];
                ry = q[3];
                q += 4;
            }
            int64_t dx = u.x - cx, dy = u.y - cy;
            if (rx > 0 && ry > 0 && (dx * ry) * (dx * ry) + (dy * rx) * (dy * rx) <= (rx * ry) * (rx * ry)) return true;
        }
    }
    return false;
}

/* hit_test_aspect() on square pixels. */
static inline bool hit_test(const int16_t *blob, int32_t w, int32_t h, int32_t px, int32_t py)
{
    return hit_test_aspect(blob, w, h, px, py, HIT_ASPECT_ONE);
}

/* Whether u is inside the ring p[0..n) by the even-odd rule (any ring, concave or crossing itself) or within r of its outline.
 * One pass over the edges does both. Units are half pixels of a box under 1000 px, so a cross product is under 2^23, a squared
 * length under 2^23 too, and the distance to an edge's line is compared as |cross| * 16 <= r * floor(16 * length): 32 bits hold
 * it all, and the length is exact to 1/16 of a half pixel. */
static inline bool hit_outline(const hit_pt_t *p, int n, hit_pt_t u, int32_t r)
{
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        int32_t dx = p[i].x - p[j].x, dy = p[i].y - p[j].y, ux = u.x - p[j].x, uy = u.y - p[j].y, cr = dx * uy - dy * ux;
        if ((p[j].y > u.y) != (p[i].y > u.y) && (p[j].y > p[i].y ? cr < 0 : cr > 0)) in = !in;
        if (r <= 0) continue;
        int32_t len2 = dx * dx + dy * dy, t = ux * dx + uy * dy;
        if (t > 0 && t < len2) {
            if ((cr < 0 ? -cr : cr) * 16 <= r * (int32_t) lumim_isqrt((uint32_t) len2 << 8)) return true;
        } else {
            if (t >= len2 && len2) {
                ux = u.x - p[i].x;
                uy = u.y - p[i].y;
            }
            if (ux * ux + uy * uy <= r * r) return true;
        }
    }
    return in;
}
