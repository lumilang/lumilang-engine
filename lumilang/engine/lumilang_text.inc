/* The object a text node becomes: an lv_obj that draws its text through lv_draw_label, ~100 B of pool under lv_label. @req CAP-1 @req UI-7 */
/* Hazard: wrap, size and "..." follow lv_label.c of LVGL 9.6 (get_label_flags, refr_text, get_letter_on); re-check on an LVGL bump. */

#define TEXT_DOTS_NONE  0xFFFFu   /* the whole text fits */
#define TEXT_DOTS_STALE 0xFFFEu   /* text, style or size moved since "..." was placed */
#define TEXT_DOT_COUNT  3         /* lv_label's LV_LABEL_DOT_NUM */

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no object classes: there a text is the mock's label, which keeps its text */

_Static_assert(LUMILANG_TEXT_SCRATCH >= LUMILANG_TEXT_MAX + TEXT_DOT_COUNT, "a cut text and its dots");
/* A cut text as drawn, shared with the dump's field text: all run on the LVGL task, and lv_draw_label copies it (text_local). */
char lumilang_text_scratch[LUMILANG_TEXT_SCRATCH];

typedef struct {
    lv_obj_t base;
    char *text;               /* lv_malloc'd, never NULL once constructed */
    lv_point_t size;          /* the text measured at `size_width`, the cache a patch and a draw share */
    int32_t size_width;       /* the width `size` was measured at; -1 when text or style moved since */
    uint16_t dots_at;         /* the byte "..." replaces from, or TEXT_DOTS_NONE / TEXT_DOTS_STALE */
    uint8_t mode;             /* LUMIVV_WRAP, LUMIVV_CLIP or LUMIVV_ELLIPSIS */
} lumilang_text_t;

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
static void text_attributes(lv_obj_t *object, lv_text_attributes_t *attributes, int32_t max_width)
{
    *attributes = (lv_text_attributes_t) { 0 };
    attributes->letter_space = lv_obj_get_style_text_letter_space(object, LV_PART_MAIN);
    attributes->line_space = lv_obj_get_style_text_line_space(object, LV_PART_MAIN);
    attributes->max_width = max_width;
    if (lv_obj_get_style_width(object, LV_PART_MAIN) == LV_SIZE_CONTENT && !object->w_layout
        && lv_obj_get_style_max_width(object, LV_PART_MAIN) == LV_COORD_MAX)
        attributes->text_flags = LV_TEXT_FLAG_FIT;
    if (((lumilang_text_t *) object)->mode == LUMIVV_CLIP) attributes->text_flags |= LV_TEXT_FLAG_EXPAND;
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

/* lv_label_get_letter_on() with no bidi or recolor: the byte under `at`, relative to the content box. */
/* @cost O(bytes) per cut; bytes = the text length, as lv_label get_letter_on */
static uint32_t text_letter_on(lv_obj_t *object, const lv_font_t *font, lv_text_attributes_t *attributes, lv_point_t at)
{
    const char *text = text_string((lumilang_text_t *) object);
    int32_t height = lv_obj_get_content_height(object), letter = lv_font_get_line_height(font), y = 0;
    uint32_t line_start = 0, next_line = 0;
    while (text[line_start] != '\0') {
        if (y + letter + attributes->line_space + letter > height) attributes->text_flags |= LV_TEXT_FLAG_BREAK_ALL;
        next_line += lv_text_get_next_line(&text[line_start], LV_TEXT_LEN_MAX, font, NULL, attributes);
        if (at.y <= y + letter) {
            uint32_t back = next_line;
            if (lv_text_encoded_prev(text, &back) != '\n' && text[next_line] == '\0') next_line++;
            break;
        }
        y += letter + attributes->line_space;
        line_start = next_line;
    }
    int32_t x = 0;
    lv_area_t box;
    lv_obj_get_content_coords(object, &box);
    lv_text_align_t align = lv_obj_calculate_style_text_align(object, LV_PART_MAIN, text);
    if (align == LV_TEXT_ALIGN_CENTER || align == LV_TEXT_ALIGN_RIGHT) {
        int32_t line = lv_text_get_line_width(&text[line_start], next_line - line_start, font, attributes);
        x += align == LV_TEXT_ALIGN_CENTER ? lv_area_get_width(&box) / 2 - line / 2 : lv_area_get_width(&box) - line;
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

/* Where "..." begins in an ellipsis text taller than its box, as lv_label_refr_text() places it. */
/* @cost O(bytes) per cut; as text_letter_on */
static uint16_t text_dots_of(lv_obj_t *object, lv_point_t size)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    const char *text = text_string(text_object);
    const lv_font_t *font = lv_obj_get_style_text_font(object, LV_PART_MAIN);
    int32_t height = lv_obj_get_content_height(object), letter = lv_font_get_line_height(font);
    if (text_object->mode != LUMIVV_ELLIPSIS || size.y <= height || size.y <= letter
        || lv_text_get_encoded_length(text) <= TEXT_DOT_COUNT) return TEXT_DOTS_NONE;
    lv_text_attributes_t attributes;
    text_attributes(object, &attributes, lv_obj_get_content_width(object));
    lv_point_t at = { lv_obj_get_content_width(object) - (lv_font_get_glyph_width(font, '.', '.') + attributes.letter_space) * TEXT_DOT_COUNT,
                      height };
    int32_t over = at.y % (letter + attributes.line_space);
    at.y = over >= letter ? at.y - over + letter : at.y - over - attributes.line_space;
    at.x -= lv_obj_get_style_pad_left(object, LV_PART_MAIN);   /* lv_label_get_letter_on() takes the point as padded */
    at.y -= lv_obj_get_style_pad_top(object, LV_PART_MAIN);
    uint32_t byte = lv_text_encoded_get_byte_id(text, text_letter_on(object, font, &attributes, at));
    size_t length = strlen(text);
    while (byte + TEXT_DOT_COUNT > length || byte >= LUMILANG_TEXT_MAX) lv_text_encoded_prev(text, &byte);   /* the copy's bound */
    return (uint16_t) byte;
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

/* The text as drawn: cut at `dots_at` with "..." into lumilang_text_scratch when it is. */
static const char *text_shown(lumilang_text_t *text_object)
{
    if (text_object->dots_at >= TEXT_DOTS_STALE) return text_string(text_object);
    memcpy(lumilang_text_scratch, text_object->text, text_object->dots_at);
    memcpy(lumilang_text_scratch + text_object->dots_at, "...", TEXT_DOT_COUNT + 1);
    return lumilang_text_scratch;
}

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

/* ---- the text API the renderer calls ---- */

static bool text_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_text_class); }

static lv_obj_t *text_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_text_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}

static const char *text_get(lv_obj_t *object) { return text_string((lumilang_text_t *) object); }

/* Text or mode moved: measure and place "..." again, redraw, lay out again. */
static void text_changed(lv_obj_t *object)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    text_object->size_width = -1;
    text_object->dots_at = TEXT_DOTS_STALE;
    lv_obj_invalidate(object);
    text_relayout(object);
}

static void text_set(lv_obj_t *object, const char *text)
{
    lumilang_text_t *text_object = (lumilang_text_t *) object;
    size_t length = strlen(text);
    char *copy = lv_realloc(text_object->text, length + 1);
    if (!copy) return;
    memcpy(copy, text, length + 1);
    text_object->text = copy;
    text_changed(object);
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

bool lumilang_text_is(lv_obj_t *object) { return text_is(object); }

/* @cost O(bytes) per dumped text; as text_settle */
const char *lumilang_text_shown(lv_obj_t *object)
{
    if (!text_is(object)) return NULL;
    text_settle(object);
    return text_shown((lumilang_text_t *) object);
}

#else

static bool text_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lv_label_class); }
static lv_obj_t *text_create(lv_obj_t *parent) { return lv_label_create(parent); }
static const char *text_get(lv_obj_t *object) { return lv_label_get_text(object); }
static void text_set(lv_obj_t *object, const char *text) { lv_label_set_text(object, text); }
static void text_mode_set(lv_obj_t *object, int mode) { (void) object; (void) mode; }

#endif
