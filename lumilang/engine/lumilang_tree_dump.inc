/* POC, not for merge. The record path, dump: the records an object draws handed to lumilang_dump.c a row at a time, which
 * writes each as it writes an object's row. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------------------------------------------------- dump -- */

/* The tree that draws in place of `object`'s children, when its entry points may run. */
/* @cost O(trees) per object; trees = the trees alive */
static tree_t *tree_drawing(const lv_obj_t *object)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree->root == object && tree_live(tree)) return tree;
    return NULL;
}

/* The text a dump gives a record, as it gives an object: its own, a slider's value, else its first label's. */
/* @cost O(children) per record; children = the record's own */
static const char *tree_dump_text(ctx_t *c, const tree_node_t *r, lumiv_t node, char *number, size_t room)
{
    if (r->text && r->kind == TK_LABEL) {   /* layout: as drawn, a cut label with its "...", as the objects' label holds it */
        static char shown[LUMILANG_TEXT_MAX];
        lv_area_t box;
        tree_area(r, &box);
        box = (lv_area_t) { box.x1 + tree_inset(r, 3), box.y1 + tree_inset(r, 0), box.x2 - tree_inset(r, 1), box.y2 - tree_inset(r, 2) };
        lv_text_attributes_t attributes;
        lv_point_t size = { 0, 0 };
        snprintf(shown, sizeof shown, "%s", tree_label_text(r, tree_font(r), tree_text_align(r), &box, &attributes, &size));
        return shown;
    }
    if (r->text) return r->text;
    const tree_reading_t *reading = r->kind == TK_SLIDER ? tree_reading_of((uint16_t) (r - s_tree.n)) : NULL;
    if (reading) {   /* the whole number lumilang_node_value() gives an object's slider */
        snprintf(number, room, "%d", (int) bound_whole(reading->value, reading->shift));
        return number;
    }
    for (uint16_t child = r->first; child != TREE_NONE; child = s_tree.n[child].next)
        if (s_tree.n[child].kind == TK_LABEL) return s_tree.n[child].text ? s_tree.n[child].text : "";
    return "";
}

/* Whether a dump shows record `at`: the objects build nothing for a node that is hidden, nor under one. */
/* @cost O(depth) per record; depth <= LUMILANG_MAX_DEPTH */
static bool tree_dumped(int at)
{
    for (uint16_t up = (uint16_t) at; up != TREE_NONE; up = s_tree.n[up].parent)
        if (!tree_shown(&s_tree.n[up])) return false;
    return true;
}

/* The rows a dump gives record `at`: one, and for a button with a text the label the objects' button holds. */
/* @cost O(depth) per record; as tree_dumped */
static int tree_dump_own(int at) { return !tree_dumped(at) ? 0 : s_tree.n[at].kind == TK_BUTTON && s_tree.n[at].text ? 2 : 1; }

/* The dump rows of the records from `from` up to `end`. */
/* @cost O(nodes x depth) per call; as tree_dumped over the records */
static int tree_dump_rows(int from, int end)
{
    int rows = 0;
    for (int at = from; at < end; at++) rows += tree_dump_own(at);
    return rows;
}

/* The record of dump row `index` counted from record `from`, -1 past the last; `label`: the row is its text's label. */
/* @cost O(nodes x depth) per row; as tree_dumped over the records */
static int tree_dump_record(int from, int index, bool *label)
{
    for (int at = from, rows = 0; at < s_tree.count; rows += tree_dump_own(at), at++)
        if (index < rows + tree_dump_own(at)) {
            *label = index > rows;
            return at;
        }
    return -1;
}

/* What a press does with the record, as the dump tells it of an object: a drag's node (clickable, a gesture strip's
 * exclusion), clickable for a press, a drag or a scroller (LVGL leaves a scroller's flag), and a press target's pad as
 * lumilang_node_grab_area() gives it. */
static void tree_dump_press(const tree_node_t *r, lumilang_dump_record_t *row)
{
    row->drag = (r->press_kind & TIN_DRAG) != 0;
    row->clickable = tree_takes_press(r) || row->drag || (r->flags & (TF_SCROLL_X | TF_SCROLL_Y));
    row->grab_pad = (r->flags & (TF_TAP | TF_HOLD)) || row->drag ? tree_grab_pad(r, zone_floor()) : -1;
}

/* Record `at`'s own fields of its dump row: its kind, name, text, paint and states. */
/* @cost O(nodes x depth + classes + children) per row; as tree_dump_rows, the id's read and tree_dump_text */
static void tree_dump_fields(int at, int skipped, lumilang_dump_record_t *row)
{
    static char name[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN], number[12], tap[LUMILANG_TEXT_MAX], hold[LUMILANG_TEXT_MAX];
    const tree_node_t *r = &s_tree.n[at];
    ctx_t c = tree_ctx();
    lumiv_t node = lumiv_at_scope(s_doc_owned, r->node, r->scope);
    repeat_scope_t frame = tree_frame_enter(&c, (uint16_t) at);   /* shapes: a repeated record's instance, its id_N */
    tree_node_id(&c, r, name, sizeof name);   /* values: the id a report carries, and the verbs a tap and a hold report */
    repeat_scope_swap(&c, &frame);
    memset(row, 0, sizeof *row);
    row->tap = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_TAP), tap, sizeof tap);
    row->hold = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_HOLD), hold, sizeof hold);
    tree_area(r, &row->area);
    row->type = TREE_KIND[r->kind].dumped;
    row->id = name;
    row->text = tree_dump_text(&c, r, node, number, sizeof number);
    row->scroll = (r->flags & TF_SCROLL_X) ? "x" : (r->flags & TF_SCROLL_Y) ? "y" : "";
    if (*row->scroll) {   /* input: where it is, how far it goes and whether a sweep still moves it */
        int32_t before, after;
        tree_scroll_room(r, &before, &after);
        row->scrollbar = true;
        row->scroll_at = r->scroll;
        row->scroll_max = r->scroll + LV_MAX(after, 0);
        row->scrolling = lv_anim_get((void *) r, tree_sweep_step) != NULL;
    }
    row->font = tree_font(r);
    row->color = r->kind != TK_IMAGE ? r->color : r->parent == TREE_NONE ? s_tree.color : s_tree.n[r->parent].color;   /* an image's is the text colour around it, its tint apart */
    row->parent = r->parent == TREE_NONE || (skipped && r->parent == 0) ? -1 : tree_dump_rows(skipped, r->parent);
    row->hidden = !tree_shown(r);
    tree_dump_press(r, row);
    const tree_lay_t *lay = tree_lay(r);   /* layout: a grid's columns, a grid child's span */
    row->cols = lay ? lay->columns : 0;
    row->span = lay && r->parent != TREE_NONE && tree_grid(&s_tree.n[r->parent]) ? lay->cell & 15 : 0;
    row->enabled = !(r->state & TST_DISABLED);
    row->checked = (r->state & TST_CHECKED) != 0;
    row->pressed = (r->state & TST_PRESSED) != 0;
    row->focused = (r->state & TST_FOCUSED) != 0;   /* focus: the states the keys set, and the ring an object's row shows */
    row->edited = (r->state & TST_EDITED) != 0;
    row->dragging = (r->state & TST_DRAGGING) != 0;
    row->ring = tree_focus_ringed((uint16_t) at) ? ring_width(row->edited) : 0;
}

/* paint: the ground `ground` gives the row of `r`, as the dump's ground_at() reads an object's: a fill's two end stops
 * (lumilang_node_fill_ends), else its colour at the two ends of `r` along an LVGL ramp (lumilang_dump_ground_stops). False:
 * `ground` does not hide what is under it. */
static bool tree_dump_grounds(const tree_node_t *ground, const tree_node_t *record, lumilang_dump_record_t *row)
{
    if (!tree_fill_ends(ground, &row->ground, &row->ground_far)) return false;
    const tree_paint_t *keys = tree_paint_of(ground);
#if LUMILANG_FILL
    if (keys && keys->fill) return true;
#endif
    if (keys && keys->ramp != LV_GRAD_DIR_NONE) {
        lv_area_t ground_box, box;
        tree_area(ground, &ground_box);
        tree_area(record, &box);
        lumilang_dump_ground_stops(&ground_box, (lv_grad_dir_t) keys->ramp, ground->bg, keys->ramp_to, &box, &row->ground, &row->ground_far);
    }
    return true;
}

/* The row's depth under its object and the ground it is drawn on: the nearest record above that paints, or its own. */
/* @cost O(depth) per row; depth <= LUMILANG_MAX_DEPTH */
static void tree_dump_ground(const tree_node_t *r, int skipped, lumilang_dump_record_t *row)
{
    row->depth = 1;
    for (uint16_t up = r->parent; up != TREE_NONE; up = s_tree.n[up].parent) {
        if (up >= skipped) row->depth++;
        if (!row->grounded && up >= skipped && tree_dump_grounds(&s_tree.n[up], r, row)) row->grounded = true;   /* paint: a fill's or a ramp's two ends */
    }
    if (r->kind == TK_BAR || r->kind == TK_SLIDER) {   /* kinds: a bar's or a slider's ground is its track, as tree_draw_reading paints it */
        row->grounded = true;
        row->ground = row->ground_far = r->bg_opa > LV_OPA_MIN ? r->bg : token_by_id(LUMIVV_SURFACE_3);
    } else if (r->kind != TK_LABEL && tree_dump_grounds(r, r, row)) {   /* a record that paints is its own ground, as an object is */
        row->grounded = true;
    }
}

/* A button's row turned into the row of its text: the label the objects' button holds, where tree_draw_text() centres it. */
/* @cost O(nodes x depth) per row; as tree_dump_rows */
static void tree_dump_label(const tree_node_t *r, int at, int skipped, lumilang_dump_record_t *row)
{
    lv_point_t size = tree_text_size(r);
    row->area.x1 = r->x + r->w / 2 - size.x / 2;
    row->area.y1 = r->y + r->h / 2 - size.y / 2;
    row->area.x2 = row->area.x1 + size.x - 1;
    row->area.y2 = row->area.y1 + size.y - 1;
    row->type = "label";
    row->id = "";
    row->scroll = "xy";   /* the objects' caption keeps LVGL's base scroll flags, resting */
    row->scrollbar = true;
    row->scroll_at = row->scroll_max = 0;
    row->scrolling = false;
    row->parent = tree_dump_rows(skipped, at);
    row->depth++;
    row->clickable = row->checked = row->pressed = row->focused = row->edited = row->dragging = false;
    row->ring = 0;
    row->enabled = true;
    row->tap = row->hold = NULL;   /* values: the verbs are the button's */
    row->grab_pad = -1;
}

/* lumilang_dump.c's question per object: its `index`th record as a dump row. A whole document's root record is the first
 * row under its object; an island's is the host's own row, so its rows start at the host's children. */
/* @cost O(trees + nodes x depth + classes) per row; as tree_dump_record and tree_dump_fields */
static bool tree_dump_row(lv_obj_t *object, int index, lumilang_dump_record_t *row)
{
    tree_t *tree = tree_drawing(object);
    if (!tree || index < 0) return false;
    tree_t *was = tree_enter(tree);
    int skipped = s_tree.host ? 1 : 0;
#ifndef LUMILANG_LVGL_MOCK
    if (index == 0 && s_tree.host) {
        tree_island_sync();
        tree_island_tint(s_tree.host, true);
    }
#endif
    bool label = false;
    int at = tree_dump_record(skipped, index, &label);
    if (at >= 0) {
        tree_dump_fields(at, skipped, row);
        tree_dump_ground(&s_tree.n[at], skipped, row);
        if (label) tree_dump_label(&s_tree.n[at], at, skipped, row);
    }
    tree_leave(was);
    return at >= 0;
}

/* The record the document calls `id`, shown, in any tree alive: its index, that tree in *holder; -1 none. */
/* @cost O(trees x nodes x (depth + len)) per lookup; as tree_dumped and the id's text over the records */
static int tree_find_record(const char *id, size_t length, tree_t **holder)
{
    int found = -1;
    for (tree_t *tree = s_tree_list; tree && found < 0; tree = tree->next) {
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
#ifndef LUMILANG_LVGL_MOCK
        if (s_tree.host) tree_island_sync();
#endif
        ctx_t c = tree_ctx();
        for (int at = s_tree.host ? 1 : 0; at < s_tree.count && found < 0; at++) {
            char composed[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
            const char *given = tree_node_id(&c, &s_tree.n[at], composed, sizeof composed);
            if (strlen(given) != length || memcmp(given, id, length) || !tree_dumped(at)) continue;
            found = at;
            *holder = tree;
        }
        tree_leave(was);
    }
    return found;
}

/* A test's finger by name: the box of the record the document calls `id`, in any tree alive; false: no such record. */
/* @cost O(trees x nodes x (depth + len)) per lookup; as tree_find_record */
bool lumilang_tree_find_debug(const char *id, size_t len, lv_area_t *box)
{
    tree_t *tree;
    int at = tree_find_record(id, len, &tree);
    if (at < 0) return false;
    tree_t *was = tree_enter(tree);
    tree_area(&s_tree.n[at], box);
    tree_leave(was);
    return true;
}

/* values: a test's finger held on the record the document calls `id` and let go (--press, --release), as
 * lv_obj_set_state(LV_STATE_PRESSED) holds an object: its pressed state and the looks that read it; false: no such record. */
/* @cost O(trees x nodes x (depth + len) + looks x entries x tracks x entries x sets) per call; as tree_find_record and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
bool lumilang_tree_press_debug(const char *id, size_t len, bool down)
{
    tree_t *tree;
    int at = tree_find_record(id, len, &tree);
    if (at < 0) return false;
    tree_t *was = tree_enter(tree);
    tree_pressed((int16_t) (down ? at : -1));
    tree_leave(was);
    return true;
}

/* The dump asks every object for its records from the first tree built on. */
static void tree_dump_hooked(void) { lumilang_dump_record_fn = tree_dump_row; }
