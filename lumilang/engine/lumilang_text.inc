/* What a record's text needs beside its layout: "..." placed and cut, a run's place on its track, a label drawn
 * clipped, a kept copy. @req CAP-1 @req UI-7 */
/* Hazard: wrap, size and "..." follow lv_label.c of LVGL 9.6 (get_label_flags, refr_text, get_letter_on); re-check on an LVGL bump. */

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

/* A text laid out in a box: what "..." placement reads. */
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

/* `text` cut at `dots_at` with "..." into lumilang_text_scratch. */
static const char *text_cut(const char *text, uint16_t dots_at)
{
    memcpy(lumilang_text_scratch, text, dots_at);
    memcpy(lumilang_text_scratch + dots_at, "...", TEXT_DOT_COUNT + 1);
    return lumilang_text_scratch;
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
