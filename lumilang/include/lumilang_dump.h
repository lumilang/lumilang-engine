#pragma once
/* The widget tree, as one line of JSON per widget: one producer for ctrl_channel.c's TREE (`espsim tree`) and the host
 * harness, so no second copy of the format can drift. @req PLG-21 */
#include <stdio.h>

#include "lumilang.h"
#include "lvgl.h"

/* @req LAB-13. On unless the build sets it: the esp-idf port sets 0 unless PANEL_TREE_DUMP; a dump call then fails to link. */
#ifndef LUMILANG_TREE_DUMP
#define LUMILANG_TREE_DUMP 1
#endif

/* @@PANEL, then @@TREE_BEGIN, the screen's plane and the top plane, each a
 * @@W line and then one a row of what it draws, @@TREE_END. The wire form of
 * the document lumilang/TREEDUMP.md describes; lumilang/uicheck.py is the consumer
 * this exists for. */
void lumilang_dump_tree(void);

/* The @@PANEL line on its own, for a producer that dumps a panel description
 * without a tree. */
void lumilang_dump_panel(void);

/* The screen's plane as one JSON document on `out`: a flat array of nodes
 * with a `parent` index in place of console dump's `depth`, meant for an
 * LLM's verify-retry loop rather than a UART. render_harness's `--dump`. No
 * dependency on ctrl_channel.c or the console framing. @req UI-27 */
void lumilang_dump_json(FILE *out);

/* The keyboard's keys, which draw themselves and have no widget each: each one's area and name; the sheet is no
 * object, NULL asks for its keys. @req UI-106 */
int lumilang_keyboard_keys(lv_obj_t *sheet);
bool lumilang_keyboard_key(lv_obj_t *sheet, int index, lv_area_t *area, char name[32]);

/* One text's worth of scratch for the LVGL task: a cut text being drawn. */
#define LUMILANG_TEXT_SCRATCH 260
extern char lumilang_text_scratch[LUMILANG_TEXT_SCRATCH];

/* One record as a dump row. `parent` counts the record rows from 0, -1 the plane that draws them; `depth` is its depth
 * under that plane, from 1 (0: the plane's own row); `grounded`: a record over it paints `ground`. */
/* One value a finger sets: x, y, angle or radius (0 to 3, as the drag's parts are numbered; a knob, an angle part that does not circle, is a relative reversed y), its range and step (0
 * continuous), and an angle part's track in degrees clockwise from three o'clock. */
typedef struct {
    unsigned char kind;
    bool reverse, wrap;
    float min, max, step, min_angle, max_angle;
} lumilang_dump_value_part_t;

typedef struct {
    lv_area_t area;
    lv_area_t parent_box;     /* its parent row's box, where `parent` >= 0 */
    bool parent_scrolls;      /* that parent scrolls, so the row may pass its box */
    bool scrolled;            /* a record above it scrolls, so it may lie off the panel */
    bool starved;             /* a flex weight along its parent's flow that resolved to 0 px */
    bool transformed;         /* drawn through a transform layer, its box and 5 px a side */
    bool keys;                /* the keyboard's sheet: its keys follow (lumilang_keyboard_keys(NULL)) */
    int record;               /* the record's index in its tree, which a meter keys its draw by; -1 none */
    const char *type, *id, *text, *scroll, *snap;   /* `snap`: the axes a scroller snaps along, "" none */
    const lv_font_t *font, *text_font;   /* `text_font`: what `text` is drawn in, a caption's for a box that shows one */
    lv_color_t color, ground, ground_far;   /* `ground` at the row's two ends along the ground's ramp */
    int parent, depth;
    int cols, span;   /* a grid's columns, a grid child's span; 0 none */
    int scroll_at, scroll_max;   /* a scroller's offset along `scroll`'s first axis and the farthest it goes */
    int down_at, down_max;       /* its offset down and the farthest it goes there; 0 where it does not scroll down */
    bool hidden, clickable, enabled, checked, pressed, grounded;
    bool focused, edited, dragging;   /* the keypad's focus is on it, its value is being edited, a drag has it */
    int ring;         /* the focus ring's width while it shows, as an object's row has it; 0 none */
    bool drag;        /* a drag's record: its finger is the drag's */
    bool strip_claimed;   /* a drag or `touch-action: none`: a gesture strip keeps away from it (UI-4) */
    bool scrollbar, scrolling;   /* a scroller shows its bar; a sweep still moves it */
    int grab_pad;     /* a press target's pad in px over TOUCH.md rule 1's floor; -1 no target */
    int knob;         /* px a slider's knob adds to its hit area above and below; read with grab_pad >= 0 */
    const int16_t *hit;       /* a shaped target's pieces, lumilang_hit_math.h's words; NULL none */
    const lv_point_precise_t *outline;   /* a polygon target's laid-out points, px of its box; NULL none */
    int outline_count;
    const char *tap, *hold, *change;   /* the verbs its tap, hold and change report (tree_fire_report()); NULL none */
    const char *note;         /* its node's `note` (tree_dump_note()); NULL none */
    const void *virt;         /* a list realised as it scrolls: its view and window, a lumilang_virt_t (lumilang_debug.h, which includes this header); NULL none */
    int item;                 /* a row of such a list: the item it stands for; -1 none */
    int value_parts;          /* the value parts a finger sets (0 none, else 1 or 2): a drag's parts, or a slider's or an arc's own */
    lumilang_dump_value_part_t value_part[2];
    bool value_relative;      /* a relative drag moves by travel, so a press with no move sets nothing */
    lv_area_t value_box;      /* what the parts map over: the content box */
    float ring_inner, ring_outer;   /* a polar part's ring, 50 reaching the shorter side's edge of the box */
} lumilang_dump_record_t;
/* Row `index` of the records drawn on the screen, or with `top` on the top plane (the layers up, the keyboard, the
 * host's layers); false past the last. lumilang_tree_dump.inc. */
bool lumilang_dump_row(bool top, int index, lumilang_dump_record_t *row);
/* Whether pixel (x, y) lands on what `row` draws, or within `pad` px of it, past its box: its hit shape or polygon
 * outline as a press reads them (lumilang_tree_input_zone.inc's tree_lands()); any pixel for a plain box, which the caller
 * cuts. @req UI-88 */
bool lumilang_dump_lands(const lumilang_dump_record_t *row, int x, int y, int pad);
/* A digest of the keys the document wrote itself (`set`, a drag) that read otherwise than the screen's state, whatever
 * the order they were written in; 0 for none. lumilang_tree_dump.inc. @req DEV-62 */
uint32_t lumilang_dump_local(void);
/* The own row of the screen, or with `top` of the top plane: what it lays under the rows no record grounds. */
void lumilang_dump_plane(bool top, lumilang_dump_record_t *row);
/* The item template of the screen's list record `record`: `emit` once with no row, then once a row, `of` the list's id;
 * false: no item to lay out. */
typedef void (*lumilang_dump_emit_fn)(const char *of, const lumilang_dump_record_t *row);
bool lumilang_dump_template(int record, lumilang_dump_emit_fn emit);
/* Extra fields appended to every row but a template's, set by a tool that links one (tools/lumilangdump); NULL in a shipped
 * image. A row under no record (`parent` -1) carries its plane's box and scroll in `parent_box` and `parent_scrolls`. */
extern void (*lumilang_dump_extra_fn)(const lumilang_dump_record_t *row, FILE *out);   // namecheck: ok the hook's name predates #3183; tools/lumilangdump sets it
