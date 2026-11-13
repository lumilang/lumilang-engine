#pragma once
/*
 * The widget tree, as one line of JSON per widget.
 *
 * This used to live inside sim_control.c, which meant it was only reachable
 * from a firmware running under QEMU. The host harness (plugin/host/) renders
 * the same documents with the same renderer and wants to make the same
 * assertions, and a second copy of the format would have drifted the first
 * time somebody added a field. So the dumper moved here and sim_control.c
 * calls it; `espsim tree` and `harness.py render --tree` now emit bytes from
 * the same function.
 */
/* @req PLG-21 */
#include <stdio.h>

#include "lumilang.h"   /* LUMILANG_RECORDS, which the declarations below read */
#include "lvgl.h"

/* @@PANEL, then @@TREE_BEGIN, one @@W line per widget depth-first,
 * @@TREE_END. The wire form of the document lumilang/TREEDUMP.md describes;
 * lumilang/uicheck.py is the consumer this exists for. */
void lumilang_dump_tree(lv_obj_t *root);

/* The @@PANEL line on its own, for a producer that dumps a panel description
 * without a tree. */
void lumilang_dump_panel(void);
/* The LumiLang type of an object the native base made (lumilang_native.inc), NULL for any other. @req UI-124 */
const char *lumilang_native_type(lv_obj_t *object);

/* `root`'s tree as one JSON document on `out`: a flat array of nodes with a
 * `parent` index in place of console dump's `depth`, meant for an LLM's
 * verify-retry loop rather than a UART. render_harness's `--dump`. No
 * dependency on ctrl_channel.c or the console framing - a plain lv_obj_t*
 * walk, same as lumilang_dump_tree(). @req UI-27 */
void lumilang_dump_json(lv_obj_t *root, FILE *out);

/* A text field and the keyboard's keys, which draw themselves and have no widget each: whether `obj` is a field and
 * what it shows (a password's bullets); the keys of the keyboard's sheet, each one's area and name (in the records-only
 * build the sheet is no object: NULL asks for its keys). @req UI-106 */
bool lumilang_input_is(lv_obj_t *widget);
const char *lumilang_input_text(lv_obj_t *widget, char *out, size_t cap);
int lumilang_keyboard_keys(lv_obj_t *sheet);
bool lumilang_keyboard_key(lv_obj_t *sheet, int index, lv_area_t *area, char name[32]);

/* A text node's own object (lumilang_text.inc): whether `object` is one, and its text as drawn (until the next draw), NULL for anything else. */
bool lumilang_text_is(lv_obj_t *object);
/* An `image` node's own object (lumilang_image_object.inc), and the turn (0.1 degree) and scale (of 256) a look sets on it. @req UI-124 */
bool lumilang_image_is(lv_obj_t *object);
void lumilang_image_set_rotation(lv_obj_t *image, int32_t rotation);
void lumilang_image_set_scale(lv_obj_t *image, int32_t scale);
int32_t lumilang_image_get_scale(lv_obj_t *image);
/* One text's worth of scratch for the LVGL task: a cut text being drawn, or the dump's widget text. */
#define LUMILANG_TEXT_SCRATCH 260
extern char lumilang_text_scratch[LUMILANG_TEXT_SCRATCH];
const char *lumilang_text_shown(lv_obj_t *object);

/* Texts a `row` or `col` lays out and draws itself, with no widget each (lumilang_text.inc): one of `host`'s, by index
 * from 0 (false past the last), with its box, its text as drawn (until the next draw), its id (NULL: none), font and
 * colour. */
typedef struct {
    lv_area_t area;
    const char *text, *id;
    const lv_font_t *font;
    lv_color_t color;
} lumilang_text_run_t;
bool lumilang_text_run(lv_obj_t *host, int index, lumilang_text_run_t *out);
/* The run named `id` (`length` bytes) under `root`: its parent, and its box in `*area`; NULL for none. A tool that finds a
 * node by id asks this after the widgets, as it asks the keyboard for a key. */
lv_obj_t *lumilang_text_run_find(lv_obj_t *root, const char *id, size_t length, lv_area_t *area);

#if LUMILANG_RECORDS
/* The ground at the two ends of `area` along a two-stop ramp over `ground_box` (`from_color` to `to_color`, `direction`
 * horizontal or vertical); `*near_colour` and `*far_colour` are left as given when the ramp is flat. */
void lumilang_dump_ground_stops(const lv_area_t *ground_box, lv_grad_dir_t direction, lv_color_t from_color, lv_color_t to_color,
                             const lv_area_t *area, lv_color_t *near_colour, lv_color_t *far_colour);

/* One record as a dump row. `parent` counts the record rows from 0, -1 the object that draws them; `depth` is its depth
 * under that object, from 1; `grounded`: a record over it paints `ground`. */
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
    int scroll_at, scroll_max;   /* a scroller's offset along `scroll` and the farthest it goes */
    bool down_still;  /* `scroll` "xy" on a row scrolling along its flow alone (tree_cover_both()): down it 0 and no room */
    bool hidden, clickable, enabled, checked, pressed, grounded;
    bool focused, edited, dragging;   /* the keypad's focus is on it, its value is being edited, a drag has it */
    int ring;         /* the focus ring's width while it shows, as an object's row has it; 0 none */
    bool drag;        /* a drag's record: its finger is the drag's, and a gesture strip keeps away from it */
    bool scrollbar, scrolling;   /* a scroller shows its bar; a sweep still moves it */
    int grab_pad;     /* a press target's pad in px, as lumilang_node_grab_area() gives an object's; -1 no target */
    const char *tap, *hold, *change;   /* the verbs its tap, hold and change report (lumilang_node_verbs(), lumilang_node_hold_verb()); NULL none */
    const char *note;         /* its node's `note` (lumilang_node_note()); NULL none */
    const void *virt;         /* a list realised as it scrolls: its view and window, a lumilang_virt_t (lumilang_debug.h, which includes this header); NULL none */
    int item;                 /* a row of such a list: the item it stands for (lumilang_node_item()); -1 none */
} lumilang_dump_record_t;
extern bool (*lumilang_dump_record_fn)(lv_obj_t *object, int index, lumilang_dump_record_t *row);
/* The item template of list record `record` drawn under `object`: `emit` once with no row, then once a row, `host` the
 * object and `of` the list's id; false: no item to lay out. */
typedef void (*lumilang_dump_emit_fn)(lv_obj_t *host, const char *of, const lumilang_dump_record_t *row);
extern bool (*lumilang_dump_template_fn)(lv_obj_t *object, int record, lumilang_dump_emit_fn emit);
#endif
/* Extra fields appended to every non-template node, set by a tool that links one
 * (tools/lumilangdump); NULL in a shipped image. `widget` is NULL for a text run or a record, whose widget is `parent`;
 * `font` is what the node's text is drawn in, NULL with no text; in the records-only build `record` is a record's row,
 * NULL for an object's or a run's. */
#if LUMILANG_RECORDS
extern void (*lumilang_dump_extra_fn)(lv_obj_t *widget, lv_obj_t *parent, const lv_area_t *area, const char *text,   // namecheck: ok the hook's name predates #3183; tools/lumilangdump sets it
                                   const lv_font_t *font, const lumilang_dump_record_t *record, FILE *out);
#else
extern void (*lumilang_dump_extra_fn)(lv_obj_t *widget, lv_obj_t *parent, const lv_area_t *area, const char *text,   // namecheck: ok the hook's name predates #3183; tools/lumilangdump sets it
                                   const lv_font_t *font, FILE *out);
#endif
