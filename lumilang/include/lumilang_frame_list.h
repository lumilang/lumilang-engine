/* @req CAP-15 A whole frame as one ordered list a graphics chip draws, as a host port reads it; no LVGL in here. Under
 * LUMILANG_FRAME_LIST the engine (lumilang_frame_list.c) keeps every draw of the display's layer instead of rasterising it; what the
 * list cannot hold the CPU draws into its own clear frame and the list keeps its box as a picture piece, in its place in the
 * order. A host draws the list: lumilang/frame_list/opengl/frame_list_opengl.c (OpenGL ES 3.0) or webgl/frame_list_painter.js (WebGL2), from the
 * same shaders (lumilang/frame_list/shaders/). */
#ifndef LUMILANG_FRAME_LIST_INCLUDED
#define LUMILANG_FRAME_LIST_INCLUDED

#include <stdbool.h>
#include <stdint.h>

enum { FRAME_KIND_FLAT, FRAME_KIND_GLOW, FRAME_KIND_BOX, FRAME_KIND_RING, FRAME_KIND_PICTURE, FRAME_KIND_GLYPH, FRAME_KIND_SHADOW, FRAME_KIND_HULL, FRAME_KINDS };
enum { FRAME_FROM_POLYGON, FRAME_FROM_KERNEL, FRAME_FROM_TASK, FRAME_SOURCES };
/* Why the CPU drew a piece: a fill under a rounded clip; a kernel paint with a mark, a ramp round a point; a shadow the list cannot
 * hold (a turned box's, or a hull past the table); another paint the list lacks; another direct write (an arc, a 3D ink); an LVGL task (cpu_tasks says which). */
enum { FRAME_LEFT_MASKED, FRAME_LEFT_MARK, FRAME_LEFT_ROUND_RAMP, FRAME_LEFT_SHADOW, FRAME_LEFT_PAINT, FRAME_LEFT_DIRECT, FRAME_LEFT_TASK, FRAME_LEFT_REASONS };
enum { FRAME_TAKE_POLYGONS = 1, FRAME_TAKE_KERNEL = 2, FRAME_TAKE_TASKS = 4, FRAME_TAKE_TEXT = 8, FRAME_TAKE_ALL = 15 };
enum { FRAME_GLYPH_ATLAS = 1024, FRAME_GRAIN_STEPS = 64 };   /* a box's kind is FRAME_KIND_BOX + grain percent / FRAME_GRAIN_STEPS */
/* A hull shadow's row of the hull table: FRAME_HULL_TEXELS of 4 int32, its count, band's half, reach and opacity, then three texels an edge
 * (normal x, y, offset, middle x; middle y, edge x, y, before; past and three zeros), lumilang_shadow_math.h's shadow_edge_t. */
enum { FRAME_HULL_TEXELS = 64 };

/* The list is one array of records, 4 words a texel, that the vertex shader reads from a texture by gl_VertexID: six vertices
 * a slot, a slot a record's first texel << 1, then 1 for a quad. A host reads no vertex arrays and needs no base instance. */
enum { FRAME_TRIANGLE_TEXELS = 2, FRAME_QUAD_TEXELS = 5, FRAME_TEXTURE_ROW = 1024 };   /* texels, slots and clips a texture row */

/* 32 bytes: a flat triangle, a polygon's or a path's; its last three vertices fall on its third corner and draw nothing. */
typedef struct {
    float corner[3][2];         /* document pixels */
    uint8_t colour[4];          /* red, green, blue, alpha: straight */
    uint32_t clip;              /* its row of the clip table */
} frame_triangle_t;

/* 80 bytes: a box opened into two triangles, corners top left, top right, bottom left twice, top right, bottom right. */
typedef struct {
    float box[4];               /* left, top, right, bottom in document pixels, the box grown as drawn */
    float local[4];             /* local x, y at the left top corner, then at the right bottom: glow: pixels from the box's corner; box and ring:
                                   from its centre; a sealed piece or a glyph: its texel; shadow: 1/8 px from its centre; hull: 1/8 px from the layer's corner */
    float shape[4];             /* glow: width, height, focus (half pixels), glow percent; box, ring: half width, half height, radius, border; picture: 1 when sealed;
                                   shadow: its straight runs, radius and band's half, 1/8 px */
    uint8_t colour[4];          /* red, green, blue, alpha: straight; the near end of a ramp */
    uint8_t far[4];             /* a ramp's far end: the right corners across, the bottom ones down */
    int16_t clip[4];            /* x1 y1 x2 y2, inclusive */
    uint8_t kind, grain, ramp, spare;   /* FRAME_KIND_*; a box's grain percent / FRAME_GRAIN_STEPS rides in the shader's kind; FRAME_QUAD_* */
    uint8_t ink[4];             /* box with a pattern: the mark's red, green, blue; shadow: the box it is not drawn under (lumilang_frame_list.c shadow_item()) */
    uint32_t marks[2];          /* box: its pattern's recipe and its grain's key (lumilang_frame_list.c marked_box(), grain_keyed()); 0 none; shadow: its turn and fall;
                                   hull: its row of the hull table */
} frame_quad_t;
enum { FRAME_QUAD_FLAT, FRAME_QUAD_ACROSS, FRAME_QUAD_DOWN };   /* a ramp's way */

typedef struct {
    uint32_t frames, triangles, quads, items[FRAME_SOURCES], kept_on_cpu[FRAME_SOURCES], fills, glyphs, peak_slots;   /* fills: paths and concave polygons cut into triangles */
    uint64_t area[FRAME_SOURCES];   /* box pixels of the items of the last frame, clipped */
    uint64_t left_area;             /* pixels of the boxes the CPU still drew, last frame */
    uint32_t pieces, pieces_sealed; /* those boxes, and the ones copied aside because a later one overlapped them */
    uint32_t left[FRAME_LEFT_REASONS];   /* the pieces by why the CPU drew them */
    uint32_t overflows;             /* draws lost to a full list, atlas or run table since the start: a frame with one is wrong */
    uint32_t glyphs_dropped;        /* letters the full glyph store dropped last frame: it is emptied, and the frame drawn again unless it began empty */
    uint32_t lost;                  /* draws lost for good since the start: overflows less the letters a later frame drew again */
    uint32_t cpu_tasks[16];         /* LVGL tasks left to the CPU, by type, last frame */
} frame_list_counts_t;

/* One finished frame, valid until the next one ends. Pixel rows are B, G, R, A, straight. */
typedef struct {
    const uint32_t *records;        /* triangles and quads, 4 words a texel */
    uint32_t record_texels;
    const uint32_t *slots;          /* in draw order: each record's first texel << 1, | 1 for a quad */
    const uint32_t *slot_items;     /* each slot's item number */
    uint32_t slot_count;
    const int16_t *clips;           /* the clip table: x1, y1, x2, y2 inclusive, a texel a clip */
    uint32_t clip_count;
    const uint8_t *pixels;          /* the CPU's own frame, NULL when it holds nothing the list reads */
    bool solid;                     /* its alpha byte is not one: every pixel is opaque */
    int width, height;
    const uint8_t *pieces;          /* sealed pieces, `width` across, `piece_rows` rows this frame */
    int piece_rows;
    const uint8_t *glyphs;          /* coverage, FRAME_GLYPH_ATLAS square */
    int glyph_rows;                 /* its rows in use */
    uint32_t glyph_stamp;           /* changes when a glyph joins: a host that drew an older stamp sends the rows again */
    const int32_t *hulls;           /* the hull table, FRAME_HULL_TEXELS x 4 words a row, `hull_rows` rows this frame */
    int hull_rows;
    uint32_t number;
    uint32_t lost;                  /* draws this frame lost that no later frame draws again: a frame with one is wrong */
} frame_list_frame_t;

/* `mode` 0 off, 1 the list is kept and nothing drawn, 2 the list goes to frame_list_present(); `take` a mask of FRAME_TAKE_*.
 * False when the list could not be made: the CPU draws alone. */
bool frame_list_start(int mode, int take);
const frame_list_frame_t *frame_list_last(void);
/* Whether the list takes draws: the CPU's frame then holds only its pieces, so a host copies none of it. */
bool frame_list_keeps(void);
const frame_list_counts_t *frame_list_counts(void);
/* A test's: the glyph store holds only its first `rows` rows (1 to FRAME_GLYPH_ATLAS, the default), so a few letters fill it. */
void frame_list_glyph_rows(int rows);

/* The host's: draws one frame. */
void frame_list_present(const frame_list_frame_t *frame);

/* A window host (lumilang/frame_list/opengl/frame_list_opengl.c on Android): the list drawn straight into a window at the window's own
 * pixels, the frame under `bar` rows at its top; each window its own. Every call on the thread that attached it; NULL when
 * OpenGL ES cannot draw there, and then nothing of the window was touched. */
typedef struct frame_list_window frame_list_window_t;
frame_list_window_t *frame_list_window_attach(void *native, int bar);
void frame_list_window_detach(frame_list_window_t *window);
/* `frame` (NULL: none, the window black) and the words over it, then shown; false when nothing could be drawn. */
bool frame_list_window_show(frame_list_window_t *window, const frame_list_frame_t *frame);
/* What the graphics chip took for a recent frame of `window`, in microseconds (EXT_disjoint_timer_query); -1 without one. */
int frame_list_window_gpu_microseconds(const frame_list_window_t *window);
/* The frame laid over window pixels `place` (left, top, right, bottom), drawn at `scale` pixels a document pixel
 * and scaled to the box, which may reach past the window (a cover) and is cut by it; at the box's own pixels the list is
 * drawn straight into the window; NULL: under the bar, edge to edge, as attached. */
void frame_list_window_place(frame_list_window_t *window, const int place[4], float scale);
/* What a window draws over every frame, each its own picture: the note that says why there is none, and the performance overlay. */
enum { FRAME_WINDOW_NOTE, FRAME_WINDOW_OVERLAY, FRAME_WINDOW_LAYERS };
/* Layer `layer`: premultiplied R, G, B, A rows of `width` x `height` at window pixel `left`, `top`, drawn over every frame; NULL: none. */
void frame_list_window_words(frame_list_window_t *window, int layer, const uint8_t *pixels, int width, int height, int left, int top);

#endif
