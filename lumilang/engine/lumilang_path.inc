/* A `path` in a `shapes` group: its `d` read once into packed commands and points, cut into edges at the size it is
 * drawn and filled by covered area, several contours by `fill-rule`. A part of lumilang.c. @req UI-59 */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_path.inc is a part of lumilang.c, not a unit of its own"
#endif

#define LUMILANG_PATH_COMMANDS_MAX 255   /* lumilangcheck.js's PATH_COMMANDS_MAX: M, L, C and Z each count one */
#define LUMILANG_PATH_EDGES_MAX 1024     /* edges one draw cuts a path into (52 B each): past it every curve is cut coarser */
#define PATH_UNIT 8192                /* a point's steps across its view; a point lies within four views of it */
#define PATH_TOLERANCE (RAST_PX / 16) /* a curve's straight pieces stay within 1/16 px of it */
#define PATH_DEPTH_MAX 5              /* a curve is halved at most five times: 32 pieces */

enum { PATH_MOVE, PATH_LINE, PATH_CUBIC, PATH_CLOSE };
static const char PATH_LETTERS[] = "MLCZ";             /* by command: the letter `d` writes it with */
static const uint8_t PATH_PAIRS[] = { 1, 1, 3, 0 };   /* by command: the points it takes */

/* One path node of one group: its commands, a byte each, after its points, x and y in PATH_UNIT steps of its view. */
typedef struct path_entry {
    struct path_entry *next;
    const void *group;
    uint16_t node, commands, points;
    bool even_odd;
    int16_t point[];   /* 2 x points, then the commands as bytes */
} path_entry_t;
_Static_assert(sizeof(void *) != 4 || sizeof(path_entry_t) == 16, "a path costs 16 B, 4 B a point and 1 B a command on a 32-bit target");

static path_entry_t *s_paths;   /* every group's paths, a list: a screen holds a few */

static rast_edge_t *s_path_edges;   /* the polygon rasteriser's edges, kept while a path lives: a frame cuts into it, nothing allocated per draw */
static uint32_t s_path_edge_cap;

static inline const uint8_t *path_commands(const path_entry_t *entry) { return (const uint8_t *) (entry->point + 2u * entry->points); }

/* `group`'s path for document node `node`; NULL when it has none (its `d` refused). */
/* @cost O(paths) per call; bounded: the screen's path nodes */
static const path_entry_t *path_of(const void *group, uint16_t node)
{
    for (const path_entry_t *entry = s_paths; entry; entry = entry->next)
        if (entry->group == group && entry->node == node) return entry;
    return NULL;
}

/* `group`'s paths gone with it, and the edge room with the last path. */
/* @cost O(paths) per call; as path_of */
static void paths_drop(const void *group)
{
    for (path_entry_t **link = &s_paths; *link;) {
        path_entry_t *entry = *link;
        if (entry->group != group) { link = &entry->next; continue; }
        *link = entry->next;
        free(entry);
    }
    if (s_paths) return;
    free(s_path_edges);
    s_path_edges = NULL;
    s_path_edge_cap = 0;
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
    path_entry_t *entry = fits ? lumilang_malloc(sizeof *entry + 4u * points + commands) : NULL;
    if (fits && !entry) return;   /* lumilang_malloc counted it: the build is refused for memory */
    if (!fits) {
        LUMILOG(W, 191, "a path's d holds %s at character %d; it is not drawn", why, (int) at);
        context->rep->ignored_props++;
        return;
    }
    *entry = (path_entry_t) { .next = s_paths, .group = group, .node = node.h, .commands = commands, .points = points,
                              .even_odd = lumiv_vocab(lumiv_get(node, LUMIK_FILL_RULE)) == LUMIVV_EVEN_ODD };
    path_read(text, length, view, entry, &commands, &points, &why, &at);
    s_paths = entry;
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

/* The edge from (x0, y0) to (x1, y1) as the polygon rasteriser's, stood at the clip's first row, into `edges` at *count,
 * or only counted when `edges` is NULL; none when it is level or its rows miss the clip's. */
static void path_edge(rast_edge_t *edges, uint32_t *count, int32_t x0, int32_t y0, int32_t x1, int32_t y1, const lv_area_t *clip)
{
    int32_t top = LV_MIN(y0, y1), bottom = LV_MAX(y0, y1);
    if (top == bottom || (bottom + RAST_PX - 1) >> RAST_FX <= clip->y1 || top >> RAST_FX > clip->y2) return;
    if (edges) {
        if (*count >= s_path_edge_cap) return;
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
 * its tolerance asks, into `edges`, or only counted (an upper bound) when `edges` is NULL; how many. */
/* @cost O(commands x pieces) per cut; commands <= 255, pieces <= 32 a cubic; bounded: a cubic is cut into at most 32 pieces */
static uint32_t path_cut(const path_entry_t *entry, const lv_area_t *area, uint8_t less, rast_edge_t *edges, const lv_area_t *clip)
{
    int32_t width = area->x2 - area->x1 + 1, height = area->y2 - area->y1 + 1;
    int32_t left = area->x1 * RAST_PX, upper = area->y1 * RAST_PX;
    const uint8_t *codes = path_commands(entry);
    const int16_t *point = entry->point;
    int32_t x = 0, y = 0, start_x = 0, start_y = 0;
    uint32_t count = 0;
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
        if (code == PATH_CUBIC) {
            uint8_t depth = path_depth(control);
            depth = depth > less ? (uint8_t) (depth - less) : 0;
            if (edges) path_cubic(edges, &count, control, depth, clip);
            else count += 1u << depth;
            x = control[6];
            y = control[7];
            open = true;   /* a segment after a Z opens a contour at the last start */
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

/* `entry` filled in `color` at `opa` over its box `area` (screen px), within the layer's clip: its edges through the
 * polygon rasteriser's rows, the coverage folded by its fill rule. */
/* @cost O(rows x (edges + w)) per draw; rows <= 40 per band, edges <= 1024, w <= 800 px; bounded: an edge row writes only the cells that edge crosses */
static void path_fill(lv_layer_t *layer, const path_entry_t *entry, const lv_area_t *area, lv_color_t color, lv_opa_t opacity)
{
    rast_target_t target;
    struct rast_pend pending = { 0 };
    if (!rast_target(layer, area, color, opacity, NULL, &target)) return;   /* nothing of it in this pass */
    uint8_t less = 0;
    uint32_t wanted = path_cut(entry, area, 0, NULL, &target.clip);
    while (wanted > LUMILANG_PATH_EDGES_MAX && less < PATH_DEPTH_MAX) wanted = path_cut(entry, area, ++less, NULL, &target.clip);
    if (wanted > s_path_edge_cap) {   /* grown to the largest path drawn, then kept */
        rast_edge_t *grown = realloc(s_path_edges, wanted * sizeof *grown);
        if (!grown) return;   /* out of memory: not drawn */
        s_path_edges = grown;
        s_path_edge_cap = wanted;
    }
    uint32_t edges = path_cut(entry, area, less, s_path_edges, &target.clip);
    rast_row_t row = { .lo = target.clip.x1, .hi = target.clip.x2, .cells = target.clip.x2 - target.clip.x1 + 1,
                       .even_odd = entry->even_odd, .hard = target.whole };
    if (!edges || !rast_scratch(row.cells)) return;
    row.acc = s_rast_acc;
    PIXEL_METER_CALL(s_pixel_meter_kind);
    target.pend = &pending;
    rast_rows(&row, &target, s_path_edges, (uint16_t) edges, 1);
    if (!target.bpp) rast_pend_flush(&target);
}
