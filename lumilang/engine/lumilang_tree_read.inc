/* POC, not for merge. The record path, reading a node: what a state change may move on a record, its text, paint,
 * bound slider value, states and hidden flag. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------- reading a node -- */

/* What a state change may move: a record's text, its paint (a picked class), a slider's value, its states. */
/* A record's text read; true where it moved. `was`, where given, takes the size the text it had shows at, measured
 * only when another text replaces it. */
/* @cost O(program + len + nodes x areas x areas) per read; len <= LUMILANG_TEXT_MAX, as tlook_swap_text and tree_text_size */
/* @lv-obj-del FX1 text_create,text_init,text_changed: lv_obj_class_create_obj lv_obj_class_init_obj lv_obj_set_clickable lv_obj_invalidate -> tree_text */
/* @lv-obj-del FX1 text_relayout: lv_obj_is_style_any_width_content lv_obj_is_style_any_height_content lv_obj_mark_layout_as_dirty -> tree_text */
/* @lv-obj-del D2b runs_restyled: lv_obj_refresh_self_size -> tree_text */
/* @lv-obj-del D2b run_set: lv_obj_invalidate_area*2 lv_obj_refresh_self_size -> tree_text */
static bool tree_text(ctx_t *c, tree_node_t *r, lumiv_t node, lv_point_t *was)
{
    lumiv_t txt = P(c, node, LUMIK_TEXT);
    if (!lumiv_ok(txt) && r->kind != TK_LABEL) return false;   /* a label with none is an empty one, a line high */
    char tb[LUMILANG_TEXT_MAX];
    const char *shown = NULL;
    if (lumiv_ok(txt)) {
        bool reads = false;
        shown = node_text(c, r->kind == TK_LABEL ? LUMIVV_LABEL : LUMIVV_BUTTON, txt, tb, sizeof tb, &reads);
        if (reads || state_binding(txt)) { r->flags |= TF_DYN; r->bound |= TREE_READS_TEXT; }
    }
    if (!shown) shown = "";
    if (lumiv_ok(txt) && tlook_swap_text(c, r, txt, shown)) return false;   /* looks: a picked text fades through to it */
    if (record_get_text(r) && !strcmp(record_get_text(r), shown)) return false;
    if (was) *was = tree_text_size(r);
    size_t len = strlen(shown);
    char *now = lumilang_malloc(len + 1);
    if (!now) return false;
    memcpy(now, shown, len + 1);
    free(record_get_text(r));
    record_set_text(r, now);
    return true;
}

/* refresh: a record's paint against what it showed; a held look laid back over a patched base shows what it showed. */
static bool tree_paint_differs(const tree_node_t *r, lv_color_t bg, lv_color_t color, lv_opa_t bg_opa, uint16_t font, int16_t radius)
{
    return !lv_color_eq(bg, record_get_background(r)) || !lv_color_eq(color, record_get_color(r)) || bg_opa != record_get_background_opacity(r) || font != record_get_font(r) || radius != record_get_radius(r);
}

/* A record's `font` where a class or the node states one, a field's body text where none does: all a trial reads of a
 * node's paint, for the width a label reserves. */
/* @cost O(classes) per read; as tree_key */
static void tree_font_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t stated = tree_key(c, node, LUMIK_FONT);
    if (lumiv_ok(stated)) record_set_font(r, lumiv_vocab(stated));
    else if (r->kind == TK_INPUT) record_set_font(r, LUMIVV_BODY);
}

/* A record's `class` folded over the values that read the state, as the object path keeps one per value
 * (record_cond_refs()'s walk and value_class_sig()): picks_of() reading; 0 where no value reads it. */
/* @cost O(refs x (program + keys)) per class list; as picks_of */
static inline uint16_t tree_picks_fold(const ctx_t *context, lumiv_t classes) { return lumiv_ok(classes) ? picks_of(context, classes, 0, 0, true) : 0; }   /* most records name no class: no call */

/* On a record's kept fold: a class states a colour that is a value, so its paint is read at every patch. A fold itself is odd. */
#define TREE_PICKS_LIVE(picks) (LUMILANG_COLOR_VALUES && (picks) && !((picks) & 1u))

/* At the build, a `class` that names a class by a value reading the state: the record keeps the fold. A pick
 * repaint_pick() moves in place, one whose every class states the keys it paints, is marked (TREE_PICK_RESHAPE where it
 * may move a box key, else TREE_PICK_PAINT) and read again where it stands (tree_reread, tree_paint); any other, one
 * that can leave a colour unstated (`unset`) among them, is read again from nothing (tree_pick_reread); either only
 * when a patch finds another fold (tree_patch_classes). The screen stands in for the widget the verdict asks. */
/* @cost O(refs x (program + keys) + cls x keys) per node; as tree_picks_fold and repaint_pick */
static void tree_picks_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t ref = patched(c, node, LUMIK_CLASS);
    uint16_t fold = tree_picks_fold(c, ref);
    record_set_picks(r, CLASS_VALUES_SEEN(node.d) && classes_live_read(c, node) ? picks_live(fold) : fold);   /* the test inline: every record asks it */
    r->bound &= (uint16_t) ~(TREE_PICK_RESHAPE | TREE_PICK_PAINT);
    if (!record_get_picks(r)) return;
    r->flags |= TF_DYN;
    if (!fold) {   /* no pick, only its colours move */
        r->bound |= TREE_PICK_PAINT;
        return;
    }
    int keys = repaint_pick(c, node, ref);
    if (!keys) return;
    r->bound |= keys & REPAINT_RESHAPE ? TREE_PICK_RESHAPE : TREE_PICK_PAINT;
}

/* tree_pick_looks()'s walk over the names a class value can give: false, which ends it, at a class that states a `while`. */
/* @cost O(keys) per name; keys = a styles object's names, as class_by_name */
static bool tree_pick_name_plain(void *user, const char *name, unsigned len)
{
    pick_names_t *names = user;
    return !len || !lumiv_ok(lumiv_get(class_by_name(names->c, names->v, name, len), LUMIK_WHILE));
}

/* Whether a class the record's `class` can name by the state, down every branch, states a `while` (or cannot be told):
 * a look is read at a build alone, so a record whose pick moves between such classes is not read again in place. */
/* @cost O(refs x (program + keys)) per class list; refs = its entries, nested at most LUMILANG_NODE_CLASSES deep, as value_names_each */
static bool tree_pick_looks(ctx_t *c, lumiv_t ref, int depth)
{
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(named, ref)
            if (depth > LUMILANG_NODE_CLASSES || tree_pick_looks(c, named, depth + 1)) return true;
        return false;
    }
    pick_names_t names = { c, ref, 0, 0, false };
    return value_is(ref) && value_string_reads(c, ref) && !value_names_each(c, ref, tree_pick_name_plain, &names);
}

/* @cost O(classes + nodes x tracks) per read; as tree_key and tree_tint_children; bounded: the subtree walk runs only when the colour moved */
static bool tree_paint(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lv_color_t bg = record_get_background(r), color = record_get_color(r);
    lv_opa_t bg_opa = record_get_background_opacity(r);
    uint16_t font = record_get_font(r);
    int16_t radius = record_get_radius(r);
    lumiv_t v;
    bool filled = lumiv_ok(v = tree_key(c, node, LUMIK_BACKGROUND_COLOR));
    if (filled) { record_set_background(r, color_of(c, v)); record_set_background_opacity(r, LV_OPA_COVER); }
    else if (tree_control(r)) tree_ground_set(r);
    if (lumiv_ok(v = tree_key(c, node, LUMIK_COLOR))) { record_set_color(r, color_of(c, v)); r->state |= TST_OWN_COLOR; }
    else if (tree_color_stops(r)) record_set_color(r, s_tree.color);
    else if (r->kind != TK_IMAGE && r->parent != TREE_NONE) record_set_color(r, tree_color_down(&s_tree.n[r->parent]));   /* inherited, as LVGL's text colour is */
    tree_font_read(c, r, node);
    int32_t corner = tree_corner_of(r);
    record_set_radius(r, tree_length(c, node, LUMIK_BORDER_RADIUS, corner));
    record_set_radius(r, tree_image_corner(c, r, node));   /* compose: an image's `radius`, as image_fit() sets it */
    bool keys_moved = tree_paint_keys(c, r, node);   /* paint: a border, a ramp, a fill, `background-opacity` */
    bool moved = !lv_color_eq(bg, record_get_background(r)) || !lv_color_eq(color, record_get_color(r)) || bg_opa != record_get_background_opacity(r) || font != record_get_font(r) || radius != record_get_radius(r);
    if (!lv_color_eq(color, record_get_color(r))) tree_tint_children(r, tree_color_down(r));
    if (record_get_look(r)) tlook_rebase(r, filled);   /* the record's own look is the base a look moves from */
    moved &= tree_paint_differs(r, bg, color, bg_opa, font, radius);   /* refresh: asked again once the look lies over its base */
    return moved | keys_moved;   /* paint: both bools, no branch */
}

/* A bound slider's range, whole numbers only in this POC: min, max and step as integers (a fraction reads as 1). */
static lumiv_t tree_bind(ctx_t *c, lumiv_t node, int32_t *min, int32_t *max, int32_t *step)
{
    lumiv_t bind = P(c, node, LUMIK_BIND);
    lumiv_t lo = lumiv_get(bind, LUMIK_MIN), hi = lumiv_get(bind, LUMIK_MAX), st = lumiv_get(bind, LUMIK_STEP);
    *min = lumiv_ok(lo) ? lumiv_int(lo, 0) : 0;
    *max = lumiv_ok(hi) ? lumiv_int(hi, 100) : 100;
    *step = lumiv_ok(st) && lumiv_int(st, 1) > 0 ? lumiv_int(st, 1) : 1;
    return bind;
}

/* @cost O(names + len) per read; as bound_value_reading */
static bool tree_value(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    int32_t min, max, step;
    lumiv_t bind = tree_bind(c, node, &min, &max, &step);
    if (!lumiv_ok(bind)) return false;
    r->flags |= TF_DYN;
    bound_range_t range = { 0, 0, 0 };   /* whole units: shift 0 */
    int32_t now = bound_value_reading(c, bind, range, min);
    now = tree_clamp(min, now, max);
    int16_t steps = (int16_t) ((now - min + step / 2) / step);
    if (steps == record_get_value(r)) return false;
    record_set_value(r, steps);
    return true;
}

/* `disabled` and `checked`, as truthy; whether either moved. */
/* @cost O(texts + instr + names + hosts + anims + areas x areas + looks x entries x tracks x node_sets) per read; as truthy and tree_toggle_patch */
static bool tree_states(ctx_t *c, tree_node_t *r, lumiv_t node, bool patched)
{
    uint8_t was = r->state;
    lumiv_t dis = P(c, node, LUMIK_DISABLED), chk = P(c, node, LUMIK_CHECKED);
    r->state &= (uint8_t) ~(r->kind == TK_TOGGLE ? TST_DISABLED : TST_DISABLED | TST_CHECKED);   /* controls: a toggle's checked is its value's (tree_toggle_turn()) */
    if (lumiv_ok(dis) && (lumiv_is_true(dis) || truthy(c, dis))) r->state |= TST_DISABLED;
    if (lumiv_ok(chk) && (lumiv_is_true(chk) || truthy(c, chk))) r->state |= TST_CHECKED;
    if (state_binding(dis) || expr_reads(c, dis) || state_binding(chk) || expr_reads(c, chk)) { r->flags |= TF_DYN; r->bound |= TREE_READS_STATES; }
    if (r->kind != TK_TOGGLE) return was != r->state;
    r->bound |= TREE_READS_STATES;   /* controls: a toggle's value is read with its states, at every patch */
    tree_toggle_patch(c, (uint16_t) (r - s_tree.n), node, patched);   /* controls: its value read, the toggle turned by a patch and set by its build */
    return was != r->state;
}

#define TREE_PAGE_SHOWS 4u   /* the pages a walk or a build shows as its last steps; one more shows where it meets it */
static uint16_t s_page_shows[TREE_PAGE_SHOWS];
static uint8_t s_page_show_count;

/* Whether record `at` is a page (page_of) queued to show as a walk's or a build's last steps; false: none, or full. */
/* @cost O(len) per call; as page_of */
static __attribute__((noinline)) bool tree_page_queue(uint16_t at, lumiv_t node)
{
    page_t page;
    if (s_page_show_count >= TREE_PAGE_SHOWS || !page_of(node, &page)) return false;
    s_page_shows[s_page_show_count++] = at;
    return true;
}

/* Whether the build, at `record` that its `hidden` shows, leaves it unbuilt for tree_pages_show(): a page of a
 * screen's tree (page_of), not the root, nor in a repeat instance or a list's row, nor under a trial or a show. */
/* @cost O(len) per call; as tree_page_queue */
static bool tree_page_later(const ctx_t *context, const tree_node_t *record, lumiv_t node)
{
    return !(record->bound & (TREE_READS_HIDDEN | TREE_UNBUILT) || s_tree_trial || s_tree_showing || record == s_tree.n
             || !context->record || context->in_repeat || context->scope.d)
        && tree_page_queue((uint16_t) (record - s_tree.n), node);
}

/* `hidden`, as truthy; whether it moved. A page the build meets shown reads as hidden (tree_page_later). */
/* @cost O(texts + instr + len) per read; as truthy and tree_page_later */
static bool tree_hidden(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t hv = P(c, node, LUMIK_HIDDEN);
    bool was = r->flags & TF_HIDDEN, hidden = lumiv_ok(hv) && (lumiv_is_true(hv) || truthy(c, hv));
    if (state_binding(hv) || expr_reads(c, hv)) {
        if (!hidden && tree_page_later(c, r, node)) {
            hidden = true;
            r->bound |= TREE_UNBUILT;   /* read once, at its show (tree_add_read): no trial */
        }
        r->flags |= TF_DYN;
        r->bound |= TREE_READS_HIDDEN;
    }
    r->flags = (uint8_t) (hidden ? r->flags | TF_HIDDEN : r->flags & ~TF_HIDDEN);
    return was != hidden;
}
