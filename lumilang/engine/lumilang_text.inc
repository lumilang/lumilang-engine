/* The object a text node becomes: an lv_obj that draws its text through lv_draw_label, ~100 B of pool under lv_label;
 * or a run its `row` or `col` lays out and draws, with no object at all (#3183). @req CAP-1 @req UI-7 */
/* Hazard: wrap, size and "..." follow lv_label.c of LVGL 9.6 (get_label_flags, refr_text, get_letter_on); re-check on an LVGL bump. */

#define TEXT_DOTS_NONE  0xFFFFu   /* the whole text fits */
#define TEXT_DOTS_STALE 0xFFFEu   /* text, style or size moved since "..." was placed */
#define TEXT_DOT_COUNT  3         /* lv_label's LV_LABEL_DOT_NUM */

_Static_assert(LUMILANG_TEXT_SCRATCH >= LUMILANG_TEXT_MAX + TEXT_DOT_COUNT, "a cut text and its dots");
/* A cut text as drawn, shared with the dump's field text and a formatted text: all run on the LVGL task, and
 * lv_draw_label copies it (text_local). */
char lumilang_text_scratch[LUMILANG_TEXT_SCRATCH];

/* A `text-align` word as LVGL's alignment: `center` centred, `end` right, anything else (or none) left. */
static lv_text_align_t text_align_of(lumiv_t value)
{
    int word = lumiv_vocab(value);
    return word == LUMIVV_CENTER ? LV_TEXT_ALIGN_CENTER : word == LUMIVV_END ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT;
}


typedef struct {
    lv_obj_t base;
    char *text;               /* lv_malloc'd, never NULL once constructed */
    lv_point_t size;          /* the text measured at `size_width`, the cache a patch and a draw share */
    int32_t size_width;       /* the width `size` was measured at; -1 when text or style moved since */
    uint16_t dots_at;         /* the byte "..." replaces from, or TEXT_DOTS_NONE / TEXT_DOTS_STALE */
    uint8_t mode;             /* LUMIVV_WRAP, LUMIVV_CLIP or LUMIVV_ELLIPSIS */
} lumilang_text_t;

_Static_assert(offsetof(lumilang_text_t, text) == sizeof(lv_obj_t), "lvmock's lv_label_get_text() reads the string that follows the lv_obj_t");

static void text_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    text_object->text = lv_strdup("");
    text_object->size_width = -1;
    text_object->dots_at = TEXT_DOTS_STALE;
    text_object->mode = LUMIVV_WRAP;
    lv_obj_set_clickable(object, false);
}

static void text_release(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    lv_free(text_object->text);
    text_object->text = NULL;
}

static const char *text_string(const lumilang_text_t *text_object) { return text_object->text ? text_object->text : ""; }

/* lv_label's get_label_flags(): clip never wraps (its expand), and a width that hugs, unbounded, need not. */
static void text_attributes_of(lv_text_attributes_t *attributes, int32_t letter_space, int32_t line_space, bool hugs_unbounded, int mode,
                               int32_t max_width)
{
    *attributes = (lv_text_attributes_t) { 0 };
    attributes->letter_space = letter_space;
    attributes->line_space = line_space;
    attributes->max_width = max_width;
    if (hugs_unbounded) attributes->text_flags = LV_TEXT_FLAG_FIT;
    if (mode == LUMIVV_CLIP) attributes->text_flags |= LV_TEXT_FLAG_EXPAND;
}

static void text_attributes(lv_obj_t *object, lv_text_attributes_t *attributes, int32_t max_width)
{
    bool hugs_unbounded = lv_obj_get_style_width(object, LV_PART_MAIN) == LV_SIZE_CONTENT && !object->w_layout
                          && lv_obj_get_style_max_width(object, LV_PART_MAIN) == LV_COORD_MAX;
    text_attributes_of(attributes, lv_obj_get_style_text_letter_space(object, LV_PART_MAIN), lv_obj_get_style_text_line_space(object, LV_PART_MAIN),
                       hugs_unbounded, ((lumilang_text_t *) object)->mode, max_width);
}

/* The text's size at `width`. Greedy wrap: a size measured at a wider width that fits `width` is the same size. */
static lv_point_t text_size_at(lv_obj_t *object, int32_t width)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    if (text_object->size_width >= 0 && (width == text_object->size_width || (text_object->size.x <= width && width <= text_object->size_width))) return text_object->size;
    lv_text_attributes_t attributes;
    text_attributes(object, &attributes, width);
    lv_text_get_size_attributes(&text_object->size, text_string(text_object), lv_obj_get_style_text_font(object, LV_PART_MAIN), &attributes);
    text_object->size_width = width;
    return text_object->size;
}

/* A text laid out in a box, apart from whatever object holds it: what "..." placement reads. */
typedef struct {
    const char *text;
    const lv_font_t *font;
    int32_t width, height;    /* the content box */
    lv_text_align_t align;    /* resolved: no AUTO */
} text_box_t;

/* The line of the box's text that height `at_y` falls in: where it ends, and where it starts in `*line_start`. */
/* @cost O(bytes) per cut; bytes = the text length, as lv_label get_letter_on */
static uint32_t text_line_on(const text_box_t *box, lv_text_attributes_t *attributes, int32_t at_y, uint32_t *line_start)
{
    const char *text = box->text;
    const lv_font_t *font = box->font;
    int32_t letter = lv_font_get_line_height(font), y = 0;
    uint32_t start = 0, next_line = 0;
    while (text[start] != '\0') {
        if (y + letter + attributes->line_space + letter > box->height) attributes->text_flags |= LV_TEXT_FLAG_BREAK_ALL;
        next_line += lv_text_get_next_line(&text[start], LV_TEXT_LEN_MAX, font, NULL, attributes);
        if (at_y <= y + letter) {
            uint32_t back = next_line;
            if (lv_text_encoded_prev(text, &back) != '\n' && text[next_line] == '\0') next_line++;
            break;
        }
        y += letter + attributes->line_space;
        start = next_line;
    }
    *line_start = start;
    return next_line;
}

/* lv_label_get_letter_on() with no bidi or recolor: the byte under `at`, relative to the content box. */
/* @cost O(bytes) per cut; bytes = the text length, as lv_label get_letter_on */
static uint32_t text_letter_on(const text_box_t *box, lv_text_attributes_t *attributes, lv_point_t at)
{
    const char *text = box->text;
    const lv_font_t *font = box->font;
    uint32_t line_start, next_line = text_line_on(box, attributes, at.y, &line_start);
    int32_t x = 0;
    if (box->align == LV_TEXT_ALIGN_CENTER || box->align == LV_TEXT_ALIGN_RIGHT) {
        int32_t line = lv_text_get_line_width(&text[line_start], next_line - line_start, font, attributes);
        x += box->align == LV_TEXT_ALIGN_CENTER ? box->width / 2 - line / 2 : box->width - line;
    }
    uint32_t index = 0, at_index = 0;
    while (next_line > 0 && index + line_start < next_line) {
        uint32_t code, code_next;
        lv_text_encoded_letter_next_2(&text[line_start], &code, &code_next, &index);
        int32_t glyph = lv_font_get_glyph_width(font, code, code_next);
        if (at.x < x + glyph || index + line_start == next_line || text[at_index + line_start] == '\0') {
            index = at_index;
            break;
        }
        x += glyph + attributes->letter_space;
        at_index = index;
    }
    return lv_text_encoded_get_char_id(&text[line_start], index) + lv_text_encoded_get_char_id(text, line_start);
}

/* Whether a text of `size` stands whole in a box `height` high: no "..." to place. */
/* @cost O(bytes) per call; as lv_text_get_encoded_length, reached only for a text taller than its box */
static bool text_whole(const char *text, const lv_font_t *font, int32_t height, lv_point_t size)
{
    return size.y <= height || size.y <= lv_font_get_line_height(font) || lv_text_get_encoded_length(text) <= TEXT_DOT_COUNT;
}

/* Where "..." begins in an ellipsis text taller than its box (not text_whole()), as lv_label_refr_text() places it;
 * `pad`, the box's top-left padding, which lv_label_get_letter_on() takes the point as. */
/* @cost O(bytes) per cut; as text_letter_on */
static uint16_t text_dots_in(const text_box_t *box, lv_text_attributes_t *attributes, lv_point_t pad)
{
    int32_t letter = lv_font_get_line_height(box->font);
    lv_point_t at = { box->width - (lv_font_get_glyph_width(box->font, '.', '.') + attributes->letter_space) * TEXT_DOT_COUNT,
                      box->height };
    int32_t over = at.y % (letter + attributes->line_space);
    at.y = over >= letter ? at.y - over + letter : at.y - over - attributes->line_space;
    at.x -= pad.x;
    at.y -= pad.y;
    uint32_t byte = lv_text_encoded_get_byte_id(box->text, text_letter_on(box, attributes, at));
    size_t length = strlen(box->text);
    while (byte + TEXT_DOT_COUNT > length || byte >= LUMILANG_TEXT_MAX) lv_text_encoded_prev(box->text, &byte);   /* the copy's bound */
    return (uint16_t) byte;
}

/* Where "..." begins in an ellipsis text object taller than its box. */
/* @cost O(bytes) per cut; as text_letter_on */
static uint16_t text_dots_of(lv_obj_t *object, lv_point_t size)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    const char *text = text_string(text_object);
    const lv_font_t *font = lv_obj_get_style_text_font(object, LV_PART_MAIN);
    int32_t height = lv_obj_get_content_height(object);
    if (text_object->mode != LUMIVV_ELLIPSIS || text_whole(text, font, height, size)) return TEXT_DOTS_NONE;
    text_box_t box = { text, font, lv_obj_get_content_width(object), height, lv_obj_calculate_style_text_align(object, LV_PART_MAIN, text) };
    lv_text_attributes_t attributes;
    text_attributes(object, &attributes, box.width);
    lv_point_t pad = { lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_top(object, LV_PART_MAIN) };
    return text_dots_in(&box, &attributes, pad);
}

/* The size at the content width, and "..." placed if it went stale: what a draw and a look read. */
/* @cost O(bytes) per text, style or size change, else O(1); as text_letter_on */
static lv_point_t text_settle(lv_obj_t *object)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    lv_point_t size = text_size_at(object, lv_obj_get_content_width(object));
    if (text_object->dots_at == TEXT_DOTS_STALE) text_object->dots_at = text_dots_of(object, size);
    return size;
}

/* lv_label's LV_EVENT_GET_SELF_SIZE, with max_height standing in for its max_lines. */
static void text_self_size(lv_obj_t *object, lv_point_t *self_size)
{
    int32_t width = lv_obj_get_style_width(object, LV_PART_MAIN) == LV_SIZE_CONTENT && !object->w_layout
                  ? LV_COORD_MAX : lv_obj_get_content_width(object);
    lv_point_t size = text_size_at(object, LV_MIN(width, lv_obj_get_style_max_width(object, LV_PART_MAIN)));
    size.y = LV_MIN(size.y, lv_obj_get_style_max_height(object, LV_PART_MAIN));
    self_size->x = LV_MAX(self_size->x, size.x);
    self_size->y = LV_MAX(self_size->y, size.y);
}

/* `text` as drawn: cut at `dots_at` with "..." into lumilang_text_scratch when it is. */
static const char *text_cut(const char *text, uint16_t dots_at)
{
    if (dots_at >= TEXT_DOTS_STALE) return text;
    memcpy(lumilang_text_scratch, text, dots_at);
    memcpy(lumilang_text_scratch + dots_at, "...", TEXT_DOT_COUNT + 1);
    return lumilang_text_scratch;
}

static const char *text_shown(lumilang_text_t *text_object) { return text_cut(text_string(text_object), text_object->dots_at); }

/* lv_label's draw_main() for WRAP, CLIP and DOTS. */
/* @cost O(bytes) per draw of a text; as text_settle */
static void text_draw(lv_obj_t *object, lv_layer_t *layer)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    lv_point_t size = text_settle(object);
    lv_area_t box, clip;
    lv_obj_get_content_coords(object, &box);
    if (!lv_area_intersect(&clip, &box, &layer->_clip_area)) return;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.text_size = size;
    lv_text_attributes_t attributes;
    text_attributes(object, &attributes, 0);
    label.flag = attributes.text_flags;
    lv_obj_init_draw_label_dsc(object, LV_PART_MAIN, &label);
    label.text = text_shown(text_object);
    if (label.text == lumilang_text_scratch) label.text_local = 1;   /* the draw task outlives the next cut text */
    else label.text_static = 1;
    lv_bidi_calculate_align(&label.align, &label.bidi_dir, label.text);
    if (text_object->mode == LUMIVV_WRAP) box.y2 = object->coords.y2;
    const lv_area_t clip_was = layer->_clip_area;
    if (text_object->mode == LUMIVV_CLIP) layer->_clip_area = clip;
    else if (label.base.drop_shadow_opa == 0) layer->_clip_area.y2 = clip.y2;
    lv_draw_label(layer, &label, &box);
    layer->_clip_area = clip_was;
}

/* As lv_label marks itself: a text whose box hugs it lays out again. */
static void text_relayout(lv_obj_t *object)
{
    if (lv_obj_is_style_any_width_content(object) || lv_obj_is_style_any_height_content(object)) lv_obj_mark_layout_as_dirty(object);
}

/* @cost O(bytes) per event; as text_settle */
static void text_event(const lv_obj_class_t *object_class, lv_event_t *event)
{
    if (lv_obj_event_base(object_class, event) != LV_RESULT_OK) return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *object = lv_event_get_current_target(event);
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    if (code == LV_EVENT_STYLE_CHANGED) {
        text_object->size_width = -1;
        text_object->dots_at = TEXT_DOTS_STALE;
    } else if (code == LV_EVENT_SIZE_CHANGED) {
        text_object->dots_at = TEXT_DOTS_STALE;
        text_relayout(object);   /* a new width can change the height its text needs */
    } else if (code == LV_EVENT_GET_SELF_SIZE) {
        text_self_size(object, lv_event_get_param(event));
    } else if (code == LV_EVENT_DRAW_MAIN) {
        text_draw(object, lv_event_get_layer(event));
    }
}

static const lv_obj_class_t lumilang_text_class = {
    .base_class = &lv_obj_class,
    .constructor_cb = text_init,
    .destructor_cb = text_release,
    .event_cb = text_event,
    .width_def = LV_SIZE_CONTENT,
    .height_def = LV_SIZE_CONTENT,
    .instance_size = sizeof(lumilang_text_t),
    .name = "lumilang_text",
};

/* ---- texts their parent lays out and draws: no object each (#3183) ---- */
/* A `row` or `col` whose children are all plain texts holds them as runs: it measures them for its own size, places
 * them as LVGL's flex places one track (lv_flex.c of LVGL 9.6: flex_update, children_repos, place_content; re-check on
 * an LVGL bump) and draws them after its own main draw, where LVGL draws a child. The run stands for the text object
 * lumilang_build.inc's build_runs() leaves out: content sized, ELLIPSIS, one line high. */

#define RUN_FONT  1u   /* `font` is its class's, else the parent's */
#define RUN_COLOR 2u   /* `color` is its class's, else the parent's */
#define RUN_ALIGN 4u   /* `align` is its own, else the parent's */

/* One text a parent draws. `marker` first: an fp entry holds a run where it holds a widget, and text_run_is() tells them
 * apart by it, as lv_obj_check_type() reads a widget's class there. */
typedef struct {
    const void *marker;       /* &s_run_marker */
    char *text;               /* lv_malloc'd; NULL reads as "" (no pool for it) */
    const char *id;           /* the dump's name, from the names arena; NULL: none */
    const lv_font_t *font;    /* RUN_FONT's */
    lv_color_t color;         /* RUN_COLOR's */
    uint8_t own;              /* RUN_* */
    uint8_t align;            /* RUN_ALIGN's lv_text_align_t */
    uint8_t index;            /* in its block: the way back to its parent */
    uint16_t dots_at;         /* as lumilang_text_t's */
    int16_t min_width, max_height;   /* the text object's (`reserve`; one line), fixed at build */
    int16_t x, y, width, height;     /* its box, from the parent's top-left */
    int16_t text_width, text_height; /* its text measured; text_height < 0: not since it or the parent's text style moved */
} text_run_t;

/* A parent's runs, the user data of its one event callback. */
typedef struct {
    lv_obj_t *host;
    const lv_font_t *font;    /* the parent's text font and spacing the sizes were measured in */
    int16_t letter_space, line_space;
    uint8_t count;
    bool row;
    text_run_t run[];
} text_runs_t;

#define TEXT_RUNS_MAX 64   /* a block's index is a byte; a parent with more children keeps their objects */

static const char s_run_marker = 0;

static bool text_run_is(const void *handle) { return handle && *(const void *const *) handle == &s_run_marker; }

static text_runs_t *text_run_block(text_run_t *run)
{
    return (text_runs_t *) ((char *) (run - run->index) - offsetof(text_runs_t, run));
}

static const char *run_text(const text_run_t *run) { return run->text ? run->text : ""; }

static const lv_font_t *run_font(const text_runs_t *runs, const text_run_t *run)
{
    return run->own & RUN_FONT ? run->font : lv_obj_get_style_text_font(runs->host, LV_PART_MAIN);
}

/* As text_attributes() reads a text object a run stands for: content sized, so FIT; ELLIPSIS, so no EXPAND. */
static void run_attributes(const text_runs_t *runs, lv_text_attributes_t *attributes, int32_t max_width)
{
    text_attributes_of(attributes, lv_obj_get_style_text_letter_space(runs->host, LV_PART_MAIN),
                       lv_obj_get_style_text_line_space(runs->host, LV_PART_MAIN), true, LUMIVV_ELLIPSIS, max_width);
}

static lv_text_align_t run_align(const text_runs_t *runs, const text_run_t *run)
{
    if (run->own & RUN_ALIGN) return run->align == LV_TEXT_ALIGN_AUTO ? LV_TEXT_ALIGN_LEFT : (lv_text_align_t) run->align;
    return lv_obj_calculate_style_text_align(runs->host, LV_PART_MAIN, run_text(run));
}

/* The size the text object took: text_self_size() at an unbounded width, then LVGL's min and max clamp. */
/* @cost O(bytes) per text or text style change, else O(1); as lv_text_get_size */
static void run_measure(const text_runs_t *runs, text_run_t *run)
{
    if (run->text_height >= 0) return;
    lv_text_attributes_t attributes;
    run_attributes(runs, &attributes, LV_COORD_MAX);
    lv_point_t size;
    lv_text_get_size_attributes(&size, run_text(run), run_font(runs, run), &attributes);
    run->text_width = (int16_t) size.x;
    run->text_height = (int16_t) size.y;
    run->width = (int16_t) LV_MAX(size.x, run->min_width);
    run->height = (int16_t) LV_MIN(size.y, run->max_height);
    run->dots_at = TEXT_DOTS_STALE;
}

/* "..." placed, as text_settle() places it in the object's box. */
/* @cost O(bytes) per text change, else O(1); as text_dots_in */
static void run_settle(const text_runs_t *runs, text_run_t *run)
{
    if (run->dots_at != TEXT_DOTS_STALE) return;
    run->dots_at = TEXT_DOTS_NONE;
    if (text_whole(run_text(run), run_font(runs, run), run->height, (lv_point_t) { run->text_width, run->text_height })) return;
    text_box_t box = { run_text(run), run_font(runs, run), run->width, run->height, run_align(runs, run) };
    lv_text_attributes_t attributes;
    run_attributes(runs, &attributes, run->width);
    run->dots_at = text_dots_in(&box, &attributes, (lv_point_t) { 0, 0 });
}

static void run_area(const text_runs_t *runs, const text_run_t *run, lv_area_t *area)
{
    area->x1 = runs->host->coords.x1 + run->x;
    area->y1 = runs->host->coords.y1 + run->y;
    area->x2 = area->x1 + run->width - 1;
    area->y2 = area->y1 + run->height - 1;
}

/* lv_flex.c's place_content(). */
static void runs_place(lv_flex_align_t place, int32_t max_size, int32_t content_size, int32_t count, int32_t *start, int32_t *gap)
{
    if (count <= 1 && (place == LV_FLEX_ALIGN_SPACE_AROUND || place == LV_FLEX_ALIGN_SPACE_EVENLY)) place = LV_FLEX_ALIGN_CENTER;
    switch (place) {
    case LV_FLEX_ALIGN_CENTER: *gap = 0; *start += (max_size - content_size) / 2; break;
    case LV_FLEX_ALIGN_END: *gap = 0; *start += max_size - content_size; break;
    case LV_FLEX_ALIGN_SPACE_BETWEEN: if (count > 1) *gap = (max_size - content_size) / (count - 1); break;
    case LV_FLEX_ALIGN_SPACE_AROUND: *gap += (max_size - content_size) / count; *start += *gap / 2; break;
    case LV_FLEX_ALIGN_SPACE_EVENLY: *gap = (max_size - content_size) / (count + 1); *start += *gap; break;
    default: *gap = 0; break;
    }
}

static int32_t runs_gap(const text_runs_t *runs)
{
    return runs->row ? lv_obj_get_style_pad_column(runs->host, LV_PART_MAIN) : lv_obj_get_style_pad_row(runs->host, LV_PART_MAIN);
}

/* The runs side by side along the track with `gap` between, and the widest across it; each measured first. */
/* @cost O(runs) per call, measuring a run whose text moved; runs <= TEXT_RUNS_MAX; bounded: a run measures once per text */
static void runs_extent(text_runs_t *runs, int32_t gap, int32_t *along, int32_t *across)
{
    *along = *across = 0;
    for (int run_index = 0; run_index < runs->count; run_index++) {
        text_run_t *run = &runs->run[run_index];
        run_measure(runs, run);
        *along += (runs->row ? run->width : run->height) + (run_index ? gap : 0);
        *across = LV_MAX(*across, runs->row ? run->height : run->width);
    }
}

/* The parent's track place; a track that hugs its runs squeezes, and any place reads as START. */
static lv_flex_align_t runs_track_place(const text_runs_t *runs)
{
    lv_obj_t *host = runs->host;
    bool hugs = runs->row ? lv_obj_get_style_height(host, LV_PART_MAIN) == LV_SIZE_CONTENT && !host->h_layout
                          : lv_obj_get_style_width(host, LV_PART_MAIN) == LV_SIZE_CONTENT && !host->w_layout;
    return hugs ? LV_FLEX_ALIGN_START : lv_obj_get_style_flex_track_place(host, LV_PART_MAIN);
}

/* A run moved to `x`, `y`; with `invalidate` it repaints where it was and where it is. */
static void run_move(text_runs_t *runs, text_run_t *run, int32_t x, int32_t y, bool invalidate)
{
    x = LV_CLAMP(INT16_MIN, x, INT16_MAX);   /* a track past 32767 px is off every panel: it stays there */
    y = LV_CLAMP(INT16_MIN, y, INT16_MAX);
    if (x == run->x && y == run->y) return;
    lv_area_t was, now;
    run_area(runs, run, &was);
    run->x = (int16_t) x;
    run->y = (int16_t) y;
    if (!invalidate) return;
    run_area(runs, run, &now);
    lv_obj_invalidate_area(runs->host, &was);
    lv_obj_invalidate_area(runs->host, &now);
}

/* Every run placed in the parent's content box as one flex track. Never wraps, no grow, no margins: build_runs() takes
 * none. */
/* @cost O(runs) per call, measuring a run whose text moved; runs <= TEXT_RUNS_MAX; bounded: as runs_extent */
static void runs_lay(text_runs_t *runs, bool invalidate)
{
    lv_obj_t *host = runs->host;
    lv_area_t content;
    lv_obj_get_content_coords(host, &content);
    bool row = runs->row;
    int32_t gap = runs_gap(runs), main_sum, cross_max;
    runs_extent(runs, gap, &main_sum, &cross_max);
    lv_flex_align_t track_place = runs_track_place(runs);
    int32_t cross_at = 0, unused = 0, main_at = 0, main_gap = 0;
    if (track_place != LV_FLEX_ALIGN_START)
        runs_place(track_place, row ? lv_area_get_height(&content) : lv_area_get_width(&content), cross_max, 1, &cross_at, &unused);
    runs_place(lv_obj_get_style_flex_main_place(host, LV_PART_MAIN), row ? lv_area_get_width(&content) : lv_area_get_height(&content),
               main_sum, runs->count, &main_at, &main_gap);
    lv_flex_align_t cross_place = lv_obj_get_style_flex_cross_place(host, LV_PART_MAIN);
    int32_t left = content.x1 - host->coords.x1, top = content.y1 - host->coords.y1;
    for (int run_index = 0; run_index < runs->count; run_index++) {
        text_run_t *run = &runs->run[run_index];
        int32_t cross = row ? run->height : run->width, offset = 0;
        if (cross_place == LV_FLEX_ALIGN_CENTER) offset = (((cross_max + 1) & ~1) - cross) / 2;
        else if (cross_place == LV_FLEX_ALIGN_END) offset = cross_max - cross;
        run_move(runs, run, left + (row ? main_at : cross_at + offset), top + (row ? cross_at + offset : main_at), invalidate);
        main_at += (row ? run->width : run->height) + gap + main_gap;
    }
}

/* The parent's own size, as LVGL sums a flex track of its children: the runs side by side along it, the widest across. */
/* @cost O(runs) per call; runs <= TEXT_RUNS_MAX; bounded: as runs_extent */
static void runs_self_size(text_runs_t *runs, lv_point_t *self)
{
    int32_t along, across;
    runs_extent(runs, runs_gap(runs), &along, &across);
    self->x = LV_MAX(self->x, runs->row ? along : across);
    self->y = LV_MAX(self->y, runs->row ? across : along);
}

/* `label` drawn into `box` with the layer clipped to `clip`, its text's alignment taken from its bidi direction. */
/* @cost O(bytes) per draw; as lv_draw_label */
static void draw_label_clipped(lv_layer_t *layer, lv_draw_label_dsc_t *label, const lv_area_t *box, const lv_area_t *clip)
{
    lv_bidi_calculate_align(&label->align, &label->bidi_dir, label->text);
    const lv_area_t clip_was = layer->_clip_area;
    layer->_clip_area = *clip;
    lv_draw_label(layer, label, box);
    layer->_clip_area = clip_was;
}

/* text_draw() of the object the run stands for, with lv_obj_init_draw_label_dsc()'s reads made on the parent, where the
 * object inherited them; the object had no opacity, recolour, filter or shadow of its own. */
/* @cost O(bytes) per draw of a run; as lv_draw_label */
static void run_draw(text_runs_t *runs, text_run_t *run, lv_layer_t *layer, const lv_area_t *kids)
{
    lv_obj_t *host = runs->host;
    lv_area_t box, clip;
    run_area(runs, run, &box);
    if (!lv_area_intersect(&clip, &box, kids)) return;
    run_settle(runs, run);
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.base.obj = host;
    label.base.part = LV_PART_MAIN;
    label.text_size = (lv_point_t) { run->text_width, run->text_height };
    label.flag = LV_TEXT_FLAG_FIT;
    label.opa = lv_obj_get_style_text_opa(host, LV_PART_MAIN);
    if (layer->opa < LV_OPA_MAX) label.opa = LV_OPA_MIX2(label.opa, layer->opa);
    if (label.opa <= LV_OPA_MIN) return;
    lv_color_t color = run->own & RUN_COLOR ? run->color : lv_obj_get_style_text_color(host, LV_PART_MAIN);
    label.color = lv_color_mix(lv_color_make(layer->recolor.red, layer->recolor.green, layer->recolor.blue), color, layer->recolor.alpha);
    label.letter_space = lv_obj_get_style_text_letter_space(host, LV_PART_MAIN);
    label.line_space = lv_obj_get_style_text_line_space(host, LV_PART_MAIN);
    label.decor = lv_obj_get_style_text_decor(host, LV_PART_MAIN);
    label.font = run_font(runs, run);
    label.align = run->own & RUN_ALIGN ? (lv_text_align_t) run->align : lv_obj_get_style_text_align(host, LV_PART_MAIN);
    label.text = text_cut(run_text(run), run->dots_at);
    if (label.text == lumilang_text_scratch) label.text_local = 1;   /* the draw task outlives the next cut text */
    else label.text_static = 1;
    draw_label_clipped(layer, &label, &box, &clip);
}

/* Where lv_obj_redraw() draws a child: after the parent's main draw, clipped to its box, skipped when it is see-through. */
/* @cost O(runs x bytes) per draw of the parent; as run_draw */
static void runs_draw(text_runs_t *runs, lv_layer_t *layer)
{
    lv_obj_t *host = runs->host;
    lv_area_t kids, ext = host->coords;
    if (lv_obj_has_flag(host, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) lv_area_increase(&ext, lv_obj_get_ext_draw_size(host), lv_obj_get_ext_draw_size(host));
    if (!lv_area_intersect(&kids, &layer->_clip_area, &ext) || layer->opa <= LV_OPA_MIN) return;
    runs_lay(runs, false);
    for (int run_index = 0; run_index < runs->count; run_index++) run_draw(runs, &runs->run[run_index], layer, &kids);
}

/* @cost O(runs) per delete; runs <= TEXT_RUNS_MAX */
static void runs_free(text_runs_t *runs)
{
    for (int run_index = 0; run_index < runs->count; run_index++) lv_free(runs->run[run_index].text);
    lv_free(runs);
}

/* The parent's text font and spacing, as the runs are measured in them. */
static void runs_measured_in(text_runs_t *runs)
{
    runs->font = lv_obj_get_style_text_font(runs->host, LV_PART_MAIN);
    runs->letter_space = (int16_t) lv_obj_get_style_text_letter_space(runs->host, LV_PART_MAIN);
    runs->line_space = (int16_t) lv_obj_get_style_text_line_space(runs->host, LV_PART_MAIN);
}

/* A text style the parent's runs inherit moved: measured again, and the parent's own size with them. */
/* @cost O(runs) per style change; runs <= TEXT_RUNS_MAX */
static void runs_restyled(text_runs_t *runs)
{
    const lv_font_t *font = runs->font;
    int16_t letter_space = runs->letter_space, line_space = runs->line_space;
    runs_measured_in(runs);
    if (font == runs->font && letter_space == runs->letter_space && line_space == runs->line_space) return;
    for (int run_index = 0; run_index < runs->count; run_index++) runs->run[run_index].text_height = -1;
    lv_obj_refresh_self_size(runs->host);
}

/* @cost O(runs x bytes) per event; runs <= TEXT_RUNS_MAX; bounded: bytes are measured once per text, drawn per draw */
static void text_runs_event(lv_event_t *event)
{
    text_runs_t *runs = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_GET_SELF_SIZE: runs_self_size(runs, lv_event_get_param(event)); break;
    case LV_EVENT_SIZE_CHANGED: runs_lay(runs, true); break;
    case LV_EVENT_STYLE_CHANGED: runs_restyled(runs); break;
    case LV_EVENT_DRAW_MAIN_END: runs_draw(runs, lv_event_get_layer(event)); break;
    case LV_EVENT_DELETE: runs_free(runs); break;
    default: break;
    }
}

static text_runs_t *text_runs_of(lv_obj_t *host) { return host ? event_user_data(host, text_runs_event) : NULL; }

#ifndef LUMILANG_LVGL_MOCK   /* its caller, build_run(), is part of the run build the mock leaves out */
/* `count` runs on `host`, filled by lumilang_build.inc's build_runs(); NULL with no pool, and the parent keeps its objects. */
static text_runs_t *text_runs_create(lv_obj_t *host, int count, bool row)
{
    text_runs_t *runs = lv_malloc_zeroed(sizeof *runs + (size_t) count * sizeof runs->run[0]);
    if (!runs) return NULL;
    runs->host = host;
    runs->row = row;
    runs_measured_in(runs);
    if (lv_obj_add_event_cb(host, text_runs_event, LV_EVENT_ALL, runs)) return runs;
    lv_free(runs);   /* no pool for the callback either: the texts are built as objects */
    return NULL;
}
#endif

/* `text` copied into the buffer `*held` owns, grown or shrunk to fit; false, and `*held` as it was, without memory. */
static bool text_keep(char **held, const char *text)
{
    size_t length = strlen(text);
    char *copy = lv_realloc(*held, length + 1);
    if (!copy) return false;
    memcpy(copy, text, length + 1);
    *held = copy;
    return true;
}

/* A run's text moved: repainted where it was, measured, the parent sized and the runs placed again. */
/* @cost O(runs + bytes) per text patch; runs <= TEXT_RUNS_MAX */
static void run_set(text_run_t *run, const char *text)
{
    if (!text_keep(&run->text, text)) return;
    text_runs_t *runs = text_run_block(run);
    lv_area_t was;
    run_area(runs, run, &was);
    lv_obj_invalidate_area(runs->host, &was);
    int16_t width = run->width, height = run->height;
    run->text_height = -1;
    run_measure(runs, run);
    if (run->width != width || run->height != height) lv_obj_refresh_self_size(runs->host);
    runs_lay(runs, true);
    run_area(runs, run, &was);
    lv_obj_invalidate_area(runs->host, &was);
}

/* The widget a text sits in: a run's parent, else the text object's. */
static lv_obj_t *text_parent(lv_obj_t *handle)
{
    return text_run_is(handle) ? text_run_block((text_run_t *) handle)->host : lv_obj_get_parent(handle);
}

/* ---- the text API the renderer calls ---- */

static bool text_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_text_class); }

static lv_obj_t *text_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_text_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}


/* Text or mode moved: measure and place "..." again, redraw, lay out again. */
static void text_changed(lv_obj_t *object)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    text_object->size_width = -1;
    text_object->dots_at = TEXT_DOTS_STALE;
    lv_obj_invalidate(object);
    text_relayout(object);
}

/* A text object's, or a run's. */
static const char *text_get(lv_obj_t *handle)
{
    return text_run_is(handle) ? run_text((text_run_t *) handle) : text_string((lumilang_text_t *) handle);
}

static void text_set(lv_obj_t *object, const char *text)
{
    if (text_keep(&((lumilang_text_t *) object)->text, text)) text_changed(object);
}

/* A bound text's new value, on a text object or a run. */
/* @cost O(runs + bytes) per call; runs <= TEXT_RUNS_MAX */
static void text_patch(lv_obj_t *handle, const char *text)
{
    if (text_run_is(handle)) run_set((text_run_t *) handle, text);
    else text_set(handle, text);
}


/* LUMIVV_CLIP, LUMIVV_WRAP or LUMIVV_ELLIPSIS. */
static void text_mode_set(lv_obj_t *object, int mode)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    text_object->mode = (uint8_t) mode;
    text_changed(object);
}

/* Whether a text sits still - no "..." cut into it - and the width its text measured. */
/* @cost O(bytes) per call; as text_settle */
static bool text_still(lv_obj_t *object, int32_t *width)
{
    *width = text_settle(object).x;
    return ((lumilang_text_t *) object)->dots_at == TEXT_DOTS_NONE;
}

#if LUMILANG_RECORDS
/* The records-only build makes no text object, no text run, and no keyboard: a record carries its text (lumilang_tree_dump.inc). */
bool lumilang_text_is(lv_obj_t *object) { (void) object; return false; }
#else
bool lumilang_text_is(lv_obj_t *object) { return text_is(object); }
#endif

/* @cost O(bytes) per dumped text; as text_settle */
const char *lumilang_text_shown(lv_obj_t *object)
{
#if LUMILANG_RECORDS
    (void) object;
    return NULL;
#else
    if (!text_is(object)) return NULL;
    text_settle(object);
    return text_shown((lumilang_text_t *) object);
#endif
}

/* @cost O(runs + bytes) per dumped run; as runs_lay, which index 0 alone runs */
bool lumilang_text_run(lv_obj_t *host, int index, lumilang_text_run_t *out)
{
#if LUMILANG_RECORDS
    (void) host; (void) index; (void) out;
    return false;   /* a row or col is records here, and its texts are label records */
}
#else
    text_runs_t *runs = text_runs_of(host);
    if (!runs || index < 0 || index >= runs->count) return false;
    if (index == 0) runs_lay(runs, false);   /* a dump reads the runs in order, from the first */
    text_run_t *run = &runs->run[index];
    run_settle(runs, run);
    run_area(runs, run, &out->area);
    out->text = text_cut(run_text(run), run->dots_at);
    out->id = run->id;
    out->font = run_font(runs, run);
    out->color = run->own & RUN_COLOR ? run->color : lv_obj_get_style_text_color(host, LV_PART_MAIN);
    return true;
}
#endif

/* @cost O(widgets + runs) per call; the subtree, depth <= 14 (LUMILANG_MAX_DEPTH); bounded: runs_lay runs once, for the match */
lv_obj_t *lumilang_text_run_find(lv_obj_t *root, const char *id, size_t length, lv_area_t *area)
{
#if LUMILANG_RECORDS
    (void) root; (void) id; (void) length; (void) area;
    return NULL;
}
#else
    text_runs_t *runs = text_runs_of(root);
    for (int run_index = 0; runs && run_index < runs->count; run_index++) {
        const char *name = runs->run[run_index].id;
        if (!name || strlen(name) != length || memcmp(name, id, length)) continue;
        runs_lay(runs, false);
        run_area(runs, &runs->run[run_index], area);
        return root;
    }
    for (uint32_t child = 0, children = lv_obj_get_child_count(root); child < children; child++) {
        lv_obj_t *host = lumilang_text_run_find(lv_obj_get_child(root, (int32_t) child), id, length, area);
        if (host) return host;
    }
    return NULL;
}
#endif


/* ---- the text object the panel's own screens draw with (lumilang.h) ---- */

lv_obj_t *lumilang_text_create(lv_obj_t *parent) { return text_create(parent); }
void lumilang_text_set(lv_obj_t *text, const char *string) { text_set(text, string); }
const char *lumilang_text_get(lv_obj_t *text) { return text_get(text); }

void lumilang_text_format(lv_obj_t *text, const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(lumilang_text_scratch, LUMILANG_TEXT_MAX + 1, format, arguments);
    va_end(arguments);
    text_set(text, lumilang_text_scratch);
}

void lumilang_text_set_mode(lv_obj_t *text, lumilang_text_mode_t mode)
{
    text_mode_set(text, mode == LUMILANG_TEXT_CLIP ? LUMIVV_CLIP : mode == LUMILANG_TEXT_ELLIPSIS ? LUMIVV_ELLIPSIS : LUMIVV_WRAP);
}
