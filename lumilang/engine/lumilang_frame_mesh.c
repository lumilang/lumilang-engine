/* @req CAP-15 A fill cut into triangles for the frame list (lumilang_frame_mesh.h), by its fill rule: edges split where they
 * cross, each slab's filled spans joined into y-monotone pieces, each piece cut when it closes. Pieces meet only on slab
 * rows, so the triangles close without a crack. Hazard: the crossing test pairs every two edges whose rows overlap. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_frame_mesh.h"

enum { EDGES_MAX = 1 << 16, SPOTS_MAX = 1 << 20 };   /* past these a fill is the CPU's */

typedef struct { double x, y; } spot_t;
typedef struct { uint32_t top, bottom; int direction; } edge_t;          /* top's row is above bottom's; +1 an edge that rises */
typedef struct { uint32_t edge; double y; uint32_t spot; } split_t;      /* a crossing on `edge` at row `y` */
typedef struct { uint32_t *spots, count, room; } chain_t;
typedef struct { uint32_t left, right; chain_t sides[2]; bool open; } piece_t;   /* the edges of its sides in this slab */

/* A cut's working lists, kept from one cut to the next: a concave polygon is cut every frame. */
static struct {
    spot_t *spots;
    edge_t *edges;
    split_t *splits;
    uint32_t *active, *spans;
    double *keys;
    double *rows;
    piece_t *pieces, *next;
    uint32_t spot_count, spot_room, edge_count, edge_room, split_count, split_room, piece_room, span_room, row_room;
} s_cut;

static bool grown(void **array, uint32_t *room, uint32_t wanted, size_t size)
{
    if (wanted <= *room) return true;
    uint32_t rows = *room ? *room : 64;
    while (rows < wanted) rows *= 2;
    void *larger = realloc(*array, (size_t) rows * size);
    if (!larger) return false;
    *array = larger;
    *room = rows;
    return true;
}

static uint32_t spot_added(double x, double y)
{
    if (s_cut.spot_count >= SPOTS_MAX || !grown((void **) &s_cut.spots, &s_cut.spot_room, s_cut.spot_count + 1, sizeof *s_cut.spots)) return UINT32_MAX;
    s_cut.spots[s_cut.spot_count] = (spot_t) { x, y };
    return s_cut.spot_count++;
}

/* The edge from `from` to `to`, counted +1 when it rises, or `direction` when that is not 0 (a piece of a split edge). */
static bool edge_added(uint32_t from, uint32_t to, int direction)
{
    const spot_t *start = &s_cut.spots[from], *end = &s_cut.spots[to];
    if (start->y == end->y) return true;   /* a level edge bounds no slab */
    if (s_cut.edge_count >= EDGES_MAX || !grown((void **) &s_cut.edges, &s_cut.edge_room, s_cut.edge_count + 1, sizeof *s_cut.edges)) return false;
    const bool rises = start->y > end->y;
    s_cut.edges[s_cut.edge_count++] = (edge_t) { rises ? to : from, rises ? from : to, direction ? direction : rises ? 1 : -1 };
    return true;
}

static int by_top(const void *one, const void *other)
{
    const double first = s_cut.spots[((const edge_t *) one)->top].y, second = s_cut.spots[((const edge_t *) other)->top].y;
    return (first > second) - (first < second);
}

static int by_edge_then_row(const void *one, const void *other)
{
    const split_t *first = one, *second = other;
    if (first->edge != second->edge) return (first->edge > second->edge) - (first->edge < second->edge);
    return (first->y > second->y) - (first->y < second->y);
}

static int by_row(const void *one, const void *other)
{
    const double first = *(const double *) one, second = *(const double *) other;
    return (first > second) - (first < second);
}

enum { SORT_IN_PLACE_MAX = 32 };   /* up to this many, a plain insertion beats qsort()'s calls: a small polygon is cut every frame */

/* The edges by their top's row. */
static void edges_sorted(void)
{
    if (s_cut.edge_count > SORT_IN_PLACE_MAX) { qsort(s_cut.edges, s_cut.edge_count, sizeof *s_cut.edges, by_top); return; }
    for (uint32_t index = 1; index < s_cut.edge_count; index++) {
        const edge_t moving = s_cut.edges[index];
        const double row = s_cut.spots[moving.top].y;
        uint32_t place = index;
        for (; place > 0 && s_cut.spots[s_cut.edges[place - 1].top].y > row; place--) s_cut.edges[place] = s_cut.edges[place - 1];
        s_cut.edges[place] = moving;
    }
}

/* The first `count` rows, ascending. */
static void rows_sorted(uint32_t count)
{
    if (count > SORT_IN_PLACE_MAX) { qsort(s_cut.rows, count, sizeof *s_cut.rows, by_row); return; }
    for (uint32_t index = 1; index < count; index++) {
        const double row = s_cut.rows[index];
        uint32_t place = index;
        for (; place > 0 && s_cut.rows[place - 1] > row; place--) s_cut.rows[place] = s_cut.rows[place - 1];
        s_cut.rows[place] = row;
    }
}

static double turn_of(const spot_t *from, const spot_t *to, const spot_t *at)
{
    return (to->x - from->x) * (at->y - from->y) - (to->y - from->y) * (at->x - from->x);
}

/* Whether two sides' turns lie strictly on either side of a line. */
static bool opposite(double one, double other)
{
    return (one < 0 && other > 0) || (one > 0 && other < 0);
}

/* Whether edges `one` and `other` lie apart across: neither reaches the other's columns. */
static bool apart_across(const spot_t *one_top, const spot_t *one_bottom, const spot_t *other_top, const spot_t *other_bottom)
{
    return fmax(one_top->x, one_bottom->x) < fmin(other_top->x, other_bottom->x) || fmin(one_top->x, one_bottom->x) > fmax(other_top->x, other_bottom->x);
}

/* Where edges `one` and `other` cross inside both, as a split of each; false without memory. Touching ends are no crossing. */
static bool crossing_split(uint32_t one, uint32_t other)
{
    const spot_t *one_top = &s_cut.spots[s_cut.edges[one].top], *one_bottom = &s_cut.spots[s_cut.edges[one].bottom];
    const spot_t *other_top = &s_cut.spots[s_cut.edges[other].top], *other_bottom = &s_cut.spots[s_cut.edges[other].bottom];
    if (apart_across(one_top, one_bottom, other_top, other_bottom)) return true;
    const double from_beside = turn_of(other_top, other_bottom, one_top), to_beside = turn_of(other_top, other_bottom, one_bottom);
    if (!opposite(turn_of(one_top, one_bottom, other_top), turn_of(one_top, one_bottom, other_bottom)) || !opposite(from_beside, to_beside)) return true;
    const double along = from_beside / (from_beside - to_beside);   /* on `one`, where it meets `other`'s line */
    const double x = one_top->x + (one_bottom->x - one_top->x) * along, y = one_top->y + (one_bottom->y - one_top->y) * along;
    if (!(y > one_top->y && y < one_bottom->y && y > other_top->y && y < other_bottom->y)) return true;   /* rounding put it on an end: the slabs part them anyway */
    const uint32_t spot = spot_added(x, y);
    if (spot == UINT32_MAX || !grown((void **) &s_cut.splits, &s_cut.split_room, s_cut.split_count + 2, sizeof *s_cut.splits)) return false;
    s_cut.splits[s_cut.split_count++] = (split_t) { one, y, spot };
    s_cut.splits[s_cut.split_count++] = (split_t) { other, y, spot };
    return true;
}

/* Every edge cut where another crosses it, so no two cross inside a slab. */
static bool crossings_split(void)
{
    edges_sorted();
    s_cut.split_count = 0;
    for (uint32_t one = 0; one < s_cut.edge_count; one++) {
        const double bottom = s_cut.spots[s_cut.edges[one].bottom].y;
        for (uint32_t other = one + 1; other < s_cut.edge_count && s_cut.spots[s_cut.edges[other].top].y < bottom; other++)
            if (!crossing_split(one, other)) return false;
    }
    if (!s_cut.split_count) return true;
    qsort(s_cut.splits, s_cut.split_count, sizeof *s_cut.splits, by_edge_then_row);
    for (uint32_t split = 0; split < s_cut.split_count;) {
        const uint32_t edge = s_cut.splits[split].edge, bottom = s_cut.edges[edge].bottom;
        const int direction = s_cut.edges[edge].direction;
        uint32_t from = s_cut.edges[edge].top;
        s_cut.edges[edge].bottom = s_cut.splits[split].spot;   /* the first piece keeps the edge's place */
        from = s_cut.splits[split++].spot;
        for (; split < s_cut.split_count && s_cut.splits[split].edge == edge; split++) {
            if (!edge_added(from, s_cut.splits[split].spot, direction)) return false;
            from = s_cut.splits[split].spot;
        }
        if (!edge_added(from, bottom, direction)) return false;
    }
    edges_sorted();
    return true;
}

static double edge_x(const edge_t *edge, double y)
{
    const spot_t *top = &s_cut.spots[edge->top], *bottom = &s_cut.spots[edge->bottom];
    if (y == top->y) return top->x;
    if (y == bottom->y) return bottom->x;
    return top->x + (bottom->x - top->x) * (y - top->y) / (bottom->y - top->y);
}

/* The spot where `edge` meets row `y`: its own end there, else a new one. */
static uint32_t edge_spot(uint32_t edge, double y)
{
    const edge_t *at = &s_cut.edges[edge];
    if (y == s_cut.spots[at->top].y) return at->top;
    if (y == s_cut.spots[at->bottom].y) return at->bottom;
    return spot_added(edge_x(at, y), y);
}

static bool fills(int winding, int rule)
{
    return rule == FRAME_FILL_EVEN_ODD ? winding & 1 : winding != 0;
}

static bool chain_added(chain_t *chain, uint32_t spot)
{
    if (spot == UINT32_MAX || !grown((void **) &chain->spots, &chain->room, chain->count + 1, sizeof *chain->spots)) return false;
    if (!chain->count || chain->spots[chain->count - 1] != spot) chain->spots[chain->count++] = spot;
    return true;
}

static bool corner_added(lumilang_frame_mesh_t *mesh, uint32_t first, uint32_t second, uint32_t third)
{
    const spot_t *a = &s_cut.spots[first], *b = &s_cut.spots[second], *c = &s_cut.spots[third];   // namecheck: ok a triangle's corners
    if (turn_of(a, b, c) == 0) return true;   /* nothing to fill */
    if (!grown((void **) &mesh->corners, &mesh->corner_room, mesh->corner_count + 3, sizeof *mesh->corners)) return false;
    mesh->corners[mesh->corner_count++] = first, mesh->corners[mesh->corner_count++] = second, mesh->corners[mesh->corner_count++] = third;
    return true;
}

static bool same_place(uint32_t one, uint32_t other)
{
    return s_cut.spots[one].x == s_cut.spots[other].x && s_cut.spots[one].y == s_cut.spots[other].y;
}

/* A piece's corners top to bottom, each with its side (0 left, 1 right, 2 both: the first and the last), for the stack. */
typedef struct { uint32_t spot; int side; } corner_t;
static struct { corner_t *corners, *stack; uint32_t room; } s_order;

/* The piece's corners top to bottom into s_order.corners, merged by row, then by x; the count. The first is the left
 * side's first, the last the right side's last; a corner both sides share at the top or the bottom is taken once. */
static uint32_t corners_ordered(const chain_t *left, const chain_t *right)
{
    const uint32_t right_from = same_place(left->spots[0], right->spots[0]), left_until = left->count - same_place(left->spots[left->count - 1], right->spots[right->count - 1]);
    uint32_t count = 0, on_left = 1, on_right = right_from;
    s_order.corners[count++] = (corner_t) { left->spots[0], 2 };
    while (on_left < left_until || on_right + 1 < right->count) {
        const spot_t *next_left = on_left < left_until ? &s_cut.spots[left->spots[on_left]] : NULL, *next_right = on_right + 1 < right->count ? &s_cut.spots[right->spots[on_right]] : NULL;
        const bool from_left = next_left && (!next_right || next_left->y < next_right->y || (next_left->y == next_right->y && next_left->x <= next_right->x));
        s_order.corners[count++] = from_left ? (corner_t) { left->spots[on_left++], 0 } : (corner_t) { right->spots[on_right++], 1 };
    }
    s_order.corners[count++] = (corner_t) { right->spots[right->count - 1], 2 };
    return count;
}

/* The ordered corners of a y-monotone polygon cut into triangles by the stack walk (de Berg et al., chapter 3): a corner
 * on the other side than the stack's fans to all of it; on the same side it cuts off each stacked corner that turns
 * toward the inside. */
static bool stack_walked(lumilang_frame_mesh_t *mesh, uint32_t count)
{
    corner_t *stack = s_order.stack;
    uint32_t height = 0;
    stack[height++] = s_order.corners[0], stack[height++] = s_order.corners[1];
    for (uint32_t index = 2; index < count; index++) {
        const corner_t here = s_order.corners[index];
        if (here.side == 2 || here.side != stack[height - 1].side) {
            for (uint32_t below = 0; below + 1 < height; below++)
                if (!corner_added(mesh, here.spot, stack[below].spot, stack[below + 1].spot)) return false;
            stack[0] = s_order.corners[index - 1], stack[1] = here, height = 2;
            continue;
        }
        corner_t last = stack[--height];
        while (height > 0) {
            const double turn = turn_of(&s_cut.spots[stack[height - 1].spot], &s_cut.spots[last.spot], &s_cut.spots[here.spot]);
            if (here.side == 0 ? turn >= 0 : turn <= 0) break;   /* `last` bends inward: no diagonal past it yet */
            if (!corner_added(mesh, here.spot, last.spot, stack[height - 1].spot)) return false;
            last = stack[--height];
        }
        stack[height++] = last, stack[height++] = here;
    }
    return true;
}

/* A piece closed at row `y`: its sides' last corners there, then cut into triangles. */
static bool piece_closed(lumilang_frame_mesh_t *mesh, piece_t *piece, double y)
{
    chain_t *left = &piece->sides[0], *right = &piece->sides[1];
    piece->open = false;
    if (!chain_added(left, edge_spot(piece->left, y)) || !chain_added(right, edge_spot(piece->right, y))) return false;
    uint32_t room = s_order.room;
    if (!grown((void **) &s_order.corners, &room, left->count + right->count, sizeof *s_order.corners)
        || !grown((void **) &s_order.stack, &s_order.room, left->count + right->count, sizeof *s_order.stack)) return false;
    const uint32_t count = corners_ordered(left, right);
    return count < 3 || stack_walked(mesh, count);
}

static bool piece_opened(piece_t *piece, uint32_t left, uint32_t right, double y)
{
    piece->left = left, piece->right = right, piece->open = true;
    piece->sides[0].count = piece->sides[1].count = 0;
    return chain_added(&piece->sides[0], edge_spot(left, y)) && chain_added(&piece->sides[1], edge_spot(right, y));
}

/* Whether a side along edge `before` goes on along `after` at row `y`: the same edge, or the next one from its end. */
static bool goes_on(uint32_t before, uint32_t after, double y)
{
    if (before == after) return true;
    const spot_t *end = &s_cut.spots[s_cut.edges[before].bottom], *start = &s_cut.spots[s_cut.edges[after].top];
    return end->y == y && start->y == y && end->x == start->x;
}

/* Last slab's open piece whose sides go on along `left` and `right` at row `y`, moved into `into` with the turn of each
 * side that changed edge; false when none does (or a side could not grow). Two sides that change onto edges starting at
 * one point are a pinch: two pieces, not one. */
static bool piece_joined(piece_t *into, uint32_t piece_count, uint32_t left, uint32_t right, double y)
{
    for (uint32_t before = 0; before < piece_count; before++) {
        piece_t *piece = &s_cut.pieces[before];
        if (!piece->open || !goes_on(piece->left, left, y) || !goes_on(piece->right, right, y)) continue;
        if (piece->left != left && piece->right != right && same_place(s_cut.edges[left].top, s_cut.edges[right].top)) continue;
        if (piece->left != left && !chain_added(&piece->sides[0], s_cut.edges[left].top)) return false;
        if (piece->right != right && !chain_added(&piece->sides[1], s_cut.edges[right].top)) return false;
        const chain_t spare[2] = { into->sides[0], into->sides[1] };
        *into = *piece;
        into->left = left, into->right = right;
        piece->sides[0] = spare[0], piece->sides[1] = spare[1], piece->open = false;   /* the spare lists stay with the slot left behind */
        return true;
    }
    return false;
}

/* The slab's spans (left and right edge each) matched to last slab's pieces: one that goes on along both sides takes its
 * side's turn there; the others close at the row and new ones open. `pieces` and `next` swap. */
static bool spans_joined(lumilang_frame_mesh_t *mesh, uint32_t span_count, uint32_t *piece_count, double y)
{
    for (uint32_t span = 0; span < span_count; span++) {
        const uint32_t left = s_cut.spans[2 * span], right = s_cut.spans[2 * span + 1];
        piece_t *into = &s_cut.next[span];
        if (!piece_joined(into, *piece_count, left, right, y) && !piece_opened(into, left, right, y)) return false;
    }
    for (uint32_t before = 0; before < *piece_count; before++)
        if (s_cut.pieces[before].open && !piece_closed(mesh, &s_cut.pieces[before], y)) return false;
    piece_t *swap = s_cut.pieces;
    s_cut.pieces = s_cut.next, s_cut.next = swap;
    *piece_count = span_count;
    return true;
}

/* Slab rows: every end's row once, top to bottom. */
static uint32_t rows_listed(void)
{
    uint32_t count = 0;
    for (uint32_t edge = 0; edge < s_cut.edge_count; edge++)
        s_cut.rows[count++] = s_cut.spots[s_cut.edges[edge].top].y, s_cut.rows[count++] = s_cut.spots[s_cut.edges[edge].bottom].y;
    rows_sorted(count);
    uint32_t unique = 0;
    for (uint32_t row = 0; row < count; row++)
        if (!unique || s_cut.rows[unique - 1] != s_cut.rows[row]) s_cut.rows[unique++] = s_cut.rows[row];
    return unique;
}

/* The edges in the slab from `top` to `bottom`, left to right at its middle row. */
static uint32_t slab_sorted(uint32_t active, double top, double bottom)
{
    const double middle = (top + bottom) / 2;
    for (uint32_t index = 0; index < active; index++) {
        const uint32_t edge = s_cut.active[index];
        const double key = edge_x(&s_cut.edges[edge], middle);
        uint32_t place = index;
        for (; place > 0 && s_cut.keys[place - 1] > key; place--) s_cut.keys[place] = s_cut.keys[place - 1], s_cut.active[place] = s_cut.active[place - 1];
        s_cut.keys[place] = key, s_cut.active[place] = edge;
    }
    return active;
}

/* The sweep's lists for `edges` edges: the active ones, their keys and spans (two words a span, at most one span for two
 * edges), the rows (two an edge) and the pieces (one a span). Lists that share a room grow from it to the same size. */
static bool lists_sized(uint32_t edges)
{
    uint32_t keys = s_cut.span_room, spans = s_cut.span_room, next = s_cut.piece_room;
    const uint32_t pieces_before = s_cut.piece_room;
    if (!grown((void **) &s_cut.rows, &s_cut.row_room, 2 * edges, sizeof *s_cut.rows)) return false;
    if (!grown((void **) &s_cut.keys, &keys, edges, sizeof *s_cut.keys) || !grown((void **) &s_cut.spans, &spans, edges, sizeof *s_cut.spans)
        || !grown((void **) &s_cut.active, &s_cut.span_room, edges, sizeof *s_cut.active)) return false;
    if (!grown((void **) &s_cut.next, &next, edges, sizeof *s_cut.next) || !grown((void **) &s_cut.pieces, &s_cut.piece_room, edges, sizeof *s_cut.pieces)) return false;
    memset(s_cut.pieces + pieces_before, 0, sizeof *s_cut.pieces * (s_cut.piece_room - pieces_before));   /* new slots hold no lists yet */
    memset(s_cut.next + pieces_before, 0, sizeof *s_cut.next * (s_cut.piece_room - pieces_before));
    return true;
}

/* The `active` edges of a slab, left to right, as spans where `rule` fills, into s_cut.spans; how many. */
static uint32_t slab_spans(uint32_t active, int rule)
{
    uint32_t span_count = 0, start = 0;
    int winding = 0;
    for (uint32_t index = 0; index < active; index++) {
        const bool before = fills(winding, rule);
        winding += s_cut.edges[s_cut.active[index]].direction;
        const bool after = fills(winding, rule);
        if (!before && after) start = s_cut.active[index];
        if (before && !after) s_cut.spans[2 * span_count] = start, s_cut.spans[2 * span_count + 1] = s_cut.active[index], span_count++;
    }
    return span_count;
}

/* The edges that cross the slab below row `top`: last slab's that go on, then those that start there; how many. */
static uint32_t slab_entered(uint32_t active, uint32_t *next_edge, double top)
{
    uint32_t kept = 0;
    for (uint32_t index = 0; index < active; index++)
        if (s_cut.spots[s_cut.edges[s_cut.active[index]].bottom].y > top) s_cut.active[kept++] = s_cut.active[index];
    for (; *next_edge < s_cut.edge_count && s_cut.spots[s_cut.edges[*next_edge].top].y <= top; ++*next_edge) s_cut.active[kept++] = *next_edge;
    return kept;
}

/* The sweep: every slab's filled spans by the winding left to right, joined into pieces, each cut when it closes. */
static bool swept(lumilang_frame_mesh_t *mesh, int rule)
{
    if (!lists_sized(s_cut.edge_count)) return false;
    const uint32_t row_count = rows_listed();
    uint32_t active = 0, next_edge = 0, piece_count = 0;
    for (uint32_t row = 0; row + 1 < row_count; row++) {
        active = slab_sorted(slab_entered(active, &next_edge, s_cut.rows[row]), s_cut.rows[row], s_cut.rows[row + 1]);
        if (!spans_joined(mesh, slab_spans(active, rule), &piece_count, s_cut.rows[row])) return false;
    }
    for (uint32_t piece = 0; piece < piece_count; piece++)
        if (s_cut.pieces[piece].open && !piece_closed(mesh, &s_cut.pieces[piece], s_cut.rows[row_count - 1])) return false;
    return true;
}

static void points_kept(lumilang_frame_mesh_t *mesh)
{
    mesh->box[0] = mesh->box[1] = INFINITY, mesh->box[2] = mesh->box[3] = -INFINITY;
    for (uint32_t spot = 0; spot < s_cut.spot_count; spot++) {
        const float x = (float) s_cut.spots[spot].x, y = (float) s_cut.spots[spot].y;
        mesh->points[2 * spot] = x, mesh->points[2 * spot + 1] = y;
        mesh->box[0] = x < mesh->box[0] ? x : mesh->box[0], mesh->box[1] = y < mesh->box[1] ? y : mesh->box[1];
        mesh->box[2] = x > mesh->box[2] ? x : mesh->box[2], mesh->box[3] = y > mesh->box[3] ? y : mesh->box[3];
    }
    mesh->point_count = s_cut.spot_count;
}

bool lumilang_frame_mesh_cut(lumilang_frame_mesh_t *mesh, const float *points, const uint32_t *ends, uint32_t contours, int rule)
{
    s_cut.spot_count = s_cut.edge_count = 0;
    mesh->corner_count = mesh->point_count = 0;
    uint32_t start = 0;
    for (uint32_t contour = 0; contour < contours; start = ends[contour++])
        for (uint32_t point = start; point < ends[contour]; point++)
            if (spot_added(points[2 * point], points[2 * point + 1]) == UINT32_MAX) return false;
    start = 0;
    for (uint32_t contour = 0; contour < contours; start = ends[contour++])
        for (uint32_t point = start; point < ends[contour]; point++)
            if (!edge_added(point, point + 1 < ends[contour] ? point + 1 : start, 0)) return false;
    if (!crossings_split() || !swept(mesh, rule)) return false;
    if (!grown((void **) &mesh->points, &mesh->point_room, s_cut.spot_count, 2 * sizeof *mesh->points)) return false;
    points_kept(mesh);
    return true;
}

void lumilang_frame_mesh_fitted(lumilang_frame_mesh_t *mesh)
{
    float *points = mesh->point_count ? realloc(mesh->points, sizeof *points * 2 * mesh->point_count) : NULL;
    uint32_t *corners = mesh->corner_count ? realloc(mesh->corners, sizeof *corners * mesh->corner_count) : NULL;
    if (points || !mesh->point_count) {
        if (!points) free(mesh->points);
        mesh->points = points, mesh->point_room = mesh->point_count;
    }
    if (corners || !mesh->corner_count) {
        if (!corners) free(mesh->corners);
        mesh->corners = corners, mesh->corner_room = mesh->corner_count;
    }
}

void lumilang_frame_mesh_free(lumilang_frame_mesh_t *mesh)
{
    free(mesh->points), free(mesh->corners);
    *mesh = (lumilang_frame_mesh_t) { 0 };
}
