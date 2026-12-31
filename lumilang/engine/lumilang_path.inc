/* A `path` in a `shapes` group: its `d` read once into packed commands and points, cut into edges at the size it is
 * drawn and filled by covered area, several contours by `fill-rule`. A part of lumilang.c. @req UI-59 */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_path.inc is a part of lumilang.c, not a unit of its own"
#endif

#define LUMILANG_PATH_COMMANDS_MAX 255   /* lumilangcheck.js's PATH_COMMANDS_MAX: M, L, C and Z each count one */
#define LUMILANG_PATH_EDGES_MAX 1024     /* edges one draw cuts a path into (52 B each): past it every curve is cut coarser */
#define PATH_EDGES_FIRST 64    /* edges a draw's scratch starts with, and how many it grows by: the rows painted cross few of a large path's */
#define PATH_EDGES_MORE 32
#define PATH_UNIT_BITS 13
#define PATH_UNIT (1 << PATH_UNIT_BITS)   /* a point's steps across its view; a point lies within four views of it */
#define PATH_TOLERANCE (RAST_PX / 16) /* a curve's straight pieces stay within 1/16 px of it */
#define PATH_DEPTH_MAX 5              /* a curve is halved at most five times: 32 pieces */
#define PATH_CORNERS 4                /* a turned path's line: its bounds' corners, which the polygon's turn places */
enum { PATH_EDGE_PLACES = (LUMILANG_PATH_COMMANDS_MAX + 1) << PATH_DEPTH_MAX };   /* the places a path's edges can take */
_Static_assert(RAST_LIST_END > PATH_EDGE_PLACES, "an edge's place in its path fits rast_edge_t's next");   /* `>`: lizard reads an assertion's `<` as a template and loses every function after it */

enum { PATH_MOVE, PATH_LINE, PATH_CUBIC, PATH_CLOSE };
static const char PATH_LETTERS[] = "MLCZ";             /* by command: the letter `d` writes it with */
static const uint8_t PATH_PAIRS[] = { 1, 1, 3, 0 };   /* by command: the points it takes */

/* One path node of one group: its commands, a byte each, after its points, x and y in PATH_UNIT steps of its view. */
typedef struct path_entry {
    struct path_entry *next;
    const void *group;
    uint16_t node, points;
    int16_t top, bottom;   /* the least and greatest point y: every edge and curve of it lies between them */
    uint8_t commands;
    bool even_odd;
#if LUMILANG_FRAME_LIST
    struct path_mesh *mesh;   /* its triangles for the frame list, made at its first draw there */
#endif
    int16_t point[];   /* 2 x points, then the commands as bytes */
} path_entry_t;
#if LUMILANG_FRAME_LIST
/* @req CAP-15 A path's triangles for the frame list: its `d` cut once in its own view steps, each cubic halved as often as the
 * finest draw so far asks; a draw moves the points by its box and turn alone. Host ports only. */
typedef struct path_mesh {
    lumilang_frame_mesh_t mesh;
    uint8_t depth[];   /* by command: the halvings its cubic was cut with */
} path_mesh_t;

static void path_mesh_free(path_mesh_t *mesh)
{
    if (!mesh) return;
    lumilang_frame_mesh_free(&mesh->mesh);
    free(mesh);
}
#else
_Static_assert(sizeof(void *) != 4 || offsetof(path_entry_t, point) == 18, "a path costs 18 B, 4 B a point and 1 B a command on a 32-bit target");
_Static_assert(LUMILANG_PATH_COMMANDS_MAX <= UINT8_MAX, "a path's commands are counted in a byte");
#endif

static path_entry_t *s_paths;   /* every group's paths, a list: a screen holds a few */

static inline const uint8_t *path_commands(const path_entry_t *entry) { return (const uint8_t *) (entry->point + 2u * entry->points); }

/* `group`'s path for document node `node`; NULL when it has none (its `d` refused). */
/* @cost O(paths) per call; bounded: the screen's path nodes */
static const path_entry_t *path_of(const void *group, uint16_t node)
{
    for (const path_entry_t *entry = s_paths; entry; entry = entry->next)
        if (entry->group == group && entry->node == node) return entry;
    return NULL;
}

/* `group`'s paths gone with it. */
/* @cost O(paths) per call; as path_of */
static void paths_drop(const void *group)
{
    for (path_entry_t **link = &s_paths; *link;) {
        path_entry_t *entry = *link;
        if (entry->group != group) { link = &entry->next; continue; }
        *link = entry->next;
#if LUMILANG_FRAME_LIST
        path_mesh_free(entry->mesh);
#endif
        free(entry);
    }
}

/* *at past the spaces and commas there. */
/* @cost O(len) per call; len <= the d text's */
static void path_skip(const char *text, unsigned length, unsigned *at)
{
    while (*at < length && (text[*at] == ' ' || text[*at] == ',' || text[*at] == '\n' || text[*at] == '\t' || text[*at] == '\r')) (*at)++;
}

/* The format's decimal after the separators at text[*at] (a sign, digits, a fraction; no exponent), *at past it; false if
 * none stands there. Single float, as the value language reads a number: a path's steps are 1/8192 of its view. */
/* @cost O(len) per number; len <= the d text's */
/* Single float (staged, tools/math-helpers.json): a path's d is read once per node, at a build or a patch's rebuild. @req FMT-30 */
static bool path_number(const char *text, unsigned length, unsigned *at, float *value)
{
    path_skip(text, length, at);
    const char *start = text + *at, *end = text + length, *digits = start + (start < end && *start == '+');
    lumilang_decimal_t number;
    const char *stop = lumilang_decimal_read(digits + (digits < end && *digits == '-'), end, &number);
    if (!stop || stop == digits || (stop < end && (*stop | 32) == 'e')) return false;
    bool negative;
    if (!lumilang_decimal_span(digits, (unsigned) (stop - digits), &number, &negative)) return false;   /* a lone sign or point */
    *value = number_of_text(digits, (unsigned) (stop - digits));
    *at = (unsigned) (stop - text);
    return true;
}

/* `value` on its view's axis from `origin` over `span`, in PATH_UNIT steps rounded to the nearest; false past four views. */
/* Single float, as path_number. @req FMT-30 */
static bool path_step(float value, float origin, float span, int16_t *step)
{
    float steps = (value - origin) * PATH_UNIT / span;
    if (!(steps >= -4.0f * PATH_UNIT && steps < 4.0f * PATH_UNIT)) return false;
    *step = (int16_t) lumilang_round_float(steps);
    return true;
}

/* Command letter `letter` as the next command: false for a letter that writes none, or one before any M but an M. */
static bool path_letter(char letter, bool open, int *command, const char **why)
{
    const char *known = memchr(PATH_LETTERS, letter, sizeof PATH_LETTERS - 1);
    if (!known) { *why = "a command other than M, L, C or Z"; return false; }
    *command = (int) (known - PATH_LETTERS);
    if (*command != PATH_MOVE && !open) { *why = "a command before any M"; return false; }
    return true;
}

/* `pairs` points at text[*at] into `entry` (NULL: only counted) over `view`, *point_count past them; false with `why`. */
/* @cost O(len) per command; len <= the d text's, pairs <= 3; bounded: the numbers advance one cursor through the text once */
/* Single float, as path_number. @req FMT-30 */
static bool path_points(const char *text, unsigned length, unsigned *at, const float *view, path_entry_t *entry, uint8_t pairs,
                        uint16_t *point_count, const char **why)
{
    for (uint8_t pair = 0; pair < pairs; pair++) {
        float x, y;
        int16_t step[2];
        if (!path_number(text, length, at, &x) || !path_number(text, length, at, &y)) { *why = "a missing or malformed number"; return false; }
        if (!path_step(x, view[0], view[2], &step[0]) || !path_step(y, view[1], view[3], &step[1])) {
            *why = "a point over four views from its view";
            return false;
        }
        if (entry) memcpy(entry->point + 2u * *point_count, step, sizeof step);
        ++*point_count;
    }
    return true;
}

/* `d` read into `entry` (NULL: only counted), over `view`: false with `why` and `*at` its place. */
/* @cost O(len) per read; len <= the d text's, commands <= 255; bounded: the skips and numbers advance one cursor through the text once */
/* Single float, as path_number. @req FMT-30 */
static bool path_read(const char *text, unsigned length, const float *view, path_entry_t *entry, uint16_t *commands,
                      uint16_t *points, const char **why, unsigned *at)
{
    int command = -1;
    uint16_t command_count = 0, point_count = 0;
    bool open = false;
    for (*at = 0;;) {
        path_skip(text, length, at);
        if (*at >= length) break;
        char letter = text[*at];
        if ((unsigned) ((letter | 32) - 'a') < 26u) {
            if (!path_letter(letter, open, &command, why)) return false;
            (*at)++;
            open = true;
        } else if (command < 0) {
            *why = "a number where a command belongs";
            return false;
        }
        if (!path_points(text, length, at, view, entry, PATH_PAIRS[command], &point_count, why)) return false;
        if (entry) ((uint8_t *) path_commands(entry))[command_count] = (uint8_t) command;
        if (++command_count > LUMILANG_PATH_COMMANDS_MAX) { *why = "more than 255 commands"; return false; }
        command = command == PATH_MOVE ? PATH_LINE : command == PATH_CLOSE ? -1 : command;   /* pairs after an M are lines */
    }
    if (!command_count) { *why = "no command"; return false; }
    *commands = command_count;
    *points = point_count;
    return true;
}

/* The least and greatest x (`axis` 0) or y (1) of `entry`'s points, in PATH_UNIT steps: its curves lie between them. */
/* @cost O(points) per call; points <= 3 a command */
static __attribute__((noinline)) void path_extent(const path_entry_t *entry, unsigned axis, int16_t *least, int16_t *most)
{
    *least = *most = entry->point[axis];
    for (uint16_t index = 1; index < entry->points; index++) {
        *least = LV_MIN(*least, entry->point[2u * index + axis]);
        *most = LV_MAX(*most, entry->point[2u * index + axis]);
    }
}

/* Path node `node` of `group` read once, for every instance of it: a malformed `d` or `view` is logged, counted and
 * draws nothing. */
/* @cost O(len) per node; as path_read */
/* Single float, as path_number; out of line so its compare is its own, not shape_init's. @req FMT-30 */
static __attribute__((noinline)) void path_keep(ctx_t *context, const void *group, lumiv_t node)
{
    if (path_of(group, node.h)) return;
    float view[4] = { 0, 0, 100, 100 };
    lumiv_t box = lumiv_get(node, LUMIK_VIEW);
    if (lumiv_len(box) == 4)
        for (unsigned side = 0; side < 4; side++) view[side] = lumiv_number(lumiv_at(box, side));
    unsigned length = 0, at = 0;
    const char *text = lumiv_span(lumiv_get(node, LUMIK_D), &length), *why = "no text";
    uint16_t commands = 0, points = 0;
    bool fits = view[2] > 0 && view[3] > 0;
    if (!fits) why = "a view of no width or height";
    else fits = text && path_read(text, length, view, NULL, &commands, &points, &why, &at);
    path_entry_t *entry = fits ? lumilang_malloc(offsetof(path_entry_t, point) + 4u * points + commands) : NULL;
    if (fits && !entry) return;   /* lumilang_malloc counted it: the build is refused for memory */
    if (!fits) {
        LUMILOG(W, 191, "a path's d holds %s at character %d; it is not drawn", why, (int) at);
        context->rep->ignored_props++;
        return;
    }
    path_entry_t head = { .next = s_paths, .group = group, .node = node.h, .points = points, .commands = (uint8_t) commands,
                              .even_odd = lumiv_vocab(lumiv_get(node, LUMIK_FILL_RULE)) == LUMIVV_EVEN_ODD };
    memcpy(entry, &head, offsetof(path_entry_t, point));   /* not `*entry =`: the allocation ends before the struct's tail padding may */
    path_read(text, length, view, entry, &commands, &points, &why, &at);
    path_extent(entry, 1, &entry->top, &entry->bottom);
    s_paths = entry;
}

/* A turned path's line: the four corners of what bounds its points as a polygon's, so the polygon's turn, ease and drawn
 * area serve it; its box's own where a point leaves the box, which cuts the path. @req UI-206 */
/* @cost O(points) per path; points <= 3 a command */
static void path_corners(line_draw_t *line, const path_entry_t *entry)
{
    int32_t bounds[4] = { 0, 0, PATH_UNIT, PATH_UNIT };   /* left, top, right, bottom */
    int16_t least = -1, most = 0;
    if (entry) path_extent(entry, 0, &least, &most);
    if (least >= 0 && most <= PATH_UNIT && entry->top >= 0 && entry->bottom <= PATH_UNIT)
        bounds[0] = least, bounds[1] = entry->top, bounds[2] = most, bounds[3] = entry->bottom;
    float *corners = line_src(line);
    for (unsigned edge = 0; edge < 4; edge++)   /* the first and third corner, percent of the box, from bits: no soft float on an esp32c3 @req FMT-30 */
        corners[edge + (edge & 2)] = fixed_to_float(bounds[edge] * 100, PATH_UNIT_BITS);
    corners[2] = corners[4], corners[3] = corners[1], corners[6] = corners[0], corners[7] = corners[5];
    line->n = PATH_CORNERS;
}

/* The turn a path's points take about the box centre: a polygon's cos and sin in Q27 (line_turn_q27()), unturned when not. */
typedef struct { int32_t cos_q27, sin_q27, centre_x, centre_y; bool turned; } path_turn_t;

/* `pairs` points at `point` (x, y in 1/256 px) turned by `turn` about its centre, as a polygon's point turns. */
/* @cost O(pairs) per command; pairs <= 3 */
static void path_turn_points(const path_turn_t *turn, int32_t *point, uint8_t pairs)
{
    for (uint8_t pair = 0; pair < pairs; pair++, point += 2) turn_about(turn->cos_q27, turn->sin_q27, turn->centre_x, turn->centre_y, &point[0], &point[1]);
}

/* How many times a cubic of control points `control` (1/256 px) is halved for its pieces to lie within PATH_TOLERANCE. */
static uint8_t path_depth(const int32_t *control)
{
    const int32_t *k = control;   // namecheck: ok the second differences read better over a one-letter array
    int32_t first = abs(k[0] - 2 * k[2] + k[4]) + abs(k[1] - 2 * k[3] + k[5]), second = abs(k[2] - 2 * k[4] + k[6]) + abs(k[3] - 2 * k[5] + k[7]);
    int32_t bend = LV_MAX(first, second) * 3 / 4;   /* a cubic leaves its chord by at most 3/4 of its largest second difference */
    uint8_t depth = 0;
    for (; depth < PATH_DEPTH_MAX && bend > PATH_TOLERANCE; depth++) bend >>= 2;   /* halving quarters it */
    return depth;
}

/* Whether rows `top` to `bottom` (1/256 px) miss the rows of `clip`, as path_edge() drops an edge. */
static inline bool path_rows_miss(int32_t top, int32_t bottom, const lv_area_t *clip)
{
    return (bottom + RAST_PX - 1) >> RAST_FX <= clip->y1 || top >> RAST_FX > clip->y2;
}

/* Whether a cubic of control points `control` (1/256 px) misses the rows of `clip`: it keeps to their hull. */
static bool path_hull_misses(const int32_t *control, const lv_area_t *clip)
{
    int32_t top = LV_MIN(LV_MIN(control[1], control[3]), LV_MIN(control[5], control[7]));
    int32_t bottom = LV_MAX(LV_MAX(control[1], control[3]), LV_MAX(control[5], control[7]));
    return path_rows_miss(top, bottom, clip);
}

/* The edge scratch, full, grown for `needed` edges and those in it kept, *room the edges it holds; NULL out of memory. */
static __attribute__((noinline)) rast_edge_t *path_grow(uint32_t needed, uint32_t *room)
{
    *room = needed + PATH_EDGES_MORE;
    return raster_edges(*room * (uint32_t) sizeof(rast_edge_t));
}

/* The edge from (x0, y0) to (x1, y1) as the polygon rasteriser's, stood at the clip's first row, into `edges` at *count, which has room,
 * none when it is level or misses the clip's; only counted, all of them, when `edges` is NULL. */
static void path_edge(rast_edge_t *edges, uint32_t *count, int32_t x0, int32_t y0, int32_t x1, int32_t y1, const lv_area_t *clip)
{
    int32_t top = LV_MIN(y0, y1), bottom = LV_MAX(y0, y1);
    if (edges) {   /* else counted whatever the clip, as a curve is: how coarse a path is drawn is no matter of the area repainted */
        if (top == bottom || path_rows_miss(top, bottom, clip)) return;
        if (LV_MIN(x0, x1) >> RAST_FX > clip->x2) return;   /* right of every column drawn: it covers none of them */
        rast_edge_init(&edges[*count], (rast_pt_t) { x0, y0 }, (rast_pt_t) { x1, y1 }, clip->y1);
        edges[*count].run = NULL;
    }
    (*count)++;
}

/* A cubic's 2^`depth` chords, their ends the curve's points at t = piece / 2^depth, each from its four Bernstein
 * weights in integers over the constant 32^3 (t in 1/32 whatever the depth: no variable 64-bit shift, FMT-30); no stack
 * of halves, and the last end is the curve's own. */
/* @cost O(pieces) per cubic; pieces = 2^depth <= 32 */
static void path_cubic(rast_edge_t *edges, uint32_t *count, const int32_t *control, uint8_t depth, const lv_area_t *clip)
{
    int32_t pieces = 1 << depth, stride = 32 >> depth, x = control[0], y = control[1];
    for (int32_t piece = 1; piece <= pieces; piece++) {
        int64_t done = piece * stride, rest = 32 - done;   /* t and 1 - t, in 1/32 */
        int64_t weight[4] = { rest * rest * rest, 3 * rest * rest * done, 3 * rest * done * done, done * done * done };
        int32_t to[2];
        for (int axis = 0; axis < 2; axis++) {
            int64_t sum = 1 << 14;   /* half of 32^3: rounds the division */
            for (int term = 0; term < 4; term++) sum += weight[term] * control[2 * term + axis];
            to[axis] = (int32_t) (sum >> 15);
        }
        path_edge(edges, count, x, y, to[0], to[1], clip);
        x = to[0];
        y = to[1];
    }
}

/* `entry` cut into edges for a box `area` (screen px) over the rows of `clip`, every curve `less` levels coarser than
 * its tolerance asks, into the scratch `edges`, grown a command at a time, or only counted (an upper bound) when `edges` is NULL;
 * how many, 0 when it could not grow. */
/* @cost O(commands x pieces) per cut; commands <= 255, pieces <= 32 a cubic; bounded: a cubic is cut into at most 32 pieces */
static uint32_t path_cut(const path_entry_t *entry, const lv_area_t *area, const path_turn_t *turn, uint8_t less, rast_edge_t *edges,
                         const lv_area_t *clip)
{
    int32_t width = area->x2 - area->x1 + 1, height = area->y2 - area->y1 + 1;
    int32_t left = area->x1 * RAST_PX, upper = area->y1 * RAST_PX;
    const uint8_t *codes = path_commands(entry);
    const int16_t *point = entry->point;
    int32_t x = 0, y = 0, start_x = 0, start_y = 0;
    uint32_t count = 0, room = edges ? s_raster_scratch.edge_bytes / sizeof *edges : UINT32_MAX;   /* the edges the scratch holds */
    bool open = false;
    for (uint16_t index = 0; index <= entry->commands; index++) {
        uint8_t code = index < entry->commands ? codes[index] : PATH_CLOSE;   /* the last contour closes as a Z would */
        int32_t control[8];   /* the current point, then the command's own in 1/256 px: PATH_UNIT steps x 256 / 8192 */
        control[0] = x;
        control[1] = y;
        for (unsigned at = 2; at < 2u + 2u * PATH_PAIRS[code]; at += 2, point += 2) {
            control[at] = left + ((point[0] * width + 16) >> 5);
            control[at + 1] = upper + ((point[1] * height + 16) >> 5);
        }
        if (turn->turned) path_turn_points(turn, control + 2, PATH_PAIRS[code]);   /* before a curve is cut: it stays smooth */
        if (code == PATH_CUBIC) {
            uint8_t depth = path_depth(control);
            depth = depth > less ? (uint8_t) (depth - less) : 0;
            if (!edges) count += 1u << depth;   /* counted whole, so `less` does not change with the band */
            else if (!path_hull_misses(control, clip)) {
                if (count + (1u << depth) > room && !(edges = path_grow(count + (1u << depth), &room))) return 0;
                path_cubic(edges, &count, control, depth, clip);
            }
            x = control[6];
            y = control[7];
            open = true;   /* a segment after a Z opens a contour at the last start */
        } else if (count >= room && !(edges = path_grow(count + 1, &room))) {
            return 0;
        } else if (code == PATH_LINE) {
            path_edge(edges, &count, x, y, control[2], control[3], clip);
            x = control[2];
            y = control[3];
            open = true;
        } else {   /* a move or a close ends the open contour where it began */
            if (open) path_edge(edges, &count, x, y, start_x, start_y, clip);
            open = code == PATH_MOVE;
            if (open) { start_x = control[2]; start_y = control[3]; }
            x = start_x;
            y = start_y;
        }
    }
    return count;
}

#if LUMILANG_FRAME_LIST
/* What path_depth() asks of a cubic whose view-step control points are `control`, drawn through the linear part of `map`. */
static uint8_t path_depth_mapped(const int16_t *control, const float map[6])
{
    float bend = 0;
    for (int which = 0; which < 2; which++) {
        const float across = (float) (control[2 * which] - 2 * control[2 * which + 2] + control[2 * which + 4]);
        const float down = (float) (control[2 * which + 1] - 2 * control[2 * which + 3] + control[2 * which + 5]);
        bend = fmaxf(bend, (fabsf(map[0] * across + map[1] * down) + fabsf(map[3] * across + map[4] * down)) * RAST_PX);
    }
    bend = bend * 3 / 4;
    uint8_t depth = 0;
    for (; depth < PATH_DEPTH_MAX && bend > PATH_TOLERANCE; depth++) bend /= 4;
    return depth;
}

/* (x, y) as point `count` of `points` (NULL: only counted); the count after it. */
static uint32_t path_put(float *points, uint32_t count, float x, float y)
{
    if (points) points[2 * count] = x, points[2 * count + 1] = y;
    return count + 1;
}

/* `entry`'s contours in view steps, closed as path_cut() closes them, each cubic in 2^depth[command] chords, into `points`
 * and `ends` (both NULL: only counted). */
/* @cost O(commands x pieces) per cut; commands <= 255, pieces <= 32 a cubic */
static void path_flattened(const path_entry_t *entry, const uint8_t *depth, float *points, uint32_t *ends, uint32_t *point_count, uint32_t *contour_count)
{
    const uint8_t *codes = path_commands(entry);
    const int16_t *point = entry->point;
    uint32_t count = 0, contours = 0;
    float x = 0, y = 0, start_x = 0, start_y = 0;
    bool open = false;
    for (uint16_t index = 0; index <= entry->commands; index++) {
        const uint8_t code = index < entry->commands ? codes[index] : PATH_CLOSE;   /* the last contour closes as a Z would */
        if (code == PATH_MOVE || code == PATH_CLOSE) {
            if (open && ends) ends[contours] = count;
            contours += open, open = false;
            x = start_x, y = start_y;
            if (code == PATH_CLOSE) continue;
            x = start_x = point[0], y = start_y = point[1];
            point += 2;
            count = path_put(points, count, x, y);
            open = true;
            continue;
        }
        if (!open) count = path_put(points, count, x, y);   /* a segment after a Z opens a contour at the last start */
        open = true;
        const int pieces = code == PATH_CUBIC ? 1 << depth[index] : 1;
        for (int piece = 1; piece <= pieces; piece++) {
            const float done = (float) piece / (float) pieces, rest = 1 - done;
            const float weight[4] = { rest * rest * rest, 3 * rest * rest * done, 3 * rest * done * done, done * done * done };
            if (code == PATH_LINE) count = path_put(points, count, point[0], point[1]);
            else count = path_put(points, count, weight[0] * x + weight[1] * point[0] + weight[2] * point[2] + weight[3] * point[4],
                                  weight[0] * y + weight[1] * point[1] + weight[2] * point[3] + weight[3] * point[5]);
        }
        point += 2 * PATH_PAIRS[code];
        x = point[-2], y = point[-1];
    }
    *point_count = count, *contour_count = contours;
}

/* View steps to layer pixels for a box `area` turned by `turn` about its centre, as path_cut() places a point. */
static void path_map(const lv_area_t *area, const path_turn_t *turn, float map[6])
{
    const float width = (float) (area->x2 - area->x1 + 1), height = (float) (area->y2 - area->y1 + 1);
    const float across = width / PATH_UNIT, down = height / PATH_UNIT, left = (float) area->x1, top = (float) area->y1;
    const float cosine = turn->turned ? (float) turn->cos_q27 / (float) (1 << 27) : 1, sine = turn->turned ? (float) turn->sin_q27 / (float) (1 << 27) : 0;
    const float centre_x = left + width / 2, centre_y = top + height / 2;
    map[0] = cosine * across, map[1] = -sine * down, map[2] = cosine * (left - centre_x) - sine * (top - centre_y) + centre_x;
    map[3] = sine * across, map[4] = cosine * down, map[5] = sine * (left - centre_x) + cosine * (top - centre_y) + centre_y;
}

/* Each cubic's halvings at this draw into `depth`, never fewer than the mesh's; whether any is more. */
/* @cost O(commands) per draw; commands <= 255 */
static bool path_depths_grew(const path_entry_t *entry, const float map[6], uint8_t *depth)
{
    const uint8_t *codes = path_commands(entry);
    const int16_t *point = entry->point;
    int16_t x = 0, y = 0, start_x = 0, start_y = 0;
    bool grew = !entry->mesh;
    for (uint16_t index = 0; index < entry->commands; index++) {
        const uint8_t code = codes[index];
        depth[index] = entry->mesh ? entry->mesh->depth[index] : 0;
        if (code == PATH_CLOSE) { x = start_x, y = start_y; continue; }
        if (code == PATH_CUBIC) {
            const int16_t control[8] = { x, y, point[0], point[1], point[2], point[3], point[4], point[5] };
            const uint8_t asked = path_depth_mapped(control, map);
            grew |= asked > depth[index];
            depth[index] = LV_MAX(depth[index], asked);
        }
        point += 2 * PATH_PAIRS[code];
        x = point[-2], y = point[-1];
        if (code == PATH_MOVE) start_x = x, start_y = y;
    }
    return grew;
}

/* `entry` over its box `area`, turned by `line`'s turn (NULL: none), as the list's triangles; false when they cannot be made. */
/* @cost O(commands x pieces) per cut, once a box outgrows the mesh's halvings, else O(commands) per draw; commands <= 255, pieces <= 32 */
static bool path_listed(path_entry_t *entry, const lv_area_t *area, const line_draw_t *line)
{
    path_turn_t turn = { .turned = false };
    if (line) turn.turned = line_turn_q27(line, &turn.cos_q27, &turn.sin_q27);
    float map[6];
    path_map(area, &turn, map);
    uint8_t depth[LUMILANG_PATH_COMMANDS_MAX];
    if (path_depths_grew(entry, map, depth)) {   /* cut again, finer: a box grown past what its curves were cut for */
        path_mesh_free(entry->mesh);
        entry->mesh = calloc(1, sizeof *entry->mesh + entry->commands);
        uint32_t point_count, contours;
        path_flattened(entry, depth, NULL, NULL, &point_count, &contours);
        float *points = entry->mesh ? malloc(sizeof *points * 2 * (point_count + 1)) : NULL;
        uint32_t *ends = points ? malloc(sizeof *ends * (contours + 1)) : NULL;
        bool made = ends != NULL;
        if (made) {
            memcpy(entry->mesh->depth, depth, entry->commands);
            path_flattened(entry, depth, points, ends, &point_count, &contours);
            made = lumilang_frame_mesh_cut(&entry->mesh->mesh, points, ends, contours, entry->even_odd ? FRAME_FILL_EVEN_ODD : FRAME_FILL_NONZERO);
            lumilang_frame_mesh_fitted(&entry->mesh->mesh);
        }
        free(points), free(ends);
        if (!made) {
            path_mesh_free(entry->mesh);
            entry->mesh = NULL;
            return false;
        }
    }
    return lumilang_frame_fill(&entry->mesh->mesh, map);
}
#endif

/* `entry` filled in `color` at `opa` over its box `area` (screen px), turned by `line`'s turn when it is a turned path's
 * (else NULL) and cut to `reach` (the box, or the turned box's bounds), within the layer's clip: its edges through the
 * polygon rasteriser's rows, the coverage folded by its fill rule. */
/* @cost O(rows x (edges + w)) per draw; rows <= 40 per band, edges <= 1024, w <= 800 px; bounded: an edge row writes only the cells that edge crosses */
static void path_fill(lv_layer_t *layer, const path_entry_t *entry, const lv_area_t *area, const line_draw_t *line, const lv_area_t *reach,
                      lv_color_t color, lv_opa_t opacity)
{
#if LUMILANG_FRAME_LIST
    if (lumilang_frame_fill_begin(layer, reach, lv_color_to_u32(color) & 0xFFFFFF, opacity) && path_listed((path_entry_t *) entry, area, line)) return;
#endif
    rast_target_t target;
    struct rast_pend pending = { 0 };
    if (!rast_target(layer, reach, color, opacity, NULL, &target)) return;   /* nothing of it in this pass */
    path_turn_t turn = { .turned = false };
    if (line) turn.turned = line_turn_q27(line, &turn.cos_q27, &turn.sin_q27);
    turn.centre_x = area->x1 * RAST_PX + (area->x2 - area->x1 + 1) * (RAST_PX / 2);   /* the polygon's pivot: the box centre */
    turn.centre_y = area->y1 * RAST_PX + (area->y2 - area->y1 + 1) * (RAST_PX / 2);
    if (!turn.turned) {   /* a path with no row in this band: no edge to cut */
        int32_t height = area->y2 - area->y1 + 1, upper = area->y1 * RAST_PX;
        if (path_rows_miss(upper + ((entry->top * height + 16) >> 5), upper + ((entry->bottom * height + 16) >> 5), &target.clip)) return;
    }
    uint8_t less = 0;
    uint32_t wanted = path_cut(entry, area, &turn, 0, NULL, &target.clip);
    while (wanted > LUMILANG_PATH_EDGES_MAX && less < PATH_DEPTH_MAX) wanted = path_cut(entry, area, &turn, ++less, NULL, &target.clip);
    rast_edge_t *cut = raster_edges(LV_MIN(wanted, PATH_EDGES_FIRST) * (uint32_t) sizeof *cut);
    if (!cut) return;   /* out of memory: not drawn */
    uint32_t edges = path_cut(entry, area, &turn, less, cut, &target.clip);
    rast_row_t row = { .lo = target.clip.x1, .hi = target.clip.x2, .cells = target.clip.x2 - target.clip.x1 + 1,
                       .even_odd = entry->even_odd, .hard = target.whole };
    if (!edges || !rast_scratch(row.cells)) return;
    cut = s_raster_scratch.edges;   /* it may have moved as it grew */
    row.acc = s_raster_scratch.cells;
    PIXEL_METER_CALL(s_pixel_meter_kind);
    target.pend = &pending;
    raster_rows(&row, &target, cut, cut + edges, 1);
    if (!target.bpp) rast_pend_flush(&target);
}
