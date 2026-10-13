#pragma once
/* A text field (`input`) and the system keyboard it opens on the top layer: the field's text, mask and caret,
 * which field takes the keys, the keyboard's press, draw and keys, submit; not the layouts or the UTF-8 edits
 * (lumilang_keyboard_math.h). A part of lumilang.c. @req UI-106 @lumilang-cap text_input */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_keyboard_math.h"

#define LUMILANG_INPUT_CHARS     64                                   /* $defs/node_input max_length's maximum */
#define LUMILANG_INPUT_BYTES     (LUMILANG_INPUT_CHARS * KEYBOARD_CHAR_MAX + 1)
#define LUMILANG_INPUT_DEFAULT   32
#define LUMILANG_NUMBER_DEFAULT  12                                   /* a number field's characters unless max_length says */
#define LUMILANG_PLACEHOLDER_MAX 48

typedef struct {
    uint8_t kind;              /* LUMIVV_TEXT, LUMIVV_PASSWORD, LUMIVV_PIN or LUMIVV_NUMBER */
    uint8_t max_chars, min_chars;
    uint8_t decimals;          /* a number's places after the point */
    double min, max;           /* a number's range: enter outside it does nothing */
    bool typed;                /* typed into since the server's value: a server change waits for submit */
    const char *verb;          /* on.submit's emit or nav verb, or NULL */
    char placeholder[LUMILANG_PLACEHOLDER_MAX + 1];
    char text[LUMILANG_INPUT_BYTES];
} input_field_t;

static struct {
    lv_obj_t *holder, *sheet, *field;   /* the keyboard's scrim and keys, and the field it types into */
    lv_obj_t *successor;                /* the same field built again under a rebuild: the keys move to it */
    input_field_t *draft;               /* the typed field a rebuild deleted, until its successor takes it */
    char draft_id[48];
    keyboard_language_t language;
} s_kb;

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

/* What the field shows: the text, a bullet a character for a password or pin, else the placeholder (`*placeholder`). */
/* @cost O(chars) per call; chars <= LUMILANG_INPUT_CHARS */
static const char *input_shown(const input_field_t *field, char *out, size_t cap, bool *placeholder)
{
    *placeholder = !field->text[0];
    if (*placeholder) return field->placeholder;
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
        bar.bg_color = lumilang_token("accent");
        lv_area_t at = { box.x2 + 1, box.y1, box.x2 + 2, box.y2 };
        lv_draw_rect(layer, &bar, &at);
    }
    layer->_clip_area = clip_was;
}

/* @cost O(chars) per call; chars <= LUMILANG_INPUT_CHARS */
static void input_draw(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    input_field_t *field = lv_event_get_user_data(e);
    lv_area_t area;
    lv_obj_get_content_coords(o, &area);
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    lv_color_t colour = placeholder ? lumilang_token("muted") : lv_obj_get_style_text_color(o, LV_PART_MAIN);
    draw_text_line(lv_event_get_layer(e), &area, shown, lv_obj_get_style_text_font(o, LV_PART_MAIN), colour,
                   s_kb.field == o && !placeholder);
}

static input_field_t *input_of(lv_obj_t *o)
{
    return o ? event_user_data(o, input_draw) : NULL;
}

/* @cost O(chars) per call; chars <= LUMILANG_INPUT_CHARS */
const char *lumilang_input_text(lv_obj_t *o, char *out, size_t cap)
{
    input_field_t *field = input_of(o);
    bool placeholder;
    return field ? input_shown(field, out, cap, &placeholder) : NULL;
}

bool lumilang_input_is(lv_obj_t *o)
{
    return input_of(o) != NULL;
}

bool lumilang_keyboard_open(void)
{
    return s_kb.sheet != NULL;
}

static void draft_drop(void)
{
    if (!s_kb.draft) return;
    memset(s_kb.draft, 0, sizeof *s_kb.draft);
    free(s_kb.draft);
    s_kb.draft = NULL;
}

/* Closes the keyboard; the field keeps what was typed, unsent. */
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

/* After a rebuild: a typed field no successor took closes its keyboard and its draft is wiped. */
static void keyboard_orphaned(void *unused)
{
    (void) unused;
    if (!s_kb.field) keyboard_close();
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
        snprintf(s_kb.draft_id, sizeof s_kb.draft_id, "%s", node_id(o));
        s_kb.draft = field;   /* kept, not freed: the successor copies it */
        lv_async_call(keyboard_orphaned, NULL);
        return;
    }
    memset(field, 0, sizeof *field);
    free(field);
}

/* A server's text as the field may hold it, in place: cleaned of what no keyboard types, a pin's digits only, cut
 * at max_length; each said, never silently. */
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
    LUMILOG(W, 152, "input: its value has %u characters; max_length %u keeps the first", count, field->max_chars);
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
    return true;
}

/* ----------------------------------------------------------- the keyboard */

static const char *const KEYBOARD_PAGE_NAMES[5] = { "letters", "accents", "symbols", "digits", "number" };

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
    case KEY_ENTER: return "OK";
    case KEY_SPACE: return "";
    default: return key->text;
    }
}

/* A key's name in the tree dump: its character, a cycle's text, or its role. */
static const char *key_name(const keyboard_key_t *key, char out[32])
{
    static const char *const ROLES[] = { [KEY_SHIFT] = "shift", [KEY_DELETE] = "delete", [KEY_ENTER] = "enter", [KEY_SPACE] = "space",
                                         [KEY_SIGN] = "sign" };
    if (key->action == KEY_TYPE) snprintf(out, 32, "sys_kb.%.*s", (int) keyboard_char_bytes(key->text), key->text);
    else if (key->action == KEY_CYCLE) snprintf(out, 32, "sys_kb.%s", key->text);
    else if (key->action == KEY_PAGE) snprintf(out, 32, "sys_kb.%s", KEYBOARD_PAGE_NAMES[key->page]);
    else snprintf(out, 32, "sys_kb.%s", ROLES[key->action]);
    return out;
}

static bool keyboard_epaper(void)
{
    lumilang_display_t display = lumilang_theme_cfg()->display;
    return display == LUMILANG_DISPLAY_MONO || display == LUMILANG_DISPLAY_GREY;
}

static void keyboard_key_area(int index, lv_area_t *area)
{
    lv_area_t sheet;
    lv_obj_get_coords(s_kb.sheet, &sheet);
    const keyboard_place_t *place = &s_live->plan.keys[index];
    area->x1 = sheet.x1 + place->x;
    area->y1 = sheet.y1 + place->y;
    area->x2 = area->x1 + place->w - 1;
    area->y2 = area->y1 + place->h - 1;
}

/* Only the key that changed is drawn again: on e-paper that is the partial refresh. */
static void keyboard_invalidate_key(int index)
{
    if (!s_kb.sheet || index < 0 || index >= s_live->plan.count) return;
    lv_area_t area;
    keyboard_key_area(index, &area);
    lv_obj_invalidate_area(s_kb.sheet, &area);
}

static void keyboard_invalidate_preview(void)
{
    lv_area_t sheet;
    lv_obj_get_coords(s_kb.sheet, &sheet);
    sheet.y2 = sheet.y1 + s_live->preview_height - 1;
    lv_obj_invalidate_area(s_kb.sheet, &sheet);
    if (s_kb.field) lv_obj_invalidate(s_kb.field);
}

/* A key's face: accent while pressed (never on paper) and for enter; shift shows once and locked; the ring. */
static bool key_face(int index, const keyboard_key_t *key, bool paper, lv_draw_rect_dsc_t *face)
{
    bool lit = (index == s_live->pressed || key->action == KEY_ENTER) && !paper;
    bool special = key->action != KEY_TYPE && key->action != KEY_CYCLE && key->action != KEY_SPACE;
    lv_draw_rect_dsc_init(face);
    face->radius = mm_to_px(0.8);
    const char *token = lit ? "accent" : special ? "surface_3" : "surface_2";
    if (key->action == KEY_SHIFT && s_live->shift) token = s_live->shift == 2 ? "accent" : "surface_2";
    face->bg_color = lumilang_token(paper ? "bg" : token);
    face->border_color = lumilang_token("fg");
    face->border_width = index == s_live->cursor ? LV_MAX(2, mm_to_px(paper ? 1.2 : 0.6)) : paper ? 1 : 0;
    return lit;
}

/* @cost O(keys) per draw; keys <= KEYBOARD_MAX_KEYS */
static void keyboard_draw_keys(lv_layer_t *layer)
{
    bool paper = keyboard_epaper();
    for (int index = 0; index < s_live->plan.count; index++) {
        const keyboard_key_t *key = &s_live->plan.keys[index].key;
        lv_area_t area;
        keyboard_key_area(index, &area);
        lv_draw_rect_dsc_t face;
        bool lit = key_face(index, key, paper, &face);
        lv_draw_rect(layer, &face, &area);
        char caption[24];
        const char *text = key_caption(key, caption);
        if (!text[0]) continue;
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.text = text;
        label.font = font_role_v(key->action == KEY_CYCLE || key->action == KEY_PAGE ? LUMIVV_CAPTION : LUMIVV_BODY);
        label.color = lumilang_token(lit ? "on_accent" : "fg");
        label.align = LV_TEXT_ALIGN_CENTER;
        int32_t line = lv_font_get_line_height(label.font), height = lv_area_get_height(&area);
        lv_area_t box = { area.x1, area.y1 + (height - line) / 2, area.x2, area.y1 + (height + line) / 2 };
        lv_draw_label(layer, &label, &box);
    }
}

/* The keyboard's top line: a close key at the start, what the field holds, and its count at the end. */
/* @cost O(chars) per draw; chars <= LUMILANG_INPUT_CHARS */
static void keyboard_draw_preview(lv_layer_t *layer, const lv_area_t *sheet)
{
    input_field_t *field = input_of(s_kb.field);
    if (!field) return;
    lv_area_t row = { sheet->x1, sheet->y1, sheet->x2, sheet->y1 + s_live->preview_height - 1 };
    const lv_font_t *font = font_role_v(LUMIVV_BODY), *small = font_role_v(LUMIVV_CAPTION);
    int32_t pad = mm_to_px(1.5);
    char count[40];
    if (field->kind == LUMIVV_NUMBER) snprintf(count, sizeof count, "%.*f \xe2\x80\x93 %.*f", field->decimals, field->min, field->decimals, field->max);
    else snprintf(count, sizeof count, "%u/%u", keyboard_char_count(field->text), field->max_chars);
    int32_t count_width = text_width(count, small);
    lv_area_t count_box = { row.x2 - pad - count_width, row.y1, row.x2 - pad, row.y2 };
    draw_text_line(layer, &count_box, count, small, lumilang_token(s_live->short_of_min ? "danger" : "muted"), false);
    lv_area_t close = { row.x1, row.y1, row.x1 + s_live->preview_height - 1, row.y2 };
    draw_text_line(layer, &(lv_area_t) { close.x1 + pad, close.y1, close.x2, close.y2 }, "\xc3\x97", font_role_v(LUMIVV_TITLE), lumilang_token("fg"), false);
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    lv_area_t text = { close.x2 + 1, row.y1, count_box.x1 - pad, row.y2 };
    draw_text_line(layer, &text, shown, font, lumilang_token(placeholder ? "muted" : "fg"), !placeholder);
}

/* @cost O(keys + chars) per draw; keys <= KEYBOARD_MAX_KEYS, chars <= LUMILANG_INPUT_CHARS */
static void keyboard_draw(lv_event_t *e)
{
    if (!s_live || lv_event_get_target_obj(e) != s_kb.sheet) return;   /* a closed sheet waits for its async delete */
    lv_area_t sheet;
    lv_obj_get_coords(s_kb.sheet, &sheet);
    lv_layer_t *layer = lv_event_get_layer(e);
    keyboard_draw_preview(layer, &sheet);
    keyboard_draw_keys(layer);
}

/* The pad a pin or a number types on, and which of the number pad's optional keys its range asks for. */
static keyboard_page_t keyboard_pad_of(const input_field_t *field)
{
    return field->kind == LUMIVV_NUMBER ? KEYBOARD_NUMBER : KEYBOARD_DIGITS;
}

static unsigned keyboard_number_keys(const input_field_t *field)
{
    if (field->kind != LUMIVV_NUMBER) return 0;
    return (field->min < 0 ? KEYBOARD_NUMBER_SIGN : 0u) | (field->decimals ? KEYBOARD_NUMBER_POINT : 0u);
}

static void keyboard_layout(void)
{
    input_field_t *field = input_of(s_kb.field);
    lv_area_t sheet;
    lv_obj_get_coords(s_kb.sheet, &sheet);
    int16_t width = (int16_t) lv_area_get_width(&sheet), height = (int16_t) lv_area_get_height(&sheet);
    int16_t gap = (int16_t) LV_MAX(2, mm_to_px(0.8));
    s_live->form = width * 25.4 / lumilang_dpi() / 10 >= 6.0 ? KEYBOARD_FULL : KEYBOARD_COMPACT;
    if (field && (field->kind == LUMIVV_PIN || field->kind == LUMIVV_NUMBER)) s_live->page = keyboard_pad_of(field);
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
    s_live->preview_height = (int16_t) LV_MAX(mm_to_px(8), lv_font_get_line_height(font_role_v(LUMIVV_BODY)) + 8);
    int32_t key = LV_MAX(mm_to_px(7), LV_MIN((bottom * 3 / 4 - s_live->preview_height) / KEYBOARD_MAX_ROWS, mm_to_px(10)));
    int32_t sheet_height = LV_MIN(bottom, s_live->preview_height + KEYBOARD_MAX_ROWS * key), x = 0, y = bottom - sheet_height;
    if (!strcmp(lumilang_shape(), "round")) {
        int32_t side = LV_MIN(width, height) * 707 / 1000;
        x = (width - side) / 2;
        y = (height - side) / 2;
        width = sheet_height = side;
        s_live->preview_height = (int16_t) LV_MIN(s_live->preview_height, side / 5);
    }
    lv_obj_set_pos(s_kb.sheet, x, y);
    lv_obj_set_size(s_kb.sheet, width, sheet_height);
    lv_obj_update_layout(s_kb.sheet);
}

static void keyboard_type(const char *character)
{
    input_field_t *field = input_of(s_kb.field);
    char upper[KEYBOARD_CHAR_MAX + 1];
    if (field->kind == LUMIVV_NUMBER && !keyboard_number_takes(field->text, character[0], field->decimals)) return;
    if (s_live->shift) keyboard_upper(character, upper);
    else snprintf(upper, sizeof upper, "%.*s", (int) keyboard_char_bytes(character), character);
    if (!keyboard_append(field->text, sizeof field->text, field->max_chars, upper)) return;
    field->typed = true;
    if (s_live->shift == 1) s_live->shift = 0;
}

/* A multi-tap key: a tap within KEYBOARD_CYCLE_MS of the last on the same key steps the character just typed. */
static void keyboard_cycle(int index)
{
    input_field_t *field = input_of(s_kb.field);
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
        keyboard_type(character);
        s_live->shift = shift;
    } else {
        s_live->cycle_index = 0;
        s_live->cycle_shift = s_live->shift;
        keyboard_cycle_char(cycle, 0, character);
        keyboard_type(character);
    }
    s_live->cycle_key = (int8_t) index;
    s_live->cycle_at = now;
}

/* Whether enter may report the field: enough characters, and a number inside min..max (@req UI-107). */
static bool input_complete(const input_field_t *field)
{
    double value;
    if (field->kind == LUMIVV_NUMBER) return keyboard_number_parse(field->text, &value) && value >= field->min && value <= field->max;
    return keyboard_char_count(field->text) >= field->min_chars;
}

static void keyboard_submit(void)
{
    input_field_t *field = input_of(s_kb.field);
    if (!input_complete(field)) {
        s_live->short_of_min = true;
        keyboard_invalidate_preview();   /* the count or range turns `danger` now, not at the next key */
        return;
    }
    lv_obj_send_event(s_kb.field, LV_EVENT_READY, NULL);
    field = input_of(s_kb.field);   /* a `set` that rebuilt the screen moved the keys to the successor, or none */
    if (field && input_secret(field)) memset(field->text, 0, sizeof field->text);
    if (field) field->typed = false;
    keyboard_close();                /* and wipes a draft the rebuild left */
}

static void keyboard_page(uint8_t page)
{
    s_live->page = page;
    s_live->cursor = s_live->cursor >= 0 ? 0 : -1;
    keyboard_layout();
    lv_obj_invalidate(s_kb.sheet);
}

/* A key that edits the text or the shift; a held delete clears, a held shift locks. */
static void keyboard_edit(int index, const keyboard_key_t *key, bool hold)
{
    input_field_t *field = input_of(s_kb.field);
    if (key->action == KEY_TYPE || key->action == KEY_SPACE) keyboard_type(key->action == KEY_SPACE ? " " : key->text);
    else if (key->action == KEY_CYCLE) keyboard_cycle(index);
    else if (key->action == KEY_SHIFT) s_live->shift = hold ? 2 : s_live->shift ? 0 : 1;
    else if (key->action == KEY_SIGN) field->typed |= keyboard_number_negate(field->text, sizeof field->text, field->max_chars);
    else if (key->action == KEY_DELETE) {
        if (hold) field->text[0] = '\0';
        else keyboard_delete_last(field->text);
        field->typed = true;
    }
}

/* What one key does to the field and the keyboard. */
static void keyboard_act(int index, bool hold)
{
    if (index < 0 || index >= s_live->plan.count || !input_of(s_kb.field)) return;
    const keyboard_key_t *key = &s_live->plan.keys[index].key;
    uint8_t shift_before = s_live->shift;
    s_live->short_of_min = false;
    if (key->action != KEY_CYCLE) s_live->cycle_key = -1;
    if (key->action == KEY_ENTER) {
        keyboard_submit();
        return;
    }
    if (key->action == KEY_PAGE) {
        keyboard_page(key->page);
        return;
    }
    keyboard_edit(index, key, hold);
    if (s_live->shift != shift_before) lv_obj_invalidate(s_kb.sheet);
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
    lv_obj_get_coords(s_kb.sheet, &sheet);
    int32_t x = point.x - sheet.x1, y = point.y - sheet.y1;
    if (y < s_live->preview_height) return x < s_live->preview_height ? KEYBOARD_CLOSE_KEY : -1;
    return keyboard_key_at(&s_live->plan, x, y, mm_to_px(3));
}

static void keyboard_pressed(lv_event_t *e)
{
    if (!s_live || lv_event_get_target_obj(e) != s_kb.sheet) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s_live->held = false;
        s_live->pressed = (int8_t) keyboard_point_key();
        keyboard_invalidate_key(s_live->pressed);
    } else if (code == LV_EVENT_LONG_PRESSED) {
        int key = s_live->pressed;
        if (key >= 0 && key < s_live->plan.count && (s_live->plan.keys[key].key.action == KEY_SHIFT || s_live->plan.keys[key].key.action == KEY_DELETE)) {
            s_live->held = true;
            keyboard_act(key, true);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        int key = s_live->pressed;
        s_live->pressed = -1;
        keyboard_invalidate_key(key);
        if (code == LV_EVENT_RELEASED && key == KEYBOARD_CLOSE_KEY) keyboard_close();
        else if (code == LV_EVENT_RELEASED && !s_live->held) keyboard_act(key, false);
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
        LUMILOG(W, 154, "input: no memory for the keyboard; the field stays closed");
        return;
    }
    if (s_kb.field && s_kb.field != field) lv_obj_remove_state(s_kb.field, LV_STATE_EDITED);
    s_kb.field = field;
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
        lv_obj_set_style_bg_color(s_kb.sheet, lumilang_token("bg"), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_kb.sheet, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_side(s_kb.sheet, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
        lv_obj_set_style_border_color(s_kb.sheet, lumilang_token("outline"), LV_PART_MAIN);
        lv_obj_set_style_border_width(s_kb.sheet, 1, LV_PART_MAIN);
        lv_obj_add_flag(s_kb.sheet, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(s_kb.sheet, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(s_kb.sheet, keyboard_draw, LV_EVENT_DRAW_MAIN, NULL);
        lv_obj_add_event_cb(s_kb.sheet, keyboard_pressed, LV_EVENT_ALL, NULL);
        keyboard_place();
    }
    const input_field_t *typed = input_of(field);
    bool pad = typed->kind == LUMIVV_PIN || typed->kind == LUMIVV_NUMBER;
    s_live->page = pad ? keyboard_pad_of(typed) : s_live->page >= KEYBOARD_DIGITS ? KEYBOARD_LETTERS : s_live->page;
    s_live->cursor = -1;
    keyboard_layout();
    lv_obj_invalidate(s_kb.sheet);
}

bool lumilang_keyboard_back(void)
{
    if (!s_kb.sheet) return false;
    keyboard_close();
    return true;
}

/* A key board's role while the keyboard is up: the ring walks the keys (no wrap across, next/previous wrap), act
 * presses the key under it, back closes. */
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

/* ------------------------------------------------- the field's own events */

static void input_tapped(lv_event_t *e)
{
    if (!press_answer(e)) return;
    keyboard_show(lv_event_get_target_obj(e));
}

/* What enter reports: the verb with the text, a password's as its length alone wherever it is printed. */
/* @cost O(chars + depth x sheets) per submit; chars <= LUMILANG_INPUT_CHARS, depth x sheets as built_locally */
static void input_submitted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    input_field_t *field = input_of(o);
    if (!field || !field->verb) return;
    const char *from = node_id(o);
    double number;
    if (!strncmp(field->verb, "nav.", 4) || field->kind == LUMIVV_NUMBER) {   /* a number goes as a number, UI-107 */
        bool valued = field->kind == LUMIVV_NUMBER && keyboard_number_parse(field->text, &number);
        lumiev_report(o, field->verb, from, valued ? &number : NULL);
        return;
    }
    bool secret = input_secret(field);
    if (secret) printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\",\"length\":%u}\n", field->verb, from, keyboard_char_count(field->text));
    else {
        char escaped[LUMILANG_INPUT_BYTES * 2];
        lumilang_json_escape(escaped, sizeof escaped, field->text);
        printf("@@FEV {\"verb\":\"%s\",\"from\":\"%s\",\"text\":\"%s\"}\n", field->verb, from, escaped);
    }
    fflush(stdout);
    if (s_event_cb)
        s_event_cb(&(lumilang_event_t) { .kind = LUMILANG_EVENT_TEXT, .verb = field->verb, .from = from, .text = field->text, .secret = secret,
                                      .local = built_locally(o) });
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

/* What the document says of the field: its kind, its lengths and its placeholder. */
static void input_options(ctx_t *c, lumiv_t node, input_field_t *field)
{
    lumiv_t kind = P(c, node, LUMIK_KIND);
    int vocab = lumiv_is_str(kind) ? lumiv_vocab(kind) : LUMIVV_TEXT;
    field->kind = (uint8_t) (vocab == LUMIVV_PASSWORD || vocab == LUMIVV_PIN || vocab == LUMIVV_NUMBER ? vocab : LUMIVV_TEXT);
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

/* The same field built again while the keyboard types into it, before or after the old one goes: the typing
 * carries over and the keys type on. */
static void input_carry_over(lv_obj_t *o, input_field_t *field)
{
    input_field_t *before = input_of(s_kb.field);
    if (before && s_kb.field != o && !strcmp(node_id(s_kb.field), node_id(o))) {
        memcpy(field->text, before->text, sizeof field->text);
        field->typed = before->typed;
        s_kb.successor = o;
    } else if (s_kb.draft && !strcmp(s_kb.draft_id, node_id(o))) {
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
