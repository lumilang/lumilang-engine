#pragma once
/* The on-screen keyboard's model, LVGL-free: each language's layouts, the pages, where each key sits, multi-tap
 * and the UTF-8 edits a key makes to a field's text; not drawing or pressing (lumilang_input.inc). @req UI-106 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lumilang_math.h"   /* utf8_cut_length() */

/* The pads a build keeps (lumilang_input.inc sets them from the engine's parts): a choice field's list, the number pad. */
#ifndef KEYBOARD_WITH_CHOICES
#define KEYBOARD_WITH_CHOICES 1
#endif
#ifndef KEYBOARD_WITH_NUMBER
#define KEYBOARD_WITH_NUMBER 1
#endif

typedef enum {
    KEYBOARD_ENGLISH, KEYBOARD_GERMAN, KEYBOARD_FRENCH, KEYBOARD_ITALIAN, KEYBOARD_SPANISH, KEYBOARD_LANGUAGES
} keyboard_language_t;

typedef enum { KEYBOARD_LETTERS, KEYBOARD_ACCENTS, KEYBOARD_SYMBOLS, KEYBOARD_DIGITS, KEYBOARD_NUMBER, KEYBOARD_CHOICES } keyboard_page_t;

/* The number pad's optional keys (KEYBOARD_NUMBER): a sign key where the range goes below zero, a point where it has places. */
#define KEYBOARD_NUMBER_SIGN  1u
#define KEYBOARD_NUMBER_POINT 2u

/* FULL: a row of ten letters, from about 6 mm a key; COMPACT: a phone's multi-tap pad, four keys across. */
typedef enum { KEYBOARD_FULL, KEYBOARD_COMPACT } keyboard_form_t;

typedef enum {
    KEY_TYPE,      /* types `text`, one character */
    KEY_CYCLE,     /* multi-tap: each tap within KEYBOARD_CYCLE_MS steps through `text` in place */
    KEY_SHIFT, KEY_DELETE, KEY_ENTER, KEY_SPACE,
    KEY_SIGN,      /* a number's leading minus, on and off */
    KEY_OPTION,    /* a choice field's option `page` (its index): picks it and reports it */
    KEY_PAGE,      /* shows page `page` */
} keyboard_action_t;

typedef struct {
    const char *text;
    uint8_t action, page, span;   /* span: columns of the row's grid this key covers */
    uint8_t offset;               /* empty columns before it */
} keyboard_key_t;

typedef struct {
    int16_t x, y, w, h;
    keyboard_key_t key;
} keyboard_place_t;

#define KEYBOARD_MAX_KEYS  44
#define KEYBOARD_MAX_ROWS  4
#define KEYBOARD_CYCLE_MS  1000u
#define KEYBOARD_CHAR_MAX  4      /* bytes of one UTF-8 character */

typedef struct {
    uint8_t count, rows, columns;
    keyboard_place_t keys[KEYBOARD_MAX_KEYS];
} keyboard_plan_t;

/* ---------------------------------------------------------------- UTF-8 */

/* Bytes of the UTF-8 character `text` starts with; 0 at the end or at a byte no character starts with. */
static inline unsigned keyboard_char_bytes(const char *text)
{
    unsigned char lead = (unsigned char) text[0];
    unsigned bytes = lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 0;
    if (!lead || !bytes) return 0;
    for (unsigned index = 1; index < bytes; index++)
        if (((unsigned char) text[index] & 0xC0) != 0x80) return 0;
    return bytes;
}

/* @cost O(bytes) per call; bytes <= 257 */
static inline unsigned keyboard_char_count(const char *text)
{
    unsigned count = 0;
    for (unsigned bytes; (bytes = keyboard_char_bytes(text)); text += bytes) count++;
    return count;
}

/* `text` with what no keyboard types removed in place: control characters and broken UTF-8. Returns the
 * characters removed; the caller logs a nonzero count. */
/* @cost O(bytes) per call; bytes <= 257 */
static inline unsigned keyboard_clean(char *text)
{
    unsigned removed = 0;
    char *write = text;
    for (const char *read = text; *read;) {
        unsigned bytes = keyboard_char_bytes(read);
        if (!bytes) { read++; removed++; continue; }
        if (bytes == 1 && ((unsigned char) *read < 0x20 || *read == 0x7F)) { read++; removed++; continue; }
        memmove(write, read, bytes);
        write += bytes;
        read += bytes;
    }
    *write = '\0';
    return removed;
}

/* The UTF-8 character `in` in upper case, for the letters the Latin-1 faces carry; others as they are. */
static inline void keyboard_upper(const char *in, char out[KEYBOARD_CHAR_MAX + 1])
{
    unsigned bytes = keyboard_char_bytes(in);
    memcpy(out, in, bytes);
    out[bytes] = '\0';
    unsigned char first = (unsigned char) in[0], second = (unsigned char) in[1];
    if (bytes == 1 && first >= 'a' && first <= 'z') out[0] = (char) (first - 32);
    /* U+00E0..U+00FE but U+00F7 (division sign): C3 A0..BE, the capital is 0x20 lower */
    if (bytes == 2 && first == 0xC3 && second >= 0xA0 && second <= 0xBE && second != 0xB7) out[1] = (char) (second - 0x20);
}

/* Appends one character when the text holds fewer than `max_chars` and `capacity` bytes take it. */
static inline bool keyboard_append(char *text, size_t capacity, unsigned max_chars, const char *character)
{
    size_t used = strlen(text), bytes = keyboard_char_bytes(character);
    if (!bytes || keyboard_char_count(text) >= max_chars || used + bytes + 1 > capacity) return false;
    memcpy(text + used, character, bytes);
    text[used + bytes] = '\0';
    return true;
}

/* Removes the last character; false when the text is empty. */
/* @cost O(bytes) per call; bytes <= 257 */
static inline bool keyboard_delete_last(char *text)
{
    size_t used = strlen(text);
    if (!used) return false;
    text[utf8_cut_length(text, used, used - 1)] = '\0';
    return true;
}

/* The `index`th character of `cycle` into `out`; false past its end. */
/* @cost O(chars) per call; chars <= 16 */
static inline bool keyboard_cycle_char(const char *cycle, unsigned index, char out[KEYBOARD_CHAR_MAX + 1])
{
    for (unsigned bytes; (bytes = keyboard_char_bytes(cycle)); cycle += bytes, index--) {
        if (index) continue;
        memcpy(out, cycle, bytes);
        out[bytes] = '\0';
        return true;
    }
    return false;
}

/* ---------------------------------------------------------------- layouts */

static const char *const KEYBOARD_ROWS[KEYBOARD_LANGUAGES][3] = {
    [KEYBOARD_ENGLISH] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" },
    [KEYBOARD_GERMAN]  = { "qwertzuiop", "asdfghjkl", "yxcvbnm" },
    [KEYBOARD_FRENCH]  = { "azertyuiop", "qsdfghjklm", "wxcvbn'" },
    [KEYBOARD_ITALIAN] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" },
    [KEYBOARD_SPANISH] = { "qwertyuiop", "asdfghjkl", "zxcvbnm" },
};

/* The digit pads' three rows: the compact symbols page, the digits and the number pad. */
static const char *const KEYBOARD_DIGIT_ROWS[3] = { "123", "456", "789" };

/* Every accented letter a language types, in Latin-1 so the text faces draw each (lumilang_fonts.h). */
static const char *const KEYBOARD_ACCENT_SET[KEYBOARD_LANGUAGES] = {
    [KEYBOARD_ENGLISH] = "\xc3\xa0\xc3\xa1\xc3\xa2\xc3\xa4\xc3\xa7\xc3\xa8\xc3\xa9\xc3\xaa\xc3\xab\xc3\xad\xc3\xb1\xc3\xb3\xc3\xb6\xc3\xba\xc3\xbc",
    [KEYBOARD_GERMAN]  = "\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f\xc3\xa9\xc3\xa8\xc3\xa0\xc3\xa1\xc3\xa7\xc3\xb1",
    [KEYBOARD_FRENCH]  = "\xc3\xa9\xc3\xa8\xc3\xaa\xc3\xab\xc3\xa0\xc3\xa2\xc3\xa7\xc3\xae\xc3\xaf\xc3\xb4\xc3\xb9\xc3\xbb\xc3\xbc\xc3\xbf\xc3\xa6",
    [KEYBOARD_ITALIAN] = "\xc3\xa0\xc3\xa8\xc3\xa9\xc3\xac\xc3\xad\xc3\xb2\xc3\xb3\xc3\xb9\xc3\xba",
    [KEYBOARD_SPANISH] = "\xc3\xa1\xc3\xa9\xc3\xad\xc3\xb3\xc3\xba\xc3\xbc\xc3\xb1\xc2\xbf\xc2\xa1",
};

/* A multi-tap key's letters past its plain ones, per language: abc, def, ghi, mno, pqrs, tuv. */
static const char *const KEYBOARD_CYCLE_EXTRA[KEYBOARD_LANGUAGES][6] = {
    [KEYBOARD_ENGLISH] = { "", "", "", "", "", "" },
    [KEYBOARD_GERMAN]  = { "\xc3\xa4", "", "", "\xc3\xb6", "\xc3\x9f", "\xc3\xbc" },
    [KEYBOARD_FRENCH]  = { "\xc3\xa0\xc3\xa2\xc3\xa7", "\xc3\xa9\xc3\xa8\xc3\xaa\xc3\xab", "\xc3\xae\xc3\xaf", "\xc3\xb4", "", "\xc3\xb9\xc3\xbb\xc3\xbc" },
    [KEYBOARD_ITALIAN] = { "\xc3\xa0", "\xc3\xa8\xc3\xa9", "\xc3\xac", "\xc3\xb2", "", "\xc3\xb9" },
    [KEYBOARD_SPANISH] = { "\xc3\xa1", "\xc3\xa9", "\xc3\xad", "\xc3\xb1\xc3\xb3", "", "\xc3\xba\xc3\xbc" },
};

/* The key text a language's tag picks: `de`, `fr`, `it`, `es`, else English. */
static inline keyboard_language_t keyboard_language_of(const char *tag)
{
    static const char TAGS[KEYBOARD_LANGUAGES][3] = { "en", "de", "fr", "it", "es" };
    for (int language = 0; tag && language < KEYBOARD_LANGUAGES; language++)
        if (!strncmp(tag, TAGS[language], 2)) return (keyboard_language_t) language;
    return KEYBOARD_ENGLISH;
}

/* The multi-tap cycles' text, built once per language into a caller's buffers: the plain letters, the
 * language's own, then the digit. */
typedef struct { char cycle[9][24]; } keyboard_cycles_t;

static inline void keyboard_cycles_build(keyboard_cycles_t *out, keyboard_language_t language)
{
    static const char *const PLAIN[9] = { ".,?!'-@:/1", "abc", "def", "ghi", "jkl", "mno", "pqrs", "tuv", "wxyz" };
    static const int8_t EXTRA_OF[9] = { -1, 0, 1, 2, -1, 3, 4, 5, -1 };
    for (int key = 0; key < 9; key++) {
        const char *extra = EXTRA_OF[key] >= 0 ? KEYBOARD_CYCLE_EXTRA[language][EXTRA_OF[key]] : "";
        if (key) snprintf(out->cycle[key], sizeof out->cycle[key], "%s%s%d", PLAIN[key], extra, key + 1);
        else snprintf(out->cycle[key], sizeof out->cycle[key], "%s", PLAIN[key]);
    }
}

/* ---------------------------------------------------------------- the plan */

typedef struct {
    keyboard_plan_t *plan;
    int16_t left, top, width, key_height, gap;
    uint8_t row, column;   /* the column the next key starts at */
    int16_t disc, centre_y;   /* a round panel's diameter (0: rectangular) and its centre's y in the sheet */
} keyboard_builder_t;

/* Half the width a disc of `disc` px around `centre_y` has over the whole of the rows `top`..`bottom`. */
static inline int32_t keyboard_half_chord(int32_t disc, int32_t centre_y, int32_t top, int32_t bottom)
{
    int32_t radius = disc / 2, above = centre_y - top, below = bottom - centre_y, far = above > below ? above : below;
    return far < radius ? (int32_t) lumim_isqrt((uint32_t) (radius * radius - far * far)) : 0;
}

static inline void keyboard_put(keyboard_builder_t *builder, keyboard_key_t key)
{
    keyboard_plan_t *plan = builder->plan;
    if (plan->count >= KEYBOARD_MAX_KEYS) return;
    builder->column += key.offset;
    int32_t columns = plan->columns, left = builder->left, usable = builder->width;
    int32_t y = builder->top + builder->row * builder->key_height + builder->gap / 2, height = builder->key_height - builder->gap;
    if (builder->disc) {   /* each row as wide as the circle is there, so no key leaves the glass */
        int32_t half = keyboard_half_chord(builder->disc, builder->centre_y, y, y + height);
        left += usable / 2 - half;
        usable = 2 * half;
    }
    int32_t x0 = left + usable * builder->column / columns;
    int32_t x1 = left + usable * (builder->column + key.span) / columns;
    keyboard_place_t *place = &plan->keys[plan->count++];
    place->x = (int16_t) (x0 + builder->gap / 2);
    place->w = (int16_t) (x1 - x0 - builder->gap);
    place->y = (int16_t) y;
    place->h = (int16_t) height;
    place->key = key;
    builder->column += key.span;
}

static inline void keyboard_next_row(keyboard_builder_t *builder)
{
    builder->row++;
    builder->column = 0;
}

/* Each character of `text` as a key `span` columns wide; `centre` pads the row so the keys sit in its middle. */
/* @cost O(chars) per call; chars <= 16 */
static inline void keyboard_put_chars(keyboard_builder_t *builder, const char *text, unsigned span, unsigned first,
                                      unsigned limit, bool centre)
{
    unsigned count = 0, skipped = 0;
    const char *at = text;
    for (unsigned bytes; (bytes = keyboard_char_bytes(at)) && count < limit; at += bytes) {
        if (skipped++ < first) continue;
        count++;
    }
    unsigned pad = centre && count * span < builder->plan->columns ? (builder->plan->columns - count * span) / 2 : 0;
    skipped = 0;
    count = 0;
    for (unsigned bytes; (bytes = keyboard_char_bytes(text)) && count < limit; text += bytes) {
        if (skipped++ < first) continue;
        keyboard_put(builder, (keyboard_key_t) { .text = text, .action = KEY_TYPE, .span = (uint8_t) span,
                                                 .offset = (uint8_t) (count ? 0 : pad) });
        count++;
    }
}

#define KEYBOARD_SPECIAL(act, label, width) ((keyboard_key_t) { .text = (label), .action = (act), .span = (width) })
#define KEYBOARD_TO_PAGE(target, label, width) ((keyboard_key_t) { .text = (label), .action = KEY_PAGE, .page = (target), .span = (width) })

/* The full form's bottom row: page keys, comma, space, full stop, enter (20 columns). */
static inline void keyboard_full_bottom(keyboard_builder_t *builder, keyboard_page_t page)
{
    if (page == KEYBOARD_LETTERS) {
        keyboard_put(builder, KEYBOARD_TO_PAGE(KEYBOARD_SYMBOLS, "?123", 3));
        keyboard_put(builder, KEYBOARD_TO_PAGE(KEYBOARD_ACCENTS, "\xc3\xa4\xc3\xa9", 2));
    } else {
        keyboard_put(builder, KEYBOARD_TO_PAGE(KEYBOARD_LETTERS, "ABC", 3));
        if (page == KEYBOARD_SYMBOLS) keyboard_put(builder, (keyboard_key_t) { .text = "=", .action = KEY_TYPE, .span = 2 });
        else keyboard_put(builder, KEYBOARD_TO_PAGE(KEYBOARD_SYMBOLS, "?123", 2));
    }
    keyboard_put(builder, (keyboard_key_t) { .text = ",", .action = KEY_TYPE, .span = 2 });
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_SPACE, " ", 7));
    keyboard_put(builder, (keyboard_key_t) { .text = ".", .action = KEY_TYPE, .span = 2 });
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_ENTER, "enter", 4));
}

static inline void keyboard_plan_full(keyboard_builder_t *builder, keyboard_page_t page, keyboard_language_t language)
{
    const char *const *rows = KEYBOARD_ROWS[language];
    if (page == KEYBOARD_LETTERS) {
        keyboard_put_chars(builder, rows[0], 2, 0, 10, true);
        keyboard_next_row(builder);
        keyboard_put_chars(builder, rows[1], 2, 0, 10, true);
        keyboard_next_row(builder);
        keyboard_put(builder, KEYBOARD_SPECIAL(KEY_SHIFT, "shift", 3));
        unsigned letters = keyboard_char_count(rows[2]);
        keyboard_put_chars(builder, rows[2], 2, 0, 7, false);
        keyboard_put(builder, KEYBOARD_SPECIAL(KEY_DELETE, "delete", (uint8_t) (20 - 3 - 2 * (letters > 7 ? 7 : letters))));
    } else if (page == KEYBOARD_ACCENTS) {
        const char *set = KEYBOARD_ACCENT_SET[language];
        keyboard_put_chars(builder, set, 2, 0, 10, true);
        keyboard_next_row(builder);
        keyboard_put_chars(builder, set, 2, 10, 10, true);
        keyboard_next_row(builder);
        keyboard_put(builder, KEYBOARD_SPECIAL(KEY_SHIFT, "shift", 3));
        keyboard_put(builder, (keyboard_key_t) { .text = "delete", .action = KEY_DELETE, .span = 3, .offset = 14 });
    } else {
        keyboard_put_chars(builder, "1234567890", 2, 0, 10, false);
        keyboard_next_row(builder);
        keyboard_put_chars(builder, "@#\xe2\x82\xac%&*-+()", 2, 0, 10, false);
        keyboard_next_row(builder);
        keyboard_put_chars(builder, "_!\"':;/?", 2, 0, 8, false);
        keyboard_put(builder, KEYBOARD_SPECIAL(KEY_DELETE, "delete", 4));
    }
    keyboard_next_row(builder);
    keyboard_full_bottom(builder, page);
}

static inline void keyboard_plan_compact(keyboard_builder_t *builder, keyboard_page_t page, const keyboard_cycles_t *cycles)
{
    if (page == KEYBOARD_SYMBOLS || page == KEYBOARD_ACCENTS) {
        static const keyboard_key_t ENDS[3] = { { "delete", KEY_DELETE, 0, 1, 0 }, { "-_/:;()", KEY_CYCLE, 0, 1, 0 },
                                                { "enter", KEY_ENTER, 0, 1, 0 } };
        for (int row = 0; row < 3; row++, keyboard_next_row(builder)) {
            keyboard_put_chars(builder, KEYBOARD_DIGIT_ROWS[row], 1, 0, 3, false);
            keyboard_put(builder, ENDS[row]);
        }
        keyboard_put(builder, KEYBOARD_TO_PAGE(KEYBOARD_LETTERS, "ABC", 1));
        keyboard_put(builder, (keyboard_key_t) { .text = "0", .action = KEY_TYPE, .span = 1 });
        keyboard_put(builder, (keyboard_key_t) { .text = ".,@#\xe2\x82\xac%&*+=", .action = KEY_CYCLE, .span = 1 });
        keyboard_put(builder, (keyboard_key_t) { .text = "\"'?!", .action = KEY_CYCLE, .span = 1 });
        return;
    }
    static const keyboard_key_t ENDS[3] = { { "delete", KEY_DELETE, 0, 1, 0 }, { "shift", KEY_SHIFT, 0, 1, 0 },
                                            { "enter", KEY_ENTER, 0, 1, 0 } };
    for (int row = 0; row < 3; row++, keyboard_next_row(builder)) {
        for (int column = 0; column < 3; column++)
            keyboard_put(builder, (keyboard_key_t) { .text = cycles->cycle[row * 3 + column], .action = KEY_CYCLE, .span = 1 });
        keyboard_put(builder, ENDS[row]);
    }
    keyboard_put(builder, KEYBOARD_TO_PAGE(KEYBOARD_SYMBOLS, "?123", 1));
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_SPACE, " ", 2));
    keyboard_put(builder, (keyboard_key_t) { .text = "0", .action = KEY_TYPE, .span = 1 });
}

static inline void keyboard_plan_digits(keyboard_builder_t *builder)
{
    for (int row = 0; row < 3; row++, keyboard_next_row(builder)) keyboard_put_chars(builder, KEYBOARD_DIGIT_ROWS[row], 1, 0, 3, false);
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_DELETE, "delete", 1));
    keyboard_put(builder, (keyboard_key_t) { .text = "0", .action = KEY_TYPE, .span = 1 });
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_ENTER, "enter", 1));
}

/* The number pad (@req UI-107): the digits, delete, the sign and point keys `keys` asks for, a wide 0 and enter. */
static inline void keyboard_plan_number(keyboard_builder_t *builder, unsigned keys)
{
    static const keyboard_key_t ENDS[3] = { { "delete", KEY_DELETE, 0, 1, 0 }, { "sign", KEY_SIGN, 0, 1, 0 }, { ".", KEY_TYPE, 0, 1, 0 } };
    static const unsigned WANTS[3] = { 0, KEYBOARD_NUMBER_SIGN, KEYBOARD_NUMBER_POINT };
    for (int row = 0; row < 3; row++, keyboard_next_row(builder)) {
        keyboard_put_chars(builder, KEYBOARD_DIGIT_ROWS[row], 1, 0, 3, false);
        if ((keys & WANTS[row]) == WANTS[row]) keyboard_put(builder, ENDS[row]);
    }
    keyboard_put(builder, (keyboard_key_t) { .text = "0", .action = KEY_TYPE, .span = 3 });
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_ENTER, "enter", 1));
}

/* A choice field's list (@req UI-109): one key per option, in reading order, one column up to 4 options, two up to 8,
 * three up to 12. */
#define KEYBOARD_CHOICES_ENTER 0x100u   /* with the option count: a multiselect's list ends in an OK key (@req UI-110) */

static inline unsigned keyboard_choice_columns(unsigned options)
{
    options = (options & 0xFFu) + ((options & KEYBOARD_CHOICES_ENTER) ? 1u : 0u);
    return options <= KEYBOARD_MAX_ROWS ? 1 : options <= 2 * KEYBOARD_MAX_ROWS ? 2 : 3;
}

/* @cost O(options) per layout; options <= 12 */
static inline void keyboard_plan_choices(keyboard_builder_t *builder, unsigned options)
{
    unsigned columns = keyboard_choice_columns(options), count = options & 0xFFu, index = 0;
    for (; index < count && index < 3 * KEYBOARD_MAX_ROWS; index++) {
        if (index && index % columns == 0) keyboard_next_row(builder);
        keyboard_put(builder, (keyboard_key_t) { .text = "", .action = KEY_OPTION, .page = (uint8_t) index, .span = 1 });
    }
    if (!(options & KEYBOARD_CHOICES_ENTER)) return;
    if (index % columns == 0) keyboard_next_row(builder);
    keyboard_put(builder, KEYBOARD_SPECIAL(KEY_ENTER, "enter", 1));
}

/* Where every key of `page` sits in a `width` x (4 x `key_height`) area at (`left`, `top`), `gap` between keys; on a
 * round panel (`disc` its diameter, `centre_y` its centre) each row takes the circle's width there, else `disc` 0. */
static inline void keyboard_plan(keyboard_plan_t *plan, keyboard_form_t form, keyboard_page_t page,
                                 keyboard_language_t language, const keyboard_cycles_t *cycles,
                                 int16_t left, int16_t top, int16_t width, int16_t key_height, int16_t gap, unsigned number_keys,
                                 int16_t disc, int16_t centre_y)
{
    memset(plan, 0, sizeof *plan);
    plan->rows = KEYBOARD_MAX_ROWS;
    plan->columns = page == KEYBOARD_DIGITS ? 3 : page == KEYBOARD_NUMBER || form == KEYBOARD_COMPACT ? 4 : 20;
    if (page == KEYBOARD_CHOICES) plan->columns = (uint8_t) keyboard_choice_columns(number_keys);
    keyboard_builder_t builder = { plan, left, top, width, key_height, gap, 0, 0, disc, centre_y };
    if (KEYBOARD_WITH_CHOICES && page == KEYBOARD_CHOICES) keyboard_plan_choices(&builder, number_keys);
    else if (KEYBOARD_WITH_NUMBER && page == KEYBOARD_NUMBER) keyboard_plan_number(&builder, number_keys);
    else if (page == KEYBOARD_DIGITS) keyboard_plan_digits(&builder);
    else if (form == KEYBOARD_FULL) keyboard_plan_full(&builder, page, language);
    else keyboard_plan_compact(&builder, page, cycles);
}

/* The key under (x, y), else the one whose centre is nearest within `reach` px (a gap belongs to the nearer key,
 * SPEC 7); -1 for none. */
/* @cost O(keys) per press; keys <= KEYBOARD_MAX_KEYS */
static inline int keyboard_key_at(const keyboard_plan_t *plan, int32_t x, int32_t y, int32_t reach)
{
    int best = -1;
    int64_t best_distance = (int64_t) reach * reach;
    for (int index = 0; index < plan->count; index++) {
        const keyboard_place_t *place = &plan->keys[index];
        if (x >= place->x && x < place->x + place->w && y >= place->y && y < place->y + place->h) return index;
        int64_t dx = x - (place->x + place->w / 2), dy = y - (place->y + place->h / 2);
        if (dx * dx + dy * dy <= best_distance) {
            best_distance = dx * dx + dy * dy;
            best = index;
        }
    }
    return best;
}

/* The key a direction key moves to from `from`: across its row, or to the nearest key by centre in the row
 * above or below; `from` itself at an edge. */
/* @cost O(keys) per key; keys <= KEYBOARD_MAX_KEYS */
static inline int keyboard_key_toward(const keyboard_plan_t *plan, int from, int dx, int dy)
{
    if (from < 0 || from >= plan->count) return 0;
    const keyboard_place_t *here = &plan->keys[from];
    int32_t here_x = here->x + here->w / 2, here_y = here->y + here->h / 2;
    int best = from;
    int64_t best_score = INT64_MAX;
    for (int index = 0; index < plan->count; index++) {
        const keyboard_place_t *place = &plan->keys[index];
        int32_t place_x = place->x + place->w / 2, place_y = place->y + place->h / 2;
        int32_t along = dx ? (place_x - here_x) * dx : (place_y - here_y) * dy, across = dx ? place_y - here_y : place_x - here_x;
        if (along <= 0 || (dx && across)) continue;
        int64_t score = (int64_t) along * along + 4 * (int64_t) across * across;
        if (score < best_score) {
            best_score = score;
            best = index;
        }
    }
    return best;
}

/* ------------------------------------------------------------- numbers */

/* Whether a number field takes `character` after `text`: a digit while the places allow it, one point where
 * `decimals` is above 0. */
/* @cost O(bytes) per key; bytes <= 257 */
static inline bool keyboard_number_takes(const char *text, char character, unsigned decimals)
{
    const char *point = strchr(text, '.');
    if (character == '.') return decimals > 0 && !point;
    if (character < '0' || character > '9') return false;
    return !point || strlen(point + 1) < decimals;
}

/* A number field's leading minus, added or taken away in place; false when `room` characters leave none for it. */
/* @cost O(bytes) per key; bytes <= 257 */
static inline bool keyboard_number_negate(char *text, size_t cap, unsigned room)
{
    size_t length = strlen(text);
    if (text[0] == '-') {
        memmove(text, text + 1, length);
        return true;
    }
    if (length + 2 > cap || keyboard_char_count(text) + 1 > room) return false;
    memmove(text + 1, text, length + 1);
    text[0] = '-';
    return true;
}

/* A number field's text as a number: a minus, digits, a point and digits, each but one digit optional; false for
 * anything else, a lone sign or point among it. */
/* @cost O(bytes) per call; bytes <= 257 */
static inline bool keyboard_number_parse(const char *text, double *out)
{
    bool negative = *text == '-', point = false;
    double whole = 0, scale = 1;
    unsigned digits = 0;
    for (text += negative; *text; text++) {
        if (*text == '.' && !point) {
            point = true;
            continue;
        }
        if (*text < '0' || *text > '9') return false;
        whole = whole * 10 + (*text - '0');
        if (point) scale *= 10;
        digits++;
    }
    if (!digits) return false;
    *out = (negative ? -whole : whole) / scale;
    return true;
}

/* ------------------------------------------------------------ patterns */

/* A text field's pattern (@req UI-112): a closed set the panel checks before enter, the same rules as lumilangcheck's
 * INPUT_PATTERNS; no regular expressions on the device. */
typedef enum { KEYBOARD_PATTERN_NONE, KEYBOARD_PATTERN_EMAIL, KEYBOARD_PATTERN_DIGITS, KEYBOARD_PATTERN_HOSTNAME,
               KEYBOARD_PATTERN_HEX } keyboard_pattern_t;

/* What the keyboard shows in `danger` when enter finds the text off its pattern: the shape, not words to translate. */
static const char *const KEYBOARD_PATTERN_HINT[] = { "", "name@host.tld", "0-9", "a-z 0-9 . -", "0-9 a-f" };

static inline bool keyboard_pattern_char(keyboard_pattern_t pattern, char character)
{
    bool digit = character >= '0' && character <= '9', lower = character >= 'a' && character <= 'z', upper = character >= 'A' && character <= 'Z';
    if (pattern == KEYBOARD_PATTERN_DIGITS) return digit;
    if (pattern == KEYBOARD_PATTERN_HEX) return digit || (character >= 'a' && character <= 'f') || (character >= 'A' && character <= 'F');
    return digit || lower || upper || character == '.' || character == '-';   /* hostname */
}

/* name@label.label[...]: a local part with no @ or space, then two or more non-empty labels. */
/* @cost O(bytes) per call; bytes <= 257 */
static inline bool keyboard_email(const char *text)
{
    const char *at = strchr(text, '@');
    if (!at || at == text || strchr(at + 1, '@')) return false;
    unsigned labels = 0, length = 0;
    for (const char *cursor = text; *cursor; cursor++)
        if (*cursor == ' ') return false;
    for (const char *cursor = at + 1;; cursor++) {
        if (*cursor == '.' || !*cursor) {
            if (!length) return false;
            labels++;
            length = 0;
            if (!*cursor) break;
        } else length++;
    }
    return labels >= 2;
}

/* @cost O(bytes) per call; bytes <= 257 */
static inline bool keyboard_pattern_matches(const char *text, keyboard_pattern_t pattern)
{
    if (pattern == KEYBOARD_PATTERN_NONE) return true;
    if (pattern == KEYBOARD_PATTERN_EMAIL) return keyboard_email(text);
    for (; *text; text++)
        if (!keyboard_pattern_char(pattern, *text)) return false;
    return true;
}
