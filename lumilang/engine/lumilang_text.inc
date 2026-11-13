/* The object a text node becomes: an lv_obj that draws its text through lv_draw_label, ~100 B of pool under lv_label.
 * @req CAP-1 @req UI-7 */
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

#if LUMILANG_RECORDS   /* as its callers, the records' flex layout (lumilang_tree_layout.inc) */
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
#endif

#ifndef LUMILANG_LVGL_MOCK   /* as its one caller, lumilang_shapes.inc's shape text draw */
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

/* @lv-obj-del D2b text_get.arm,text_run_is: lv_obj_check_type -> none */
/* @lv-obj-del D2b text_get.arm,run_font: lv_obj_get_style_text_font -> none */
/* @lv-obj-del D2b text_get.arm,run_attributes: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> none */
/* @lv-obj-del D2b text_get.arm,run_align: lv_obj_calculate_style_text_align -> none */
/* @lv-obj-del D2b text_get.arm,runs_gap: lv_obj_get_style_pad_column lv_obj_get_style_pad_row -> none */
/* @lv-obj-del D2b text_get.arm,runs_track_place: lv_obj_get_style_height lv_obj_get_style_width lv_obj_get_style_flex_track_place -> none */
/* @lv-obj-del D2b text_get.arm,run_move: lv_obj_invalidate_area*2 -> none */
/* @lv-obj-del D2b text_get.arm,runs_lay: lv_obj_get_content_coords lv_obj_get_style_flex_main_place lv_obj_get_style_flex_cross_place -> none */
/* @lv-obj-del D2b text_get.arm,run_draw: lv_obj_init_draw_label_dsc lv_obj_get_style_text_opa lv_obj_get_style_text_color -> none */
/* @lv-obj-del D2b text_get.arm,run_draw: lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space lv_obj_get_style_text_decor -> none */
/* @lv-obj-del D2b text_get.arm,run_draw: lv_obj_get_style_text_align -> none */
/* @lv-obj-del D2b text_get.arm,runs_draw: lv_obj_redraw lv_obj_has_flag lv_obj_get_ext_draw_size*2 -> none */
/* @lv-obj-del D2b text_get.arm,runs_measured_in: lv_obj_get_style_text_font lv_obj_get_style_text_letter_space lv_obj_get_style_text_line_space -> none */
/* @lv-obj-del D2b text_get.arm,runs_restyled: lv_obj_refresh_self_size -> none */
/* @lv-obj-del D2b text_get.arm,run_set: lv_obj_invalidate_area*2 lv_obj_refresh_self_size -> none */
/* @lv-obj-del D2b text_get.arm,text_parent: lv_obj_get_parent*2 -> none */
static const char *text_get(lv_obj_t *handle) { return text_string((lumilang_text_t *) handle); }

static void text_set(lv_obj_t *object, const char *text)
{
    if (text_keep(&((lumilang_text_t *) object)->text, text)) text_changed(object);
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
/* The records-only build makes no text object and no keyboard: a record carries its text (lumilang_tree_dump.inc). */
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

/* No build makes a text run any more: a row or col's texts are label records. */
/* @lv-obj-del D2b lumilang_text_run.arm: lv_obj_get_style_text_color -> none */
bool lumilang_text_run(lv_obj_t *host, int index, lumilang_text_run_t *out)
{
    (void) host; (void) index; (void) out;
    return false;
}

/* @lv-obj-del D2b lumilang_text_run_find.arm: lv_obj_get_child_count lv_obj_get_child -> none */
lv_obj_t *lumilang_text_run_find(lv_obj_t *root, const char *id, size_t length, lv_area_t *area)
{
    (void) root; (void) id; (void) length; (void) area;
    return NULL;
}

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
