#pragma once
/* A text field (`input`) and the system keyboard it opens on the top layer: the field's text, mask and caret,
 * which field takes the keys, the keyboard's press, draw and keys, submit; not the layouts or the UTF-8 edits
 * (lumilang_keyboard_math.h). A part of lumilang.c. @req UI-106 @lumilang-cap text_input */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define INPUT_CHOICES (LUMILANG_INPUT_SELECT || LUMILANG_INPUT_MULTISELECT || LUMILANG_INPUT_SEGMENTED)   /* a field with options */
#define KEYBOARD_WITH_CHOICES (LUMILANG_INPUT_SELECT || LUMILANG_INPUT_MULTISELECT)   /* a segmented field opens no list */
#define KEYBOARD_WITH_NUMBER LUMILANG_INPUT_NUMBER
#include "lumilang_keyboard_math.h"
/* The keyboard's own density: what was entered, put back by KEYBOARD_AS. */
#if LUMILANG_DENSITY
#define KEYBOARD_TWICE(was) bool was = density_switch(true)
#define KEYBOARD_AS(was) do { if (was) density_switch(false); } while (0)
#else
#define KEYBOARD_TWICE(was) ((void) 0)
#define KEYBOARD_AS(was) ((void) 0)
#endif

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
    bool layered;              /* in a layer of the host's, not the screen's document */
    uint16_t record;           /* the record that hosts it, in `tree`; both in padding */
    double min, max;           /* a number's range: enter outside it does nothing */
    bool typed;                /* typed into since the server's value: a server change waits for submit */
    uint8_t tree;              /* the number of the tree whose record hosts it (tree_numbered()) */
    const char *verb;          /* on.submit's emit or nav verb, or NULL */
    input_choices_t *choices;  /* a choice field's options, else NULL */
    char placeholder[LUMILANG_PLACEHOLDER_MAX + 1];
    char text[LUMILANG_INPUT_BYTES];
} input_field_t;
_Static_assert(offsetof(input_field_t, verb) == offsetof(input_field_t, typed) + sizeof(void *), "a field's tree number lies in the room after typed");

static struct {
    input_field_t *draft;               /* the typed field a rebuild deleted, until its successor takes it */
    char field_id[48];                  /* the typed field's id: its document is freed before it is @req UI-106 */
    keyboard_language_t language;
    input_field_t *typing;              /* the field record's block the keys type into (lumilang_tree_field.inc) */
    lv_area_t box;                      /* the sheet's box while it is up, drawn over the tree */
} s_kb;

/* What the keyboard asks of the field record it types into (lumilang_tree_field.inc); lumilang.c fills the table. @req CI-31 */
typedef struct {
    void (*edited)(const input_field_t *field, bool on);   /* tree_field_edited(): its `edited` state, the field repainted */
    void (*repaint)(const input_field_t *field);           /* tree_field_repaint(): its box drawn again */
    void (*submitted)(input_field_t *field);               /* tree_field_submitted(): enter reports it */
} keyboard_hooks_t;
static const keyboard_hooks_t s_keyboard_hooks;

/* Whether this image keeps a field of `kind`: a choice field's and a number's are parts (UI-208), refused at the build
 * (input_parts_check()) and read as text where the part is out, so `INPUT_IS` folds their code away. Macros, so an image
 * with every part compiles the very text it did before the parts. */
#define INPUT_KIND_KEPT(kind) ((kind) == LUMIVV_NUMBER ? LUMILANG_INPUT_NUMBER : (kind) == LUMIVV_SELECT ? LUMILANG_INPUT_SELECT \
    : (kind) == LUMIVV_MULTISELECT ? LUMILANG_INPUT_MULTISELECT : (kind) == LUMIVV_SEGMENTED ? LUMILANG_INPUT_SEGMENTED : 1)
#define INPUT_IS(field, kind_word) (INPUT_KIND_KEPT(kind_word) && (field)->kind == (kind_word))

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
    int16_t preview_height;             /* where the keys start */
    int16_t disc, cap_height;           /* a round panel's diameter and its close key's cap above the text line; else 0 */
    bool masked;                        /* a password shows bullets on the preview line; off when the keyboard opens */
} keyboard_live_t;
static keyboard_live_t *s_live;

/* Whether the keyboard is up, the field the keys type into, the sheet's box, a part of the sheet or all of it drawn
 * again, the field drawn again: the sheet is a box over the tree and the field a record's block (lumilang_tree_field.inc). */
#define KEYBOARD_UP (s_live != NULL)
#define KEYBOARD_DOWN (!s_live)
static input_field_t *keyboard_field(void) { return s_kb.typing; }
/* @lv-obj-del FI1 keyboard_sheet_box.arm,keyboard_repaint.arm: lv_obj_get_coords lv_obj_invalidate_area -> keyboard_sheet_box */
static void keyboard_sheet_box(lv_area_t *box) { *box = s_kb.box; }
/* @cost O(areas x areas) per repaint; as surface_dirty */
static void keyboard_repaint(const lv_area_t *area) { surface_dirty(area); }
/* @lv-obj-del FI1 keyboard_repaint_all.arm,keyboard_field_repaint.arm: lv_obj_invalidate*2 -> keyboard_repaint_all */
/* @cost O(areas x areas) per repaint; as surface_dirty */
static void keyboard_repaint_all(void) { surface_dirty(&s_kb.box); }
static void keyboard_field_repaint(void) { if (s_kb.typing) s_keyboard_hooks.repaint(s_kb.typing); }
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
    return INPUT_CHOICES && field->choices != NULL;
}

/* The option whose value the field holds, or -1. */
/* @cost O(options) per call; options <= LUMILANG_CHOICES_MAX */
static int input_chosen(const input_field_t *field)
{
    for (int index = 0; input_choice(field) && index < field->choices->count; index++)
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
    bool single = input_choice(field) && !INPUT_IS(field, LUMIVV_MULTISELECT);
    *placeholder = single ? chosen < 0 : !field->text[0];
    if (*placeholder) return field->placeholder;
    if (INPUT_IS(field, LUMIVV_MULTISELECT)) return input_ticked_labels(field, out, cap);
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


/* A segmented field: every option side by side, the chosen one filled with the accent (outlined on paper). */
/* @cost O(options) per draw; options <= LUMILANG_CHOICES_MAX */
/* Out of line: inlined, its locals would widen every level of tree_draw()'s recursion. */
/* @lv-obj-del FI1 input_draw_segments.arm: lv_obj_get_style_text_font*2 -> input_draw_segments */
static __attribute__((noinline)) void input_draw_segments(lv_layer_t *layer, const lv_font_t *font, const input_field_t *field, const lv_area_t *area)
{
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
/* Out of line: inlined, its locals would widen every level of tree_draw()'s recursion. */
static __attribute__((noinline)) void input_draw_chevron(lv_layer_t *layer, lv_area_t *area, lv_color_t colour)
{
    int32_t half = LV_MAX(3, mm_milli_px(1200)), mid_y = (area->y1 + area->y2) / 2, mid_x = area->x2 - half;
    int32_t width = LV_MAX(2, mm_milli_px(350));
    lv_point_precise_t tip = { mid_x, mid_y + half / 2 };   /* two round-capped strokes, as a `line` draws them */
    line_seg(layer, (lv_point_precise_t) { mid_x - half, mid_y - half / 2 }, tip, colour, layer->opa, width, true, NULL);
    line_seg(layer, (lv_point_precise_t) { mid_x + half, mid_y - half / 2 }, tip, colour, layer->opa, width, true, NULL);
    rast_release();
    area->x2 -= 3 * half;
}

/* A field record drawn in its content box, its font and text colour given (lumilang_tree_field.inc). */
/* @cost O(options x chars) per draw; as input_shown */
static void input_draw_at(lv_layer_t *layer, const input_field_t *field, lv_area_t area, const lv_font_t *font, lv_color_t colour, bool typing)
{
    if (INPUT_IS(field, LUMIVV_SEGMENTED)) {
        input_draw_segments(layer, font, field, &area);
        return;
    }
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    if (INPUT_IS(field, LUMIVV_SELECT) || INPUT_IS(field, LUMIVV_MULTISELECT)) input_draw_chevron(layer, &area, token_by_id(LUMIVV_MUTED));
    draw_text_line(layer, &area, shown, font, placeholder ? token_by_id(LUMIVV_MUTED) : colour, typing && !placeholder && !input_choice(field));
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
/* The field record leaves its `edited` state, and what lay under the sheet is drawn again. */
/* @lv-obj-del FI1 keyboard_close.arm: lv_obj_remove_state lv_obj_invalidate lv_obj_delete_async -> keyboard_close */
/* @cost O(areas x areas) per close; as keyboard_repaint_all */
static void keyboard_close(void)
{
    if (!LUMILANG_TEXT_INPUT) return;   /* the part is left out */
    draft_drop();
    if (s_kb.typing) s_keyboard_hooks.edited(s_kb.typing, false);
    s_kb.typing = NULL;
    if (s_live) keyboard_repaint_all();
    free(s_live);
    s_live = NULL;
}

/* The screen document's keyboard goes with its typing before the host's layer or screen takes its place. @req SEC-32 */
/* @cost O(areas x areas) per call; as keyboard_close */
static void screen_keyboard_close(void)
{
    if (s_kb.typing && !s_kb.typing->layered) keyboard_close();
}

/* After a rebuild: a typed field no successor took closes its keyboard and its draft is wiped. */
/* @cost O(areas x areas) per rebuild; as keyboard_close */
static void keyboard_orphaned(void *unused)
{
    (void) unused;
    if (!s_kb.typing) keyboard_close();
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
    if (INPUT_IS(field, LUMIVV_NUMBER)) input_number_text(field, now, text, sizeof text);
    else input_clean(field, text);
    if (!strcmp(field->text, text)) return false;
    memcpy(field->text, text, sizeof text);
    if (input_choice(field) && !INPUT_IS(field, LUMIVV_MULTISELECT) && text[0] && input_chosen(field) < 0)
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
/* @cost O(chars) per key drawn; chars <= 4 */
static const char *key_caption(const keyboard_key_t *key, char out[24])
{
    switch (key->action) {
    case KEY_TYPE:
    case KEY_CYCLE: {   /* one character, a cycle's first four: in the case they will be typed */
        size_t at = 0;
        unsigned chars = key->action == KEY_TYPE ? 1 : 4;
        for (unsigned bytes; chars && (bytes = keyboard_char_bytes(key->text + at)); chars--, at += bytes) {
            if (s_live->shift) keyboard_upper(key->text + at, out + at);
            else memcpy(out + at, key->text + at, bytes);
        }
        out[at] = '\0';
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
/* @cost O(areas x areas) per key; as keyboard_repaint */
static void keyboard_invalidate_key(int index)
{
    if (!LUMILANG_TEXT_INPUT) return;   /* the part is left out */
    if (KEYBOARD_DOWN || index < 0 || index >= s_live->plan.count) return;
    lv_area_t area;
    keyboard_key_area(index, &area);
    keyboard_repaint(&area);
}

/* @cost O(areas x areas) per change; as keyboard_repaint */
static void keyboard_invalidate_preview(void)
{
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    sheet.y2 = sheet.y1 + s_live->preview_height - 1;
    keyboard_repaint(&sheet);
    keyboard_field_repaint();
}

/* A key's face token: accent while lit, surface-3 for a special key, surface-2 for a character. */
static int key_token(const keyboard_key_t *key, bool lit)
{
    if (lit) return LUMIVV_ACCENT;
    bool special = key->action != KEY_TYPE && key->action != KEY_CYCLE && key->action != KEY_SPACE;
    return special ? LUMIVV_SURFACE_3 : LUMIVV_SURFACE_2;
}

/* A key's face: accent while pressed (never on paper), for enter and for shift while on; the ring. */
static bool key_face(int index, const keyboard_key_t *key, bool paper, bool chosen, lv_draw_rect_dsc_t *face)
{
    bool on = key->action == KEY_ENTER || chosen || (key->action == KEY_SHIFT && s_live->shift);
    bool lit = (index == s_live->pressed || on) && !paper;
    lv_draw_rect_dsc_init(face);
    face->radius = mm_milli_px(800);
    face->bg_color = token_by_id(paper ? LUMIVV_BG : key_token(key, lit));
    face->border_color = token_by_id(LUMIVV_FG);
    face->border_width = index == s_live->cursor ? LV_MAX(2, mm_milli_px(paper ? 1200 : 600)) : paper ? 1 : 0;
    return lit;
}

/* @cost O(keys x chars) per draw; keys <= KEYBOARD_MAX_KEYS, chars <= LUMILANG_INPUT_BYTES */
/* Out of line: inlined, its locals would widen tree_draw_all()'s frame at every band. */
static __attribute__((noinline)) void keyboard_draw_keys(lv_layer_t *layer)
{
    if (!LUMILANG_TEXT_INPUT) return;   /* the part is left out */
    bool paper = keyboard_epaper();
    const input_field_t *field = keyboard_field();
    int chosen = field ? input_chosen(field) : -1;   /* the option a list shows lit */
    bool multi = field && INPUT_IS(field, LUMIVV_MULTISELECT);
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
        label.font = font_role_v(panel_role_v(key->action == KEY_CYCLE || key->action == KEY_PAGE ? LUMIVV_CAPTION : LUMIVV_BODY));
        label.color = token_by_id(lit ? LUMIVV_ON_ACCENT : LUMIVV_FG);
        label.align = LV_TEXT_ALIGN_CENTER;
        int32_t line = lv_font_get_line_height(label.font), height = lv_area_get_height(&area);
        lv_area_t box = { area.x1, area.y1 + (height - line) / 2, area.x2, area.y1 + (height + line) / 2 };
        lv_draw_label(layer, &label, &box);
    }
}

/* A password the preview line shows as typed, unless the person hid it (@req UI-106). */
static bool keyboard_revealable(const input_field_t *field)
{
    return field && field->kind == LUMIVV_PASSWORD;
}

/* `text` in the middle of `area` when it fits, else its tail, as draw_text_line(). */
static void draw_text_middle(lv_layer_t *layer, const lv_area_t *area, const char *text, const lv_font_t *font, lv_color_t colour,
                             bool caret)
{
    lv_area_t box = *area;
    box.x1 += LV_MAX(0, (lv_area_get_width(area) - text_width(text, font)) / 2);
    draw_text_line(layer, &box, text, font, colour, caret);
}

/* The keyboard's top line: a close key, what the field holds, on a password the key that hides or shows it, and the
 * count. On a round panel the close key is in the cap above the line and the count under the keys. */
/* @cost O(options x chars) per draw; as input_shown */
/* Out of line: inlined, its locals would widen tree_draw_all()'s frame at every band. */
static __attribute__((noinline)) void keyboard_draw_preview(lv_layer_t *layer, const lv_area_t *sheet)
{
    if (!LUMILANG_TEXT_INPUT) return;   /* the part is left out */
    input_field_t *field = keyboard_field();
    if (!field) return;
    const lv_font_t *font = font_role_v(panel_role_v(LUMIVV_BODY)), *small = font_role_v(panel_role_v(LUMIVV_CAPTION));
    int32_t pad = mm_milli_px(1500), disc = s_live->disc;
    lv_area_t line = { sheet->x1, sheet->y1 + s_live->cap_height, sheet->x2, sheet->y1 + s_live->preview_height - 1 };
    char count[40];
    if (input_choice(field)) count[0] = '\0';
    else if (LUMILANG_INPUT_PATTERNS && s_live->short_of_min && !keyboard_pattern_matches(field->text, field->pattern))
        snprintf(count, sizeof count, "%s", KEYBOARD_PATTERN_HINT[field->pattern]);   /* @req UI-112 */
    else if (INPUT_IS(field, LUMIVV_NUMBER)) snprintf(count, sizeof count, "%.*f \xe2\x80\x93 %.*f", field->decimals, field->min, field->decimals, field->max);
    else snprintf(count, sizeof count, "%u/%u", keyboard_char_count(field->text), field->max_chars);
    lv_area_t close = { line.x1 + pad, line.y1, line.x1 + s_live->preview_height - 1, line.y2 }, count_box = line;
    if (disc) {
        int32_t middle = (sheet->x1 + sheet->x2 + 1) / 2;
        int32_t half = keyboard_half_chord(disc, disc / 2, line.y1 - sheet->y1, line.y2 - sheet->y1);
        line.x1 = middle - half;
        line.x2 = middle + half - 1;
        close = (lv_area_t) { middle - pad, sheet->y1 + s_live->cap_height - lv_font_get_line_height(font), middle + pad,
                              sheet->y1 + s_live->cap_height - 1 };
        int32_t foot = sheet->y1 + s_live->preview_height + KEYBOARD_MAX_ROWS * (s_live->plan.keys[0].h + LV_MAX(2, mm_milli_px(800)));
        count_box = (lv_area_t) { sheet->x1, foot, sheet->x2, foot + lv_font_get_line_height(small) - 1 };
        draw_text_middle(layer, &count_box, count, small, token_by_id(s_live->short_of_min ? LUMIVV_DANGER : LUMIVV_MUTED), false);
    } else {
        count_box.x2 -= pad;
        count_box.x1 = count_box.x2 - text_width(count, small);
        draw_text_line(layer, &count_box, count, small, token_by_id(s_live->short_of_min ? LUMIVV_DANGER : LUMIVV_MUTED), false);
        line.x1 += s_live->preview_height;
        line.x2 = count_box.x1 - pad;
    }
    draw_text_middle(layer, &close, "\xc3\x97", font_role_v(LUMIVV_TITLE), token_by_id(LUMIVV_FG), false);
    if (keyboard_revealable(field)) {
        /* What a tap on the line turns it into: bullets while it shows, letters while it is hidden. */
        const char *mark = s_live->masked ? "abc" : "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2";
        lv_area_t chip = { line.x2 - text_width(mark, small) - 2 * pad, line.y1 + 2, line.x2, line.y2 - 2 };
        lv_draw_rect_dsc_t face;
        lv_draw_rect_dsc_init(&face);
        face.radius = mm_milli_px(800);
        face.bg_color = token_by_id(keyboard_epaper() ? LUMIVV_BG : LUMIVV_SURFACE_3);
        face.border_color = token_by_id(LUMIVV_FG);
        face.border_width = keyboard_epaper() ? 1 : 0;
        lv_draw_rect(layer, &face, &chip);
        draw_text_middle(layer, &chip, mark, small, token_by_id(LUMIVV_FG), false);
        line.x2 = chip.x1 - pad;
    }
    char mask[LUMILANG_INPUT_BYTES];
    bool placeholder;
    const char *shown = input_shown(field, mask, sizeof mask, &placeholder);
    if (!placeholder && keyboard_revealable(field) && !s_live->masked) shown = field->text;
    draw_text_middle(layer, &line, shown, font, token_by_id(placeholder ? LUMIVV_MUTED : LUMIVV_FG), !placeholder && !input_choice(field));
}

/* records: the sheet as its object's own style draws it (`bg`, a 1 px `outline` edge on top), its preview line and its
 * keys, into a layer whose clip the tree set (lumilang_tree_field.inc). */
/* @cost O(keys x chars) per draw; as keyboard_draw_keys */
static void keyboard_draw_sheet(lv_layer_t *layer)
{
    KEYBOARD_TWICE(was);
    lv_draw_rect_dsc_t sheet;
    lv_draw_rect_dsc_init(&sheet);
    sheet.bg_color = token_by_id(LUMIVV_BG);
    sheet.border_color = token_by_id(LUMIVV_OUTLINE);
    sheet.border_width = s_live->disc ? 0 : 1;   /* a round panel's sheet is the whole glass: it has no edge */
    sheet.border_side = LV_BORDER_SIDE_TOP;
    lv_draw_rect(layer, &sheet, &s_kb.box);
    keyboard_draw_preview(layer, &s_kb.box);
    keyboard_draw_keys(layer);
    KEYBOARD_AS(was);
}

/* The pad a pin or a number types on, and which of the number pad's optional keys its range asks for. */
static keyboard_page_t keyboard_pad_of(const input_field_t *field)
{
    return input_choice(field) ? KEYBOARD_CHOICES : INPUT_IS(field, LUMIVV_NUMBER) ? KEYBOARD_NUMBER : KEYBOARD_DIGITS;
}

/* A pad that is not the text keyboard: a pin's, a number's or a choice field's list. */
static bool keyboard_is_pad(const input_field_t *field)
{
    return field->kind == LUMIVV_PIN || INPUT_IS(field, LUMIVV_NUMBER) || input_choice(field);
}

/* The number pad's optional keys, or a choice list's option count. */
static unsigned keyboard_number_keys(const input_field_t *field)
{
    if (input_choice(field)) return field->choices->count | (INPUT_IS(field, LUMIVV_MULTISELECT) ? KEYBOARD_CHOICES_ENTER : 0u);
    if (!INPUT_IS(field, LUMIVV_NUMBER)) return 0;
    return (field->min < 0 ? KEYBOARD_NUMBER_SIGN : 0u) | (field->decimals ? KEYBOARD_NUMBER_POINT : 0u);
}

static void keyboard_layout(void)
{
    KEYBOARD_TWICE(was);
    input_field_t *field = keyboard_field();
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    int16_t width = (int16_t) lv_area_get_width(&sheet), height = (int16_t) lv_area_get_height(&sheet);
    int16_t gap = (int16_t) LV_MAX(2, mm_milli_px(800));
    int32_t keys_bottom = height, narrowest = width, disc = s_live->disc, centre = disc / 2;
    if (disc) {   /* the last row ends where a foot for the count is left under it */
        keys_bottom = LV_MIN(height - lv_font_get_line_height(font_role_v(panel_role_v(LUMIVV_CAPTION))), disc * 88 / 100);
        narrowest = 2 * keyboard_half_chord(disc, centre, keys_bottom - 1, keys_bottom);
    }
    s_live->form = px_versus_tenth_millimetres(narrowest, 600) >= 0 ? KEYBOARD_FULL : KEYBOARD_COMPACT;   /* 6 cm */
    if (field && keyboard_is_pad(field)) s_live->page = keyboard_pad_of(field);
    keyboard_plan(&s_live->plan, s_live->form, (keyboard_page_t) s_live->page, s_kb.language, &s_live->cycles, 0,
                  s_live->preview_height, width, (int16_t) ((keys_bottom - s_live->preview_height) / KEYBOARD_MAX_ROWS), gap,
                  field ? keyboard_number_keys(field) : 0, (int16_t) disc, (int16_t) centre);
    if (s_live->cursor >= s_live->plan.count) s_live->cursor = s_live->plan.count - 1;
    KEYBOARD_AS(was);
}

/* Where the keyboard sits: the full width at the bottom, above a navigation bar, at most three quarters of the
 * height, keys 7 to 10 mm tall where they fit; on a round panel the whole glass, a cap for the close key, the text line,
 * and four rows each as wide as the circle is there (TOUCH.md rule 17). */
static void keyboard_place(void)
{
    KEYBOARD_TWICE(was);
    int32_t width = surface_width(), height = surface_height();
    int32_t bottom = height - lumilang_bar_inset();
    s_live->preview_height = (int16_t) LV_MAX(mm_milli_px(8000), lv_font_get_line_height(font_role_v(panel_role_v(LUMIVV_BODY))) + 8);
    int32_t key = LV_MAX(mm_milli_px(7000), LV_MIN((bottom * 3 / 4 - s_live->preview_height) / KEYBOARD_MAX_ROWS, mm_milli_px(10000)));
    int32_t sheet_height = LV_MIN(bottom, s_live->preview_height + KEYBOARD_MAX_ROWS * key), y = bottom - sheet_height;
    s_live->disc = s_live->cap_height = 0;
    if (!strcmp(lumilang_shape(), "round")) {
        s_live->disc = (int16_t) LV_MIN(width, height);
        s_live->cap_height = (int16_t) (s_live->disc / 10);
        s_live->preview_height = (int16_t) (s_live->disc * 22 / 100);
        y = 0;
        sheet_height = bottom;
    }
    /* @lv-obj-del FI1 keyboard_place.arm: lv_obj_set_pos lv_obj_set_size lv_obj_update_layout -> s_kb.box */
    s_kb.box = (lv_area_t) { 0, y, width - 1, y + sheet_height - 1 };
    KEYBOARD_AS(was);
}

static void keyboard_type(input_field_t *field, const char *character)
{
    char upper[KEYBOARD_CHAR_MAX + 1];
    if (INPUT_IS(field, LUMIVV_NUMBER) && !keyboard_number_takes(field->text, character[0], field->decimals)) return;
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
    if (INPUT_IS(field, LUMIVV_MULTISELECT)) return true;   /* none ticked is an answer too */
    if (input_choice(field)) return input_chosen(field) >= 0;
    if (INPUT_IS(field, LUMIVV_NUMBER)) return keyboard_number_parse(field->text, &value) && value >= field->min && value <= field->max;
    return keyboard_char_count(field->text) >= field->min_chars && (!LUMILANG_INPUT_PATTERNS || keyboard_pattern_matches(field->text, field->pattern));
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

/* @cost O(chars + options + areas x areas) per enter; as input_complete and keyboard_invalidate_preview */
static void keyboard_submit(input_field_t *field)
{
    if (!input_complete(field)) {
        s_live->short_of_min = true;
        keyboard_invalidate_preview();   /* the count or range turns `danger` now, not at the next key */
        return;
    }
    /* @lv-obj-del FI1 keyboard_submit.arm: lv_obj_send_event -> s_keyboard_hooks.submitted */
    s_keyboard_hooks.submitted(field);
    field = keyboard_field();   /* a `set` that rebuilt the screen moved the keys to the successor, or none */
    if (field && input_secret(field)) memset(field->text, 0, sizeof field->text);
    if (field) field->typed = false;
    keyboard_close();                /* and wipes a draft the rebuild left */
}

/* @cost O(areas x areas) per page change; as keyboard_repaint_all */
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
    else if (LUMILANG_INPUT_NUMBER && key->action == KEY_SIGN) field->typed |= keyboard_number_negate(field->text, sizeof field->text, field->max_chars);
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
    if (!LUMILANG_TEXT_INPUT) return;   /* the part is left out */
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
    if (key->action == KEY_OPTION && INPUT_IS(field, LUMIVV_MULTISELECT)) {
        input_toggle(field, key->page);
        keyboard_invalidate_key(index);
        keyboard_invalidate_preview();
        return;
    }
    if (KEYBOARD_WITH_CHOICES && key->action == KEY_OPTION) {
        input_pick(field, key->page);
        keyboard_submit(field);
        return;
    }
    keyboard_edit(field, index, key, hold);
    if (s_live->shift != shift_before) keyboard_repaint_all();
    else keyboard_invalidate_key(index);
    keyboard_invalidate_preview();
}

#define KEYBOARD_CLOSE_KEY 100    /* the preview line's close key: no index of the plan's */
#define KEYBOARD_REVEAL_KEY 101   /* a password's line: hides it, or shows it again */

/* The key under the finger: the plan's, the close key, or -1. */
static int keyboard_point_key(void)
{
    lv_point_t point = s_pointer.at;
    lv_area_t sheet;
    keyboard_sheet_box(&sheet);
    int32_t x = point.x - sheet.x1, y = point.y - sheet.y1;
    if (y < s_live->preview_height) {
        bool close = s_live->disc ? y < s_live->cap_height : x < s_live->preview_height;
        return close ? KEYBOARD_CLOSE_KEY : keyboard_revealable(keyboard_field()) ? KEYBOARD_REVEAL_KEY : -1;
    }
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
    else if (key == KEYBOARD_REVEAL_KEY) {
        s_live->masked = !s_live->masked;
        keyboard_invalidate_preview();
    } else if (!s_live->held) keyboard_act(key, false);
}

/* records: the keyboard opened on the field record whose block is `field` (its id `id`), or moved there, as
 * keyboard_show() opens it on an object; the record takes the `edited` state while it types. */
/* @cost O(areas x areas) per field; as keyboard_repaint_all */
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

/* @cost O(areas x areas) per back; as keyboard_close */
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
int lumilang_keyboard_keys(lv_obj_t *sheet) { return !sheet && KEYBOARD_UP ? s_live->plan.count : 0; }   /* the sheet is a box over the tree */

bool lumilang_keyboard_key(lv_obj_t *sheet, int index, lv_area_t *area, char name[32])
{
    if (index < 0 || index >= lumilang_keyboard_keys(sheet)) return false;
    keyboard_key_area(index, area);
    key_name(&s_live->plan.keys[index].key, name);
    return true;
}

/* ------------------------------------------------- the field's own events */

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
    if (number_below(field->min, field->max)) return;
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
        if (vocab == KINDS[index] && (INPUT_PARTS_KEPT || INPUT_KIND_KEPT(vocab))) return (uint8_t) vocab;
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
    if (INPUT_CHOICES && input_kind_chooses(field->kind)) input_choice_options(c, node, field);
    if (LUMILANG_INPUT_PATTERNS && field->kind == LUMIVV_TEXT) field->pattern = (uint8_t) input_pattern_of(P(c, node, LUMIK_PATTERN));
    lumiv_t most = P(c, node, LUMIK_MAX_LENGTH), least = P(c, node, LUMIK_MIN_LENGTH);
    int32_t default_chars = INPUT_IS(field, LUMIVV_NUMBER) ? LUMILANG_NUMBER_DEFAULT : LUMILANG_INPUT_DEFAULT;
    field->max_chars = (uint8_t) LV_MAX(1, LV_MIN(lumiv_is_num(most) ? lumiv_int(most, default_chars) : default_chars, LUMILANG_INPUT_CHARS));
    if (INPUT_IS(field, LUMIVV_NUMBER)) input_number_options(c, node, field);
    field->min_chars = (uint8_t) LV_MAX(0, LV_MIN(lumiv_is_num(least) ? lumiv_int(least, 0) : 0, field->max_chars));
    unsigned length = 0;
    lumiv_t hint = P(c, node, LUMIK_PLACEHOLDER);
    const char *text = lumiv_is_str(hint) ? lumiv_span(hint, &length) : NULL;
    if (text) snprintf(field->placeholder, sizeof field->placeholder, "%.*s", (int) length, text);
}

/* A field whose kind or pattern is a part this image leaves out names it, so tree_parts_kept() refuses the document; a
 * trial too, which reads no field. An image with every part has no such function. @req UI-208 */
#if INPUT_PARTS_KEPT
#define input_parts_check(c, node) ((void) 0)
#else
static void input_parts_check(ctx_t *c, lumiv_t node)
{
    lumiv_t kind = P(c, node, LUMIK_KIND);
    int vocab = lumiv_is_str(kind) ? lumiv_vocab(kind) : LUMIVV_TEXT;
    static const struct { int kind; const char *part; } KINDS[] = {
        { LUMIVV_SELECT, "input-select" }, { LUMIVV_MULTISELECT, "input-multiselect" }, { LUMIVV_SEGMENTED, "input-segmented" },
        { LUMIVV_NUMBER, "input-number" },
    };
    for (size_t index = 0; index < sizeof KINDS / sizeof KINDS[0]; index++)
        if (vocab == KINDS[index].kind && !INPUT_KIND_KEPT(vocab)) s_part_left_out = KINDS[index].part;
    if (!LUMILANG_INPUT_PATTERNS && !s_part_left_out && input_kind_of(vocab) == LUMIVV_TEXT && input_pattern_of(P(c, node, LUMIK_PATTERN)) != KEYBOARD_PATTERN_NONE)
        s_part_left_out = "input-patterns";
}
#endif

/* What enter or a segment reports from a field record (input_submitted()): the verb with the text, a password's as its
 * length alone wherever it is printed; `doc` its tree's document, which says whether it shipped with the host, `from`
 * its id. */
/* @cost O(chars + depth x sheets + waiting) per submit; chars <= LUMILANG_INPUT_CHARS, as built_locally and report_add */
static void input_report(const luminode_doc_t *doc, const input_field_t *field, const char *from)
{
    if (!strncmp(field->verb, "nav.", 4) || INPUT_IS(field, LUMIVV_NUMBER)) {   /* a number goes as a number, UI-107 */
        double number;
        bool valued = INPUT_IS(field, LUMIVV_NUMBER) && keyboard_number_parse(field->text, &number);
        lumiev_report(doc, field->verb, from, valued ? &number : NULL);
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
    report_add(&(lumilang_event_t) { .kind = LUMILANG_EVENT_TEXT, .verb = field->verb, .from = from, .text = field->text, .secret = secret,
                                  .local = built_locally(doc) }, false);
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
 * went, as input_carry_over() has an object's: the typing carries over and the keys type into it, never from a layer
 * into the screen or back (SEC-32). Whether it does. */
static bool input_record_carry(input_field_t *field, const char *id)
{
    const input_field_t *before = s_kb.typing ? s_kb.typing : s_kb.draft;
    if (!before || before == field || before->layered != field->layered || strcmp(s_kb.field_id, id)) return false;
    memcpy(field->text, before->text, sizeof field->text);
    field->typed = before->typed;
    draft_drop();
    s_kb.typing = field;
    return true;
}
