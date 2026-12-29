/* @req DES-4 */
/* Redraws of a settled frame (as drawn, texts hidden, texts last, texts by halves) separate each label's ground, the ink a later draw hides and the ink two texts share. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "lumilang.h"
#include "misc/lv_area_private.h"   /* lv_area_intersect() */
#include "label_check.h"

enum { MODE_OFF, MODE_NOTE, MODE_HIDE, MODE_LAST, MODE_HALF, MODE_PROBE };
#define WORDS_BYTES 28
#define MIN_INK_STEP 32        /* a channel moving less than this between "with" and "without" the text is antialiasing, not ink */
#define HIDDEN_BELOW 128       /* an ink pixel showing under this share of its text colour (of 255) is hidden */
#define RATIO_TOP 2100         /* 21:1 in hundredths */
#define BUCKET_WIDTH 5         /* the tenth-worst ratio is kept to 0.05, and both of its floors are multiples of it */
#define LUMINANCE_ONE 32767
#define LUMINANCE_FLARE 1638   /* 0.05 of LUMINANCE_ONE */
#define MAX_OTHERS 16
#define SAME_RATIO 150         /* a glyph pixel whose ground is closer to the text's colour than this, in hundredths, is lost */

typedef struct {
    lv_area_t box, clip, text;
    uint8_t red, green, blue, opa;
    int16_t line_height;
    char words[WORDS_BYTES];
    uint32_t text_number;   /* twins share one */
} noted_t;

typedef struct {
    lv_layer_t *layer;
    lv_draw_label_dsc_t description;
    lv_area_t box, clip;
    char *text;
} queued_t;

static int s_mode;
static noted_t *s_noted;
static uint32_t s_noted_count, s_noted_cap;
static queued_t *s_queued;
static uint32_t s_queued_count, s_queued_cap;
static uint32_t s_half_bit, s_half_side;   /* MODE_HALF: only the texts whose number has this bit at this side are drawn */

void __real_lv_draw_label(lv_layer_t *layer, const lv_draw_label_dsc_t *description, const lv_area_t *area);   // namecheck: ok the linker's --wrap name for lv_draw_label
void __real_lv_draw_dispatch_wait_for_request(void);   // namecheck: ok the linker's --wrap name for lv_draw_dispatch_wait_for_request

static noted_t make_noted(const lv_layer_t *layer, const lv_draw_label_dsc_t *description, const lv_area_t *area)
{
    noted_t label = { .box = *area, .clip = layer->_clip_area, .opa = description->opa, .line_height = (int16_t) lv_font_get_line_height(description->font) };
    lv_color32_t color = lv_color_to_32(description->color, LV_OPA_COVER);
    label.red = color.red;
    label.green = color.green;
    label.blue = color.blue;
    size_t length = strlen(description->text);
    if (length > WORDS_BYTES - 1) {
        length = WORDS_BYTES - 1;
        while (length > 0 && ((uint8_t) description->text[length] & 0xC0) == 0x80) length--;
    }
    memcpy(label.words, description->text, length);
    lv_point_t size = description->text_size;
    if (size.x <= 0 || size.y <= 0) lv_text_get_size(&size, description->text, description->font, description->letter_space, description->line_space, lv_area_get_width(area), description->flag);
    int32_t room = lv_area_get_width(area), shift = 0;
    if (size.x < room) shift = description->align == LV_TEXT_ALIGN_CENTER ? (room - size.x) / 2 : description->align == LV_TEXT_ALIGN_RIGHT ? room - size.x : 0;
    label.text = (lv_area_t) { area->x1 + shift, area->y1, area->x1 + shift + LV_MIN(size.x, room) - 1, area->y1 + size.y - 1 };
    return label;
}

static noted_t *find_noted(const noted_t *label)
{
    for (uint32_t index = 0; index < s_noted_count; index++) {
        noted_t *seen = &s_noted[index];
        if (!memcmp(&seen->box, &label->box, sizeof label->box) && !strcmp(seen->words, label->words) && seen->red == label->red && seen->green == label->green
            && seen->blue == label->blue && seen->opa == label->opa)
            return seen;
    }
    return NULL;
}

/* A label drawn in each band of a partial display is one label: this widens the noted one's clip and says so. */
static bool merge_band_copy(const noted_t *label)
{
    noted_t *seen = find_noted(label);
    if (!seen) return false;
    seen->clip.x1 = LV_MIN(seen->clip.x1, label->clip.x1);
    seen->clip.y1 = LV_MIN(seen->clip.y1, label->clip.y1);
    seen->clip.x2 = LV_MAX(seen->clip.x2, label->clip.x2);
    seen->clip.y2 = LV_MAX(seen->clip.y2, label->clip.y2);
    return true;
}

static void note_label(lv_layer_t *layer, const lv_draw_label_dsc_t *description, const lv_area_t *area)
{
    if (description->opa == 0 || !description->text || !description->text[0] || !description->font || area->x1 > area->x2) return;
    noted_t label = make_noted(layer, description, area);
    if (merge_band_copy(&label)) return;
    if (s_noted_count == s_noted_cap) {
        s_noted_cap = s_noted_cap ? s_noted_cap * 2 : 256;
        s_noted = realloc(s_noted, s_noted_cap * sizeof *s_noted);
    }
    s_noted[s_noted_count++] = label;
}

/* MODE_HALF: whether this draw's text is on the side drawn now. */
static bool in_half(const lv_layer_t *layer, const lv_draw_label_dsc_t *description, const lv_area_t *area)
{
    if (description->opa == 0 || !description->text || !description->text[0] || !description->font || area->x1 > area->x2) return false;
    noted_t label = make_noted(layer, description, area);
    const noted_t *seen = find_noted(&label);
    return seen && (seen->text_number >> s_half_bit & 1) == s_half_side;
}

static void queue_label(lv_layer_t *layer, const lv_draw_label_dsc_t *description, const lv_area_t *area)
{
    if (s_queued_count == s_queued_cap) {
        s_queued_cap = s_queued_cap ? s_queued_cap * 2 : 256;
        s_queued = realloc(s_queued, s_queued_cap * sizeof *s_queued);
    }
    queued_t *late = &s_queued[s_queued_count++];
    late->layer = layer;
    late->description = *description;
    late->box = *area;
    late->clip = layer->_clip_area;
    late->text = description->text ? strdup(description->text) : NULL;
    late->description.text = late->text;
    late->description.text_local = 1;
    late->description.text_static = 0;
}

void __wrap_lv_draw_label(lv_layer_t *layer, const lv_draw_label_dsc_t *description, const lv_area_t *area)
{
    if (s_mode == MODE_HIDE || (s_mode == MODE_HALF && !in_half(layer, description, area))) return;
    if (s_mode == MODE_LAST) {
        queue_label(layer, description, area);
        return;
    }
    if (s_mode == MODE_NOTE) note_label(layer, description, area);
    if (s_mode == MODE_PROBE) {   /* every text in its opposite colour: a glyph shows where the ground is the text's own colour */
        lv_draw_label_dsc_t opposite = *description;
        opposite.color = lv_color_make(255 - description->color.red, 255 - description->color.green, 255 - description->color.blue);
        queue_label(layer, &opposite, area);
        return;
    }
    __real_lv_draw_label(layer, description, area);
}

static void replay_queued(void)
{
    for (uint32_t index = 0; index < s_queued_count; index++) {
        queued_t *late = &s_queued[index];
        lv_area_t clip_was = late->layer->_clip_area;
        late->layer->_clip_area = late->clip;
        __real_lv_draw_label(late->layer, &late->description, &late->box);
        late->layer->_clip_area = clip_was;
        free(late->text);
    }
    s_queued_count = 0;
}

/* The engine asks for the dispatch once a band's tasks are all queued: the texts kept for last go in now, behind every other task. */
void __wrap_lv_draw_dispatch_wait_for_request(void)
{
    replay_queued();
    __real_lv_draw_dispatch_wait_for_request();
}

/* A band with no other task never asks for the dispatch: the harness's flush calls this first, and the texts are drawn there. */
void label_check_late(void)
{
    if (!s_queued_count) return;
    lv_layer_t *layer = s_queued[0].layer;
    replay_queued();
    while (layer->draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
}

/* sRGB step to linear light, 0..LUMINANCE_ONE: round(32767 * (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ^ 2.4)) for c = step / 255 (test_label_check.py recomputes it). */
static const uint16_t s_linear[256] = {
    0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 99, 110, 120, 132, 144, 157,
    170, 184, 198, 213, 229, 246, 263, 281, 299, 319, 338, 359, 380, 403, 425, 449,
    473, 498, 524, 551, 578, 606, 635, 665, 695, 727, 759, 792, 825, 860, 895, 931,
    968, 1006, 1045, 1085, 1125, 1167, 1209, 1252, 1296, 1341, 1386, 1433, 1481, 1529, 1578, 1629,
    1680, 1732, 1785, 1839, 1894, 1950, 2007, 2065, 2123, 2183, 2244, 2305, 2368, 2432, 2496, 2562,
    2629, 2696, 2765, 2834, 2905, 2977, 3049, 3123, 3198, 3273, 3350, 3428, 3507, 3587, 3668, 3750,
    3833, 3917, 4002, 4088, 4176, 4264, 4354, 4444, 4536, 4629, 4723, 4818, 4914, 5011, 5109, 5209,
    5309, 5411, 5514, 5618, 5723, 5829, 5936, 6045, 6154, 6265, 6377, 6490, 6604, 6720, 6836, 6954,
    7073, 7193, 7315, 7437, 7561, 7686, 7812, 7939, 8067, 8197, 8328, 8460, 8593, 8728, 8863, 9000,
    9139, 9278, 9419, 9560, 9704, 9848, 9994, 10140, 10288, 10438, 10588, 10740, 10893, 11048, 11204, 11360,
    11519, 11678, 11839, 12001, 12164, 12329, 12495, 12662, 12831, 13000, 13172, 13344, 13518, 13693, 13869, 14047,
    14226, 14406, 14588, 14771, 14955, 15141, 15328, 15516, 15706, 15897, 16089, 16283, 16478, 16675, 16872, 17071,
    17272, 17474, 17677, 17882, 18088, 18295, 18504, 18714, 18926, 19138, 19353, 19569, 19786, 20004, 20224, 20445,
    20668, 20892, 21118, 21345, 21573, 21803, 22034, 22267, 22501, 22736, 22973, 23211, 23451, 23692, 23935, 24179,
    24425, 24672, 24920, 25170, 25421, 25674, 25928, 26184, 26441, 26700, 26960, 27222, 27485, 27749, 28016, 28283,
    28552, 28823, 29095, 29368, 29643, 29920, 30197, 30477, 30758, 31040, 31324, 31610, 31897, 32185, 32475, 32767,
};

/* WCAG's relative luminance, 0..LUMINANCE_ONE. 32-bit: the weights sum to 65536 and each term is at most 32767. */
static uint32_t luminance(int red, int green, int blue)
{
    return (13933u * s_linear[red] + 46871u * s_linear[green] + 4732u * s_linear[blue]) >> 16;
}

/* The WCAG contrast ratio of two colours in hundredths (21:1 is 2100). */
static int ratio_of_colours(const int *first, const int *second)
{
    uint32_t one = luminance(first[0], first[1], first[2]), other = luminance(second[0], second[1], second[2]);
    uint32_t light = one > other ? one : other, dark = one > other ? other : one;
    return (int) (((light + LUMINANCE_FLARE) * 100u) / (dark + LUMINANCE_FLARE));
}


static void write_escaped(FILE *out, const char *text)
{
    fputc('"', out);
    for (const unsigned char *at = (const unsigned char *) text; *at; at++) {
        if (*at == '"' || *at == '\\') fprintf(out, "\\%c", *at);
        else if (*at < 0x20) fprintf(out, "\\u%04x", *at);
        else fputc(*at, out);
    }
    fputc('"', out);
}

typedef struct {
    int minimum, tenth;                  /* the text colour's contrast against each ground pixel under its glyph box, hundredths */
    int worst[3];                        /* the ground colour where it is least */
    uint32_t pixels, ink, covered;       /* box pixels, ink pixels, ink pixels a later draw hides */
    uint32_t glyph, lost, shared;        /* glyph pixels, those on ground of the text's own colour, ink pixels another text inks too */
    lv_area_t covered_box, shared_box;
} result_t;

static uint32_t s_histogram[RATIO_TOP / BUCKET_WIDTH + 1];

/* In "last" every text is drawn behind nothing, so two overlapping texts' inks mix and neither is this label's alone. */
static bool in_any(const lv_area_t *rectangles, int count, int x, int y)
{
    for (int index = 0; index < count; index++)
        if (x >= rectangles[index].x1 && x <= rectangles[index].x2 && y >= rectangles[index].y1 && y <= rectangles[index].y2) return true;
    return false;
}

/* The same words drawn again within a few pixels (the stone examples' engraving) are one text with a shadow, not another label. */
static bool twins(const noted_t *first, const noted_t *second)
{
    return !strcmp(first->words, second->words) && abs((int) (first->text.x1 - second->text.x1)) <= 3 && abs((int) (first->text.y1 - second->text.y1)) <= 3;
}

static void ground_contrast(const noted_t *label, const uint8_t *bare, int width, const lv_area_t *region, result_t *out)
{
    memset(s_histogram, 0, sizeof s_histogram);
    out->minimum = INT32_MAX;
    for (int y = region->y1; y <= region->y2; y++) {
        for (int x = region->x1; x <= region->x2; x++) {
            const uint8_t *at = bare + ((size_t) y * width + x) * 3;
            int ground[3] = { at[0], at[1], at[2] }, ink[3] = { label->red, label->green, label->blue };
            for (int channel = 0; channel < 3; channel++)
                ink[channel] = ground[channel] + ((ink[channel] - ground[channel]) * label->opa + (ink[channel] >= ground[channel] ? 127 : -127)) / 255;
            int ratio = ratio_of_colours(ink, ground);
            s_histogram[ratio / BUCKET_WIDTH]++;
            if (ratio < out->minimum) {
                out->minimum = ratio;
                memcpy(out->worst, ground, sizeof ground);
            }
        }
    }
    uint32_t seen = 0;
    for (int bucket = 0; bucket <= RATIO_TOP / BUCKET_WIDTH; bucket++) {
        seen += s_histogram[bucket];
        if (seen * 10 >= out->pixels) {
            out->tenth = bucket * BUCKET_WIDTH;
            break;
        }
    }
}

static void widen(lv_area_t *area, int x, int y)
{
    area->x1 = LV_MIN(area->x1, x);
    area->y1 = LV_MIN(area->y1, y);
    area->x2 = LV_MAX(area->x2, x);
    area->y2 = LV_MAX(area->y2, y);
}

static bool shows_ink(const uint8_t *frame, const uint8_t *bare, size_t at)
{
    for (size_t channel = at * 3; channel < at * 3 + 3; channel++)
        if (abs(frame[channel] - bare[channel]) >= MIN_INK_STEP) return true;
    return false;
}

/* The share of the text colour each ink pixel shows in the frame as drawn: the dot product of what changed with what the text alone would change. */
static void ink_cover(const uint8_t *drawn, const uint8_t *bare, const uint8_t *last, const uint8_t *probe, int width, const int *ink, const lv_area_t *region, const lv_area_t *others, int other_count, result_t *out)
{
    out->covered_box = (lv_area_t) { INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN };
    for (int y = region->y1; y <= region->y2; y++) {
        for (int x = region->x1; x <= region->x2; x++) {
            if (in_any(others, other_count, x, y)) continue;
            size_t at = ((size_t) y * width + x) * 3;
            int step = 0, dot = 0, norm = 0;
            for (int channel = 0; channel < 3; channel++) {
                int ideal = last[at + channel] - bare[at + channel], actual = drawn[at + channel] - bare[at + channel];
                step = LV_MAX(step, abs(ideal));
                dot += ideal * actual;
                norm += ideal * ideal;
            }
            if (step >= MIN_INK_STEP || shows_ink(probe, bare, at / 3)) {
                const int ground[3] = { bare[at], bare[at + 1], bare[at + 2] };
                out->glyph++;
                out->lost += ratio_of_colours(ink, ground) < SAME_RATIO;
            }
            if (step < MIN_INK_STEP) continue;
            out->ink++;
            if ((dot <= 0 ? 0 : dot >= norm ? 255 : dot * 255 / norm) >= HIDDEN_BELOW) continue;
            out->covered++;
            widen(&out->covered_box, x, y);
        }
    }
}

/* The label's glyph box as far as it shows; false when none of it does. */
static bool shown_region(const noted_t *label, int width, int height, lv_area_t *region)
{
    lv_area_t screen = { 0, 0, width - 1, height - 1 };
    *region = label->text;
    return lv_area_intersect(region, region, &label->box) && lv_area_intersect(region, region, &label->clip) && lv_area_intersect(region, region, &screen);
}

static void shared_ink(const noted_t *label, const uint8_t *shared, int width, int height, result_t *out)
{
    lv_area_t region;
    out->shared_box = (lv_area_t) { INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN };
    if (!shown_region(label, width, height, &region)) return;
    for (int y = region.y1; y <= region.y2; y++) {
        for (int x = region.x1; x <= region.x2; x++) {
            if (!shared[(size_t) y * width + x]) continue;
            out->shared++;
            widen(&out->shared_box, x, y);
        }
    }
}

static void judge(uint32_t which, const uint8_t *drawn, const uint8_t *bare, const uint8_t *last, const uint8_t *probe, int width, int height, result_t *out)
{
    const noted_t *label = &s_noted[which];
    memset(out, 0, sizeof *out);
    lv_area_t region;
    if (!shown_region(label, width, height, &region)) return;
    lv_area_t others[MAX_OTHERS];
    int other_count = 0;
    for (uint32_t index = 0; index < s_noted_count && other_count < MAX_OTHERS; index++) {
        lv_area_t shared;
        if (index == which || !lv_area_intersect(&shared, &s_noted[index].text, &region) || !lv_area_intersect(&shared, &shared, &s_noted[index].clip) || twins(label, &s_noted[index])) continue;
        others[other_count++] = shared;
    }
    out->pixels = (uint32_t) lv_area_get_width(&region) * (uint32_t) lv_area_get_height(&region);
    ground_contrast(label, bare, width, &region, out);
    ink_cover(drawn, bare, last, probe, width, (const int[3]) { label->red, label->green, label->blue }, &region, others, other_count, out);
}

static void pass(int mode, uint8_t *frame, uint8_t *keep, size_t bytes)
{
    s_mode = mode;
    lumilang_redraw();
    lumilang_refresh_now();
    memcpy(keep, frame, bytes);
}

/* Gives each text its number, twins one between them; returns how many numbers there are. */
static uint32_t number_texts(void)
{
    uint32_t numbers = 0;
    for (uint32_t index = 0; index < s_noted_count; index++) {
        uint32_t first = 0;
        while (first < index && !twins(&s_noted[first], &s_noted[index])) first++;
        s_noted[index].text_number = first < index ? s_noted[first].text_number : numbers++;
    }
    return numbers;
}

/* Marks the pixels two texts ink. Any two numbers differ in some bit, so drawing each bit's two sides apart finds every such pixel in 2 * log2(texts) passes. */
static bool find_shared_ink(uint8_t *frame, const uint8_t *bare, uint8_t *shared, size_t bytes)
{
    uint8_t *one = malloc(bytes), *other = malloc(bytes);
    if (one && other) {
        uint32_t numbers = number_texts();
        for (s_half_bit = 0; 1u << s_half_bit < numbers; s_half_bit++) {
            s_half_side = 0;
            pass(MODE_HALF, frame, one, bytes);
            s_half_side = 1;
            pass(MODE_HALF, frame, other, bytes);
            for (size_t at = 0; at < bytes / 3; at++) shared[at] |= shows_ink(one, bare, at) && shows_ink(other, bare, at);
        }
    }
    bool ran = one && other;
    free(one);
    free(other);
    return ran;
}

static void print_label(FILE *out, const noted_t *label, const result_t *result)
{
    fprintf(out, "{\"text\":");
    write_escaped(out, label->words);
    fprintf(out, ",\"box\":[%d,%d,%d,%d],\"glyphs\":[%d,%d,%d,%d],\"line\":%d,\"fg\":\"#%02x%02x%02x\",\"px\":%u,\"min\":%d,\"p10\":%d,\"worst\":\"#%02x%02x%02x\",\"ink\":%u,\"covered\":%u,\"mask\":%u,\"lost\":%u,\"shared\":%u",
            (int) label->box.x1, (int) label->box.y1, (int) label->box.x2, (int) label->box.y2, (int) label->text.x1, (int) label->text.y1, (int) label->text.x2, (int) label->text.y2,
            label->line_height, label->red, label->green, label->blue, (unsigned) result->pixels, result->minimum, result->tenth,
            result->worst[0], result->worst[1], result->worst[2], (unsigned) result->ink, (unsigned) result->covered, (unsigned) result->glyph, (unsigned) result->lost, (unsigned) result->shared);
    if (result->covered)
        fprintf(out, ",\"covered_box\":[%d,%d,%d,%d]", (int) result->covered_box.x1, (int) result->covered_box.y1, (int) result->covered_box.x2, (int) result->covered_box.y2);
    if (result->shared)
        fprintf(out, ",\"shared_box\":[%d,%d,%d,%d]", (int) result->shared_box.x1, (int) result->shared_box.y1, (int) result->shared_box.x2, (int) result->shared_box.y2);
    fputs("}\n", out);
}

static bool label_check_run(uint8_t *frame, int width, int height, FILE *out)
{
    size_t bytes = (size_t) width * height * 3;
    uint8_t *drawn = malloc(bytes), *bare = malloc(bytes), *last = malloc(bytes), *probe = malloc(bytes);
    uint8_t *shared = calloc(bytes / 3, 1);
    if (!drawn || !bare || !last || !probe || !shared) {
        free(probe);
        free(shared);
        free(drawn);
        free(bare);
        free(last);
        return false;
    }
    s_noted_count = 0;
    pass(MODE_NOTE, frame, drawn, bytes);
    pass(MODE_HIDE, frame, bare, bytes);
    pass(MODE_LAST, frame, last, bytes);
    pass(MODE_PROBE, frame, probe, bytes);
    bool found = find_shared_ink(frame, bare, shared, bytes);
    s_mode = MODE_OFF;
    memcpy(frame, drawn, bytes);
    fprintf(out, "{\"width\":%d,\"height\":%d,\"labels\":%u}\n", width, height, (unsigned) s_noted_count);
    for (uint32_t index = 0; index < s_noted_count; index++) {
        result_t result;
        judge(index, drawn, bare, last, probe, width, height, &result);
        shared_ink(&s_noted[index], shared, width, height, &result);
        print_label(out, &s_noted[index], &result);
    }
    free(drawn);
    free(bare);
    free(last);
    free(probe);
    free(shared);
    return found;
}

bool label_check_to_file(uint8_t *frame, int width, int height, const char *picture_path)
{
    char path[4096];
    snprintf(path, sizeof path, "%s.labels.json", picture_path);
    FILE *out = fopen(path, "wb");
    if (!out) return false;
    bool ran = label_check_run(frame, width, height, out);
    fclose(out);
    return ran;
}
