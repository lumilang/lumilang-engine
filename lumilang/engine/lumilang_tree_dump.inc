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

/* kinds: an image drawing its `alt` (tree_draw_alt), whose object holds it as a caption label. */
static bool tree_dump_captioned(const tree_node_t *r) { return r->kind == TK_IMAGE && !r->pic && r->text; }

/* An image's `alt` as tree_draw_alt() draws it, and its caption's box in `*caption`. */
/* @cost O(len) per image; as tree_label_text */
static const char *tree_dump_caption_shown(const tree_node_t *r, lv_area_t *caption)
{
    static char shown[IMAGE_ALT_MAX];
    lv_area_t box, line_box;
    tree_area(r, &box);
    const lv_font_t *font = font_role_v(LUMIVV_CAPTION);
    int32_t line = lv_font_get_line_height(font), top = box.y1 + lv_area_get_height(&box) / 2 - line / 2;
    line_box = (lv_area_t) { box.x1, top, box.x2, top + line - 1 };
    if (caption) *caption = line_box;
    lv_text_attributes_t attributes;
    lv_point_t size = { 0, 0 };
    snprintf(shown, sizeof shown, "%s", tree_label_text(r, font, LV_TEXT_ALIGN_CENTER, &line_box, &attributes, &size));
    return shown;
}

/* A label's text as it is drawn, a cut one with its "...", as the objects' label holds it. */
/* @cost O(len) per label; as tree_label_text */
static const char *tree_dump_shown(const tree_node_t *r)
{
    static char shown[LUMILANG_TEXT_MAX];
    lv_area_t box;
    tree_area(r, &box);
    box = (lv_area_t) { box.x1 + tree_inset(r, 3), box.y1 + tree_inset(r, 0), box.x2 - tree_inset(r, 1), box.y2 - tree_inset(r, 2) };
    lv_text_attributes_t attributes;
    lv_point_t size = { 0, 0 };
    snprintf(shown, sizeof shown, "%s", tree_label_text(r, tree_font(r), tree_text_align(r), &box, &attributes, &size));
    return shown;
}

/* The text a dump gives a record, as it gives an object: its own, a slider's value, else its first label's that shows
 * (the objects build no label hidden at the build), as that label draws it. */
/* @cost O(children) per record; children = the record's own; bounded: a field's shown text, options x chars <= LUMILANG_CHOICES_MAX x LUMILANG_INPUT_CHARS */
static const char *tree_dump_text(ctx_t *c, const tree_node_t *r, lumiv_t node, char *number, size_t room)
{
    (void) c;
    (void) node;
    if (r->text && r->kind == TK_LABEL) return tree_dump_shown(r);   /* layout: as drawn */
    if (tree_dump_captioned(r)) return tree_dump_caption_shown(r, NULL);
    if (r->kind == TK_INPUT) return tree_field_shown((uint16_t) (r - s_tree.n));   /* controls: what a field shows */
    if (r->text) return r->text;
    const tree_reading_t *reading = r->kind == TK_SLIDER ? tree_reading_of((uint16_t) (r - s_tree.n)) : NULL;
    if (reading) {   /* the whole number lumilang_node_value() gives an object's slider */
        snprintf(number, room, "%d", (int) bound_whole(reading->value, reading->shift));
        return number;
    }
    const tree_node_t *caption = NULL;
    for (uint16_t child = r->first; child != TREE_NONE && !caption; child = s_tree.n[child].next)
        if (s_tree.n[child].kind == TK_LABEL && tree_shown(&s_tree.n[child])) caption = &s_tree.n[child];
    return caption && caption->text ? tree_dump_shown(caption) : "";
}

/* Whether a dump shows record `at`: the objects build nothing for a node hidden as the build comes to it, nor under one
 * (TREE_UNBUILT: no record under it); a subtree its own `hidden` hid again stays built and is listed hidden (SPEC.md,
 * #1769; TREEDUMP.md), unless a flow started in it (TREE_RUNS: torn down) or it is a list's slot past its window. */
/* @cost O(depth) per record; depth <= LUMILANG_MAX_DEPTH; bounded: tree_virt_parked's slots, a list's rows, are asked of a hidden record only */
static bool tree_dumped(int at)
{
    for (uint16_t up = (uint16_t) at; up != TREE_NONE; up = s_tree.n[up].parent) {
        const tree_node_t *r = &s_tree.n[up];
        if (!tree_built(r) || (!tree_shown(r) && ((r->bound & TREE_RUNS) || tree_virt_parked(up)))) return false;
    }
    return true;
}

/* The record a dump goes on to after `at`: none past the last under the document's root. A layer's records are no rows
 * of the screen: the dump's flat list is the screen's, on either build; the console's top plane has them. */
/* @cost O(depth) per step; as tree_after */
static uint16_t tree_dump_after(uint16_t at)
{
    at = tree_after(at);
    return at != TREE_NONE && tree_scrim(&s_tree.n[at]) ? TREE_NONE : at;
}

/* The rows a dump gives record `at`: one, and for a button with a text the label the objects' button holds. */
/* @cost O(depth) per record; as tree_dumped */
static int tree_dump_own(int at)
{
    const tree_node_t *r = &s_tree.n[at];
    return !tree_dumped(at) ? 0 : (tree_captioned(r->kind) && r->text) || tree_dump_captioned(r) ? 2 : 1;
}

/* The dump rows of the records before record `end` on the screen or (`top`) the top plane, in the order the tree is
 * drawn (tree_dump_record): the row a dump gives `end` itself, a scrim's its layer's hold. */
/* @cost O(nodes x depth) per call; as tree_dumped over the records */
static int tree_dump_rows(int end, bool top)
{
    int rows = 0;
    for (uint16_t at = top ? s_tree.n[0].next : 0; at != TREE_NONE && at != end; at = top ? tree_after(at) : tree_dump_after(at))
        rows += tree_dump_own(at) + (top && tree_scrim(&s_tree.n[at]));
    return rows;
}

/* The parts of a record a dump row stands for: the record itself, its text's label, its layer's hold. */
enum { TREE_ROW_OWN, TREE_ROW_LABEL, TREE_ROW_HOLD };

/* The record of dump row `index`, the records in the order the tree is drawn, -1 past the last, and which of its parts
 * the row is. On the screen (`top` false) the document's root and what it holds; on the top plane the layers that are
 * up, where the objects hold each (SPEC.md section 11: the dump names `<id>`, `<id>.scrim` and `<id>.sheet`): a
 * scrim's first row is its layer's hold, which holds the scrim and the sheet side by side. */
/* @cost O(nodes x depth) per row; as tree_dumped over the records */
static int tree_dump_record(int index, bool top, int *part)
{
    int rows = 0;
    for (uint16_t at = top ? s_tree.n[0].next : 0; at != TREE_NONE; at = top ? tree_after(at) : tree_dump_after(at)) {
        bool scrim = top && tree_scrim(&s_tree.n[at]);
        int own = tree_dump_own(at) + scrim;
        if (index < rows + own) {
            *part = index == rows ? (scrim ? TREE_ROW_HOLD : TREE_ROW_OWN) : (scrim ? TREE_ROW_OWN : TREE_ROW_LABEL);
            return at;
        }
        rows += own;
    }
    return -1;
}

/* What a press does with the record, as the dump tells it of an object: a drag's node (clickable, a gesture strip's
 * exclusion), clickable for a press, a drag or a scroller (LVGL leaves a scroller's flag), and a press target's pad as
 * lumilang_node_grab_area() gives it. */
static void tree_dump_press(const tree_node_t *r, lumilang_dump_record_t *row, lumiv_t node)
{
    row->drag = (r->press_kind & TIN_DRAG) != 0;
    row->clickable = tree_takes_press(r) || row->drag || (r->flags & (TF_SCROLL_X | TF_SCROLL_Y));
    ctx_t c = tree_ctx();   /* values: a tap or a hold the document gave that names no verb and writes no `set` takes no press, as apply_actions() leaves it */
    lumiv_t on = P(&c, node, LUMIK_ON), tap = lumiv_get(on, LUMIK_TAP), hold = lumiv_get(on, LUMIK_HOLD);
    if ((lumiv_ok(tap) || lumiv_ok(hold)) && !row->tap && !row->hold && !lumiv_is_obj(action_set(tap)) && !lumiv_is_obj(action_set(hold)))
        row->clickable = row->drag || r->kind == TK_SLIDER || (r->flags & (TF_SCROLL_X | TF_SCROLL_Y));
    row->grab_pad = (r->flags & (TF_TAP | TF_HOLD)) || row->drag ? tree_grab_pad(r, zone_floor()) : -1;
}

/* The text colour an object of this record carries, where the record keeps what it inherits: a box, row, col, spacer and
 * shapes group object has its own (box_look_made(): the theme's text), a checked button's is the theme's white (its style
 * for the state beats a class's plain `color`), the rest pass what is above. A colour a look moved is left as it is. */
/* @cost O(depth) per record; depth <= LUMILANG_MAX_DEPTH */
static lv_color_t tree_dump_color(const tree_node_t *r, bool self)
{
    if (r->parent == TREE_NONE) return r->color;
    const tree_node_t *up = &s_tree.n[r->parent];
    if (!lv_color_eq(r->color, up->color)) return r->color;   /* a look moved it, or the node's own differs */
    if (self && r->kind == TK_BUTTON && (r->state & TST_CHECKED)) return lv_color_white();   /* its label keeps the colour above it */
    if (r->state & TST_OWN_COLOR) return r->color;
    if (r->kind <= TK_SPACER || r->kind == TK_SHAPES) return token_by_id(LUMIVV_FG);
    return tree_dump_color(up, false);
}

/* kinds: a placeholder's row, as the dump tells its object, LVGL's default: no id and no verb, clickable, the theme
 * card's text colour, scrolling both ways by what its card leaves short of its size, with scrollbars. */
static void tree_dump_placeholder(const tree_node_t *r, lumilang_dump_record_t *row, char *name)
{
    int32_t over = tree_placeholder_over(r);
    *name = '\0';
    row->tap = row->hold = NULL;
    row->clickable = true;
    row->grab_pad = -1;
    row->color = s_box.theme_text;
    if (over <= 0) return;
    row->scroll = "xy";
    row->scrollbar = true;
    row->scroll_max = over;
}

/* A node's `note` for its dump row, read off the node as apply_note() reads it; NULL for none or an empty one. */
/* @cost O(1) per row; bounded: a scoped name, as apply_note */
static const char *tree_dump_note(ctx_t *c, lumiv_t node)
{
    lumiv_t note = lumiv_get(node, LUMIK_NOTE);
    unsigned length = 0;
    if (lumiv_is_str(note)) lumiv_span(note, &length);
    return length ? name_of(c, note) : NULL;
}

/* Record `at`'s own fields of its dump row; not inlined: wasmmeter.py maps a record's @@W line by its calls. */
/* @cost O(nodes x depth + classes + children) per row; as tree_dump_rows, the id's read and tree_dump_text */
static __attribute__((noinline)) void tree_dump_fields(int at, lumilang_dump_record_t *row)
{
    static char name[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN], number[12], tap[LUMILANG_TEXT_MAX], hold[LUMILANG_TEXT_MAX], change[LUMILANG_TEXT_MAX];
    const tree_node_t *r = &s_tree.n[at];
    ctx_t c = tree_ctx();
    lumiv_t node = lumiv_at_scope(s_doc_owned, r->node, r->scope);
    repeat_scope_t frame = tree_frame_enter(&c, (uint16_t) at);   /* shapes: a repeated record's instance, its id_N */
    tree_node_id(&c, r, name, sizeof name);   /* values: the id a report carries, and the verbs a tap and a hold report */
    memset(row, 0, sizeof *row);
    row->record = at;
    row->tap = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_TAP), tap, sizeof tap);   /* a bound verb reads in the instance's scope */
    row->hold = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_HOLD), hold, sizeof hold);
    row->change = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_CHANGE), change, sizeof change);
    repeat_scope_swap(&c, &frame);
    tree_area(r, &row->area);
    row->type = TREE_KIND[r->kind].dumped;
    row->id = name;
    row->text = tree_dump_text(&c, r, node, number, sizeof number);
    static const char *const AXES[] = { "", "x", "y", "xy" };   /* by TF_SCROLL_X | TF_SCROLL_Y */
    row->down_still = (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) == (TF_SCROLL_X | TF_SCROLL_Y);
    row->scroll = AXES[r->flags & (TF_SCROLL_X | TF_SCROLL_Y)];
    row->snap = (r->press_kind & TIN_SNAP) ? row->scroll : "";   /* a snapping scroller snaps along its one axis, as layout sets the object's */
    if (*row->scroll) {   /* input: where it is, how far it goes and whether a sweep still moves it */
        int32_t before, after;
        tree_scroll_room(r, &before, &after);
        row->scrollbar = true;
        row->scroll_at = r->scroll;
        row->scroll_max = r->scroll + LV_MAX(after, 0);
        row->scrolling = lv_anim_get((void *) r, tree_sweep_step) != NULL;
    }
    row->font = tree_font(r);
    row->color = r->kind != TK_IMAGE ? tree_dump_color(r, true) : r->parent == TREE_NONE ? s_tree.color : tree_dump_color(&s_tree.n[r->parent], false);   /* an image's is the text colour around it, its tint apart */
    row->parent = r->parent == TREE_NONE ? -1 : tree_dump_rows(r->parent, false);
    row->hidden = !tree_shown(r);
    tree_dump_press(r, row, node);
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
    row->note = tree_dump_note(&c, node);
    const tree_virt_t *v = tree_virt_of((uint16_t) at);   /* a list realised as it scrolls: its window, and the item each of its rows stands for */
    row->virt = v ? &v->pub : NULL;
    row->item = tree_virt_item((uint16_t) at);
    if (r->press_kind & TREE_PLACEHOLDER) tree_dump_placeholder(r, row, name);
}

/* paint: the ground `ground` gives the row of `r`, as the dump's ground_at() reads an object's: a fill's two end stops
 * (lumilang_node_fill_ends), else its colour at the two ends of `r` along an LVGL ramp (lumilang_dump_ground_stops). False:
 * `ground` does not hide what is under it. */
static bool tree_dump_grounds(const tree_node_t *ground, const tree_node_t *record, lumilang_dump_record_t *row)
{
    if (!tree_fill_ends(ground, &row->ground, &row->ground_far)) return false;
    const tree_paint_t *keys = tree_paint_of(ground);
#if LUMILANG_FILL
    if (keys && keys->fill) {   /* a fill's ends are its own stops, as lumilang_node_fill_ends() gives them; the record's `bg` is the colour under it */
        row->ground = keys->fill->stop[0];
        row->ground_far = keys->fill->recipe.stops > 1 ? keys->fill->stop[2] : keys->fill->stop[0];
        return true;
    }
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
static void tree_dump_ground(const tree_node_t *r, lumilang_dump_record_t *row)
{
    row->depth = 1;
    for (uint16_t up = r->parent; up != TREE_NONE; up = s_tree.n[up].parent) {
        row->depth++;
        if (!row->grounded && tree_dump_grounds(&s_tree.n[up], r, row)) row->grounded = true;   /* paint: a fill's or a ramp's two ends */
    }
    if (r->kind == TK_BAR || r->kind == TK_SLIDER || r->kind == TK_TOGGLE) {   /* kinds: a bar's, a slider's or a toggle's ground is its track's base */
        row->grounded = true;
        row->ground = row->ground_far = r->bg_opa > LV_OPA_MIN ? r->bg : token_by_id(LUMIVV_SURFACE_3);
    } else if (tree_dump_grounds(r, r, row)) {   /* a record that paints is its own ground, as an object is */
        row->grounded = true;
    }
}

/* A button's row turned into the row of its text: the label the objects' button holds, where tree_draw_text() centres it. */
/* @cost O(nodes x depth) per row; as tree_dump_rows */
static void tree_dump_label(const tree_node_t *r, int at, lumilang_dump_record_t *row)
{
    ctx_t c = tree_ctx();   /* values: a text that is no string leaves the objects' caption hidden (build_text()) */
    lumiv_t txt = P(&c, lumiv_at_scope(s_doc_owned, r->node, r->scope), LUMIK_TEXT);
    char buffer[LUMILANG_TEXT_MAX];
    bool reads = false;
    repeat_scope_t frame = tree_frame_enter(&c, (uint16_t) at);
    row->hidden = lumiv_ok(txt) && !node_text(&c, LUMIVV_BUTTON, lumiv_is_obj(txt) ? bound(&c, txt) : txt, txt, buffer, sizeof buffer, &reads);
    repeat_scope_swap(&c, &frame);
    lv_point_t size = tree_text_size(r);
    row->area.x1 = r->x + r->w / 2 - size.x / 2;
    row->area.y1 = r->y + r->h / 2 - size.y / 2;
    row->area.x2 = row->area.x1 + size.x - 1;
    row->area.y2 = row->area.y1 + size.y - 1;
    row->type = "label";
    row->id = "";
    row->note = NULL;   /* the note is the button's, as its object carries it */
    row->color = tree_dump_color(r, false);   /* the caption keeps the button's colour, not the theme's for its checked state */
    row->scroll = "xy";   /* the objects' caption keeps LVGL's base scroll flags, resting */
    row->scrollbar = true;
    row->scroll_at = row->scroll_max = 0;
    row->scrolling = false;
    row->parent = tree_dump_rows(at, false);
    row->depth++;
    row->clickable = row->checked = row->pressed = row->focused = row->edited = row->dragging = false;
    row->ring = 0;
    row->enabled = true;
    row->tap = row->hold = row->change = NULL;   /* values: the verbs are the button's */
    row->grab_pad = -1;
    row->cols = row->span = 0;   /* layout: no grid child */
    if (!tree_dump_captioned(r)) return;
    row->text = tree_dump_caption_shown(r, &row->area);   /* kinds: image_placeholder()'s caption, one line, no scroll */
    row->font = font_role_v(LUMIVV_CAPTION);
    row->color = token_by_id(LUMIVV_MUTED);
    row->scroll = "";
    row->scrollbar = false;
}

/* layers: a scrim's two rows as the objects give them, the hold's (`hold`: the panel less the bar, named by the layer's
 * whole id, taking no press) and its own, beside the sheet under the hold; both unstyled objects (LVGL's default text
 * colour, no font); the scrim reports its layer's `on.dismiss` with the note layer_dismiss() gives it. */
/* @cost O(keys + bytes) per row; as tree_scrim_verb */
static void tree_dump_scrim(const tree_node_t *r, bool hold, lumilang_dump_record_t *row)
{
    static char verb[LUMILANG_TEXT_MAX], name[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    row->color = lv_style_prop_get_default(LV_STYLE_TEXT_COLOR).color;
    row->font = NULL;
    row->depth = hold ? 1 : 2;
    ctx_t c = tree_ctx();
    scope_read_in(&c, r->scope);
    lumiv_t layer = lumiv_at_scope(s_doc_owned, r->node, r->scope);
    if (hold) {
        const char *given = node_id_of(&c, layer);
        strlcpy(name, given ? given : "", sizeof name);
        row->id = name;
        row->clickable = row->grounded = false;
        row->tap = row->note = NULL;
        return;
    }
    bool asked;
    const char *tap = tree_scrim_verb(&c, layer, &asked);
    if (tap) strlcpy(verb, tap, sizeof verb);
    row->tap = tap ? verb : NULL;
    lumiv_t dismiss = lumiv_get(layer, LUMIK_DISMISS);
    row->note = tap ? "layer scrim: modal, tap outside emits the dismiss verb"
              : lumiv_is_str(dismiss) && lumiv_vocab(dismiss) == LUMIVV_BUTTON ? "layer scrim: modal, dismiss by a button in the sheet"
                                                                      : "layer scrim: modal, dismiss none";
}

/* layers: a row of the top plane: its parent row there (-1 for a hold). Nothing under the plane paints: where no record
 * above paints, a scrim, a sheet and a button are their own ground, as the dump's ground_of() starts from an object's
 * own colour (the sheet's is style_ground()'s). */
/* @cost O(nodes x depth + keys + bytes) per row; as tree_dump_rows and tree_dump_scrim */
static void tree_dump_layer(int at, int part, lumilang_dump_record_t *row)
{
    const tree_node_t *r = &s_tree.n[at];
    row->parent = part == TREE_ROW_HOLD ? -1 : tree_dump_rows(part != TREE_ROW_OWN || tree_scrim(r) ? at : r->parent, true);
    if (part != TREE_ROW_LABEL && !row->grounded && (tree_scrim(r) || tree_sheet(r) || r->kind == TK_BUTTON)) {
        row->grounded = true;
        row->ground = row->ground_far = tree_sheet(r) ? token_by_id(LUMIVV_BG) : r->bg;
    }
    if (tree_scrim(r)) tree_dump_scrim(r, part == TREE_ROW_HOLD, row);
}

/* layout: what tools/lumilangdump judges a row by, as it reads an object's (a scaled look's layer: tree_draw_layered()). */
/* @cost O(depth) per row; depth <= LUMILANG_MAX_DEPTH */
static void tree_dump_layout(const tree_node_t *r, int at, int part, bool top, lumilang_dump_record_t *row)
{
    uint16_t up = part == TREE_ROW_HOLD ? TREE_NONE : part == TREE_ROW_LABEL || (top && tree_scrim(r)) ? (uint16_t) at : r->parent;
    if (up != TREE_NONE) {
        tree_area(&s_tree.n[up], &row->parent_box);
        row->parent_scrolls = (s_tree.n[up].flags & (TF_SCROLL_X | TF_SCROLL_Y)) != 0;
    }
    for (uint16_t above = up; above != TREE_NONE && !row->scrolled; above = s_tree.n[above].parent)
        row->scrolled = (s_tree.n[above].flags & (TF_SCROLL_X | TF_SCROLL_Y)) != 0;
    if (part != TREE_ROW_OWN) return;
    row->starved = (r->flags & TF_GROW) && (r->w <= 0 || r->h <= 0);   /* a weight its parent's flow takes, as flex_grow is */
    const tlook_t *look = r->look ? s_tree.look[r->look - 1] : NULL;
    row->transformed = look && !look->turns && tlook_scale_drawn(look) != LV_SCALE_NONE;
}

/* controls: the keyboard's holder (`part` 0) and sheet as keyboard_show()'s objects give them, after `rows` top rows. */
static bool tree_dump_keyboard(int part, int rows, lumilang_dump_record_t *row)
{
    if (part < 0 || part > 1 || !lumilang_keyboard_open()) return false;
    memset(row, 0, sizeof *row);
    row->type = "obj";
    row->id = part ? "sys_kb.sheet" : "sys_kb";
    row->text = row->scroll = "";
    row->color = lv_style_prop_get_default(LV_STYLE_TEXT_COLOR).color;
    row->clickable = row->enabled = true;
    row->parent = part ? rows : -1;
    row->depth = 1 + part;
    row->grab_pad = row->item = row->record = -1;
    row->area = (lv_area_t) { 0, 0, lv_display_get_horizontal_resolution(NULL) - 1, lv_display_get_vertical_resolution(NULL) - 1 };
    if (!part) return true;
    row->parent_box = row->area;
    keyboard_sheet_box(&row->area);
    row->grounded = row->keys = true;
    row->ground = row->ground_far = token_by_id(LUMIVV_BG);
    return true;
}

/* lumilang_dump.c's question per object: its `index`th record as a dump row. A whole document's root record is the first
 * row under its object; the layers that are up are rows under the top layer's object, as the objects build them there,
 * and after them the keyboard's. */
/* @cost O(trees + nodes x depth + classes) per row; as tree_dump_record and tree_dump_fields */
static bool tree_dump_row(lv_obj_t *object, int index, lumilang_dump_record_t *row)
{
    bool top = object == lv_layer_top();
    tree_t *tree = tree_drawing(top ? lv_screen_active() : object);
    if (!tree || index < 0) return false;
    tree_t *was = tree_enter(tree);
    int part = TREE_ROW_OWN;
    int at = tree_dump_record(index, top, &part);
    bool keyboard = false;
    if (at >= 0) {
        tree_dump_fields(at, row);
        tree_dump_ground(&s_tree.n[at], row);
        if (part == TREE_ROW_LABEL) {
            tree_dump_label(&s_tree.n[at], at, row);
            row->virt = NULL;   /* a row's item is its root's, as the objects mark it */
            row->item = -1;
        }
        if (top) tree_dump_layer(at, part, row);
        tree_dump_layout(&s_tree.n[at], at, part, top, row);
    } else if (top) {
        int rows = tree_dump_rows(-1, true);
        keyboard = tree_dump_keyboard(index - rows, rows, row);
    }
    tree_leave(was);
    return at >= 0 || keyboard;
}

/* The record the document calls `id`, shown, in any tree alive: its index, that tree in *holder; -1 none. */
/* @cost O(trees x nodes x (depth + len)) per lookup; as tree_shown_up and the id's text over the records */
static int tree_find_record(const char *id, size_t length, tree_t **holder)
{
    int found = -1;
    for (tree_t *tree = s_tree_list; tree && found < 0; tree = tree->next) {
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        ctx_t c = tree_ctx();
        for (uint16_t at = 0; at != TREE_NONE && found < 0; at = tree_dump_after(at)) {   /* the first of that name as the tree is drawn; layers: no record of a layer, as no row of the dump names one */
            char composed[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
            repeat_scope_t frame = tree_frame_enter(&c, at);   /* shapes: a repeated record's instance, its id_N, as the dump names it */
            const char *given = tree_shown_up(at) ? tree_node_id(&c, &s_tree.n[at], composed, sizeof composed) : NULL;
            repeat_scope_swap(&c, &frame);
            if (!given || strlen(given) != length || memcmp(given, id, length)) continue;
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
