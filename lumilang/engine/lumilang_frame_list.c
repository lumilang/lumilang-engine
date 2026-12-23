/* @req CAP-15 The frame list: see lumilang_frame_list.h. A host port's source: lumilang/engine/sources.cmake does not list it, so no firmware compiles it. Hazard: one display, one list; a second display's draws are the CPU's. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "lvgl_private.h"

#include "lumilang_frame_hooks.h"
#include "lumilang_frame_list.h"

enum { LIST_FIRST = 4096, TEXELS_MAX = 1 << 21, SLOTS_MAX = 1 << 20, CLIPS_MAX = 1 << 16, POLYGON_POINTS_MAX = 256, PIECES_MAX = 4096, GLYPH_SLOTS = 4096, PIECE_SCREENS = 64, HULLS_MAX = 1024 };
enum { HULL_WORDS = FRAME_HULL_TEXELS * 4 };
_Static_assert(1 + 3 * FRAME_HULL_EDGES <= FRAME_HULL_TEXELS, "a hull's row holds its fall and three texels an edge");
enum { RAMP_FLAT, RAMP_ACROSS, RAMP_DOWN };   /* lumilang_paint_math.h's first three PAINT_RAMP_*; radial and conic follow, up to FRAME_RAMP_LAST */
enum { MARKS_ROUND_SHIFT = 29 };   /* marks[0]: a round ramp's kind, 1 radial, 2 conic, then bit 31 a middle stop */
_Static_assert(sizeof(frame_triangle_t) == 16 * FRAME_TRIANGLE_TEXELS && offsetof(frame_triangle_t, colour) == 24, "frame_list.vert.glsl reads a triangle's texels at these offsets");
_Static_assert(sizeof(frame_quad_t) == 16 * FRAME_QUAD_TEXELS && offsetof(frame_quad_t, colour) == 48 && offsetof(frame_quad_t, kind) == 64 && offsetof(frame_quad_t, marks) == 72,
               "frame_list.vert.glsl reads a quad's texels at these offsets");
_Static_assert(TEXELS_MAX / FRAME_TEXTURE_ROW <= 2048 && SLOTS_MAX / FRAME_TEXTURE_ROW <= 2048 && CLIPS_MAX / FRAME_TEXTURE_ROW <= 2048,
               "each texture stays within OpenGL ES 3.0's least texture size");
_Static_assert(SLOTS_MAX * 6ull <= 0x7FFFFFFF, "a slot's vertices are counted in a GLint");
enum { MODE_UNSET = -1, MODE_OFF, MODE_LIST, MODE_PRESENT };

typedef struct { lv_area_t box; uint32_t first; bool sealed; } piece_t;   /* first: its quad's first texel */
typedef struct { const lv_font_t *font; uint32_t index; uint16_t x, y, width, height; } glyph_t;   /* font NULL: a free slot */
typedef struct { int x, y, height; } shelf_t;   /* where the next slot of an atlas goes */

static struct {
    int mode, take, building;
    bool fresh, made;   /* fresh: no draw of this frame has been seen yet; made: the lists exist */
    uint32_t *records[2], *slots[2], *slot_items[2];   /* each list's records, 4 words a texel; its slots and their item numbers */
    int16_t (*clips[2])[4];
    uint32_t texel_count[2], slot_count[2], clip_count[2], item;
    uint32_t texel_room[2], slot_room[2], item_room[2], clip_room[2];   /* what each array holds before it grows */
    int32_t *hulls[2];                     /* the hull table of each list, grown a row at a time up to HULLS_MAX */
    uint32_t hull_count[2], hull_capacity[2];
    piece_t *pieces;   /* PIECES_MAX, and glyphs GLYPH_SLOTS: made with the lists, so a context that never keeps one holds neither */
    uint32_t piece_count, pieces_before;   /* pieces_before: last frame's, whose boxes are all the CPU wrote then */
    uint32_t overflows_before, lost_before;   /* counts.overflows when the last frame ended; the draws lost for good till then */
    bool clear_due;                        /* the CPU's frame is cleared whole before the next draw: the list just began */
    const void *cleared;                   /* the CPU frame's buffer that was cleared, and its size: a new one is cleared too */
    size_t cleared_bytes;
    uint8_t *piece_pixels;
    int piece_width, piece_capacity;
    shelf_t piece_shelf, glyph_shelf;
    uint8_t *glyph_pixels;
    glyph_t *glyphs;
    uint32_t glyph_stamp;
    int glyph_room;          /* the store's rows in use, FRAME_GLYPH_ATLAS unless a test holds it smaller */
    bool glyph_foreign;                /* the label being listed holds a glyph the store cannot */
    bool glyphs_fresh, glyphs_stale;   /* fresh: emptied before this frame; stale: a face changed size, emptied after it */
    bool glyphs_short;                 /* the last frame dropped letters no redraw brings back: said once in the log */
    lv_layer_t *layer;   /* the display's, while a draw is on it */
    int reason;          /* why the next direct write is the CPU's: FRAME_LEFT_*, FRAME_LEFT_DIRECT when no hook said */
    frame_list_counts_t counts, frame_counts;
    frame_list_frame_t last;
    lv_display_flush_cb_t flush;
    lv_color_format_t opaque_before;   /* the display's format the list replaced by ARGB8888; UNKNOWN: none */
} s_list = { .mode = MODE_UNSET, .take = FRAME_TAKE_ALL, .reason = FRAME_LEFT_DIRECT, .fresh = true, .glyph_room = FRAME_GLYPH_ATLAS, .glyphs_fresh = true };

static void frame_flushed(lv_display_t *display, const lv_area_t *area, uint8_t *pixels);
static int32_t task_dispatch(lv_draw_unit_t *unit, lv_layer_t *layer);
/* Hazard: LVGL's software unit is shared by every context a host swaps; one that swaps contexts moves only .data and .bss, so its dispatch lives outside them. */
#ifdef __ELF__
static int32_t (*s_software_dispatch)(lv_draw_unit_t *unit, lv_layer_t *layer) __attribute__((section("frame_list_shared")));
#else
static int32_t (*s_software_dispatch)(lv_draw_unit_t *unit, lv_layer_t *layer);
#endif
static void display_hooked(lv_display_t *display);

/* The mode and what is taken; the lists are made the first time a mode keeps one, and without them the CPU draws alone. */
static void mode_set(int mode, int take)
{
    s_list.mode = mode;
    s_list.take = take;
    if (mode == MODE_OFF || s_list.made) return;
    for (int list = 0; list < 2; list++) {
        /* small at first: a context drawing a small screen keeps a small list */
        s_list.texel_room[list] = s_list.slot_room[list] = s_list.item_room[list] = s_list.clip_room[list] = LIST_FIRST;
        s_list.records[list] = malloc(sizeof(uint32_t) * 4 * LIST_FIRST);
        s_list.slots[list] = malloc(sizeof(uint32_t) * LIST_FIRST);
        s_list.slot_items[list] = malloc(sizeof(uint32_t) * LIST_FIRST);
        s_list.clips[list] = malloc(sizeof *s_list.clips[list] * LIST_FIRST);
        s_list.made = (list == 0 || s_list.made) && s_list.records[list] && s_list.slots[list] && s_list.slot_items[list] && s_list.clips[list];
    }
    s_list.glyph_pixels = calloc(FRAME_GLYPH_ATLAS, FRAME_GLYPH_ATLAS);
    s_list.pieces = calloc(PIECES_MAX, sizeof *s_list.pieces);
    s_list.glyphs = calloc(GLYPH_SLOTS, sizeof *s_list.glyphs);
    s_list.made = s_list.made && s_list.glyph_pixels && s_list.pieces && s_list.glyphs;
    if (s_list.made) return;
    printf("frame list: no memory for the list, the CPU draws alone\n");
    s_list.mode = MODE_OFF;
    for (int list = 0; list < 2; list++) {
        free(s_list.records[list]), free(s_list.slots[list]), free(s_list.slot_items[list]), free(s_list.clips[list]), free(s_list.hulls[list]);
        s_list.records[list] = s_list.slots[list] = s_list.slot_items[list] = NULL, s_list.clips[list] = NULL, s_list.hulls[list] = NULL;
    }
    free(s_list.glyph_pixels), free(s_list.pieces), free(s_list.glyphs);
    memset(s_list.hull_capacity, 0, sizeof s_list.hull_capacity);
    s_list.glyph_pixels = NULL, s_list.pieces = NULL, s_list.glyphs = NULL;
}

/* A flush ends a list, so the display must draw each frame whole; a band's flush would end it early. */
static bool frame_whole(const lv_display_t *display)
{
    if (display->render_mode == LV_DISPLAY_RENDER_MODE_FULL) return true;
    printf("frame list: the display is not in FULL render mode, the CPU draws alone\n");
    return false;
}

/* Hazard: invalidates the display, so never from inside a draw. */
bool frame_list_start(int mode, int take)
{
    const bool kept = s_list.mode > MODE_OFF;
    const int asked = mode;
    const lv_display_t *shown = lv_display_get_default();
    if (mode != MODE_OFF && shown && !frame_whole(shown)) mode = MODE_OFF, take = 0;
    mode_set(mode, take);
    lv_display_t *display = lv_display_get_default();
    if (!display || (s_list.mode == MODE_OFF && !kept)) return s_list.mode == asked;
    const lv_area_t whole = { 0, 0, lv_display_get_horizontal_resolution(display) - 1, lv_display_get_vertical_resolution(display) - 1 };
    if (s_list.mode == MODE_OFF) {   /* the CPU's frame holds only the pieces: it is drawn whole again, opaque as before */
        if (s_list.opaque_before) lv_display_set_color_format(display, s_list.opaque_before);
        s_list.opaque_before = LV_COLOR_FORMAT_UNKNOWN;
        lv_inv_area(display, &whole);
        return asked == MODE_OFF;
    }
    if (display->flush_cb != frame_flushed) display_hooked(display);
    const lv_color_format_t format = lv_display_get_color_format(display);
    if (take && format != LV_COLOR_FORMAT_ARGB8888 && lv_color_format_get_size(format) == 4) {   /* a piece keeps its alpha */
        s_list.opaque_before = format;   /* the CPU alone fills an opaque frame faster: it gets it back with the list off */
        lv_display_set_color_format(display, LV_COLOR_FORMAT_ARGB8888);
    }
    s_list.clear_due = true;   /* the frame drawn before the list began is still in the buffer */
    lv_inv_area(display, &whole);
    return true;
}

/* A native host names the mode in the environment (FRAME_LIST=list|gl, FRAME_LIST_TAKE=mask); a wasm host calls frame_list_start(). */
static void mode_from_environment(void)
{
    const char *mode = getenv("FRAME_LIST"), *take = getenv("FRAME_LIST_TAKE");
    int named = !mode ? MODE_OFF : !strcmp(mode, "gl") ? MODE_PRESENT : !strcmp(mode, "list") ? MODE_LIST : MODE_OFF;
    mode_set(named, take ? atoi(take) : FRAME_TAKE_ALL);
}

/* Once per display: every frame's end and every LVGL task pass through the list from here on. */
static void display_hooked(lv_display_t *display)
{
    lv_draw_unit_t *software = LV_GLOBAL_DEFAULT()->draw_info.unit_head;
    s_list.clear_due = true;
    s_list.flush = display->flush_cb;
    lv_display_set_flush_cb(display, frame_flushed);
    if (!software || software->next || software->dispatch_cb == task_dispatch) return;   /* more than one unit, or hooked by another context */
    s_software_dispatch = software->dispatch_cb;
    software->dispatch_cb = task_dispatch;
}

/* Before a frame's first draw the CPU's frame is clear: whole when the list begins or the buffer is new, else where last
 * frame's pieces lay. The ground that used to cover the last frame is the list's now, and a piece's alpha would add up. */
static void frame_cleared(lv_layer_t *layer)
{
    const lv_draw_buf_t *frame = layer->draw_buf;
    const lv_area_t *held = &layer->buf_area;
    const size_t bytes = (size_t) frame->header.stride * frame->header.h;
    if (s_list.clear_due || frame->data != s_list.cleared || bytes != s_list.cleared_bytes) {
        memset(frame->data, 0, bytes);
        s_list.clear_due = false;
        s_list.cleared = frame->data;
        s_list.cleared_bytes = bytes;
        s_list.pieces_before = 0;
    }
    for (uint32_t piece = 0; piece < s_list.pieces_before; piece++) {
        lv_area_t box;
        if (!lv_area_intersect(&box, &s_list.pieces[piece].box, held)) continue;
        for (int32_t row = box.y1; row <= box.y2; row++)
            memset(frame->data + (size_t) (row - held->y1) * frame->header.stride + (size_t) (box.x1 - held->x1) * 4, 0, (size_t) lv_area_get_width(&box) * 4);
    }
    s_list.pieces_before = 0;
}

static bool list_on(lv_layer_t *layer)
{
    if (s_list.mode == MODE_UNSET) mode_from_environment();
    if (s_list.mode == MODE_OFF) return false;
    lv_display_t *display = lv_display_get_default();
    /* an opacity group's or a cache's layer is the CPU's: lumilang_cache.inc's heads the display's list while it fills, over its own buffer */
    if (!display || layer->parent || layer != display->layer_head || layer->draw_buf != display->buf_act) return false;
    const bool hooked = display->flush_cb == frame_flushed;   /* not a new display, or one whose flush its host changed */
    if (!hooked && !frame_whole(display)) { s_list.mode = MODE_OFF; return false; }
    if (!hooked) display_hooked(display);
    s_list.layer = layer;
    if (s_list.fresh && s_list.take && layer->color_format == LV_COLOR_FORMAT_ARGB8888 && layer->draw_buf) frame_cleared(layer);
    s_list.fresh = false;
    return true;
}

bool lumilang_frame_cleared(lv_layer_t *layer)
{
    return list_on(layer) && s_list.take && layer->color_format == LV_COLOR_FORMAT_ARGB8888 && layer->draw_buf;   /* list_on() cleared it */
}

/* Where the building list stands: what a draw that turns out not to be listed is cut back to. */
typedef struct { uint32_t texels, slots, clips; } list_mark_t;

static list_mark_t list_mark(void)
{
    const int built = s_list.building;
    return (list_mark_t) { s_list.texel_count[built], s_list.slot_count[built], s_list.clip_count[built] };
}

static void list_cut(list_mark_t mark)
{
    const int built = s_list.building;
    s_list.texel_count[built] = mark.texels, s_list.slot_count[built] = mark.slots, s_list.clip_count[built] = mark.clips;
}

/* `array` holding at least `need` elements of `size`, moved if it grew; NULL, the array kept, when the heap has no room. */
static void *grown(void *array, uint32_t *room, uint32_t need, size_t size)
{
    if (need <= *room) return array;
    uint32_t wanted = *room;
    while (wanted < need) wanted *= 2;
    void *moved = realloc(array, size * wanted);
    if (!moved) { s_list.counts.overflows++; return NULL; }
    *room = wanted;
    return moved;
}

/* Hazard: a growth moves the list, so a pointer into it holds only until the next records_for() or clip_row(). */
static bool records_room(uint32_t texels, uint32_t slots)
{
    const int built = s_list.building;
    uint32_t *records = grown(s_list.records[built], &s_list.texel_room[built], texels, 4 * sizeof(uint32_t));
    if (records) s_list.records[built] = records;
    uint32_t *slot_texels = records ? grown(s_list.slots[built], &s_list.slot_room[built], slots, sizeof(uint32_t)) : NULL;
    if (slot_texels) s_list.slots[built] = slot_texels;
    uint32_t *items = slot_texels ? grown(s_list.slot_items[built], &s_list.item_room[built], slots, sizeof(uint32_t)) : NULL;
    if (items) s_list.slot_items[built] = items;
    return items;
}

/* `count` records of `texels` each, a slot each, after the list's last. NULL, the list untouched, when it is full. */
static inline __attribute__((always_inline)) uint32_t *records_for(uint32_t count, uint32_t texels, bool quad)
{
    const int built = s_list.building;
    const uint32_t texel = s_list.texel_count[built], slot = s_list.slot_count[built];
    if (texel + count * texels > TEXELS_MAX || slot + count > SLOTS_MAX) { s_list.counts.overflows++; return NULL; }
    if (!records_room(texel + count * texels, slot + count)) return NULL;
    for (uint32_t record = 0; record < count; record++) {
        s_list.slots[built][slot + record] = (texel + record * texels) << 1 | quad;
        s_list.slot_items[built][slot + record] = s_list.item;
    }
    s_list.texel_count[built] = texel + count * texels, s_list.slot_count[built] = slot + count;
    return s_list.records[built] + 4 * (size_t) texel;
}

/* `clip`'s row of the clip table: the last row when it is the same clip, as one item's and its neighbours' mostly are. */
static bool clip_row(const lv_area_t *clip, uint32_t *row)
{
    const int built = s_list.building;
    const uint32_t rows = s_list.clip_count[built];
    const int16_t want[4] = { (int16_t) clip->x1, (int16_t) clip->y1, (int16_t) clip->x2, (int16_t) clip->y2 };
    if (rows && !memcmp(s_list.clips[built][rows - 1], want, sizeof want)) { *row = rows - 1; return true; }
    if (rows == CLIPS_MAX) { s_list.counts.overflows++; return false; }
    int16_t (*clips)[4] = grown(s_list.clips[built], &s_list.clip_room[built], rows + 1, sizeof *clips);
    if (!clips) return false;
    s_list.clips[built] = clips;
    memcpy(s_list.clips[built][rows], want, sizeof want);
    s_list.clip_count[built] = rows + 1;
    *row = rows;
    return true;
}

static frame_triangle_t *triangles_for(uint32_t count) { return (frame_triangle_t *) records_for(count, FRAME_TRIANGLE_TEXELS, false); }

static void clip_of(const lv_area_t *clip, int16_t out[4])
{
    out[0] = (int16_t) clip->x1, out[1] = (int16_t) clip->y1, out[2] = (int16_t) clip->x2, out[3] = (int16_t) clip->y2;
}

static frame_quad_t *quad_at(uint32_t texel) { return (frame_quad_t *) (s_list.records[s_list.building] + 4 * (size_t) texel); }

static void colour_of(uint32_t colour, uint8_t opacity, uint8_t out[4])
{
    out[0] = (uint8_t) (colour >> 16), out[1] = (uint8_t) (colour >> 8), out[2] = (uint8_t) colour, out[3] = opacity;
}

static void counted(int source, const lv_area_t *box, const lv_area_t *clip)
{
    lv_area_t seen;
    s_list.frame_counts.items[source]++;
    if (lv_area_intersect(&seen, box, clip)) s_list.frame_counts.area[source] += lv_area_get_size(&seen);
    s_list.item++;
}

/* A quad over `box` grown by `grow` pixels, `far` the colour of its far side along `ramp` (FRAME_QUAD_*); `origin` is where local 0, 0 lies, `unit` local units a pixel. */
static frame_quad_t *quad_put(const lv_area_t *box, float grow, const lv_area_t *clip, int kind, const float shape[4], const uint8_t colour[4], const uint8_t far[4], int ramp,
                              const float origin[2], float unit)
{
    frame_quad_t *made = (frame_quad_t *) records_for(1, FRAME_QUAD_TEXELS, true);
    if (!made) return NULL;
    const float left = (float) box->x1 - grow, top = (float) box->y1 - grow, right = (float) box->x2 + 1 + grow, bottom = (float) box->y2 + 1 + grow;
    *made = (frame_quad_t) { .box = { left, top, right, bottom }, .local = { (left - origin[0]) * unit, (top - origin[1]) * unit, (right - origin[0]) * unit, (bottom - origin[1]) * unit },
                             .kind = (uint8_t) kind, .ramp = (uint8_t) ramp };
    memcpy(made->shape, shape, sizeof made->shape);
    memcpy(made->colour, colour, 4);
    memcpy(made->far, far, 4);
    clip_of(clip, made->clip);
    return made;
}

static frame_quad_t *quad_of_one(const lv_area_t *box, float grow, const lv_area_t *clip, int kind, const float shape[4], const uint8_t colour[4], const float origin[2])
{
    return quad_put(box, grow, clip, kind, shape, colour, colour, FRAME_QUAD_FLAT, origin, 1.0f);
}

/* ---- polygons and paths ---- */

/* `count` points as a fan from the first, a triangle each corner past the second. */
static bool fan(const float *points, int count, const uint8_t colour[4], const lv_area_t *clip)
{
    uint32_t row;
    frame_triangle_t *out = clip_row(clip, &row) ? triangles_for((uint32_t) (count - 2)) : NULL;
    if (!out) return false;
    for (int point = 1; point + 1 < count; point++, out++) {
        *out = (frame_triangle_t) { { { points[0], points[1] }, { points[2 * point], points[2 * point + 1] }, { points[2 * point + 2], points[2 * point + 3] } }, { 0 }, row };
        memcpy(out->colour, colour, 4);
    }
    return true;
}

/* Whether the polygon is convex and simple: every corner turns one way and its x turns back at most twice (a star's points
 * all turn one way too); then its fan alone is the fill, each pixel once. */
static bool convex_of(const float *points, int count)
{
    int positive = 0, negative = 0, reversals = 0;
    float last_step = 0;
    for (int point = 0; point < count; point++) {
        const float *here = points + 2 * point, *next = points + 2 * ((point + 1) % count), *after = points + 2 * ((point + 2) % count);
        const float turn = (next[0] - here[0]) * (after[1] - here[1]) - (next[1] - here[1]) * (after[0] - here[0]), step = next[0] - here[0];
        positive += turn > 0, negative += turn < 0;
        if (step != 0) reversals += (step > 0) != (last_step > 0) && last_step != 0, last_step = step;
    }
    return (!positive || !negative) && reversals <= 2;
}

/* The fill lumilang_frame_fill_begin() took: its colour and clip, for lumilang_frame_fill(). */
static struct {
    uint8_t colour[4];
    lv_area_t clip, box;
} s_fill;

bool lumilang_frame_fill_begin(lv_layer_t *layer, const lv_area_t *box, uint32_t colour, uint8_t opacity)
{
    lv_area_t seen;
    if (!list_on(layer) || !(s_list.take & FRAME_TAKE_POLYGONS) || !lv_area_intersect(&seen, box, &layer->_clip_area)) return false;   /* out of the clip the CPU draws nothing either */
    s_fill.box = *box;
    colour_of(colour, opacity, s_fill.colour);
    s_fill.clip = layer->_clip_area;
    return true;
}

static bool fill_past_box(const lumilang_frame_mesh_t *mesh, const float map[6])
{
    float low[2] = { INFINITY, INFINITY }, high[2] = { -INFINITY, -INFINITY };
    for (int corner = 0; corner < 4; corner++) {
        const float x = mesh->box[corner & 1 ? 2 : 0], y = mesh->box[corner & 2 ? 3 : 1];
        for (int axis = 0; axis < 2; axis++) {
            const float placed = map[3 * axis] * x + map[3 * axis + 1] * y + map[3 * axis + 2];
            low[axis] = LV_MIN(low[axis], placed), high[axis] = LV_MAX(high[axis], placed);
        }
    }
    return low[0] < (float) s_fill.box.x1 || low[1] < (float) s_fill.box.y1 || high[0] > (float) s_fill.box.x2 + 1 || high[1] > (float) s_fill.box.y2 + 1;
}

bool lumilang_frame_fill(const lumilang_frame_mesh_t *mesh, const float map[6])
{
    uint32_t row;
    lv_area_t cut = s_fill.clip;
    if (fill_past_box(mesh, map) && !lv_area_intersect(&cut, &s_fill.box, &s_fill.clip)) return true;   /* a path's points may pass its view: the CPU cuts it to its box */
    frame_triangle_t *out = clip_row(&cut, &row) ? triangles_for(mesh->corner_count / 3) : NULL;
    if (!out) return false;
    for (uint32_t corner = 0; corner + 2 < mesh->corner_count; corner += 3, out++) {
        *out = (frame_triangle_t) { .clip = row };
        memcpy(out->colour, s_fill.colour, 4);
        for (int at = 0; at < 3; at++) {
            const float *point = mesh->points + 2 * mesh->corners[corner + at];
            out->corner[at][0] = map[0] * point[0] + map[1] * point[1] + map[2], out->corner[at][1] = map[3] * point[0] + map[4] * point[1] + map[5];
        }
    }
    s_list.frame_counts.fills++;
    counted(FRAME_FROM_POLYGON, &s_fill.box, &s_fill.clip);
    return true;
}

bool lumilang_frame_polygon(lv_layer_t *layer, const int32_t *points, int count, uint32_t colour, uint8_t opacity, bool masked)
{
    static lumilang_frame_mesh_t cut;   /* a concave polygon's, cut again each frame: its points may move */
    static const float same[6] = { 1, 0, 0, 0, 1, 0 };
    if (!list_on(layer) || !(s_list.take & FRAME_TAKE_POLYGONS)) return false;
    if (masked || count > POLYGON_POINTS_MAX) {   /* under a rounded clip: the CPU's; lumilang_frame_left() lists its box */
        s_list.reason = FRAME_LEFT_MASKED;
        s_list.frame_counts.kept_on_cpu[FRAME_FROM_POLYGON]++;
        return false;
    }
    float at[2 * POLYGON_POINTS_MAX];
    int32_t low_x = points[0], high_x = points[0], low_y = points[1], high_y = points[1];
    for (int point = 0; point < count; point++) {
        at[2 * point] = (float) points[2 * point] / 256.0f, at[2 * point + 1] = (float) points[2 * point + 1] / 256.0f;
        low_x = LV_MIN(low_x, points[2 * point]), high_x = LV_MAX(high_x, points[2 * point]);
        low_y = LV_MIN(low_y, points[2 * point + 1]), high_y = LV_MAX(high_y, points[2 * point + 1]);
    }
    const lv_area_t box = { low_x >> 8, low_y >> 8, (high_x + 255) >> 8, (high_y + 255) >> 8 };
    if (!lumilang_frame_fill_begin(layer, &box, colour, opacity)) return true;   /* none of it shows */
    const uint32_t ends[1] = { (uint32_t) count };
    if (convex_of(at, count)) {
        if (!fan(at, count, s_fill.colour, &s_fill.clip)) {
            s_list.frame_counts.kept_on_cpu[FRAME_FROM_POLYGON]++;
            return false;
        }
        counted(FRAME_FROM_POLYGON, &box, &layer->_clip_area);
        return true;
    }
    /* any winding fills, as the CPU's coverage (rast_opa()) folds its sum */
    if (!lumilang_frame_mesh_cut(&cut, at, ends, 1, FRAME_FILL_NONZERO) || !lumilang_frame_fill(&cut, same)) {
        s_list.frame_counts.kept_on_cpu[FRAME_FROM_POLYGON]++;
        return false;
    }
    return true;
}

/* ---- boxes, ramps and lights ---- */

static float radius_in(const lv_area_t *box, int32_t radius)
{
    int32_t shorter = LV_MIN(lv_area_get_width(box), lv_area_get_height(box));
    return (float) LV_MIN(radius, shorter / 2);
}

/* A box of one colour or of a ramp along `direction`, rounded, or its ring `border` wide. */
static frame_quad_t *box_item(const lv_area_t *box, const lv_area_t *clip, int32_t radius, int32_t border, int direction, uint32_t from, uint32_t to, uint8_t opacity, uint8_t grain)
{
    /* a square ramp is its quad alone (radius -1): an edge of the shader's own would halve where two ramps meet, a hairline at any scale but 1 */
    const float shape[4] = { (float) lv_area_get_width(box) / 2, (float) lv_area_get_height(box) / 2, direction != RAMP_FLAT && !radius ? -1.0f : radius_in(box, radius), (float) border };
    const float centre[2] = { ((float) box->x1 + (float) box->x2 + 1) / 2, ((float) box->y1 + (float) box->y2 + 1) / 2 };
    uint8_t near[4], far[4];
    colour_of(from, opacity, near);
    colour_of(direction == RAMP_FLAT ? from : to, opacity, far);
    _Static_assert((int) RAMP_ACROSS == (int) FRAME_QUAD_ACROSS && (int) RAMP_DOWN == (int) FRAME_QUAD_DOWN, "a quad's ramp is the paint's");
    /* a ramp's colours are the box's own ends, so its quad is the box: a rounded ramp's straight edges are cut at whole pixels */
    frame_quad_t *made = quad_put(box, direction == RAMP_FLAT ? 1.0f : 0.0f, clip, border ? FRAME_KIND_RING : FRAME_KIND_BOX, shape, near, far, direction, centre, 1.0f);
    if (made) made->grain = (uint8_t) LV_MIN(grain, 31);   /* the shader's kind gains grain / FRAME_GRAIN_STEPS */
    return made;
}

/* A light: the ellipse in `ramp`, one colour. */
static bool glow_item(const lumilang_frame_paint_t *paint, const lv_area_t *ramp, const lv_area_t *clip, int32_t radius)
{
    if (radius || paint->ramp != RAMP_FLAT) return false;
    const int32_t height = lv_area_get_height(ramp);
    const float shape[4] = { (float) lv_area_get_width(ramp), (float) height, (float) ((2 * height * (paint->glow_at ? paint->glow_at : 50) + 50) / 100), (float) paint->glow };
    const float corner[2] = { (float) ramp->x1, (float) ramp->y1 };
    uint8_t colour[4];
    colour_of(paint->stop[0], paint->opacity, colour);
    return quad_of_one(ramp, 0.0f, clip, FRAME_KIND_GLOW, shape, colour, corner) != NULL;
}

/* A ramp of three stops: near to middle, middle to far, two boxes that meet at the middle stop's place. */
static bool ramp_of_three(const lumilang_frame_paint_t *paint, const lv_area_t *ramp, const lv_area_t *clip, int32_t radius)
{
    lv_area_t first = *ramp, second = *ramp;
    const bool across = paint->ramp == RAMP_ACROSS;
    const int32_t along = across ? lv_area_get_width(ramp) : lv_area_get_height(ramp), place = along * (paint->via_at ? paint->via_at : 50) / 100;
    if (radius || place <= 0 || place >= along) return false;
    if (across) first.x2 = ramp->x1 + place - 1, second.x1 = ramp->x1 + place;
    else first.y2 = ramp->y1 + place - 1, second.y1 = ramp->y1 + place;
    return box_item(&first, clip, 0, 0, paint->ramp, paint->stop[0], paint->stop[1], paint->opacity, paint->grain)
           && box_item(&second, clip, 0, 0, paint->ramp, paint->stop[1], paint->stop[2], paint->opacity, paint->grain) != NULL;
}

/* A box whose pattern the shader draws over its one colour or two-stop ramp: its quad carries the mark's recipe and ink. */
static bool marked_box(const lumilang_frame_paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, const lv_area_t *clip, int32_t radius)
{
    if (paint->mark > FRAME_MARK_LAST || paint->glow || (paint->stops > 2 && paint->ramp != RAMP_FLAT) || (radius && !lv_area_is_equal(box, ramp))) return false;
    frame_quad_t *made = box_item(ramp, clip, radius, 0, paint->ramp, paint->stop[0], paint->stop[2], paint->opacity, paint->grain);
    if (!made) return false;
    made->ink[0] = (uint8_t) (paint->ink >> 16), made->ink[1] = (uint8_t) (paint->ink >> 8), made->ink[2] = (uint8_t) paint->ink, made->ink[3] = 255;
    made->marks[0] = (uint32_t) paint->mark | (uint32_t) paint->angle_step << 3 | (uint32_t) paint->seed << 5 | (uint32_t) paint->level << 13 | (uint32_t) paint->pitch << 20;
    made->marks[1] = (uint32_t) paint->jitter | (uint32_t) paint->alpha << 7 | (uint32_t) paint->count << 14 | (uint32_t) paint->blur << 22;
    return true;
}

/* A radial or conic ramp: a box of the near stop whose quad carries the far stop (ink) and the middle one with its place (marks[1]);
 * the shader takes its parameter by lumilang_paint_math.h's integer root and turn. */
static bool round_ramp(const lumilang_frame_paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, const lv_area_t *clip, int32_t radius)
{
    if (paint->mark || paint->glow || (radius && !lv_area_is_equal(box, ramp))) return false;
    frame_quad_t *made = box_item(ramp, clip, radius, 0, RAMP_FLAT, paint->stop[0], paint->stop[0], paint->opacity, paint->grain);
    if (!made) return false;
    const uint32_t middle = paint->stops > 2 ? 1u : 0u;
    made->ink[0] = (uint8_t) (paint->stop[2] >> 16), made->ink[1] = (uint8_t) (paint->stop[2] >> 8), made->ink[2] = (uint8_t) paint->stop[2], made->ink[3] = 255;
    made->marks[0] = (uint32_t) (paint->ramp - RAMP_DOWN) << MARKS_ROUND_SHIFT | middle << 31;
    made->marks[1] = (paint->stop[1] & 0xFFFFFFu) | (uint32_t) (paint->via_at ? paint->via_at : 50) << 24;
    return true;
}

/* Whether the list holds this paint: flat, a ramp along, down, round a point or round its centre, with or without grain; a pattern
 * on a flat or straight ramp; no two inks, and no grain on a light. A blur softens a pattern's marks alone. */
static bool paint_listed(const lumilang_frame_paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, const lv_area_t *clip, int32_t radius)
{
    if (!(s_list.take & FRAME_TAKE_KERNEL) || (paint->flags & FRAME_PAINT_INKS) || paint->ramp > FRAME_RAMP_LAST || paint->stops > 3) return false;
    if (paint->ramp > RAMP_DOWN) return round_ramp(paint, box, ramp, clip, radius);
    if (paint->mark) return marked_box(paint, box, ramp, clip, radius);
    if (paint->glow) return !paint->grain && glow_item(paint, ramp, clip, radius);
    if (paint->stops == 3 && paint->ramp != RAMP_FLAT) return ramp_of_three(paint, ramp, clip, radius);
    return (!radius || lv_area_is_equal(box, ramp)) && box_item(ramp, clip, radius, 0, paint->ramp, paint->stop[0], paint->stop[2], paint->opacity, paint->grain) != NULL;
}

/* A grain's key on the boxes of one paint from `first`: its seed, its plane's size (paint_grain_size()) and, on a box that holds no pattern,
 * where the box lies in the paint's box, so the shader reads the CPU's grain level at every pixel. */
static void grain_keyed(const lumilang_frame_paint_t *paint, const lv_area_t *ramp, uint32_t first)
{
    uint32_t bits = 9;
    while (bits < 11 && (1 << bits) < lv_area_get_width(ramp)) bits++;
    for (uint32_t slot = first; slot < s_list.slot_count[s_list.building]; slot++) {   /* a paint's records are its boxes */
        frame_quad_t *made = quad_at(s_list.slots[s_list.building][slot] >> 1);
        if (!(made->marks[0] & (7u | 3u << MARKS_ROUND_SHIFT))) {   /* a pattern's or a round ramp's box is the paint's box whole */
            const int32_t left = (int32_t) lroundf(made->box[0] - made->local[0] - made->shape[0]) - ramp->x1, top = (int32_t) lroundf(made->box[1] - made->local[1] - made->shape[1]) - ramp->y1;
            made->marks[1] = (uint32_t) left | (uint32_t) top << 12;
        }
        made->marks[0] |= (uint32_t) paint->seed << 5 | (bits - 9) << 27;
    }
}

bool lumilang_frame_paint(lv_layer_t *layer, const lumilang_frame_paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, int32_t radius)
{
    if (!list_on(layer)) return false;
    lv_area_t clip;
    if (!lv_area_intersect(&clip, box, &layer->_clip_area)) return true;
    const list_mark_t mark = list_mark();
    if (paint_listed(paint, box, ramp, &clip, radius)) {
        if (paint->grain) grain_keyed(paint, ramp, mark.slots);
        counted(FRAME_FROM_KERNEL, box, &layer->_clip_area);
        return true;
    }
    list_cut(mark);   /* half a ramp is none */
    s_list.reason = paint->ramp > RAMP_DOWN ? FRAME_LEFT_ROUND_RAMP : paint->mark ? FRAME_LEFT_MARK : FRAME_LEFT_PAINT;
    s_list.frame_counts.kept_on_cpu[FRAME_FROM_KERNEL]++;
    return false;
}

/* ---- shadows ---- */

/* A shadow's quad: its numbers ride in the quad (lumilang_frame_list.h); `knock` must be the box whose rounded rectangle the shadow is,
 * moved by whole pixels, as shadow_draw_box() makes it, for the shader to find it from the offset alone. */
static bool shadow_item(const lv_area_t *area, const lv_area_t *clip, const lumilang_frame_shadow_t *shadow, const lv_area_t *knock, uint32_t colour)
{
    enum { UNIT = 8, TURN_ONE = 16384, BIAS = 32768 };   /* lumilang_shadow_math.h's SHADOW_UNIT and SHADOW_TURN_ONE; a signed half word rides biased */
    int32_t offset_x = 0, offset_y = 0;
    if (knock) {
        offset_x = shadow->centre_x - (knock->x1 + knock->x2 + 1) * (UNIT / 2), offset_y = shadow->centre_y - (knock->y1 + knock->y2 + 1) * (UNIT / 2);
        const bool held = shadow->cosine == TURN_ONE && !shadow->sine && !(shadow->radius % UNIT) && !(offset_x % UNIT) && !(offset_y % UNIT)
                          && LV_ABS(offset_x) <= 127 * UNIT && LV_ABS(offset_y) <= 127 * UNIT
                          && lv_area_get_width(knock) * (UNIT / 2) == shadow->straight_x + shadow->radius && lv_area_get_height(knock) * (UNIT / 2) == shadow->straight_y + shadow->radius;
        if (!held) return false;
    }
    const float shape[4] = { (float) shadow->straight_x, (float) shadow->straight_y, (float) shadow->radius, (float) shadow->half };
    const float centre[2] = { (float) shadow->centre_x / UNIT, (float) shadow->centre_y / UNIT };
    uint8_t opaque[4];
    colour_of(colour, 255, opaque);
    frame_quad_t *made = quad_put(area, 0.0f, clip, FRAME_KIND_SHADOW, shape, opaque, opaque, FRAME_QUAD_FLAT, centre, UNIT);
    if (!made) return false;
    made->ink[0] = (uint8_t) (int8_t) (offset_x / UNIT), made->ink[1] = (uint8_t) (int8_t) (offset_y / UNIT), made->ink[2] = knock ? 255 : 0, made->ink[3] = 0;
    made->marks[0] = (uint32_t) (shadow->cosine + BIAS) | (uint32_t) (shadow->sine + BIAS) << 16;
    made->marks[1] = (uint32_t) (shadow->reach + BIAS) | (uint32_t) shadow->opacity << 16;
    return true;
}

bool lumilang_frame_shadow(lv_layer_t *layer, const lv_area_t *area, const lumilang_frame_shadow_t *shadow, const lv_area_t *knock, uint32_t colour)
{
    if (!list_on(layer)) return false;
    lv_area_t clip;
    if (!lv_area_intersect(&clip, area, &layer->_clip_area)) return true;   /* rast_target() draws nothing there either */
    if ((s_list.take & FRAME_TAKE_KERNEL) && shadow && shadow_item(area, &clip, shadow, knock, colour)) {
        counted(FRAME_FROM_KERNEL, area, &layer->_clip_area);
        return true;
    }
    s_list.reason = FRAME_LEFT_SHADOW;
    s_list.frame_counts.kept_on_cpu[FRAME_FROM_KERNEL]++;
    return false;
}

/* A hull's row of the building list's table, grown when full; NULL past HULLS_MAX or without memory. */
static int32_t *hull_row(void)
{
    const int built = s_list.building;
    if (s_list.hull_count[built] == s_list.hull_capacity[built]) {
        const uint32_t rows = s_list.hull_capacity[built] ? 2 * s_list.hull_capacity[built] : 16;
        int32_t *grown = rows > HULLS_MAX ? NULL : realloc(s_list.hulls[built], (size_t) rows * HULL_WORDS * sizeof(int32_t));
        if (!grown) return NULL;
        s_list.hulls[built] = grown;
        s_list.hull_capacity[built] = rows;
    }
    return s_list.hulls[built] + (size_t) s_list.hull_count[built] * HULL_WORDS;
}

/* A hull shadow's quad over `area`: the shader reads its edges from the table row the marks name, in 1/8 px of the layer. */
bool lumilang_frame_hull(lv_layer_t *layer, const lv_area_t *area, const lumilang_frame_hull_t *hull, uint32_t colour)
{
    static const float none[4] = { 0 }, origin[2] = { 0 };
    enum { UNIT = 8 };   /* lumilang_shadow_math.h's SHADOW_UNIT */
    if (!list_on(layer)) return false;
    lv_area_t clip;
    if (!lv_area_intersect(&clip, area, &layer->_clip_area)) return true;
    int32_t *row = (s_list.take & FRAME_TAKE_KERNEL) && hull->count >= 3 && hull->count <= FRAME_HULL_EDGES ? hull_row() : NULL;
    uint8_t opaque[4];
    colour_of(colour, 255, opaque);
    frame_quad_t *made = row ? quad_put(area, 0.0f, &clip, FRAME_KIND_HULL, none, opaque, opaque, FRAME_QUAD_FLAT, origin, UNIT) : NULL;
    if (!made) {
        s_list.reason = FRAME_LEFT_SHADOW;
        s_list.frame_counts.kept_on_cpu[FRAME_FROM_KERNEL]++;
        return false;
    }
    memset(row, 0, HULL_WORDS * sizeof(int32_t));
    row[0] = hull->count, row[1] = hull->half, row[2] = hull->reach, row[3] = hull->opacity;
    for (int32_t at = 0; at < hull->count; at++) {
        memcpy(row + 4 * (1 + 3 * at), hull->edge[at], FRAME_HULL_EDGE_WORDS * sizeof(int32_t));   /* three texels, the last padded */
    }
    made->marks[0] = s_list.hull_count[s_list.building];
    s_list.hull_count[s_list.building]++;
    counted(FRAME_FROM_KERNEL, area, &layer->_clip_area);
    return true;
}

/* ---- what the CPU still draws ---- */

/* Room for `width` x `height` on an atlas `across` wide and `down` high, shelf by shelf; false when it is full. */
static bool shelf_room(shelf_t *shelf, int width, int height, int across, int down, int *x, int *y)
{
    if (shelf->x + width > across) shelf->x = 0, shelf->y += shelf->height, shelf->height = 0;
    if (width > across || shelf->y + height > down) return false;
    *x = shelf->x, *y = shelf->y;
    shelf->x += width;
    shelf->height = LV_MAX(shelf->height, height);
    return true;
}

/* A piece a later one is about to draw over: its pixels are copied aside and cleared, and its quad reads the copy. */
static void piece_sealed(piece_t *piece)
{
    const lv_draw_buf_t *frame = s_list.layer->draw_buf;
    const lv_area_t *held = &s_list.layer->buf_area;
    const int width = lv_area_get_width(&piece->box), height = lv_area_get_height(&piece->box);
    int x, y;
    s_list.piece_width = lv_area_get_width(held);
    while (!shelf_room(&s_list.piece_shelf, width, height, s_list.piece_width, s_list.piece_capacity, &x, &y)) {   /* a screen more, up to PIECE_SCREENS */
        const int rows = s_list.piece_capacity + lv_area_get_height(held);
        uint8_t *grown = rows > lv_area_get_height(held) * PIECE_SCREENS ? NULL : realloc(s_list.piece_pixels, (size_t) s_list.piece_width * (size_t) rows * 4);
        if (!grown) { s_list.counts.overflows++, s_list.clear_due = true; return; }
        s_list.piece_pixels = grown;
        s_list.piece_capacity = rows;
    }
    for (int row = 0; row < height; row++) {
        uint8_t *from = frame->data + (size_t) (piece->box.y1 - held->y1 + row) * frame->header.stride + (size_t) (piece->box.x1 - held->x1) * 4;
        memcpy(s_list.piece_pixels + ((size_t) (y + row) * (size_t) s_list.piece_width + (size_t) x) * 4, from, (size_t) width * 4);
        memset(from, 0, (size_t) width * 4);
    }
    frame_quad_t *quad = quad_at(piece->first);
    for (int side = 0; side < 4; side++) quad->local[side] = quad->box[side] - (float) (side & 1 ? piece->box.y1 : piece->box.x1) + (float) (side & 1 ? y : x);
    quad->shape[0] = 1.0f;
    piece->sealed = true;
    s_list.frame_counts.pieces_sealed++;
}

/* The CPU is about to draw into `seen` of its own frame: the box joins the list as a piece of that picture. */
static void left_to_cpu(const lv_area_t *seen)
{
    static const float none[4] = { 0 }, origin[2] = { 0 };
    static const uint8_t white[4] = { 255, 255, 255, 255 };
    if (s_list.take == 0) return;   /* nothing taken: the frame is shown whole */
    if (s_list.layer->color_format != LV_COLOR_FORMAT_ARGB8888) {   /* an opaque frame holds no piece: a host that draws would lose this one */
        s_list.counts.overflows += s_list.mode == MODE_PRESENT;
        return;
    }
    for (uint32_t earlier = 0; earlier < s_list.piece_count; earlier++) {
        piece_t *piece = &s_list.pieces[earlier];
        bool apart = piece->box.x1 > seen->x2 || seen->x1 > piece->box.x2 || piece->box.y1 > seen->y2 || seen->y1 > piece->box.y2;
        if (!piece->sealed && !apart) piece_sealed(piece);
    }
    const uint32_t first = s_list.texel_count[s_list.building];
    s_list.counts.overflows += s_list.piece_count == PIECES_MAX;
    if (s_list.piece_count == PIECES_MAX || !quad_of_one(seen, 0.0f, seen, FRAME_KIND_PICTURE, none, white, origin)) {
        s_list.clear_due = true;   /* its pixels lie in no box the next frame clears */
        return;
    }
    s_list.pieces[s_list.piece_count++] = (piece_t) { *seen, first, false };
    s_list.frame_counts.left[s_list.reason]++;
    s_list.frame_counts.left_area += lv_area_get_size(seen);
    s_list.frame_counts.pieces++;
    s_list.item++;
}

void lumilang_frame_left(lv_layer_t *layer, const lv_area_t *clip)
{
    if (list_on(layer)) left_to_cpu(clip);
    s_list.reason = FRAME_LEFT_DIRECT;
}

/* ---- text ---- */

/* The store emptied, between frames only: a letter listed earlier in the frame reads its place until the frame is drawn. */
static void glyphs_forgotten(void)
{
    memset(s_list.glyphs, 0, GLYPH_SLOTS * sizeof *s_list.glyphs);
    s_list.glyph_shelf = (shelf_t) { 0 };
    s_list.glyph_stamp++;
    s_list.glyphs_fresh = true, s_list.glyphs_stale = false;
}

void frame_list_glyph_rows(int rows) { s_list.glyph_room = LV_CLAMP(1, rows, FRAME_GLYPH_ATLAS); }

/* lv_async_call()'s, after the frame whose letters the store dropped: drawn again whole. */
static void frame_redrawn(void *unused)
{
    (void) unused;
    lv_display_t *display = lv_display_get_default();
    if (!display) return;
    const lv_area_t whole = { 0, 0, lv_display_get_horizontal_resolution(display) - 1, lv_display_get_vertical_resolution(display) - 1 };
    lv_inv_area(display, &whole);
}

/* Whether the frame ending dropped letters that glyphs_settled() draws again: it began on a store not emptied for it. */
static bool glyphs_again(void) { return s_list.counts.glyphs_dropped && !s_list.glyphs_fresh; }

/* At a frame's end: a store that dropped a letter, or holds a face of an old size, is emptied, so a changed screen finds room; a
 * frame that began on a used store is drawn again. Hazard: a screen needing more than the store empties it every frame. */
static void glyphs_settled(bool again)
{
    const uint32_t dropped = s_list.counts.glyphs_dropped;
    const bool lost = dropped && !again;
    if (again || (lost && !s_list.glyphs_short))
        printf("frame list: frame %u dropped %u letters, the glyph store was full; %s\n", (unsigned) s_list.counts.frames, (unsigned) dropped,
               again ? "it is emptied and the frame drawn again" : "one frame needs more than it holds, so they stay dropped");
    s_list.glyphs_short = lost;
    s_list.glyphs_fresh = false;
    if (dropped || s_list.glyphs_stale) glyphs_forgotten();
    if (again) lv_async_call(frame_redrawn, NULL);
}

/* The glyph's place in the store, drawn into it the first time; false when the store or its table is full. A face refilled at
 * another size (a density or a display class change) keeps its pointer and indices: the glyph takes a new place, and the store
 * is emptied after the frame. */
static bool glyph_place(lv_draw_glyph_dsc_t *glyph, int *x, int *y)
{
    const lv_font_glyph_dsc_t *found = glyph->g;
    uint32_t slot = (uint32_t) (((uintptr_t) found->resolved_font >> 4) * 31u + found->gid.index * 2654435761u) % GLYPH_SLOTS;
    for (uint32_t tried = 0; tried < GLYPH_SLOTS; tried++, slot = (slot + 1) % GLYPH_SLOTS) {
        glyph_t *kept = &s_list.glyphs[slot];
        const bool same = kept->font == found->resolved_font && kept->index == found->gid.index;
        if (same && kept->width == found->box_w && kept->height == found->box_h) {
            *x = kept->x, *y = kept->y;
            return true;
        }
        if (same) s_list.glyphs_stale = true;
        else if (kept->font) continue;
        const lv_draw_buf_t *bitmap = lv_font_get_glyph_bitmap(glyph->g, glyph->_draw_buf);
        if (!bitmap || !shelf_room(&s_list.glyph_shelf, found->box_w + 1, found->box_h + 1, FRAME_GLYPH_ATLAS, s_list.glyph_room, x, y)) return false;
        for (int row = 0; row < found->box_h; row++)
            memcpy(s_list.glyph_pixels + (size_t) (*y + row) * FRAME_GLYPH_ATLAS + (size_t) *x, bitmap->data + (size_t) row * bitmap->header.stride, found->box_w);
        *kept = (glyph_t) { found->resolved_font, found->gid.index, (uint16_t) *x, (uint16_t) *y, found->box_w, found->box_h };
        s_list.glyph_stamp++;
        return true;
    }
    return false;
}

/* lv_draw_label_iterate_characters()'s: one glyph as a quad over its coverage in the atlas, or a letter's background, underline or strike as a box. */
static void glyph_listed(lv_draw_task_t *task, lv_draw_glyph_dsc_t *glyph, lv_draw_fill_dsc_t *fill, const lv_area_t *fill_area)
{
    static const float none[4] = { 0 };
    if (glyph && glyph->format >= LV_FONT_GLYPH_FORMAT_A1 && glyph->format <= LV_FONT_GLYPH_FORMAT_A8) {
        int x, y;
        uint8_t colour[4];
        colour_of(lv_color_to_u32(glyph->color) & 0xFFFFFF, glyph->opa, colour);
        if (glyph_place(glyph, &x, &y)) {
            const float origin[2] = { (float) glyph->letter_coords->x1 - (float) x, (float) glyph->letter_coords->y1 - (float) y };
            quad_of_one(glyph->letter_coords, 0.0f, &task->clip_area, FRAME_KIND_GLYPH, none, colour, origin);
            s_list.frame_counts.glyphs++;
        } else {
            s_list.counts.overflows++;
            s_list.frame_counts.glyphs_dropped++;   /* glyphs_settled() empties the store */
        }
    } else if (glyph && glyph->format != LV_FONT_GLYPH_FORMAT_NONE) {
        s_list.glyph_foreign = true;   /* a picture or outline glyph: the whole label is the CPU's */
    }
    if (fill && fill_area) box_item(fill_area, &task->clip_area, fill->radius, 0, RAMP_FLAT, lv_color_to_u32(fill->color) & 0xFFFFFF, 0, fill->opa, 0);
}

/* ---- LVGL's tasks ---- */

static bool fill_taken(const lv_draw_task_t *task)
{
    const lv_draw_fill_dsc_t *fill = task->draw_dsc;
    const int direction = fill->grad.dir == LV_GRAD_DIR_NONE ? RAMP_FLAT : fill->grad.dir == LV_GRAD_DIR_HOR ? RAMP_ACROSS : RAMP_DOWN;
    const lv_grad_stop_t *stops = fill->grad.stops;
    if (fill->grad.dir > LV_GRAD_DIR_HOR) return false;
    if (direction != RAMP_FLAT && (fill->grad.stops_count != 2 || stops[0].frac != 0 || stops[1].frac != 255 || stops[0].opa != LV_OPA_COVER || stops[1].opa != LV_OPA_COVER)) return false;
    const uint32_t from = lv_color_to_u32(direction == RAMP_FLAT ? fill->color : fill->grad.stops[0].color) & 0xFFFFFF;
    const uint32_t to = direction == RAMP_FLAT ? from : lv_color_to_u32(fill->grad.stops[1].color) & 0xFFFFFF;
    return box_item(&task->area, &task->clip_area, fill->radius, 0, direction, from, to, fill->opa, 0);
}

static bool task_taken(lv_draw_task_t *task)
{
    lv_area_t clip;
    if (!lv_area_intersect(&clip, &task->area, &task->clip_area)) return true;
    if (task->type == LV_DRAW_TASK_TYPE_FILL && (s_list.take & FRAME_TAKE_TASKS)) return fill_taken(task);
    if (task->type == LV_DRAW_TASK_TYPE_BORDER && (s_list.take & FRAME_TAKE_TASKS)) {
        const lv_draw_border_dsc_t *border = task->draw_dsc;
        if (border->side != LV_BORDER_SIDE_FULL || border->width <= 0) return false;
        return box_item(&task->area, &task->clip_area, border->radius, border->width, RAMP_FLAT, lv_color_to_u32(border->color) & 0xFFFFFF, 0, border->opa, 0);
    }
    if (task->type == LV_DRAW_TASK_TYPE_LABEL && (s_list.take & FRAME_TAKE_TEXT)) {
        const lv_draw_label_dsc_t *label = task->draw_dsc;
        if (label->rotation % 3600) return false;
        const list_mark_t before = list_mark();
        s_list.glyph_foreign = false;
        lv_draw_label_iterate_characters(task, label, &task->area, glyph_listed);
        if (s_list.glyph_foreign) list_cut(before);
        return !s_list.glyph_foreign;
    }
    return false;
}

/* The software unit takes the next task right after this, unless the list takes it. */
static int32_t task_dispatch(lv_draw_unit_t *unit, lv_layer_t *layer)
{
    lv_draw_task_t *task = list_on(layer) ? lv_draw_get_available_task(layer, NULL, (uint8_t) unit->idx) : NULL;
    if (!task) return s_software_dispatch(unit, layer);
    lv_area_t clip;
    if (task_taken(task)) {
        counted(FRAME_FROM_TASK, &task->area, &task->clip_area);
        task->state = LV_DRAW_TASK_STATE_FINISHED;
        lv_draw_dispatch_request();
        return 1;
    }
    s_list.frame_counts.kept_on_cpu[FRAME_FROM_TASK]++;
    if (task->type < 16) s_list.frame_counts.cpu_tasks[task->type]++;
    s_list.reason = FRAME_LEFT_TASK;
    if (lv_area_intersect(&clip, &task->_real_area, &task->clip_area)) left_to_cpu(&clip);   /* a scaled or turned image reaches past its own box */
    s_list.reason = FRAME_LEFT_DIRECT;
    return s_software_dispatch(unit, layer);
}

/* ---- a frame's end ---- */

/* FULL render mode: one flush is one whole frame. */
static void frame_flushed(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    static const float none[4] = { 0 }, origin[2] = { 0 };
    static const uint8_t white[4] = { 255, 255, 255, 255 };
    const bool alpha = lv_display_get_color_format(display) == LV_COLOR_FORMAT_ARGB8888;
    if (!s_list.take) quad_of_one(area, 0.0f, area, FRAME_KIND_PICTURE, none, white, origin);   /* nothing taken: the CPU's whole frame is the one piece */
    const int built = s_list.building;
    s_list.frame_counts.frames = s_list.counts.frames + 1;
    uint32_t quads = 0;
    for (uint32_t slot = 0; slot < s_list.slot_count[built]; slot++) quads += s_list.slots[built][slot] & 1;
    s_list.frame_counts.triangles = s_list.slot_count[built] - quads, s_list.frame_counts.quads = quads;
    s_list.frame_counts.peak_slots = LV_MAX(s_list.counts.peak_slots, s_list.slot_count[built]);
    s_list.frame_counts.overflows = s_list.counts.overflows;
    s_list.counts = s_list.frame_counts;
    const bool again = glyphs_again();
    memset(&s_list.frame_counts, 0, sizeof s_list.frame_counts);
    s_list.last = (frame_list_frame_t) {
        .records = s_list.records[built], .record_texels = s_list.texel_count[built], .slots = s_list.slots[built], .slot_items = s_list.slot_items[built],
        .slot_count = s_list.slot_count[built], .clips = (const int16_t *) s_list.clips[built], .clip_count = s_list.clip_count[built],
        .pixels = alpha || !s_list.take ? pixels : NULL, .solid = !alpha, .width = lv_area_get_width(area), .height = lv_area_get_height(area),
        .pieces = s_list.piece_pixels, .piece_rows = s_list.piece_shelf.y + s_list.piece_shelf.height,
        .glyphs = s_list.glyph_pixels, .glyph_rows = s_list.glyph_shelf.y + s_list.glyph_shelf.height, .glyph_stamp = s_list.glyph_stamp,
        .hulls = s_list.hulls[built], .hull_rows = (int) s_list.hull_count[built], .number = s_list.counts.frames,
        .lost = s_list.counts.overflows - s_list.overflows_before - (again ? s_list.counts.glyphs_dropped : 0) };
    s_list.overflows_before = s_list.counts.overflows;
    s_list.counts.lost = s_list.lost_before += s_list.last.lost;
    if (s_list.mode == MODE_PRESENT) frame_list_present(&s_list.last);
    glyphs_settled(again);
    s_list.building ^= 1;
    s_list.texel_count[s_list.building] = s_list.slot_count[s_list.building] = s_list.clip_count[s_list.building] = s_list.hull_count[s_list.building] = 0;
    s_list.pieces_before = s_list.piece_count;
    s_list.item = s_list.piece_count = 0;
    s_list.fresh = true;
    s_list.piece_shelf = (shelf_t) { 0 };
    s_list.flush(display, area, pixels);
}

const frame_list_frame_t *frame_list_last(void) { return &s_list.last; }

bool frame_list_keeps(void) { return s_list.mode > MODE_OFF && s_list.take; }

const frame_list_counts_t *frame_list_counts(void) { return &s_list.counts; }
