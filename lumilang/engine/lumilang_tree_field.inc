/* POC, not for merge. The record path, a text field (`input`): drawn by lumilang_input.inc's own pieces, its field block
 * kept beside it as the object keeps one, opened by a tap or a key's act; the keyboard drawn over the tree and pressed
 * before any record while up, as its holder object takes every press; the report at enter. Included by lumilang_tree.inc
 * after the toggle; the keyboard's model, keys and edits stay in lumilang_input.inc.
 * @req UI-106 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* What a field, and a tree going with focus on it, ask of the focus part, which comes after them; lumilang.c fills the
 * table. @req CI-31 */
typedef struct {
    void (*focus)(focus_stop_t stop);   /* focus_move(): off the group's object, onto the record */
    void (*lost)(focus_stop_t stop);    /* focus_record_lost(): the focused record's tree is going */
} tree_field_hooks_t;
static const tree_field_hooks_t s_tree_field;

/* @cost O(hosts) per call; as tree_host_of; bounded: a binary search, log hosts steps */
static input_field_t *tree_field_of(uint16_t record)
{
    return s_tree.n[record].kind == TK_INPUT ? tree_host_of(record) : NULL;
}

/* The id field record `at` reports and carries its typing by, as tree_node_id() spells it; `framed`: read in its
 * `repeat` instance, which a build is in already. */
/* @cost O(bytes + frames) per call; as node_id_of and tree_frame_enter */
static const char *tree_field_id(ctx_t *c, uint16_t at, bool framed, char *out, size_t capacity)
{
    repeat_scope_t frame;
    if (framed) frame = tree_frame_enter(c, at);
    scope_read_in(c, s_tree.n[at].scope);
    const char *given = node_id_of(c, lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope));
    strlcpy(out, given ? given : "", capacity);
    if (framed) repeat_scope_swap(c, &frame);
    return out;
}

/* The edge the object's look gives a field: 1 px of `outline`, wider in the accent while the keys type into it. */
static int32_t tree_field_edge(const tree_node_t *r) { return (r->state & TST_EDITED) ? LV_MAX(2, mm_milli_px(500)) : 1; }

/* What lies inside a field record's padding and edge, as lv_obj_get_content_coords() gives the object's. */
static void tree_field_content(const tree_node_t *r, lv_area_t *content)
{
    int32_t edge = tree_field_edge(r);
    tree_area(r, content);
    content->x1 += r->pad[3] + edge;
    content->y1 += r->pad[0] + edge;
    content->x2 -= r->pad[1] + edge;
    content->y2 -= r->pad[2] + edge;
}

/* Record `at`'s field, kept beside it as build_input() keeps an object's, read by lumilang_input.inc's own readers; the
 * look the object's kind gives a field (the second surface, 1 mm round, 1.5 mm in, the body text in `fg`); it takes a
 * tap and is a keypad stop. A field the keyboard typed into before a rebuild carries the typing over. A trial hosts
 * nothing. False: no room to keep it. */
/* @cost O(options + chars + bytes) per build; as input_read, input_record_carry and tree_field_id; bounded: a refusal is counted as tree_reason, reasons <= TREE_REASONS */
static bool tree_field_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    tree_node_t *r = &s_tree.n[at];
    r->flags |= TF_TAP;
    r->bg = token_by_id(LUMIVV_SURFACE_2);
    r->bg_opa = LV_OPA_COVER;
    r->radius = (int16_t) mm_milli_px(1000);
    for (int side = 0; side < 4; side++) r->pad[side] = (int16_t) mm_milli_px(1500);
    r->font = LUMIVV_BODY;
    r->color = token_by_id(LUMIVV_FG);
    if (state_binding(P(c, node, LUMIK_VALUE))) r->flags |= TF_DYN;
    if (s_tree_trial) return true;
    input_field_t *field = lumilang_calloc(1, sizeof *field);
    if (!field || !tree_host_add(at, TK_INPUT, field)) {
        free(field);
        tree_refused("memory");
        return false;
    }
    input_read(c, node, field);
    field->verb = action_verb(c, NULL, lumiv_get(P(c, node, LUMIK_ON), LUMIK_SUBMIT));
    char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    if (input_record_carry(field, tree_field_id(c, at, false, id, sizeof id))) s_tree.n[at].state |= TST_EDITED;
    return true;
}

/* A state change at field record `at`: its bound value shown again unless typed into since, as input_patch() has it. */
/* @cost O(names + chars + areas x areas) per patch; as input_value and tree_invalidate */
static void tree_field_patch(ctx_t *c, uint16_t at, lumiv_t node)
{
    input_field_t *field = tree_field_of(at);
    lumiv_t value = field && field->kind != LUMIVV_PASSWORD ? P(c, node, LUMIK_VALUE) : lumiv_none();
    if (state_binding(value) && input_value(field, bound(c, value))) tree_invalidate(&s_tree.n[at], 0);
}

/* A field record as its object draws: its fill, the keypad's ring, its edge over the ring, then what it shows inside
 * its padding and edge (input_draw()), the caret while the keys type into it. */
/* @cost O(options x chars + depth x tracks) per draw; as input_draw_at, tlook_fade and tree_draw_ring */
static void tree_draw_field(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t recolor)
{
    const tree_node_t *r = &s_tree.n[at];
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.base.layer = layer;
    paint.radius = r->radius;
    paint.bg_color = tree_recolored(r->bg, recolor);
    paint.bg_opa = tlook_fade(r, r->bg_opa);
    paint.border_color = tree_recolored(token_by_id((r->state & TST_EDITED) ? LUMIVV_ACCENT : LUMIVV_OUTLINE), recolor);
    paint.border_width = tree_field_edge(r);
    paint.border_post = true;   /* the fill first, as lv_draw_rect() sizes it under its edge */
    lv_draw_rect(layer, &paint, box);
    tree_draw_ring(layer, at, box, 0, tree_recolored(token_by_id(LUMIVV_FG), recolor), true);   /* focus: under the edge, as on the object */
    paint.bg_opa = LV_OPA_TRANSP;
    paint.border_post = false;
    lv_draw_rect(layer, &paint, box);
    const input_field_t *field = tree_field_of(at);
    if (!field) return;
    lv_area_t content;
    tree_field_content(r, &content);
    input_draw_at(layer, field, content, tree_font(r), tree_recolored(r->color, recolor), field == s_kb.typing);
}

/* What a dump gives field record `at` as its text: what it shows, a password's bullets (lumilang_input_text()). */
/* @cost O(options x chars) per call; as input_shown */
static const char *tree_field_shown(uint16_t at)
{
    static char shown[LUMILANG_INPUT_BYTES];
    const input_field_t *field = tree_field_of(at);
    bool placeholder;
    return field ? input_shown(field, shown, sizeof shown, &placeholder) : "";
}

/* What enter or a segment reports from field record `at` (input_submitted()). */
/* @cost O(chars + bytes + frames + depth x sheets) per report; as input_report and tree_field_id */
static void tree_field_report(ctx_t *c, uint16_t at, const input_field_t *field)
{
    char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    if (field->verb) input_report(s_tree.root, field, tree_field_id(c, at, true, id, sizeof id));
}

/* A tap or a key's act on field record `at`, as input_tapped() answers its object: a segmented field takes the segment
 * under a finger (the next one for a key) and reports it at once; any other opens the keyboard on it. A finger's tap
 * focuses it, as LVGL focuses a clicked object of the keypad's group, with no ring. */
/* @cost O(options + chars + bytes + frames + looks x entries x tracks x node_sets) per tap; as tree_field_report, keyboard_show_field and focus_move */
static void tree_field_tap(ctx_t *c, uint16_t at)
{
    input_field_t *field = tree_field_of(at);
    if (!field) return;
    lv_indev_t *indev = lv_indev_active();
    bool finger = indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER;
    if (finger && !(s_tree_focus.tree == s_tree_now && s_tree_focus.record == at)) s_tree_field.focus((focus_stop_t) { NULL, s_tree_now, at });
    if (field->kind != LUMIVV_SEGMENTED) {
        char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
        keyboard_show_field(field, tree_field_id(c, at, true, id, sizeof id));
        return;
    }
    int index = (input_chosen(field) + 1) % field->choices->count;
    if (finger) {
        lv_point_t point;
        lv_area_t content;
        lv_indev_get_point(indev, &point);
        tree_field_content(&s_tree.n[at], &content);
        index = clampi((int32_t) ((point.x - content.x1) * field->choices->count / LV_MAX(1, lv_area_get_width(&content))), 0,
                       field->choices->count - 1);   /* input_segment_tapped()'s segment under the finger */
    }
    input_pick(field, index);
    tree_invalidate(&s_tree.n[at], 0);
    tree_field_report(c, at, field);
    field->typed = false;
}

/* --------------------------------------------------------------------------------------- the keyboard's hooks -- */

/* The field record whose block is `field`, in the tree that holds it, entered; -1 none. */
/* @cost O(trees x hosts) per call; as tree_enter_of_host and tree_host_record */
static int tree_field_enter(const input_field_t *field, tree_t **was)
{
    *was = tree_enter_of_host(field);
    const tree_node_t *r = tree_host_record(field);
    return r && r->kind == TK_INPUT ? (int) (r - s_tree.n) : -1;
}

/* @cost O(trees x hosts + looks x entries x tracks x node_sets + areas x areas) per call; as tree_field_enter and tree_state_set */
static void tree_field_edited(const input_field_t *field, bool on)
{
    tree_t *was;
    int at = tree_field_enter(field, &was);
    if (at >= 0) {
        tree_state_set((uint16_t) at, TST_EDITED, on);
        tree_invalidate(&s_tree.n[at], 0);
    }
    tree_leave(was);
}

/* @cost O(trees x hosts + areas x areas) per call; as tree_field_enter and tree_invalidate */
static void tree_field_repaint(const input_field_t *field)
{
    tree_t *was;
    int at = tree_field_enter(field, &was);
    if (at >= 0) tree_invalidate(&s_tree.n[at], 0);
    tree_leave(was);
}

/* @cost O(trees x hosts + chars + bytes + frames) per call; as tree_field_enter and tree_field_report */
static void tree_field_submitted(input_field_t *field)
{
    tree_t *was;
    int at = tree_field_enter(field, &was);
    if (at >= 0) {
        ctx_t c = doc_ctx(s_tree.doc ? s_tree.doc : s_doc_owned, 0);
        tree_field_report(&c, (uint16_t) at, field);
    }
    tree_leave(was);
}

/* ------------------------------------------------------------------------------------- the keyboard over it -- */

static struct { bool on_sheet, long_heard; uint32_t down_ms; } s_tree_keys;   /* the press the keyboard holds */

/* While the keyboard is up it takes every press, as its holder object over the screen does: on the sheet the key under
 * the finger is pressed, held past TREE_HOLD_MS (LVGL's long press) and acted at the lift (keyboard_pressed()); a tap
 * off the sheet closes it (keyboard_scrim_tapped()). False: it is down, and the records hear the press. */
/* @cost O(keys + options x chars) per event; as keyboard_point_key, keyboard_held and keyboard_lifted */
static bool tree_keyboard_press(lv_event_code_t code, lv_point_t p)
{
    if (!lumilang_keyboard_open()) return false;
    if (code == LV_EVENT_PRESSED) {
        s_tree_keys.on_sheet = lv_area_is_point_on(&s_kb.box, &p, 0);
        s_tree_keys.long_heard = false;
        s_tree_keys.down_ms = lv_tick_get();
        if (!s_tree_keys.on_sheet) return true;
        s_live->held = false;
        s_live->pressed = (int8_t) keyboard_point_key();   /* the pointer's point, which `p` is */
        keyboard_invalidate_key(s_live->pressed);
    } else if (!s_tree_keys.on_sheet) {
        if (code == LV_EVENT_RELEASED) keyboard_close();
    } else if (code == LV_EVENT_PRESSING) {
        if (s_tree_keys.long_heard || lv_tick_get() - s_tree_keys.down_ms < TREE_HOLD_MS) return true;
        s_tree_keys.long_heard = true;
        keyboard_held();
    } else {
        keyboard_lifted(code);
    }
    return true;
}

/* The keyboard over the tree, where it meets `clip`. */
/* @cost O(keys x chars) per draw; as keyboard_draw_sheet */
static void tree_keyboard_draw(lv_layer_t *layer, const lv_area_t *clip)
{
    lv_area_t here;
    if (!lumilang_keyboard_open() || !lv_area_intersect(&here, &s_kb.box, clip)) return;
    const lv_area_t clip_was = layer->_clip_area;
    layer->_clip_area = here;
    keyboard_draw_sheet(layer);
    layer->_clip_area = clip_was;
}
