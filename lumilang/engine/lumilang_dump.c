/* One dump, shared by every producer, so what a consumer judges does not
 * depend on which tier laid the screen out. @req PLG-21 @req LAB-13 */
#include "lumilang_dump.h"
#include "lumilang_hit_math.h"

#include "lumilang.h"
#include "lumilang_debug.h"
#include "lumilang_input.h"
#include "lumilang_theme.h"

#include <stdio.h>
#include <string.h>

#if LUMILANG_TREE_DUMP   /* LAB-13: a chip image only where its build asks (PANEL_TREE_DUMP) */

/* Which plane the walk is on: the screen, or the top plane the settings sheet and the gesture overlay live on, labelled
 * apart, so a consumer never grades the screen under an opaque sheet against the sheet (uicheck.py did). @req UI-2 */
static const char *s_layer = "screen";

/* The plane's own row (lumilang_dump_plane()): the ground under a row no record grounds, the box and scroll a root row sits in. */
static lumilang_dump_record_t s_plane;

void (*lumilang_dump_extra_fn)(const lumilang_dump_record_t *row, FILE *out);   // namecheck: ok the hook's name predates #3183; tools/lumilangdump sets it

/* The list records seen during the walk, so their templates are dumped once it is done - a `@@TEMPLATE`/`@@TW` block per
 * list, after every `@@W` line and still inside `@@TREE_BEGIN`/`_END`. lumilang/TREEDUMP.md "A virtualised container". @req UI-15 */
#define DUMP_MAX_VIRT 8
static struct { bool top; int record; } s_dump_lists[DUMP_MAX_VIRT];
static int s_dump_list_count;

static const char *tf(bool b) { return b ? "true" : "false"; }

/* Where a scrolling node is and how far it goes, per axis it scrolls, and
 * whether a drag, momentum or animation is still moving it: absent on a node
 * that does not scroll. lumilang/TREEDUMP.md "Scroll state". @req UI-5 */
static void scroll_fields(const char *scroll, const int offset[2], const int most[2], bool settled, char *out, size_t cap)
{
    *out = '\0';
    if (!*scroll) return;
    char *p = out;
    for (int a = 0; a < 2; a++) {
        const char k = "xy"[a];
        if (strchr(scroll, k))
            p += snprintf(p, cap - (size_t) (p - out), ",\"scroll_%c\":%d,\"scroll_%c_max\":%d",
                          k, offset[a], k, most[a]);
    }
    snprintf(p, cap - (size_t) (p - out), ",\"settled\":%s", tf(settled));
}

/* What one @@W line says of a row, gathered by dump_row_body() and written by dump_fields(). */
typedef struct {
    const lv_area_t *area;
    const char *type, *tap, *change, *scroll, *snap, *hold, *gesture, *font, *grid, *live, *position;
    bool hidden, clickable, enabled, scrollbar, drag;
    lv_color_t foreground, ground, ground_far;
    char name[64], text[192], note[512];
} node_fields_t;

/* One node's fields as a JSON object body, written straight to `out` (no
 * surrounding braces, no tag, no trailing newline) - the console `@@W`/
 * `@@TW` line and render_harness's --dump JSON array element are one
 * fprintf call, not two descriptions of the same node that could drift
 * apart. A buffer big enough for the worst case (a 512-byte `note` alone)
 * would cost that much stack on every recursion level of a real board's
 * TREE walk; writing straight through costs none. */
static void dump_fields(const node_fields_t *fields, FILE *out)
{
    const lv_area_t *area = fields->area;
    fprintf(out,
           "\"name\":\"%s\",\"type\":\"%s\","
           "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
           "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,"
           "\"enabled\":%s,\"emit\":\"%s\",\"emit_change\":\"%s\","
           "\"scroll\":\"%s\",\"scrollbar\":%s,\"gesture\":\"%s\","
           "\"layer\":\"%s\",\"note\":\"%s\",\"snap\":\"%s\","
           "\"emit_hold\":\"%s\"%s%s,\"fg\":\"#%02x%02x%02x\","
           "\"bg\":\"#%02x%02x%02x\",\"bg2\":\"#%02x%02x%02x\","
           "\"font\":\"%s\"%s%s",
           fields->name, fields->type,
           (int) area->x1, (int) area->y1,
           (int) lv_area_get_width(area), (int) lv_area_get_height(area),
           (int) ((area->x1 + area->x2) / 2), (int) ((area->y1 + area->y2) / 2),
           fields->text, tf(fields->hidden), tf(fields->clickable), tf(fields->enabled),
           fields->tap ? fields->tap : "", fields->change ? fields->change : "",
           fields->scroll, tf(fields->scrollbar), fields->gesture,
           s_layer, fields->note, fields->snap, fields->hold ? fields->hold : "", fields->grid,
           /* The finger's to drag: an action, not an inert blocker. @req UI-57 */
           fields->drag ? ",\"drag\":true" : "",
           fields->foreground.red, fields->foreground.green, fields->foreground.blue, fields->ground.red, fields->ground.green, fields->ground.blue,
           fields->ground_far.red, fields->ground_far.green, fields->ground_far.blue, fields->font, fields->live, fields->position);
}

/* A shaped target's pieces in box units, or a polygon target's outline in px of its box and its pad (TREEDUMP.md), so
 * uicheck and the MCP grade it by its shape. @req UI-88 */
static void dump_shape(const lumilang_dump_record_t *row, FILE *out)
{
    if (row->grab_pad >= 0 && row->knob > 0) fprintf(out, ",\"knob\":%d", row->knob);
    if (row->outline) {
        fputs(",\"outline\":[", out);
        for (int vertex = 0; vertex < row->outline_count; vertex++)
            fprintf(out, "%s%d,%d", vertex ? "," : "", (int) row->outline[vertex].x, (int) row->outline[vertex].y);
        fprintf(out, "],\"pad\":%d", row->grab_pad);
        return;
    }
    if (row->grab_pad > 0) fprintf(out, ",\"pad\":%d", row->grab_pad);
    if (!row->hit) return;
    fputs(",\"hit\":[", out);
    const int16_t *word = row->hit + 1;
    for (int piece = 0; piece < row->hit[0]; piece++) {
        int kind = word[0] & 15, count = hit_piece_words(word[0]);
        fprintf(out, "%s{\"%s\":[", piece ? "," : "", kind == HIT_POLY ? "poly" : kind == HIT_CIRCLE ? "circle" : "ellipse");
        for (int at = 1; at <= count; at++) fprintf(out, "%s%d", at > 1 ? "," : "", word[at]);
        fputs("]}", out);
        word += 1 + count;
    }
    fputc(']', out);
}

/* The window of a list realised as it scrolls and the item a row of one stands for, into `out`. */
static void record_window(const lumilang_dump_record_t *row, char *out, size_t cap)
{
    const lumilang_virt_t *virt = (const lumilang_virt_t *) row->virt;
    size_t written = 0;
    if (virt) written = (size_t) snprintf(out, cap, ",\"virt\":\"%s\",\"items\":%d,\"real_first\":%d,\"real_n\":%d,"
                                          "\"view_first\":%d,\"view_n\":%d,\"margin\":%d,\"offset\":%d,\"offset_max\":%d",
                                          virt->paged ? "page" : "scroll", virt->items, virt->real_first, virt->real_n,
                                          virt->view_first, virt->view_n, virt->margin, virt->offset, virt->offset_max);
    if (row->item >= 0 && written < cap) snprintf(out + written, cap - written, ",\"item\":%d", row->item);
}

/* What a row is written as: a record's (marked `record`), a template's (no live fields, no judgements) or its plane's. */
typedef enum { ROW_RECORD, ROW_TEMPLATE, ROW_PLANE } row_form_t;

/* A row's fields; one a record does not ground is drawn on its plane's ground. */
static void dump_row_body(const lumilang_dump_record_t *row, row_form_t form, FILE *out)
{
    bool in_template = form == ROW_TEMPLATE;
    char grid[24], pos[112] = "";
    snprintf(grid, sizeof grid, ",\"cols\":%d,\"span\":%d", row->cols, row->span);
    const int at[2] = { row->scroll_at, row->down_at }, most[2] = { row->scroll_max, row->down_max };
    if (!in_template) scroll_fields(row->scroll, at, most, !row->scrolling, pos, sizeof pos);
    char live[288] = ",\"state\":[";   /* the states a recycled row could carry wrongly, a focused row's ring, a list's window and a row's item */
    const struct { bool on; const char *name; } states[] = { { row->pressed, "pressed" }, { row->focused, "focused" }, { row->checked, "checked" },
                                                               { row->dragging, "dragging" }, { row->edited, "edited" } };
    size_t written = strlen(live);
    for (size_t state = 0, named = 0; state < sizeof states / sizeof states[0]; state++)
        if (states[state].on) written += (size_t) snprintf(live + written, sizeof live - written, "%s\"%s\"", named++ ? "," : "", states[state].name);
    if (row->focused) written += (size_t) snprintf(live + written, sizeof live - written, "],\"ring\":%d", row->ring);   /* @req UI-101 */
    else written += (size_t) snprintf(live + written, sizeof live - written, "]");
    record_window(row, live + written, sizeof live - written);
    /* @lv-obj-del RD1 ground_stops,ground_at,ground_of: lv_obj_get_coords*2 lv_obj_get_style_bg_grad_dir -> s_plane */
    /* @lv-obj-del RD1 ground_stops,ground_at: lv_obj_get_style_bg_color lv_obj_get_style_bg_grad_color -> s_plane */
    const lumilang_dump_record_t *ground = row->grounded ? row : &s_plane;
    node_fields_t fields = { .area = &row->area, .type = row->type, .scroll = row->scroll, .snap = row->snap ? row->snap : "", .gesture = row->strip_claimed ? "exclude" : "", .enabled = row->enabled,
                        .tap = row->tap, .hold = row->hold, .change = row->change,
                        .hidden = row->hidden, .clickable = row->clickable, .font = lumilang_font_role(row->font), .foreground = row->color,
                        .ground = ground->ground, .ground_far = ground->ground_far, .grid = in_template ? "" : grid, .drag = row->drag,
                        .live = in_template ? "" : live, .position = pos, .scrollbar = row->scrollbar };
    lumilang_json_escape(fields.name, sizeof fields.name, row->id);
    lumilang_json_escape(fields.text, sizeof fields.text, row->text);
    lumilang_json_escape(fields.note, sizeof fields.note, row->note);
    /* @lv-obj-del RD1 scroll_of,dump_node_body: lv_obj_get_scroll_snap_x lv_obj_get_scroll_snap_y lv_obj_has_flag -> dump_fields */
    dump_fields(&fields, out);
    if (!in_template) dump_shape(row, out);
    if (form != ROW_PLANE) fputs(",\"record\":true", out);
    /* @lv-obj-del CF1 dump_node_body: lv_obj_get_parent -> lumilang_dump_extra_fn */
    if (!in_template && lumilang_dump_extra_fn) lumilang_dump_extra_fn(row, out);
}

/* A record's row as tools/lumilangdump judges it: a row under no record sits in its plane's box, and a scrolling plane lets
 * every row pass it. */
static void dump_row_planed(lumilang_dump_record_t *row)
{
    if (row->parent < 0) {
        row->parent_box = s_plane.area;
        row->parent_scrolls = *s_plane.scroll != 0;
    }
    row->scrolled |= *s_plane.scroll != 0;
}

/* The keyboard's keys, which draw themselves: one target each, a child of the sheet, so a scenario taps `sys_kb.q`
 * and uicheck grades every key; each carries rule 17's note for its size and its gap. @req UI-106 */
static void dump_key_body(int index, FILE *out)
{
    lv_area_t a;
    char name[32], esc[96];
    lumilang_keyboard_key(NULL, index, &a, name);
    lumilang_json_escape(esc, sizeof esc, name);
    fprintf(out, "\"name\":\"%s\",\"type\":\"key\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
            "\"text\":\"\",\"hidden\":false,\"clickable\":true,\"enabled\":true,\"emit\":\"key\",\"emit_change\":\"\","
            "\"scroll\":\"\",\"scrollbar\":false,\"gesture\":\"\",\"layer\":\"%s\",\"note\":\"%s\",\"snap\":\"\",\"emit_hold\":\"\"",
            esc, (int) a.x1, (int) a.y1, (int) lv_area_get_width(&a), (int) lv_area_get_height(&a),
            (int) ((a.x1 + a.x2) / 2), (int) ((a.y1 + a.y2) / 2), s_layer,
            "an on-screen keyboard key: ten letters across with a 0.8 mm gap is the row people type on, and a press in a gap goes to the nearer key");
}

/* The screen's or the `top` plane's own row into s_plane, written: not inlined, tools/wasmsim/wasmmeter.py maps the plane's draw by it. */
static __attribute__((noinline)) void dump_plane_row(bool top, FILE *out)
{
    /* @lv-obj-del FX1 text_owner_of: lv_obj_get_child_count lv_obj_get_child -> lumilang_dump_plane */
    /* @lv-obj-del FX1 text_font_of: lv_obj_get_style_text_font -> lumilang_dump_plane */
    /* @lv-obj-del DP1 widget_type,text_font_of: lv_obj_check_type -> lumilang_dump_plane */
    /* @lv-obj-del DP1 text_font_of,dump_node_body: lv_obj_get_style_text_font lv_obj_get_style_text_color -> lumilang_dump_plane */
    /* @lv-obj-del DP1 live_fields,dump_node_body: lv_obj_has_state*3 lv_obj_get_style_outline_width -> lumilang_dump_plane */
    /* @lv-obj-del DP1 scroll_of,dump_node_body: lv_obj_has_flag*4 lv_obj_get_scroll_dir lv_obj_get_scrollbar_mode lv_obj_get_parent -> lumilang_dump_plane */
    /* @lv-obj-del DP1 scroll_state: lv_obj_get_scroll_x lv_obj_get_scroll_y lv_obj_get_scroll_right lv_obj_get_scroll_bottom -> lumilang_dump_plane */
    /* @lv-obj-del DP1 scroll_state: lv_obj_is_scrolling -> lumilang_dump_plane */
    lumilang_dump_plane(top, &s_plane);
    s_plane.hidden = top && lumilang_unloaded();   /* lumilang_unload() hides the top plane */
    dump_row_body(&s_plane, ROW_PLANE, out);
}

/* A plane's `@@W` line, then one a record it draws, in z-order: TREEDUMP.md makes that order the format, so never sort
 * it; a list is noted for its template, the keyboard's sheet is followed by its keys. */
static void dump_plane(bool top, const char *layer)
{
    s_layer = layer;
    /* @lv-obj-del DP1 dump_node,dump_node_json: lv_obj_get_coords*2 lv_obj_get_child_count*2 lv_obj_get_child*2 -> dump_plane_row */
    printf("@@W {");
    dump_plane_row(top, stdout);
    printf(",\"depth\":0}\n");
    lumilang_dump_record_t record;
    for (int index = 0; lumilang_dump_row(top, index, &record); index++) {
        /* @lv-obj-del RD1 grid_fields: lv_obj_get_style_layout*2 lv_obj_get_parent -> dump_row_body */
        /* @lv-obj-del RD1 grid_fields: lv_obj_get_style_grid_column_dsc_array lv_obj_get_style_grid_cell_column_span -> dump_row_body */
        dump_row_planed(&record);
        printf("@@W {");
        dump_row_body(&record, ROW_RECORD, stdout);
        printf(",\"depth\":%d}\n", record.depth);
        if (record.virt && s_dump_list_count < DUMP_MAX_VIRT) {
            s_dump_lists[s_dump_list_count].top = top;
            s_dump_lists[s_dump_list_count++].record = record.record;
        }
        for (int key = 0, keys = record.keys ? lumilang_keyboard_keys(NULL) : 0; key < keys; key++) {
            printf("@@W {");
            dump_key_body(key, stdout);
            printf(",\"depth\":%d}\n", record.depth + 1);
        }
    }
}

/* --dump's whole document: `{"panel":{...},"nodes":[...]}`, one flat array
 * in document order (a node always follows its own parent), with `parent`
 * (an index into that same array) in place of `depth`, for a verify-retry
 * loop that has to say "fix this node" without walking a tree to find it.
 * Not lumilang_dump_tree()'s console form: no `@@TREE_BEGIN` framing (nothing
 * here interleaves with another task's UART lines), no top plane and no
 * `@@TEMPLATE` blocks - the screen is the one plane render_harness ever
 * has. @req UI-27 */
void lumilang_dump_json(FILE *out)
{
    fprintf(out, "{\"panel\":{\"w\":%d,\"h\":%d,\"dpi\":%d,\"shape\":\"%s\"},\"nodes\":[{",
           (int) lv_display_get_horizontal_resolution(NULL),
           (int) lv_display_get_vertical_resolution(NULL),
           lumilang_dpi(), lumilang_shape());
    s_layer = "screen";
    dump_plane_row(false, out);
    fputc('}', out);
    lumilang_dump_record_t record;
    for (int index = 0; lumilang_dump_row(false, index, &record); index++) {
        dump_row_planed(&record);
        fprintf(out, ",{\"parent\":%d,", record.parent < 0 ? 0 : 1 + record.parent);
        dump_row_body(&record, ROW_RECORD, out);
        fputc('}', out);
    }
    fprintf(out, "]}\n");
}

/* The panel the widgets were laid out for.
 *
 * Every rule in lumilang/TOUCH.md is stated in millimetres and millimetres
 * cannot be checked against pixels without a density: 7 mm is 46 px on the
 * bench and 127 px on the 1.43" round panel, which is the whole argument of
 * rule 1. lumilang/TREEDUMP.md notes that the console stream had nowhere to put
 * this and that a consumer therefore had to be told the panel from elsewhere.
 * It has somewhere now. A dump that carries its own panel is a complete case
 * on its own, which is what makes a fixture worth keeping.
 *
 * `dpi` and `shape` used to be the host's arguments wherever they were not the
 * defaults - the only things that ever called lumilang_set_dpi() and
 * lumilang_set_shape() with a real value were the harness's own flags, because
 * panel_config_t carried a diagonal nothing wrote and no shape at all. Both
 * are now the board's own facts on a device: the board file states them,
 * tools/boardgen.py generates them, the probe's handover carries them, and
 * panel_display_start() and main.c hand them to the renderer before the first
 * layout. So a dump taken on a real panel describes that panel, and
 * lumilang/uicheck.py grades it by what it is rather than by what it was told.
 * A board that stated neither still reaches here as 150 and rect - and says so
 * on the console on its way past, which is the difference between a default
 * and a silent one. @req HW-11
 */
void lumilang_dump_panel(void)
{
    const lumilang_report_t *r = lumilang_last_report();
    /* `nav` and `bar`: which navigation mode the panel is in and how much of
     * the bottom of the glass the system bar takes in it. A consumer grades
     * clipping and the fold against h - bar, not h; in gesture and edge
     * modes bar is 0 and the edge pill is in the tree like any other widget
     * on the top layer, named sys_nav, so what it covers is hit-tested
     * rather than declared. */
    /* `theme` and `display` say which of the token model's answers these
     * pixels came out of. Without them a contrast finding is unactionable: the
     * same document passes in hearth-dark and can fail in hearth-night, and a
     * dump that does not say which one it is describes neither. @req UI-11 */
    const lumilang_theme_cfg_t *th = lumilang_theme_cfg();
    int w = (int) lv_display_get_horizontal_resolution(NULL);
    int h = (int) lv_display_get_vertical_resolution(NULL);
    printf("@@PANEL {\"w\":%d,\"h\":%d,\"dpi\":%d,\"shape\":\"%s\","
           "\"classes\":\"%s\",\"safe\":%d,\"nav\":\"%s\",\"bar\":%d,"
           "\"theme\":\"%s\",\"mode\":\"%s\",\"display\":\"%s\","
           "\"seed\":\"#%06x\",\"swipe\":{",
           w, h, lumilang_dpi(), lumilang_shape(), r ? r->classes : "",
           lumilang_safe_inset(), lumilang_nav(), lumilang_bar_inset(),
           lumilang_theme_id(), lumilang_theme_mode_name(th->effective),
           lumilang_theme_display_name(th->display), (unsigned) th->seed);
    /* The edge swipes the document claimed from back and home. @req UI-53 */
    static const char *const dirs[] = { "left", "right", "up" };
    const char *sep = "";
    for (size_t d = 0; d < sizeof(dirs) / sizeof(dirs[0]); d++) {
        char esc[104];
        if (lumilang_swipe_verb(dirs[d])) {
            lumilang_json_escape(esc, sizeof(esc), lumilang_swipe_verb(dirs[d]));
            printf("%s\"%s\":\"%s\"", sep, dirs[d], esc);
            sep = ",";
        }
    }
    printf("}}\n");
}

/* A template block's head: `of` names the container; `item` is always 0, a fixed and stated choice rather than whichever
 * item happened to be realised. @req UI-15 */
static void dump_template_head(const char *of)
{
    char esc_of[64];
    lumilang_json_escape(esc_of, sizeof esc_of, of);
    printf("@@TEMPLATE {\"of\":\"%s\",\"item\":0}\n", esc_of);
}

/* A list record's template block: its head (no row), then a `@@TW` line a row, the item's root at 0. */
static void dump_template_row(const char *of, const lumilang_dump_record_t *row)
{
    if (!row) {
        dump_template_head(of);
        return;
    }
    printf("@@TW {");
    dump_row_body(row, ROW_TEMPLATE, stdout);
    printf(",\"depth\":%d}\n", row->depth - 1);
}

void lumilang_dump_tree(void)
{
    lumilang_dump_panel();
    printf("@@TREE_BEGIN\n");
    s_dump_list_count = 0;
    dump_plane(false, "screen");
    /* The other plane. Empty on a panel with no sheet up, and empty in the
     * host harness, which has no top layer of its own - so a consumer that
     * knows nothing about layers reads exactly what it read before. */
    dump_plane(true, "top");
    s_layer = "screen";

    /* One `@@TEMPLATE`/`@@TW` block per virtualised container the walk just
     * found, after every `@@W` line and still inside `@@TREE_BEGIN`/`_END` -
     * lumilang/TREEDUMP.md's console-stream example. */
    for (int list = 0; list < s_dump_list_count; list++) {
        lumilang_dump_plane(s_dump_lists[list].top, &s_plane);
        lumilang_dump_template(s_dump_lists[list].record, dump_template_row);
    }

    printf("@@TREE_END\n");
    fflush(stdout);
}

_Static_assert((lv_value_precise_t) 0.5 == 0 && sizeof(lv_point_precise_t) == 2 * sizeof(int32_t),
               "an outline is read as int32 x, y pairs");

bool lumilang_dump_lands(const lumilang_dump_record_t *row, int x, int y, int pad)
{
    int across = x - row->area.x1, down = y - row->area.y1;
    if (row->hit) return hit_test(row->hit, lv_area_get_width(&row->area), lv_area_get_height(&row->area), across, down);
    return !row->outline || (row->outline_count >= 3 &&
           hit_outline((const int32_t *) row->outline, row->outline_count,
                       (hit_pt_t) { 2 * across + 1, 2 * down + 1 }, 2 * pad));
}

#endif   /* LUMILANG_TREE_DUMP */
