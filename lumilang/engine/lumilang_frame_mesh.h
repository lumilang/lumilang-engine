/* @req CAP-15 The frame list's fill cut (lumilang_frame_mesh.c): a host port's, under LUMILANG_FRAME_LIST only. */
#ifndef LUMILANG_FRAME_MESH_INCLUDED
#define LUMILANG_FRAME_MESH_INCLUDED

#include <stdbool.h>
#include <stdint.h>

/* A fill cut into triangles (lumilang_frame_mesh.c): `points` x, y pairs, three point numbers a triangle in `corners`. */
typedef struct {
    float *points;
    uint32_t *corners;
    uint32_t point_count, corner_count, point_room, corner_room;
    float box[4];   /* the points' least x, least y, greatest x, greatest y */
} lumilang_frame_mesh_t;
/* Which windings fill: any but zero, or the odd ones. */
enum { FRAME_FILL_NONZERO, FRAME_FILL_EVEN_ODD };
/* `mesh` made anew from contours of `points` (x, y pairs), contour c ending before point `ends[c]`, each closed, filled where
 * `rule` holds; false without memory or past its limits. */
bool lumilang_frame_mesh_cut(lumilang_frame_mesh_t *mesh, const float *points, const uint32_t *ends, uint32_t contours, int rule);
/* Its lists held to what they hold: a mesh kept, not cut again. */
void lumilang_frame_mesh_fitted(lumilang_frame_mesh_t *mesh);
void lumilang_frame_mesh_free(lumilang_frame_mesh_t *mesh);

#endif
