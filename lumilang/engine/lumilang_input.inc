#pragma once
/* A text field (`input`) and the system keyboard it opens on the top layer: the field's text, mask and caret,
 * which field takes the keys, the keyboard's press, draw and keys, submit; not the layouts or the UTF-8 edits
 * (lumilang_keyboard_math.h). A part of lumilang.c. @req UI-106 @lumilang-cap text_input */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_keyboard_math.h"

#define LUMILANG_INPUT_CHARS     64                                   /* $defs/node_input max-length's maximum */
#define LUMILANG_INPUT_BYTES     (LUMILANG_INPUT_CHARS * KEYBOARD_CHAR_MAX + 1)
#define LUMILANG_INPUT_DEFAULT   32
#define LUMILANG_NUMBER_DEFAULT  12                                   /* a number field's characters unless max-length says */
#define LUMILANG_PLACEHOLDER_MAX 48

#define LUMILANG_CHOICES_MAX     12                                   /* $defs/node_input options' maxItems */

/* A select's or segmented field's options, on the lumilang heap beside its field. @req UI-109 */
typedef struct {
    char value[33];
    char label[25];
} input_option_t;

typedef struct {
    uint8_t count;
    input_option_t option[LUMILANG_CHOICES_MAX];
} input_choices_t;

typedef struct {
    uint8_t kind;              /* LUMIVV_TEXT, LUMIVV_PASSWORD, LUMIVV_PIN, LUMIVV_NUMBER, LUMIVV_SELECT or LUMIVV_SEGMENTED */
    uint8_t max_chars, min_chars;
    uint8_t decimals;          /* a number's places after the point */
    uint8_t pattern;           /* a text field's keyboard_pattern_t, checked before enter */
    double min, max;           /* a number's range: enter outside it does nothing */
    bool typed;                /* typed into since the server's value: a server change waits for submit */
    const char *verb;          /* on.submit's emit or nav verb, or NULL */
    input_choices_t *choices;  /* a choice field's options, else NULL */
    char placeholder[LUMILANG_PLACEHOLDER_MAX + 1];
    char text[LUMILANG_INPUT_BYTES];
} input_field_t;

static struct {
    lv_obj_t *holder, *sheet, *field;   /* the keyboard's scrim and keys, and the field it types into */
    lv_obj_t *successor;                /* the same field built again under a rebuild: the keys move to it */
    input_field_t *draft;               /* the typed field a rebuild deleted, until its successor takes it */
    char field_id[48];                  /* `field`'s id: its document is freed before it is @req UI-106 */
    keyboard_language_t language;
#if LUMILANG_RECORDS
    input_field_t *typing;              /* records: the field record's block the keys type into (lumilang_tree_field.inc) */
    lv_area_t box;                      /* records: the sheet's box while it is up, drawn over the tree */
#endif
} s_kb;

#if LUMILANG_RECORDS
/* What the keyboard asks of the field record it types into (lumilang_tree_field.inc); lumilang.c fills the table. @req CI-31 */
typedef struct {
    void (*edited)(const input_field_t *field, bool on);   /* tree_field_edited(): its `edited` state, the field repainted */
    void (*repaint)(const input_field_t *field);           /* tree_field_repaint(): its box drawn again */
    void (*submitted)(input_field_t *field);               /* tree_field_submitted(): enter reports it */
} keyboard_hooks_t;
static const keyboard_hooks_t s_keyboard_hooks;
#endif

/* What the keyboard holds while it is up, on the heap: none of it costs internal RAM while it is down. */
typedef struct {
    keyboard_plan_t plan;
    keyboard_cycles_t cycles;
    keyboard_form_t form;
    uint8_t page;
    uint8_t shift;                      /* 0 off, 1 the next letter, 2 locked */
    int8_t pressed, cursor;             /* the key a finger holds, the key the keys' ring is on */
    int8_t cycle_key;                   /* the multi-tap key last typed, and when */
    uint8_t cycle_index, cycle_shift;
    uint32_t cycle_at;
    bool held, short_of_min;            /* a hold acted already; enter found too few characters */
    int16_t preview_height;
} keyboard_live_t;
static keyboard_live_t *s_live;

/* The keyboard's parts the records keep apart from the objects, written so that the object path compiles as it did
 * (UI-157: the shipped objects stay identical): whether it is up or down, the field the keys type into, the sheet's box,
 * a part of the sheet or all of it drawn again, the field drawn again. On records the sheet is a box over the tree and
 * the field a record's block (lumilang_tree_field.inc). */
#if LUMILANG_RECORDS
#define KEYBOARD_UP (s_live != NULL)
#define KEYBOARD_DOWN (!s_live)
static input_field_t *keyboard_field(void) { return s_kb.typing; }
static void keyboard_sheet_box(lv_area_t *box) { *box = s_kb.box; }
static void keyboard_repaint(const lv_area_t *area) { lv_inv_area(NULL, area); }
static void keyboard_repaint_all(void) { lv_inv_area(NULL, &s_kb.box); }
static void keyboard_field_repaint(void) { if (s_kb.typing) s_keyboard_hooks.repaint(s_kb.typing); }
#else
#define KEYBOARD_UP (s_kb.sheet != NULL)
#define KEYBOARD_DOWN (!s_kb.sheet)
#define keyboard_field() input_of(s_kb.field)
#define keyboard_sheet_box(box) lv_obj_get_coords(s_kb.sheet, (box))
#define keyboard_repaint(area) lv_obj_invalidate_area(s_kb.sheet, (area))
#define keyboard_repaint_all() lv_obj_invalidate(s_kb.sheet)
#define keyboard_field_repaint() do { if (s_kb.field) lv_obj_invalidate(s_kb.field); } while (0)
#endif
/* The keyboard's live block could not be made; one message for both paths. */
#define KEYBOARD_NO_MEMORY() LUMILOG(W, 154, "input: no memory for the keyboard; the field stays closed")

void lumilang_set_keyboard_language(const char *tag)
{
    s_kb.language = keyboard_language_of(tag);
    if (s_live) keyboard_cycles_build(&s_live->cycles, s_kb.language);
}

/* -------------------------------------------------------------- the field */

/* A password's and a pin's characters are never drawn, printed or kept past enter. */
static bool input_secret(const input_field_t *field)
{
    return field->kind == LUMIVV_PASSWORD || field->kind == LUMIVV_PIN;
}

static bool input_choice(const input_field_t *field)
{
    return field->choices != NULL;
}

/* The option whose value the field holds, or -1. */
/* @cost O(options) per call; options <= LUMILANG_CHOICES_MAX */
static int input_chosen(const input_field_t *field)
{
    for (int index = 0; field->choices && index < field->choices->count; index++)
        if (!strcmp(field->choices->option[index].value, field->text)) return index;
    return -1;
}

static const char *input_option_label(const input_field_t *field, int index)
{
    const input_option_t *option = &field->choices->option[index];
    return option->label[0] ? option->label : option->value;
}

/* Whether a multiselect's comma-joined text holds option `index`'s value. @req UI-110 */
/* @cost O(chars) per call; chars <= LUMILANG_INPUT_BYTES */
static bool input_ticked(const input_field_t *field, int index)
{
    const char *value = field->choices->option[index].value;
    size_t length = strlen(value);
    for (const char *at = field->text; *at; at = strchr(at, ',') ? strchr(at, ',') + 1 : at + strlen(at))
        if (!strncmp(at, value, length) && (at[length] == ',' || !at[length])) return true;
    return false;
}

/* A multiselect's ticked labels joined by ", " into `out`, cut at `cap`. */
/* @cost O(options x chars) per call; options <= LUMILANG_CHOICES_MAX, chars <= LUMILANG_INPUT_BYTES */
static const char *input_ticked_labels(const input_field_t *field, char *out, size_t cap)
{
    size_t at = 0;
    out[0] = '\0';
    for (int index = 0; index < field->choices->count && at < cap; index++) {
        if (!input_ticked(field, index)) continue;
        int wrote = snprintf(out + at, cap - at, "%s%s", at ? ", " : "", input_option_label(field, index));
        at += wrote > 0 ? (size_t) wrote : 0;
    }
    return out;
}

/* What the field shows: the text, a bullet a character for a password or pin, else the placeholder (`*placeholder`). */
/* @cost O(options x chars) per call; options <= LUMILANG_CHOICES_MAX, chars <= LUMILANG_INPUT_BYTES */
static const char *input_shown(const input_field_t *field, char *out, size_t cap, bool *placeholder)
{
    int chosen = input_chosen(field);
    bool single = input_choice(field) && field->kind != LUMIVV_MULTISELECT;
    *placeholder = single ? chosen < 0 : !field->text[0];
    if (*placeholder) return field->placeholder;
    if (field->kind == LUMIVV_MULTISELECT) return input_ticked_labels(field, out, cap);
    if (single) return input_option_label(field, chosen);
    if (!input_secret(field)) return field->text;
    size_t at = 0;
    for (unsigned count = keyboard_char_count(field->text); count-- && at + 4 <= cap; at += 3) memcpy(out + at, "\xe2\x80\xa2", 3);
    out[at] = '\0';
    return out;
}

static int32_t text_width(const char *text, const lv_font_t *font)
{
    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

/* One line of `text` in `area`, its tail kept in view when it is wider, with a caret after it when `caret`. */
static void draw_text_line(lv_layer_t *layer, const lv_area_t *area, const char *text, const lv_font_t *font,
                           lv_color_t colour, bool caret)
{
    int32_t width = text_width(text, font), room = lv_area_get_width(area) - (caret ? 3 : 0);
    int32_t line = lv_font_get_line_height(font);
    lv_area_t box = *area;
    box.y1 = area->y1 + (lv_area_get_height(area) - line) / 2;
    box.y2 = box.y1 + line - 1;
    if (width > room) box.x1 -= width - room;
    box.x2 = box.x1 + width;
    lv_area_t clip_was = layer->_clip_area, clip = clip_was;
    if (!line_area_clip(&clip, area)) return;
    layer->_clip_area = clip;
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.text = text;
    label.font = font;
    label.color = colour;
    lv_draw_label(layer, &label, &box);
    if (caret) {
        lv_draw_rect_dsc_t bar;
        lv_draw_rect_dsc_init(&bar);
        bar.bg_color = token_by_id(LUMIVV_ACCENT);
        lv_area_t at = { box.x2 + 1, box.y1, box.x2 + 2, box.y2 };
        lv_draw_rect(layer, &bar, &at);
    }
    layer->_clip_area = clip_was;
}

/* Segment `index` of a segmented field drawn across `area`. */
static void input_segment_area(const lv_area_t *area, int index, int count, lv_area_t *out)
{
    int32_t width = lv_area_get_width(area);
    *out = *area;
    out->x1 = area->x1 + width * index / count;
    out->x2 = area->x1 + width * (index + 1) / count - 1;
}

/* What a segmented field's drawing is given for its font: records the font (a record's), the object path the field's
 * object, whose style gives it. */
#if LUMILANG_RECORDS
typedef const lv_font_t *input_face_t;
#define INPUT_FACE(o) lv_obj_get_style_text_font(o, LV_PART_MAIN)
#define INPUT_FONT(face) (face)
#else
typedef lv_obj_t *input_face_t;
#define INPUT_FACE(o) (o)
#define INPUT_FONT(face) lv_obj_get_style_text_font(face, LV_PART_MAIN)
#endif

/* A segmented field: every option side by side, the chosen one filled with the accent (outlined on paper). */
/* @cost O(options) per draw; options <= LUMILANG_CHOICES_MAX */
static void input_draw_segments(lv_layer_t *layer, input_face_t face, const input_field_t *field, const lv_area_t *area)
{
    const lv_font_t *font = INPUT_FONT(face);
    int chosen = input_chosen(field), count = field->choices->count;
    bool paper = lumilang_theme_display() == LUMILANG_DISPLAY_MONO || lumilang_theme_display() == LUMILANG_DISPLAY_GREY;
    for (int index = 0; index < count; index++) {
        lv_area_t segment;
        input_segment_area(area, index, count, &segment);
        if (index == chosen) {
            lv_draw_rect_dsc_t fill;
            lv_draw_rect_dsc_init(&fill);
            fill.radius = mm_milli_px(800);
            fill.bg_color = token_by_id(paper ? LUMIVV_BG : LUMIVV_ACCENT);
            fill.border_color = token_by_id(LUMIVV_FG);
            fill.border_width = paper ? LV_MAX(2, mm_milli_px(500)) : 0;
            lv_draw_rect(layer, &fill, &segment);
        }
        const char *label = input_option_label(field, index);
        int32_t inset = LV_MAX(0, (lv_area_get_width(&segment) - text_width(label, font)) / 2);
        lv_area_t text = { segment.x1 + inset, segment.y1, segment.x2, segment.y2 };
        draw_text_line(layer, &text, label, font, token_by_id(index == chosen && !paper ? LUMIVV_ON_ACCENT : LUMIVV_FG), false);
    }
}

/* A select's chevron at the end of `area`, which it takes out of the text's room. */
/* @cost O(rows x w) per chevron; two strokes, rows <= 40 per band, w <= 800 px */
static void input_draw_chevron(lv_layer_t *layer, lv_area_t *area, lv_color_t colour)
{
    int32_t half = LV_MAX(3, mm_milli_px(1200)), mid_y = (area->y1 + area->y2) / 2, mid_x = area->x2 - half;
    int32_t width = LV_MAX(2, mm_milli_px(350));
    lv_point_precise_t tip = { mid_x, mid_y + half / 2 };   /* two round-capped strokes, as a `line` draws them */
    line_seg(layer, (lv_point_precise_t) { mid_x - half, mid_y - half / 2 }, tip, colour, layer->opa, width, true, NULL);
    line_seg(layer, (lv_point_precise_t) { mid_x + half, mid_y - half / 2 }, tip, colour, layer->opa, width, true, NULL);
    rast_release();
    area->x2 -= 3 * half;
}

/* @cost O(options x chars) per draw; as input_shown */
static void input_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    input_field_t *field = lv_event_get_user_data(e);
    lv_area_t area;
    lv_obj_get_content_coords(o, &area);
    if (field->kind == LUMIVV_SEGMENTED) {
        input_draw_segments(lv_event_get_layer(e), INPUT_FACE(o), field, &area);
        return;
    }
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    lv_color_t colour = placeholder ? token_by_id(LUMIVV_MUTED) : lv_obj_get_style_text_color(o, LV_PART_MAIN);
    if (field->kind == LUMIVV_SELECT || field->kind == LUMIVV_MULTISELECT) input_draw_chevron(lv_event_get_layer(e), &area, token_by_id(LUMIVV_MUTED));
    draw_text_line(lv_event_get_layer(e), &area, shown, lv_obj_get_style_text_font(o, LV_PART_MAIN), colour,
                   s_kb.field == o && !placeholder && !input_choice(field));
}

static input_field_t *input_of(lv_obj_t *o)
{
    return o ? event_user_data(o, input_draw) : NULL;
}

#if LUMILANG_RECORDS
/* records: input_draw() for a field record, its content box, font and text colour given (lumilang_tree_field.inc). */
/* @cost O(options x chars) per draw; as input_shown */
static void input_draw_at(lv_layer_t *layer, const input_field_t *field, lv_area_t area, const lv_font_t *font, lv_color_t colour, bool typing)
{
    if (field->kind == LUMIVV_SEGMENTED) {
        input_draw_segments(layer, font, field, &area);
        return;
    }
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    if (field->kind == LUMIVV_SELECT || field->kind == LUMIVV_MULTISELECT) input_draw_chevron(layer, &area, token_by_id(LUMIVV_MUTED));
    draw_text_line(layer, &area, shown, font, placeholder ? token_by_id(LUMIVV_MUTED) : colour, typing && !placeholder && !input_choice(field));
}
#endif

/* @cost O(options x chars) per call; as input_shown */
const char *lumilang_input_text(lv_obj_t *o, char *out, size_t cap)
{
#if LUMILANG_RECORDS
    (void) o; (void) out; (void) cap;
    return NULL;   /* a document with an `input` is refused (kind:input): there is no field */
#else
    input_field_t *field = input_of(o);
    bool placeholder;
    return field ? input_shown(field, out, cap, &placeholder) : NULL;
#endif
}

bool lumilang_input_is(lv_obj_t *o)
{
#if LUMILANG_RECORDS
    (void) o;
    return false;
#else
    return input_of(o) != NULL;
#endif
}

bool lumilang_keyboard_open(void)
{
    return KEYBOARD_UP;
}

/* A field's memory, wiped where it lay and given back, its options with it. */
static void input_free(input_field_t *field)
{
    free(field->choices);
    memset(field, 0, sizeof *field);
    free(field);
}

static void draft_drop(void)
{
    if (!s_kb.draft) return;
    input_free(s_kb.draft);
    s_kb.draft = NULL;
}

/* Closes the keyboard; the field keeps what was typed, unsent. */
#if LUMILANG_RECORDS
/* records: the field record leaves its `edited` state, and what lay under the sheet is drawn again. */
static void keyboard_close(void)
{
    draft_drop();
    if (s_kb.typing) s_keyboard_hooks.edited(s_kb.typing, false);
    s_kb.typing = NULL;
    if (s_live) keyboard_repaint_all();
    free(s_live);
    s_live = NULL;
}
#else
static void keyboard_close(void)
{
    draft_drop();
    if (s_kb.field) {
        lv_obj_remove_state(s_kb.field, LV_STATE_EDITED);
        lv_obj_invalidate(s_kb.field);
    }
    s_kb.field = s_kb.successor = NULL;
    if (s_kb.holder) lv_obj_delete_async(s_kb.holder);
    s_kb.holder = s_kb.sheet = NULL;
    free(s_live);
    s_live = NULL;
}
#endif

/* After a rebuild: a typed field no successor took closes its keyboard and its draft is wiped. */
static void keyboard_orphaned(void *unused)
{
    (void) unused;
#if LUMILANG_RECORDS
    if (!s_kb.typing) keyboard_close();
#else
    if (!s_kb.field) keyboard_close();
#endif
}

/* A password's or PIN's text is wiped where it lay, not just freed. The field the keyboard types into, deleted by
 * a rebuild of its document, leaves a draft its successor (the same id, built after this) takes. */
static void input_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    input_field_t *field = lv_event_get_user_data(e);
    if (s_kb.field == o && s_kb.successor) {
        s_kb.field = s_kb.successor;
        s_kb.successor = NULL;
        lv_obj_add_state(s_kb.field, LV_STATE_EDITED);
    } else if (s_kb.field == o) {
        s_kb.field = NULL;
        draft_drop();
        s_kb.draft = field;   /* kept, not freed: the successor copies it */
        lv_async_call(keyboard_orphaned, NULL);
        return;
    }
    input_free(field);
}

/* A server's text as the field may hold it, in place: cleaned of what no keyboard types, a pin's digits only, cut
 * at max-length; each said, never silently. */
/* @cost O(chars) per call; chars <= LUMILANG_INPUT_CHARS */
static void input_clean(const input_field_t *field, char *text)
{
    unsigned removed = keyboard_clean(text);
    if (field->kind == LUMIVV_PIN) {
        char *write = text;
        for (const char *read = text; *read; read++) {
            if (*read >= '0' && *read <= '9') *write++ = *read;
            else removed++;
        }
        *write = '\0';
    }
    if (removed) LUMILOG(W, 150, "input: %u character(s) the field does not take removed from its value", removed);
    unsigned count = keyboard_char_count(text);
    if (count <= field->max_chars) return;
    LUMILOG(W, 152, "input: its value has %u characters; max-length %u keeps the first", count, field->max_chars);
    while (keyboard_char_count(text) > field->max_chars) keyboard_delete_last(text);
}

/* A number field's value as it types (@req UI-107): `decimals` places, or nothing (logged) for a value that is no number. */
static void input_number_text(const input_field_t *field, lumiv_t now, char *text, size_t cap)
{
    double value;
    bool number = lumiv_is_num(now) ? (value = lumiv_dbl(now), true) : keyboard_number_parse(text, &value);
    if (number) snprintf(text, cap, "%.*f", field->decimals, value);
    else if (text[0]) {
        LUMILOG(W, 155, "input: a number field's value is not a number; it shows empty");
        text[0] = '\0';
    }
}

/* The server's value, bound: shown unless the person has typed since. True when the text changed. */
/* @cost O(chars) per call; chars <= LUMILANG_INPUT_CHARS */
static bool input_value(input_field_t *field, lumiv_t now)
{
    if (field->typed) return false;
    char text[LUMILANG_INPUT_BYTES];
    lumiv_text(now, text, sizeof text);   /* JSON's escapes decoded; a longer value cut on a whole character */
    if (field->kind == LUMIVV_NUMBER) input_number_text(field, now, text, sizeof text);
    else input_clean(field, text);
    if (!strcmp(field->text, text)) return false;
    memcpy(field->text, text, sizeof text);
    if (input_choice(field) && field->kind != LUMIVV_MULTISELECT && text[0] && input_chosen(field) < 0)
        LUMILOG(W, 158, "input: a choice field's value is not one of its options; none shows chosen");
    return true;
}

/* ----------------------------------------------------------- the keyboard */

static const char *const KEYBOARD_PAGE_NAMES[6] = { "letters", "accents", "symbols", "digits", "number", "choices" };

/* An option key's label, read from the field the list is up for (a rebuild may have replaced it). */
static const char *key_option_caption(const keyboard_key_t *key)
{
    input_field_t *field = keyboard_field();
    return field && input_choice(field) && key->page < field->choices->count ? input_option_label(field, key->page) : "";
}

/* What a key shows: its character in the shift's case, a cycle's letters, or a word for a special key. */
static const char *key_caption(const keyboard_key_t *key, char out[24])
{
    switch (key->action) {
    case KEY_TYPE:
        if (s_live->shift) keyboard_upper(key->text, out);
        else snprintf(out, 24, "%.*s", (int) keyboard_char_bytes(key->text), key->text);
        return out;
    case KEY_CYCLE: {
        size_t at = 0;
        for (unsigned index = 0, bytes; (bytes = keyboard_char_bytes(key->text + at)) && index < 4; index++) at += bytes;
        snprintf(out, 24, "%.*s", (int) at, key->text);
        return out;
    }
    case KEY_SHIFT: return s_live->shift == 2 ? "AA" : "Aa";
    case KEY_DELETE: return "\xc2\xab";   /* « */
    case KEY_SIGN: return "\xc2\xb1";     /* ± */
    case KEY_OPTION: return key_option_caption(key);
    case KEY_ENTER: return "OK";
    default: return key->text;
    }
}

#if !LUMILANG_RECORDS   /* no key_name without an object build */
/* A key's name in the tree dump: its character, a cycle's text, or its role. */
static const char *key_name(const keyboard_key_t *key, char out[32])
{
    static const char *const ROLES[] = { [KEY_SHIFT] = "shift", [KEY_DELETE] = "delete", [KEY_ENTER] = "enter", [KEY_SPACE] = "space",
                                         [KEY_SIGN] = "sign" };
    if (key->action == KEY_TYPE) snprintf(out, 32, "sys_kb.%.*s", (int) keyboard_char_bytes(key->text), key->text);
    else if (key->action == KEY_CYCLE) snprintf(out, 32, "sys_kb.%s", key->text);
    else if (key->action == KEY_PAGE) snprintf(out, 32, "sys_kb.%s", KEYBOARD_PAGE_NAMES[key->page]);
    else if (key->action == KEY_OPTION) snprintf(out, 32, "sys_kb.option.%u", key->page);
    else snprintf(out, 32, "sys_kb.%s", ROLES[key->action]);
    return out;
}
#endif

static bool keyboard_epaper(void)
{
    lumilang_display_t display = lumilang_theme_display();
    return display == LUMILANG_DISPLAY_MONO || display == LUMILANG_DISPLAY_GREY;
}

static void keyboard_key_area(int index, lv_area_t *area)
{
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    const keyboard_place_t *place = &s_live->plan.keys[index];
    area->x1 = sheet.x1 + place->x;
    area->y1 = sheet.y1 + place->y;
    area->x2 = area->x1 + place->w - 1;
    area->y2 = area->y1 + place->h - 1;
}

/* Only the key that changed is drawn again: on e-paper that is the partial refresh. */
static void keyboard_invalidate_key(int index)
{
    if (KEYBOARD_DOWN || index < 0 || index >= s_live->plan.count) return;
    lv_area_t area;
    keyboard_key_area(index, &area);
    keyboard_repaint(&area);
}

static void keyboard_invalidate_preview(void)
{
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    sheet.y2 = sheet.y1 + s_live->preview_height - 1;
    keyboard_repaint(&sheet);
    keyboard_field_repaint();
}

/* A key's face token: accent while lit, surface-3 for a special key, surface-2 for a character; shift shows once and locked. */
static int key_token(const keyboard_key_t *key, bool lit)
{
    if (key->action == KEY_SHIFT && s_live->shift) return s_live->shift == 2 ? LUMIVV_ACCENT : LUMIVV_SURFACE_2;
    if (lit) return LUMIVV_ACCENT;
    bool special = key->action != KEY_TYPE && key->action != KEY_CYCLE && key->action != KEY_SPACE;
    return special ? LUMIVV_SURFACE_3 : LUMIVV_SURFACE_2;
}

/* A key's face: accent while pressed (never on paper) and for enter; shift shows once and locked; the ring. */
static bool key_face(int index, const keyboard_key_t *key, bool paper, bool chosen, lv_draw_rect_dsc_t *face)
{
    bool lit = (index == s_live->pressed || key->action == KEY_ENTER || chosen) && !paper;
    lv_draw_rect_dsc_init(face);
    face->radius = mm_milli_px(800);
    face->bg_color = token_by_id(paper ? LUMIVV_BG : key_token(key, lit));
    face->border_color = token_by_id(LUMIVV_FG);
    face->border_width = index == s_live->cursor ? LV_MAX(2, mm_milli_px(paper ? 1200 : 600)) : paper ? 1 : 0;
    return lit;
}

/* @cost O(keys x chars) per draw; keys <= KEYBOARD_MAX_KEYS, chars <= LUMILANG_INPUT_BYTES */
static void keyboard_draw_keys(lv_layer_t *layer)
{
    bool paper = keyboard_epaper();
    const input_field_t *field = keyboard_field();
    int chosen = field ? input_chosen(field) : -1;   /* the option a list shows lit */
    bool multi = field && field->kind == LUMIVV_MULTISELECT;
    for (int index = 0; index < s_live->plan.count; index++) {
        const keyboard_key_t *key = &s_live->plan.keys[index].key;
        lv_area_t area;
        keyboard_key_area(index, &area);
        lv_draw_rect_dsc_t face;
        bool ticked = key->action == KEY_OPTION && (multi ? input_ticked(field, key->page) : key->page == chosen);
        bool lit = key_face(index, key, paper, ticked, &face);
        lv_draw_rect(layer, &face, &area);
        char caption[24];
        const char *text = key_caption(key, caption);
        if (!text[0]) continue;
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.text = text;
        label.font = font_role_v(key->action == KEY_CYCLE || key->action == KEY_PAGE ? LUMIVV_CAPTION : LUMIVV_BODY);
        label.color = token_by_id(lit ? LUMIVV_ON_ACCENT : LUMIVV_FG);
        label.align = LV_TEXT_ALIGN_CENTER;
        int32_t line = lv_font_get_line_height(label.font), height = lv_area_get_height(&area);
        lv_area_t box = { area.x1, area.y1 + (height - line) / 2, area.x2, area.y1 + (height + line) / 2 };
        lv_draw_label(layer, &label, &box);
    }
}

/* The keyboard's top line: a close key at the start, what the field holds, and its count at the end. */
/* @cost O(options x chars) per draw; as input_shown */
static void keyboard_draw_preview(lv_layer_t *layer, const lv_area_t *sheet)
{
    input_field_t *field = keyboard_field();
    if (!field) return;
    lv_area_t row = { sheet->x1, sheet->y1, sheet->x2, sheet->y1 + s_live->preview_height - 1 };
    const lv_font_t *font = font_role_v(LUMIVV_BODY), *small = font_role_v(LUMIVV_CAPTION);
    int32_t pad = mm_milli_px(1500);
    char count[40];
    if (input_choice(field)) count[0] = '\0';
    else if (s_live->short_of_min && !keyboard_pattern_matches(field->text, field->pattern))
        snprintf(count, sizeof count, "%s", KEYBOARD_PATTERN_HINT[field->pattern]);   /* @req UI-112 */
    else if (field->kind == LUMIVV_NUMBER) snprintf(count, sizeof count, "%.*f \xe2\x80\x93 %.*f", field->decimals, field->min, field->decimals, field->max);
    else snprintf(count, sizeof count, "%u/%u", keyboard_char_count(field->text), field->max_chars);
    int32_t count_width = text_width(count, small);
    lv_area_t count_box = { row.x2 - pad - count_width, row.y1, row.x2 - pad, row.y2 };
    draw_text_line(layer, &count_box, count, small, token_by_id(s_live->short_of_min ? LUMIVV_DANGER : LUMIVV_MUTED), false);
    lv_area_t close = { row.x1, row.y1, row.x1 + s_live->preview_height - 1, row.y2 };
    draw_text_line(layer, &(lv_area_t) { close.x1 + pad, close.y1, close.x2, close.y2 }, "\xc3\x97", font_role_v(LUMIVV_TITLE), token_by_id(LUMIVV_FG), false);
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    lv_area_t text = { close.x2 + 1, row.y1, count_box.x1 - pad, row.y2 };
    draw_text_line(layer, &text, shown, font, token_by_id(placeholder ? LUMIVV_MUTED : LUMIVV_FG), !placeholder && !input_choice(field));
}

/* @cost O(keys x chars) per draw; as keyboard_draw_keys */
static void keyboard_draw(lv_event_t *e)
{
    if (!s_live || lv_event_get_target_obj(e) != s_kb.sheet) return;   /* a closed sheet waits for its async delete */
    lv_area_t sheet;
    lv_obj_get_coords(s_kb.sheet, &sheet);
    lv_layer_t *layer = lv_event_get_layer(e);
    keyboard_draw_preview(layer, &sheet);
    keyboard_draw_keys(layer);
}

#if LUMILANG_RECORDS
/* records: the sheet as its object's own style draws it (`bg`, a 1 px `outline` edge on top), its preview line and its
 * keys, into a layer whose clip the tree set (lumilang_tree_field.inc). */
/* @cost O(keys x chars) per draw; as keyboard_draw_keys */
static void keyboard_draw_sheet(lv_layer_t *layer)
{
    lv_draw_rect_dsc_t sheet;
    lv_draw_rect_dsc_init(&sheet);
    sheet.bg_color = token_by_id(LUMIVV_BG);
    sheet.border_color = token_by_id(LUMIVV_OUTLINE);
    sheet.border_width = 1;
    sheet.border_side = LV_BORDER_SIDE_TOP;
    lv_draw_rect(layer, &sheet, &s_kb.box);
    keyboard_draw_preview(layer, &s_kb.box);
    keyboard_draw_keys(layer);
}
#endif

/* The pad a pin or a number types on, and which of the number pad's optional keys its range asks for. */
static keyboard_page_t keyboard_pad_of(const input_field_t *field)
{
    return input_choice(field) ? KEYBOARD_CHOICES : field->kind == LUMIVV_NUMBER ? KEYBOARD_NUMBER : KEYBOARD_DIGITS;
}

/* A pad that is not the text keyboard: a pin's, a number's or a choice field's list. */
static bool keyboard_is_pad(const input_field_t *field)
{
    return field->kind == LUMIVV_PIN || field->kind == LUMIVV_NUMBER || input_choice(field);
}

/* The number pad's optional keys, or a choice list's option count. */
static unsigned keyboard_number_keys(const input_field_t *field)
{
    if (input_choice(field)) return field->choices->count | (field->kind == LUMIVV_MULTISELECT ? KEYBOARD_CHOICES_ENTER : 0u);
    if (field->kind != LUMIVV_NUMBER) return 0;
    return (field->min < 0 ? KEYBOARD_NUMBER_SIGN : 0u) | (field->decimals ? KEYBOARD_NUMBER_POINT : 0u);
}

static void keyboard_layout(void)
{
    input_field_t *field = keyboard_field();
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    int16_t width = (int16_t) lv_area_get_width(&sheet), height = (int16_t) lv_area_get_height(&sheet);
    int16_t gap = (int16_t) LV_MAX(2, mm_milli_px(800));
    s_live->form = px_versus_tenth_millimetres(width, 600) >= 0 ? KEYBOARD_FULL : KEYBOARD_COMPACT;   /* 6 cm */
    if (field && keyboard_is_pad(field)) s_live->page = keyboard_pad_of(field);
    keyboard_plan(&s_live->plan, s_live->form, (keyboard_page_t) s_live->page, s_kb.language, &s_live->cycles, 0,
                  s_live->preview_height, width, (int16_t) ((height - s_live->preview_height) / KEYBOARD_MAX_ROWS), gap,
                  field ? keyboard_number_keys(field) : 0);
    if (s_live->cursor >= s_live->plan.count) s_live->cursor = s_live->plan.count - 1;
}

/* Where the keyboard sits: the full width at the bottom, above a navigation bar, at most three quarters of the
 * height, keys 7 to 10 mm tall where they fit; on a round panel the inscribed square, whose corners are the
 * standing exemption (TOUCH.md rule 17). */
static void keyboard_place(void)
{
    lv_display_t *display = lv_display_get_default();
    int32_t width = lv_display_get_horizontal_resolution(display), height = lv_display_get_vertical_resolution(display);
    int32_t bottom = height - lumilang_bar_inset();
    s_live->preview_height = (int16_t) LV_MAX(mm_milli_px(8000), lv_font_get_line_height(font_role_v(LUMIVV_BODY)) + 8);
    int32_t key = LV_MAX(mm_milli_px(7000), LV_MIN((bottom * 3 / 4 - s_live->preview_height) / KEYBOARD_MAX_ROWS, mm_milli_px(10000)));
    int32_t sheet_height = LV_MIN(bottom, s_live->preview_height + KEYBOARD_MAX_ROWS * key), x = 0, y = bottom - sheet_height;
    if (!strcmp(lumilang_shape(), "round")) {
        int32_t side = LV_MIN(width, height) * 707 / 1000;
        x = (width - side) / 2;
        y = (height - side) / 2;
        width = sheet_height = side;
        s_live->preview_height = (int16_t) LV_MIN(s_live->preview_height, side / 5);
    }
#if LUMILANG_RECORDS
    s_kb.box = (lv_area_t) { x, y, x + width - 1, y + sheet_height - 1 };
#else
    lv_obj_set_pos(s_kb.sheet, x, y);
    lv_obj_set_size(s_kb.sheet, width, sheet_height);
    lv_obj_update_layout(s_kb.sheet);
#endif
}

static void keyboard_type(input_field_t *field, const char *character)
{
    char upper[KEYBOARD_CHAR_MAX + 1];
    if (field->kind == LUMIVV_NUMBER && !keyboard_number_takes(field->text, character[0], field->decimals)) return;
    if (s_live->shift) keyboard_upper(character, upper);
    else snprintf(upper, sizeof upper, "%.*s", (int) keyboard_char_bytes(character), character);
    if (!keyboard_append(field->text, sizeof field->text, field->max_chars, upper)) return;
    field->typed = true;
    if (s_live->shift == 1) s_live->shift = 0;
}

/* A multi-tap key: a tap within KEYBOARD_CYCLE_MS of the last on the same key steps the character just typed. */
static void keyboard_cycle(input_field_t *field, int index)
{
    const char *cycle = s_live->plan.keys[index].key.text;
    uint32_t now = lv_tick_get();
    char character[KEYBOARD_CHAR_MAX + 1];
    bool again = s_live->cycle_key == index && now - s_live->cycle_at < KEYBOARD_CYCLE_MS && field->text[0];
    if (again) {
        s_live->cycle_index = keyboard_cycle_char(cycle, s_live->cycle_index + 1u, character) ? s_live->cycle_index + 1 : 0;
        keyboard_delete_last(field->text);
        uint8_t shift = s_live->shift;
        s_live->shift = s_live->cycle_shift;
        keyboard_cycle_char(cycle, s_live->cycle_index, character);
        keyboard_type(field, character);
        s_live->shift = shift;
    } else {
        s_live->cycle_index = 0;
        s_live->cycle_shift = s_live->shift;
        keyboard_cycle_char(cycle, 0, character);
        keyboard_type(field, character);
    }
    s_live->cycle_key = (int8_t) index;
    s_live->cycle_at = now;
}

/* Whether enter may report the field: enough characters, and a number inside min..max (@req UI-107). */
/* @cost O(chars + options) per enter; chars <= LUMILANG_INPUT_CHARS, options <= LUMILANG_CHOICES_MAX */
static bool input_complete(const input_field_t *field)
{
    double value;
    if (field->kind == LUMIVV_MULTISELECT) return true;   /* none ticked is an answer too */
    if (input_choice(field)) return input_chosen(field) >= 0;
    if (field->kind == LUMIVV_NUMBER) return keyboard_number_parse(field->text, &value) && value >= field->min && value <= field->max;
    return keyboard_char_count(field->text) >= field->min_chars && keyboard_pattern_matches(field->text, field->pattern);
}

/* A choice field takes option `index` as its value; nothing past its options. */
static void input_pick(input_field_t *field, int index)
{
    if (!input_choice(field) || index < 0 || index >= field->choices->count) return;
    snprintf(field->text, sizeof field->text, "%s", field->choices->option[index].value);
    field->typed = true;
}

/* A multiselect's option `index` ticked or unticked: the text is rebuilt in the options' order, so it never holds a
 * value twice; one that would not fit is refused and logged. @req UI-110 */
/* @cost O(options x chars) per key; as input_ticked_labels */
static void input_toggle(input_field_t *field, int index)
{
    char text[LUMILANG_INPUT_BYTES];
    size_t at = 0;
    text[0] = '\0';
    for (int option = 0; option < field->choices->count; option++) {
        if (input_ticked(field, option) == (option != index)) {
            int wrote = snprintf(text + at, sizeof text - at, "%s%s", at ? "," : "", field->choices->option[option].value);
            if (wrote < 0 || (size_t) wrote >= sizeof text - at) {
                LUMILOG(W, 162, "input: a multiselect's ticked values do not fit %u bytes; the tick is refused", (unsigned) sizeof text);
                return;
            }
            at += (size_t) wrote;
        }
    }
    memcpy(field->text, text, sizeof text);
    field->typed = true;
}

/* @cost O(chars + options) per enter; as input_complete */
static void keyboard_submit(input_field_t *field)
{
    if (!input_complete(field)) {
        s_live->short_of_min = true;
        keyboard_invalidate_preview();   /* the count or range turns `danger` now, not at the next key */
        return;
    }
#if LUMILANG_RECORDS
    s_keyboard_hooks.submitted(field);
#else
    lv_obj_send_event(s_kb.field, LV_EVENT_READY, NULL);
#endif
    field = keyboard_field();   /* a `set` that rebuilt the screen moved the keys to the successor, or none */
    if (field && input_secret(field)) memset(field->text, 0, sizeof field->text);
    if (field) field->typed = false;
    keyboard_close();                /* and wipes a draft the rebuild left */
}

static void keyboard_page(uint8_t page)
{
    s_live->page = page;
    s_live->cursor = s_live->cursor >= 0 ? 0 : -1;
    keyboard_layout();
    keyboard_repaint_all();
}

/* A key that edits the text or the shift; a held delete clears, a held shift locks. */
static void keyboard_edit(input_field_t *field, int index, const keyboard_key_t *key, bool hold)
{
    if (key->action == KEY_TYPE || key->action == KEY_SPACE) keyboard_type(field, key->action == KEY_SPACE ? " " : key->text);
    else if (key->action == KEY_CYCLE) keyboard_cycle(field, index);
    else if (key->action == KEY_SHIFT) s_live->shift = hold ? 2 : s_live->shift ? 0 : 1;
    else if (key->action == KEY_SIGN) field->typed |= keyboard_number_negate(field->text, sizeof field->text, field->max_chars);
    else if (key->action == KEY_DELETE) {
        if (hold) field->text[0] = '\0';
        else keyboard_delete_last(field->text);
        field->typed = true;
    }
}

/* What one key does to the field and the keyboard; nothing before the submit's event replaces the field. */
/* @cost O(options x chars) per key; options <= LUMILANG_CHOICES_MAX, chars <= LUMILANG_INPUT_BYTES */
static void keyboard_act(int index, bool hold)
{
    input_field_t *field = index >= 0 && index < s_live->plan.count ? keyboard_field() : NULL;
    if (!field) return;
    const keyboard_key_t *key = &s_live->plan.keys[index].key;
    uint8_t shift_before = s_live->shift;
    s_live->short_of_min = false;
    if (key->action != KEY_CYCLE) s_live->cycle_key = -1;
    if (key->action == KEY_ENTER) {
        keyboard_submit(field);
        return;
    }
    if (key->action == KEY_PAGE) {
        keyboard_page(key->page);
        return;
    }
    if (key->action == KEY_OPTION && field->kind == LUMIVV_MULTISELECT) {
        input_toggle(field, key->page);
        keyboard_invalidate_key(index);
        keyboard_invalidate_preview();
        return;
    }
    if (key->action == KEY_OPTION) {
        input_pick(field, key->page);
        keyboard_submit(field);
        return;
    }
    keyboard_edit(field, index, key, hold);
    if (s_live->shift != shift_before) keyboard_repaint_all();
    else keyboard_invalidate_key(index);
    keyboard_invalidate_preview();
}

#define KEYBOARD_CLOSE_KEY 100   /* the preview line's close key: no index of the plan's */

/* The key under the finger: the plan's, the close key, or -1. */
static int keyboard_point_key(void)
{
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return -1;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    int32_t x = point.x - sheet.x1, y = point.y - sheet.y1;
    if (y < s_live->preview_height) return x < s_live->preview_height ? KEYBOARD_CLOSE_KEY : -1;
    return keyboard_key_at(&s_live->plan, x, y, mm_milli_px(3000));
}

/* Shift and delete held down repeat until the finger lifts. */
/* @cost O(options x chars) per key; as keyboard_act */
static void keyboard_held(void)
{
    int key = s_live->pressed;
    if (key < 0 || key >= s_live->plan.count) return;
    uint8_t action = s_live->plan.keys[key].key.action;
    if (action != KEY_SHIFT && action != KEY_DELETE) return;
    s_live->held = true;
    keyboard_act(key, true);
}

/* A lifted or lost finger: the key it was on is acted, the close key closes, and a held key already acted. */
/* @cost O(options x chars) per key; as keyboard_act */
static void keyboard_lifted(lv_event_code_t code)
{
    int key = s_live->pressed;
    s_live->pressed = -1;
    keyboard_invalidate_key(key);
    if (code != LV_EVENT_RELEASED) return;
    if (key == KEYBOARD_CLOSE_KEY) keyboard_close();
    else if (!s_live->held) keyboard_act(key, false);
}

/* @cost O(options x chars) per key; as keyboard_act */
static void keyboard_pressed(lv_event_t *e)
{
    if (!s_live || lv_event_get_target_obj(e) != s_kb.sheet) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_live->held = false;
        s_live->pressed = (int8_t) keyboard_point_key();
        keyboard_invalidate_key(s_live->pressed);
    } else if (code == LV_EVENT_LONG_PRESSED) {
        keyboard_held();
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        keyboard_lifted(code);
    }
}

static void keyboard_scrim_tapped(lv_event_t *e)
{
    if (lv_event_get_target_obj(e) == s_kb.holder) keyboard_close();
}

/* Opens the keyboard on `field`, or moves it there; the field takes the `edited` state while it types. */
static void keyboard_show(lv_obj_t *field)
{
    if (!input_of(field) || lv_obj_has_state(field, LV_STATE_DISABLED)) return;
    if (!s_live && !(s_live = lumilang_calloc(1, sizeof *s_live))) {
        KEYBOARD_NO_MEMORY();
        return;
    }
    if (s_kb.field && s_kb.field != field) lv_obj_remove_state(s_kb.field, LV_STATE_EDITED);
    s_kb.field = field;
    snprintf(s_kb.field_id, sizeof s_kb.field_id, "%s", node_id(field));
    s_live->short_of_min = false;
    s_live->cycle_key = -1;
    s_live->pressed = -1;
    lv_obj_add_state(field, LV_STATE_EDITED);
    lv_obj_invalidate(field);
    if (!s_kb.sheet) {
        keyboard_cycles_build(&s_live->cycles, s_kb.language);
        s_live->page = KEYBOARD_LETTERS;
        s_kb.holder = lv_obj_create(lv_layer_top());
        lv_obj_set_user_data(s_kb.holder, (void *) "sys_kb");
        lv_obj_remove_style_all(s_kb.holder);
        lv_obj_set_size(s_kb.holder, lv_pct(100), lv_pct(100));
        lv_obj_add_flag(s_kb.holder, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(s_kb.holder, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(s_kb.holder, keyboard_scrim_tapped, LV_EVENT_CLICKED, NULL);
        s_kb.sheet = lv_obj_create(s_kb.holder);
        lv_obj_set_user_data(s_kb.sheet, (void *) "sys_kb.sheet");
        lv_obj_remove_style_all(s_kb.sheet);
        lv_obj_set_style_bg_color(s_kb.sheet, token_by_id(LUMIVV_BG), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_kb.sheet, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_side(s_kb.sheet, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
        lv_obj_set_style_border_color(s_kb.sheet, token_by_id(LUMIVV_OUTLINE), LV_PART_MAIN);
        lv_obj_set_style_border_width(s_kb.sheet, 1, LV_PART_MAIN);
        lv_obj_add_flag(s_kb.sheet, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(s_kb.sheet, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(s_kb.sheet, keyboard_draw, LV_EVENT_DRAW_MAIN, NULL);
        lv_obj_add_event_cb(s_kb.sheet, keyboard_pressed, LV_EVENT_ALL, NULL);
        keyboard_place();
    }
    const input_field_t *typed = input_of(field);
    bool pad = keyboard_is_pad(typed);
    s_live->page = pad ? keyboard_pad_of(typed) : s_live->page >= KEYBOARD_DIGITS ? KEYBOARD_LETTERS : s_live->page;
    s_live->cursor = -1;
    keyboard_layout();
    lv_obj_invalidate(s_kb.sheet);
}

#if LUMILANG_RECORDS
/* records: the keyboard opened on the field record whose block is `field` (its id `id`), or moved there, as
 * keyboard_show() opens it on an object; the record takes the `edited` state while it types. */
static void keyboard_show_field(input_field_t *field, const char *id)
{
    bool opening = !s_live;
    if (!s_live && !(s_live = lumilang_calloc(1, sizeof *s_live))) {
        KEYBOARD_NO_MEMORY();
        return;
    }
    if (s_kb.typing && s_kb.typing != field) s_keyboard_hooks.edited(s_kb.typing, false);
    s_kb.typing = field;
    snprintf(s_kb.field_id, sizeof s_kb.field_id, "%s", id);
    s_live->short_of_min = false;
    s_live->cycle_key = -1;
    s_live->pressed = -1;
    s_keyboard_hooks.edited(field, true);
    if (opening) {
        keyboard_cycles_build(&s_live->cycles, s_kb.language);
        s_live->page = KEYBOARD_LETTERS;
        keyboard_place();
    }
    bool pad = keyboard_is_pad(field);
    s_live->page = pad ? keyboard_pad_of(field) : s_live->page >= KEYBOARD_DIGITS ? KEYBOARD_LETTERS : s_live->page;
    s_live->cursor = -1;
    keyboard_layout();
    keyboard_repaint_all();
}
#endif

bool lumilang_keyboard_back(void)
{
    if (KEYBOARD_DOWN) return false;
    keyboard_close();
    return true;
}

/* A key board's role while the keyboard is up: the ring walks the keys (no wrap across, next/previous wrap), act
 * presses the key under it, back closes. */
/* @cost O(options x chars) per key; as keyboard_act */
static void keyboard_key_role(lumilang_key_role_t role)
{
    if (role == LUMILANG_KEY_BACK) {
        keyboard_close();
        return;
    }
    if (s_live->cursor < 0) {   /* the first key shows the ring and does nothing else (SPEC 12, the ring) */
        s_live->cursor = 0;
        keyboard_invalidate_key(0);
        return;
    }
    int from = s_live->cursor, to = from;
    if (role == LUMILANG_KEY_ACT) {
        keyboard_act(from, false);
        return;
    }
    int count = s_live->plan.count;
    if (role == LUMILANG_KEY_NEXT) to = (from + 1) % count;
    else if (role == LUMILANG_KEY_PREV) to = (from + count - 1) % count;
    else if (role == LUMILANG_KEY_JUMP_NEXT) to = LV_MIN(count - 1, from + 5);
    else if (role == LUMILANG_KEY_JUMP_PREV) to = LV_MAX(0, from - 5);
    else if (role >= LUMILANG_KEY_UP)
        to = keyboard_key_toward(&s_live->plan, from, role == LUMILANG_KEY_LEFT ? -1 : role == LUMILANG_KEY_RIGHT ? 1 : 0,
                                 role == LUMILANG_KEY_UP ? -1 : role == LUMILANG_KEY_DOWN ? 1 : 0);
    s_live->cursor = (int8_t) to;
    keyboard_invalidate_key(from);
    keyboard_invalidate_key(to);
}

/* The keyboard's keys, for the tree dump: how many, and each one's area and name. */
#if LUMILANG_RECORDS
int lumilang_keyboard_keys(lv_obj_t *sheet) { (void) sheet; return 0; }   /* no field, so no keyboard sheet */

bool lumilang_keyboard_key(lv_obj_t *sheet, int index, lv_area_t *area, char name[32])
{
    (void) sheet; (void) index; (void) area; (void) name;
    return false;
}
#else
int lumilang_keyboard_keys(lv_obj_t *sheet)
{
    return sheet && sheet == s_kb.sheet ? s_live->plan.count : 0;
}

bool lumilang_keyboard_key(lv_obj_t *sheet, int index, lv_area_t *area, char name[32])
{
    if (index < 0 || index >= lumilang_keyboard_keys(sheet)) return false;
    keyboard_key_area(index, area);
    key_name(&s_live->plan.keys[index].key, name);
    return true;
}
#endif

/* ------------------------------------------------- the field's own events */

/* A segmented field's tap: the segment under the finger, or the next option for a key's act; reported at once. */
/* @cost O(options) per tap; options <= LUMILANG_CHOICES_MAX */
static void input_segment_tapped(lv_obj_t *o, input_field_t *field)
{
    lv_indev_t *indev = lv_indev_active();
    int index = (input_chosen(field) + 1) % field->choices->count;
    if (indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
        lv_point_t point;
        lv_area_t area;
        lv_indev_get_point(indev, &point);
        lv_obj_get_content_coords(o, &area);
        index = clampi((int32_t) ((point.x - area.x1) * field->choices->count / LV_MAX(1, lv_area_get_width(&area))), 0,
                         field->choices->count - 1);
    }
    input_pick(field, index);
    lv_obj_invalidate(o);
    lv_obj_send_event(o, LV_EVENT_READY, NULL);
    field = input_of(o);   /* a `set` may have rebuilt the screen */
    if (field) field->typed = false;
}

/* @cost O(options) per tap; as input_segment_tapped */
static void input_tapped(lv_event_t *e)
{
    if (!press_answer(e)) return;
    lv_obj_t *o = lv_event_get_target_obj(e);
    input_field_t *field = input_of(o);
    if (field && field->kind == LUMIVV_SEGMENTED) input_segment_tapped(o, field);
    else keyboard_show(o);
}

/* What enter reports: the verb with the text, a password's as its length alone wherever it is printed; `o` the field's
 * object (NULL for a record's report), `from` its id. One body for both builds' reports, the last statements of the
 * function using it: a macro, so the object path's input_submitted() compiles to the code it had. */
#define INPUT_REPORT(o, field, from)                                                                                    \
    double number;                                                                                                      \
    if (!strncmp(field->verb, "nav.", 4) || field->kind == LUMIVV_NUMBER) {   /* a number goes as a number, UI-107 */      \
        bool valued = field->kind == LUMIVV_NUMBER && keyboard_number_parse(field->text, &number);                         \
        lumiev_report(o, field->verb, from, valued ? &number : NULL);                                                      \
        return;                                                                                                         \
    }                                                                                                                   \
    bool secret = input_secret(field);                                                                                  \
    if (secret) printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\",\"length\":%u}\n", field->verb, from, keyboard_char_count(field->text)); \
    else {                                                                                                              \
        char escaped[LUMILANG_INPUT_BYTES * 2];                                                                            \
        lumilang_json_escape(escaped, sizeof escaped, field->text);                                                        \
        printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\",\"text\":\"%s\"}\n", field->verb, from, escaped);                \
    }                                                                                                                   \
    fflush(stdout);                                                                                                     \
    if (s_event_cb)                                                                                                     \
        s_event_cb(&(lumilang_event_t) { .kind = LUMILANG_EVENT_TEXT, .verb = field->verb, .from = from, .text = field->text, .secret = secret, \
                                      .local = built_locally(o) })

/* @cost O(chars + depth x sheets) per submit; chars <= LUMILANG_INPUT_CHARS, depth x sheets as built_locally */
static void input_submitted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    input_field_t *field = input_of(o);
    if (!field || !field->verb) return;
    const char *from = node_id(o);
    INPUT_REPORT(o, field, from);
}

/* A choice field's options: each a value, or a value and its label; past LUMILANG_CHOICES_MAX, or fewer than two, or
 * no memory for them, logged, and a field short of two options types text instead. @req UI-109 */
/* @cost O(options) per node; options <= LUMILANG_CHOICES_MAX */
static void input_choice_options(ctx_t *c, lumiv_t node, input_field_t *field)
{
    input_choices_t *choices = lumilang_calloc(1, sizeof *choices);
    if (!choices) LUMILOG(W, 159, "input: no memory for a choice field's options; it types text");
    LUMIV_FOREACH(item, choices ? P(c, node, LUMIK_OPTIONS) : lumiv_none()) {
        if (choices->count == LUMILANG_CHOICES_MAX) {
            LUMILOG(W, 160, "input: a choice field keeps its first %u options", (unsigned) LUMILANG_CHOICES_MAX);
            break;
        }
        input_option_t *option = &choices->option[choices->count];
        lumiv_t value = lumiv_is_obj(item) ? lumiv_get(item, LUMIK_VALUE) : item, label = lumiv_is_obj(item) ? lumiv_get(item, LUMIK_LABEL) : lumiv_none();
        if (!lumiv_is_str(value)) continue;
        lumiv_text(value, option->value, sizeof option->value);
        if (lumiv_is_str(label)) lumiv_text(label, option->label, sizeof option->label);
        choices->count++;
    }
    if (choices && choices->count >= 2) {
        field->choices = choices;
        return;
    }
    if (choices) LUMILOG(W, 161, "input: a choice field has fewer than two options; it types text");
    free(choices);
    field->kind = LUMIVV_TEXT;
}

/* A number field's range and places: min 0, max 100, no places unless the document says; a range that holds
 * nothing is logged and opened to the default's. */
static void input_number_options(ctx_t *c, lumiv_t node, input_field_t *field)
{
    lumiv_t least = P(c, node, LUMIK_MIN), most = P(c, node, LUMIK_MAX);
    field->min = lumiv_is_num(least) ? lumiv_dbl(least) : 0;
    field->max = lumiv_is_num(most) ? lumiv_dbl(most) : 100;
    field->decimals = (uint8_t) clampi(lumiv_int(P(c, node, LUMIK_DECIMALS), 0), 0, 3);
    if (field->min < field->max) return;
    LUMILOG(W, 156, "input: a number field's min is not below its max; it takes 0 to 100");
    field->min = 0;
    field->max = 100;
}

/* A text field's pattern from the document's word; none for any other. @req UI-112 */
static keyboard_pattern_t input_pattern_of(lumiv_t word)
{
    int vocab = lumiv_is_str(word) ? lumiv_vocab(word) : -1;
    return vocab == LUMIVV_EMAIL ? KEYBOARD_PATTERN_EMAIL : vocab == LUMIVV_DIGITS ? KEYBOARD_PATTERN_DIGITS
         : vocab == LUMIVV_HOSTNAME ? KEYBOARD_PATTERN_HOSTNAME : vocab == LUMIVV_HEXADECIMAL ? KEYBOARD_PATTERN_HEX : KEYBOARD_PATTERN_NONE;
}

/* A field's kind from the document's word: text for any word the panel does not know as a kind. */
static uint8_t input_kind_of(int vocab)
{
    static const int KINDS[] = { LUMIVV_PASSWORD, LUMIVV_PIN, LUMIVV_NUMBER, LUMIVV_SELECT, LUMIVV_SEGMENTED, LUMIVV_MULTISELECT };
    for (size_t index = 0; index < sizeof KINDS / sizeof KINDS[0]; index++)
        if (vocab == KINDS[index]) return (uint8_t) vocab;
    return LUMIVV_TEXT;
}

static bool input_kind_chooses(uint8_t kind)
{
    return kind == LUMIVV_SELECT || kind == LUMIVV_SEGMENTED || kind == LUMIVV_MULTISELECT;
}

/* What the document says of the field: its kind, its lengths and its placeholder. */
/* @cost O(options) per node; options <= LUMILANG_CHOICES_MAX */
static void input_options(ctx_t *c, lumiv_t node, input_field_t *field)
{
    lumiv_t kind = P(c, node, LUMIK_KIND);
    field->kind = input_kind_of(lumiv_is_str(kind) ? lumiv_vocab(kind) : LUMIVV_TEXT);
    if (input_kind_chooses(field->kind)) input_choice_options(c, node, field);
    if (field->kind == LUMIVV_TEXT) field->pattern = (uint8_t) input_pattern_of(P(c, node, LUMIK_PATTERN));
    lumiv_t most = P(c, node, LUMIK_MAX_LENGTH), least = P(c, node, LUMIK_MIN_LENGTH);
    int32_t default_chars = field->kind == LUMIVV_NUMBER ? LUMILANG_NUMBER_DEFAULT : LUMILANG_INPUT_DEFAULT;
    field->max_chars = (uint8_t) LV_MAX(1, LV_MIN(lumiv_is_num(most) ? lumiv_int(most, default_chars) : default_chars, LUMILANG_INPUT_CHARS));
    if (field->kind == LUMIVV_NUMBER) input_number_options(c, node, field);
    field->min_chars = (uint8_t) LV_MAX(0, LV_MIN(lumiv_is_num(least) ? lumiv_int(least, 0) : 0, field->max_chars));
    unsigned length = 0;
    lumiv_t hint = P(c, node, LUMIK_PLACEHOLDER);
    const char *text = lumiv_is_str(hint) ? lumiv_span(hint, &length) : NULL;
    if (text) snprintf(field->placeholder, sizeof field->placeholder, "%.*s", (int) length, text);
}

#if LUMILANG_RECORDS
/* records: what enter or a segment reports from a field record (input_submitted()); `from` its id. */
/* @cost O(chars) per submit; chars <= LUMILANG_INPUT_CHARS */
static void input_report(const input_field_t *field, const char *from)
{
    INPUT_REPORT(NULL, field, from);
}

/* records: a field read from its node as build_input() reads one: its kind, lengths, options and placeholder, and the
 * value it shows (a password's none). */
/* @cost O(options + chars) per node; as input_options and input_value */
static void input_read(ctx_t *c, lumiv_t node, input_field_t *field)
{
    input_options(c, node, field);
    lumiv_t value = field->kind == LUMIVV_PASSWORD ? lumiv_none() : P(c, node, LUMIK_VALUE);
    if (lumiv_ok(value)) input_value(field, bound(c, value));
}
#endif

/* The same field built again while the keyboard types into it, before or after the old one goes: the typing
 * carries over and the keys type on. */
static void input_carry_over(lv_obj_t *o, input_field_t *field)
{
    input_field_t *before = input_of(s_kb.field);
    if (before && s_kb.field != o && !strcmp(s_kb.field_id, node_id(o))) {
        memcpy(field->text, before->text, sizeof field->text);
        field->typed = before->typed;
        s_kb.successor = o;
    } else if (s_kb.draft && !strcmp(s_kb.field_id, node_id(o))) {
        memcpy(field->text, s_kb.draft->text, sizeof field->text);
        field->typed = s_kb.draft->typed;
        draft_drop();
        s_kb.field = o;
        lv_obj_add_state(o, LV_STATE_EDITED);
        if (s_kb.sheet) lv_obj_invalidate(s_kb.sheet);
    }
}

/* The field's widget: a plain box that draws its own line of text; the text lives on the lumilang heap, not in
 * LVGL's pool. A field with no room for its text is a placeholder-less empty box, logged. */
/* @cost O(chars) per node; chars <= LUMILANG_INPUT_CHARS */
static void build_input(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    input_field_t *field = lumilang_calloc(1, sizeof *field);
    if (!field) {
        LUMILOG(W, 153, "input: no memory for a field's text");
        c->rep->ignored_props++;
        return;
    }
    input_options(c, node, field);
    lumiv_t value = field->kind == LUMIVV_PASSWORD ? lumiv_none() : P(c, node, LUMIK_VALUE);
    if (lumiv_ok(value)) input_value(field, bound(c, value));

    lumiv_t submit = lumiv_get(P(c, node, LUMIK_ON), LUMIK_SUBMIT);
    field->verb = action_verb(c, o, submit);
    lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, input_draw, LV_EVENT_DRAW_MAIN, field);
    lv_obj_add_event_cb(o, input_deleted, LV_EVENT_DELETE, field);
    lv_obj_add_event_cb(o, input_tapped, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(o, input_submitted, LV_EVENT_READY, NULL);   /* before a `set`, which may rebuild the screen */
    if (lumiv_ok(value) && state_binding(value)) lumip_add(c, o, value, LUMIP_INPUT, false);
    input_carry_over(o, field);
}

/* A bound value that moved, patched in place. */
/* @cost O(chars) per patch; chars <= LUMILANG_INPUT_CHARS */
static void input_patch(lumip_entry_t *e, lumiv_t now, int *moved)
{
    input_field_t *field = input_of(e->obj);
    if (field && input_value(field, now)) {
        lv_obj_invalidate(e->obj);
        (*moved)++;
    }
}

#if LUMILANG_RECORDS
/* records: a field record's block going with its tree (a rebuild, another document), as input_deleted() has an
 * object's: the one the keys type into is kept as the draft the field of the same id built next takes, its keyboard
 * closed after the rebuild if none does; any other is wiped. */
static void input_record_gone(input_field_t *field)
{
    if (s_kb.typing != field) {
        input_free(field);
        return;
    }
    s_kb.typing = NULL;
    draft_drop();
    s_kb.draft = field;
    lv_async_call(keyboard_orphaned, NULL);
}

/* records: a field record built while the keyboard types into the field of its id (`id`), before or after the old one
 * went, as input_carry_over() has an object's: the typing carries over and the keys type into it. Whether it does. */
static bool input_record_carry(input_field_t *field, const char *id)
{
    const input_field_t *before = s_kb.typing ? s_kb.typing : s_kb.draft;
    if (!before || before == field || strcmp(s_kb.field_id, id)) return false;
    memcpy(field->text, before->text, sizeof field->text);
    field->typed = before->typed;
    draft_drop();
    s_kb.typing = field;
    return true;
}
#endif
