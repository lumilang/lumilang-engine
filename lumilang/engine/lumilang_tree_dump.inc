/* The records handed to lumilang_dump.c a row at a time, and what the document wrote itself. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------------------------------------------------- dump -- */

/* The item list record `at`'s row stands for where `at` is a slot of a list realised as it scrolls, as the objects mark
 * an item's root (mark_item()); -1 for any other. */
/* @cost O(LUMILANG_VIRT_MAX + frames) per call; as tree_virt_of and tree_virt_frame */
static int tree_virt_item(uint16_t at)
{
    uint16_t list = s_tree.n[at].parent;
    const tree_frame_t *frame = list != TREE_NONE && tree_virt_of(list) ? tree_virt_frame(at) : NULL;
    return frame ? tree_row_item(frame->packed) : -1;
}

/* What a dump gives field record `at` as its text: what it shows, a password's bullets. */
/* @cost O(options x chars) per call; as input_shown */
static const char *tree_field_shown(uint16_t at)
{
    static char shown[LUMILANG_INPUT_BYTES];
    const input_field_t *field = tree_field_of(at);
    bool placeholder;
    return field ? input_shown(field, shown, sizeof shown, &placeholder) : "";
}

/* The opacity the record's fill covers what is under it with: its fill's, else its own `background-opacity`. */
static lv_opa_t tree_fill_opacity(const tree_node_t *record)
{
#if FILL_KEYS_READ
    const tree_paint_t *paint = tree_paint_of(record);
    if (paint && paint->fill) return paint->fill->opacity;
#endif
    return record_get_background_opacity(record);
}

/* The ground the record gives what lies over it, as the dump's ground_stops() reads an object's: its fill's two end
 * stops, else its colour at both ends. False: it does not hide what is under. @req UI-134 */
static bool tree_fill_ends(const tree_node_t *record, lv_color_t *near_stop, lv_color_t *far_stop)
{
    if (tree_fill_opacity(record) < LV_OPA_80) return false;
    *near_stop = *far_stop = record_get_background(record);
#if FILL_KEYS_READ
    const tree_paint_t *paint = tree_paint_of(record);
    if (paint && paint->fill && paint->fill->recipe.stops > 1) *far_stop = paint->fill->stop[2];
#endif
    return true;
}

/* The verb an action reports (action_verb()), copied into `out` so a bound verb's one room may serve the next; NULL none. */
/* @cost O(keys + bytes) per action; as action_verb */
static const char *tree_verb_text(ctx_t *context, lumiv_t action, char *out, size_t capacity)
{
    const char *verb = action_verb(context, action);
    if (!verb) return NULL;
    strlcpy(out, verb, capacity);
    return out;
}

/* kinds: an image drawing its `alt` (tree_draw_alt), whose object holds it as a caption label. */
static bool tree_dump_captioned(const tree_node_t *r) { return r->kind == TK_IMAGE && (record_get_press_kind(r) & TREE_IMAGE_CAPTION); }

/* A record's text as it is drawn in `box`, a cut one with its "...", as the objects' label holds it; one buffer for
 * every row, which is written out before the next is read. */
/* @cost O(len) per call; as tree_label_text */
static const char *tree_dump_drawn(const tree_node_t *r, const lv_font_t *font, lv_text_align_t align, lv_area_t box)
{
    static char shown[LUMILANG_TEXT_MAX];
    lv_text_attributes_t attributes;
    lv_point_t size = { 0, 0 };
    snprintf(shown, sizeof shown, "%s", tree_label_text(r, font, align, &box, &attributes, &size));
    return shown;
}

/* An image's `alt` as tree_draw_alt() draws it, and its caption's box in `*caption`. */
/* @cost O(len) per image; as tree_dump_drawn */
static const char *tree_dump_caption_shown(const tree_node_t *r, lv_area_t *caption)
{
    lv_area_t box;
    tree_area(r, &box);
    const lv_font_t *font = font_role_v(LUMIVV_CAPTION);
    int32_t line = lv_font_get_line_height(font), top = box.y1 + lv_area_get_height(&box) / 2 - line / 2;
    box = (lv_area_t) { box.x1, top, box.x2, top + line - 1 };
    if (caption) *caption = box;
    return tree_dump_drawn(r, font, LV_TEXT_ALIGN_CENTER, box);
}

/* A label's text as it is drawn. */
/* @cost O(len) per label; as tree_dump_drawn */
static const char *tree_dump_shown(const tree_node_t *r)
{
    lv_area_t box;
    tree_area(r, &box);
    box = (lv_area_t) { box.x1 + tree_inset(r, 3), box.y1 + tree_inset(r, 0), box.x2 - tree_inset(r, 1), box.y2 - tree_inset(r, 2) };
    return tree_dump_drawn(r, tree_font(r), tree_text_align(r), box);
}

/* A record's first label that shows and has a text: the objects build no label hidden at the build. */
/* @cost O(children) per record; children = the record's own */
static const tree_node_t *tree_dump_caption(const tree_node_t *r)
{
    for (uint16_t child = r->first; child != TREE_NONE; child = s_tree.n[child].next)
        if (s_tree.n[child].kind == TK_LABEL && tree_shown(&s_tree.n[child])) return record_get_text(&s_tree.n[child]) ? &s_tree.n[child] : NULL;
    return NULL;
}

/* The text a dump gives a record, as it gives an object: its own, a slider's value, else its first label's that shows
 * (the objects build no label hidden at the build), as that label draws it, and that label's font in *font. */
/* @cost O(children) per record; children = the record's own; bounded: a field's shown text, options x chars <= LUMILANG_CHOICES_MAX x LUMILANG_INPUT_CHARS */
static const char *tree_dump_text(const tree_node_t *r, char *number, size_t room, const lv_font_t **font)
{
    if (r->kind == TK_LABEL && record_get_text(r)) return tree_dump_shown(r);   /* layout: as drawn */
    if (tree_dump_captioned(r)) {
        *font = font_role_v(LUMIVV_CAPTION);
        return tree_dump_caption_shown(r, NULL);
    }
    if (r->kind == TK_INPUT) return tree_field_shown((uint16_t) (r - s_tree.n));   /* controls: what a field shows */
    if (tree_captioned(r->kind) && !record_scrolls(r) && record_get_text(r)) return record_get_text(r);
    const tree_reading_t *reading = r->kind == TK_SLIDER ? tree_reading_of((uint16_t) (r - s_tree.n)) : NULL;
    if (reading) {   /* the whole number lumilang_node_value() gives an object's slider */
        snprintf(number, room, "%d", (int) bound_whole(reading->value, reading->shift));
        return number;
    }
    const tree_node_t *caption = tree_dump_caption(r);
    if (!caption) return "";
    *font = tree_font(caption);   /* as text_font_of() reads an object's text owner */
    return tree_dump_shown(caption);
}

/* Whether a dump shows record `at`: the objects build nothing for a node hidden as the build comes to it, nor under one
 * (TREE_UNBUILT: no record under it); a subtree its own `hidden` hid again stays built and is listed hidden (SPEC.md,
 * #1769; TREEDUMP.md), unless a flow or a `tick` started in it (TREE_RUNS: torn down), it is a page (tree_unbuild) or it is a
 * list's row parked (tree_parked). */
/* @cost O(depth) per record; depth <= LUMILANG_MAX_DEPTH; bounded: tree_parked's slots, a list's rows, are asked of a hidden record only */
static bool tree_dumped(int at)
{
    for (uint16_t up = (uint16_t) at; up != TREE_NONE; up = s_tree.n[up].parent) {
        const tree_node_t *r = &s_tree.n[up];
        if (!tree_built(r) || (!tree_shown(r) && ((r->bound & TREE_RUNS) || tree_parked(up)))) return false;
    }
    return true;
}

/* The rows a dump gives record `at`: one, and for a button with a text the label the objects' button holds. */
/* @cost O(depth) per record; as tree_dumped */
static int tree_dump_own(int at)
{
    const tree_node_t *r = &s_tree.n[at];
    return !tree_dumped(at) ? 0 : (tree_captioned(r->kind) && !record_scrolls(r) && record_get_text(r)) || tree_dump_captioned(r) ? 2 : 1;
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

/* A press target's shape as the dump tells it: a shaped target's hit pieces, else a polygon target's drawn outline. */
/* @cost O(lines) per record; as tree_line_of */
static void tree_dump_shape(const tree_node_t *r, lumilang_dump_record_t *row)
{
    const tree_grab_t *grab = tree_grab(r);
    row->hit = grab && grab->words ? grab->blob : NULL;   /* @req UI-88 */
    const line_draw_t *line = !row->hit && r->kind == TK_POLYGON && tree_answers(r) ? tree_line_of((uint16_t) (r - s_tree.n)) : NULL;
    row->outline = line ? line->pt : NULL;
    row->outline_count = line ? line->n : 0;
}

/* What a press does with the record, as the dump tells it of an object: a drag's node (clickable), a gesture strip
 * claimed back, clickable for a press, a drag or a scroller (LVGL leaves a scroller's flag), and a press target's pad
 * over the floor a press uses. */
/* @cost O(lines) per record; as tree_dump_shape */
static void tree_dump_press(const tree_node_t *r, lumilang_dump_record_t *row, lumiv_t node)
{
    row->drag = (record_get_press_kind(r) & TIN_DRAG) != 0;
    row->strip_claimed = (record_get_press_kind(r) & (TIN_DRAG | TIN_CLAIM)) != 0;
    row->clickable = tree_takes_press(r) || row->drag || (r->flags & (TF_SCROLL_X | TF_SCROLL_Y));
    ctx_t c = tree_ctx();   /* values: a tap or a hold the document gave that names no verb and writes no `set` takes no press, as apply_actions() leaves it */
    lumiv_t on = P(&c, node, LUMIK_ON), tap = lumiv_get(on, LUMIK_TAP), hold = lumiv_get(on, LUMIK_HOLD);
    if ((lumiv_ok(tap) || lumiv_ok(hold)) && !row->tap && !row->hold && !lumiv_is_obj(action_set(tap)) && !lumiv_is_obj(action_set(hold)))
        row->clickable = row->drag || r->kind == TK_SLIDER || (r->flags & (TF_SCROLL_X | TF_SCROLL_Y));
    row->grab_pad = (r->flags & (TF_TAP | TF_HOLD)) || tree_answers(r) ? tree_grab_pad(r, mm_milli_px(ZONE_FLOOR_MILLI_MM)) : -1;
    row->knob = tree_knob_reach(r);
    tree_dump_shape(r, row);
}

static lumilang_dump_value_part_t tree_dump_part_of(const drag_axis_t *axis)
{
    return (lumilang_dump_value_part_t) { axis->kind, axis->reverse, axis->wrap, axis->min, axis->max, axis->step, axis->min_angle, axis->max_angle };
}

/* The parts the node's `drag` and `bind` state, as drag_config() reads them, up to two, into `row`. */
/* @cost O(parts) per record; parts <= 2, as drag_axis_read */
static void tree_dump_drag_parts(const tree_node_t *record, lumilang_dump_record_t *row, lumiv_t node, lumiv_t drag_node, int32_t width, int32_t height)
{
    const tree_arc_t *block = record->kind == TK_ARC ? tree_host_of((uint16_t) (record - s_tree.n)) : NULL;
    for (size_t index = 0; index < sizeof PARTS / sizeof PARTS[0] && row->value_parts < 2; index++) {
        const bool control = PARTS[index].kind == DRAG_BIND;
        lumiv_t part = lumiv_get(control ? node : drag_node, PARTS[index].key);
        if (!lumiv_is_str(lumiv_get(part, PARTS[index].set))) continue;
        drag_axis_t axis;
        drag_axis_read(control ? lumiv_none() : drag_node, part, control ? (record->kind == TK_ARC ? DRAG_ANGLE : record->w >= record->h ? DRAG_X : DRAG_Y) : PARTS[index].kind, width, height, &axis);
        if (control && axis.kind == DRAG_ANGLE && block) arc_track_in(&block->shape, &axis);
        if (control) axis.reverse = axis.kind == DRAG_Y;
        row->value_part[row->value_parts++] = tree_dump_part_of(&axis);
    }
}

/* The value parts a finger sets on the record, as the press reads them (drag_config() and the controls' own tracks): a
 * `drag` node's parts, a bound control's one part, a slider's or an arc's own. A relative or polar-only drag has parts too;
 * the caller says what a tap does with them. @req DEV-66 */
/* @cost O(parts + readings) per record; parts <= 2, as tree_dump_drag_parts and tree_reading_of */
static void tree_dump_value(const tree_node_t *record, lumilang_dump_record_t *row, lumiv_t node)
{
    const bool plain = record->kind == TK_SLIDER || record->kind == TK_ARC;
    if (!(row->drag || plain)) return;
    lumiv_t drag_node = lumiv_get(node, LUMIK_DRAG);
    lumiv_t mode = lumiv_get(drag_node, LUMIK_MODE);
    const bool was_relative = s_drag.relative;
    s_drag.relative = lumiv_is_str(mode) && lumiv_vocab(mode) == LUMIVV_RELATIVE;
    drag_box_t box = { record->x, record->y, record->x + record->w - 1, record->y + record->h - 1 };
    box = drag_area((drag_box_t) { box.x1 + tree_inset(record, 3), box.y1 + tree_inset(record, 0), box.x2 - tree_inset(record, 1), box.y2 - tree_inset(record, 2) }, box);
    row->value_box = (lv_area_t) { box.x1, box.y1, box.x2, box.y2 };
    const int32_t width = LV_MAX(box.x2 - box.x1 + 1, 1), height = LV_MAX(box.y2 - box.y1 + 1, 1);
    double inner, outer;
    drag_ring(drag_node, LV_MIN(width, height) / 100.0, &inner, &outer);
    row->ring_inner = (float) inner;
    row->ring_outer = (float) outer;
    tree_dump_drag_parts(record, row, node, drag_node, width, height);
    row->value_relative = s_drag.relative;   /* as the parts leave it: a knob is relative */
    const tree_reading_t *reading = plain ? tree_reading_of((uint16_t) (record - s_tree.n)) : NULL;
    if (!row->value_parts && reading) {   /* a slider with a `value` or an arc with a change: its own track */
        const tree_arc_t *block = record->kind == TK_ARC ? tree_host_of((uint16_t) (record - s_tree.n)) : NULL;
        drag_axis_t axis = { .min = (float) reading->min, .max = (float) reading->max, .reverse = reading->reversed,
                             .kind = record->kind == TK_ARC ? DRAG_ANGLE : record->w >= record->h ? DRAG_X : DRAG_Y };
        if (block) arc_track_in(&block->shape, &axis);
        row->value_part[row->value_parts++] = tree_dump_part_of(&axis);
    }
    s_drag.relative = was_relative;
}

/* The text colour an object of this record carries, where the record keeps what it inherits: a box, row, col, spacer and
 * shapes group object has its own (s_box: the theme's text), a checked button's is the theme's white (its style
 * for the state beats a class's plain `color`), the rest pass what is above. A colour a look moved is left as it is. */
/* @cost O(depth) per record; depth <= LUMILANG_MAX_DEPTH */
static lv_color_t tree_dump_color(const tree_node_t *r, bool self)
{
    if (r->parent == TREE_NONE) return record_get_color(r);
    const tree_node_t *up = &s_tree.n[r->parent];
    if (!lv_color_eq(record_get_color(r), record_get_color(up))) return record_get_color(r);   /* a look moved it, or the node's own differs */
    if (self && r->kind == TK_BUTTON && (r->state & TST_CHECKED)) return lv_color_white();   /* its label keeps the colour above it */
    if (r->state & TST_OWN_COLOR) return record_get_color(r);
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
    row->scroll_max = row->down_max = over;
}

/* A scroller's offset across or down and the farthest it goes there; 0 on an axis it does not scroll. */
static void tree_dump_axis(const tree_node_t *record, bool down, int *at, int *most)
{
    int32_t before = 0, after = 0;
    if (record->flags & (down ? TF_SCROLL_Y : TF_SCROLL_X)) tree_room(record, down, tree_axis(record, down), &before, &after);
    *at = before;
    *most = before + LV_MAX(after, 0);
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

/* The item a template's rows read in (lumilang_dump_template()), none outside one: the scope a frame gives a slot's rows. */
static lumiv_t s_dump_item;

/* tree_frame_enter() for a dump row: in a template, item 0's scope and the template's own ids, as virt_template()
 * builds it. */
/* @cost O(frames + items) per call; as tree_frame_enter */
static repeat_scope_t tree_dump_enter(ctx_t *c, uint16_t at)
{
    repeat_scope_t frame = tree_frame_enter(c, at);
    if (lumiv_ok(s_dump_item)) {
        c->scope = s_dump_item;
        c->scope_idx = 0;
        c->template_mode = true;
    }
    return frame;
}

/* Whether the finger holds scroller `at` or the sweep it left still moves it: the dump's `settled` is the opposite. */
/* @cost O(1) per call */
static bool tree_dump_scrolling(int at)
{
    return (s_tree.dragging && s_tree.scroller == at) || lv_anim_get(&s_tree.n[at], tree_sweep_step) != NULL;
}

/* Record `at`'s own fields of its dump row; not inlined: wasmmeter.py maps a record's @@W line by its calls. */
/* @cost O(nodes x depth + classes + children) per row; as tree_dump_rows, the id's read and tree_dump_text */
static __attribute__((noinline)) void tree_dump_fields(int at, lumilang_dump_record_t *row)
{
    static char name[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN], number[12], tap[LUMILANG_TEXT_MAX], hold[LUMILANG_TEXT_MAX], change[LUMILANG_TEXT_MAX];
    const tree_node_t *r = &s_tree.n[at];
    ctx_t c = tree_ctx();
    lumiv_t node = lumiv_at_scope(c.doc, r->node, r->scope);
    repeat_scope_t frame = tree_dump_enter(&c, (uint16_t) at);   /* shapes: a repeated record's instance, its id_N */
    const char *id = tree_node_id(&c, r, name, sizeof name);   /* values: the id a report carries, and the verbs a tap and a hold report */
    memset(row, 0, sizeof *row);
    row->record = at;
    row->tap = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_TAP), tap, sizeof tap);   /* a bound verb reads in the instance's scope */
    row->hold = tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_HOLD), hold, sizeof hold);
    row->change = tree_kind_changes(r->kind) ? tree_verb_text(&c, lumiv_get(P(&c, node, LUMIK_ON), LUMIK_CHANGE), change, sizeof change) : NULL;
    repeat_scope_swap(&c, &frame);
    tree_area(r, &row->area);
    row->type = TCK(r->kind) & (TCK(TK_BOX) | TCK(TK_ROW) | TCK(TK_COL) | TCK(TK_SPACER) | TCK(TK_SHAPES) | TCK_SHAPE) ? "obj" : TREE_KIND[r->kind].name;   /* a container and a shape dump as the plain object they stood for */
    row->id = id;
    row->font = row->text_font = tree_font(r);
    row->text = tree_dump_text(r, number, sizeof number, &row->text_font);
    static const char *const AXES[] = { "", "x", "y", "xy" };   /* by TF_SCROLL_X | TF_SCROLL_Y */
    row->scroll = AXES[r->flags & (TF_SCROLL_X | TF_SCROLL_Y)];
    row->snap = (record_get_press_kind(r) & TIN_SNAP) ? row->scroll : "";   /* a snapping scroller snaps along each axis it scrolls, as layout sets the object's */
    if (*row->scroll) {   /* input: where it is, how far it goes and whether a finger or a sweep still moves it */
        tree_dump_axis(r, true, &row->down_at, &row->down_max);
        tree_dump_axis(r, !(r->flags & TF_SCROLL_X), &row->scroll_at, &row->scroll_max);   /* `scroll`'s first axis */
        row->scrollbar = true;
        row->scrolling = tree_dump_scrolling(at);
    }
    row->color = r->kind != TK_IMAGE ? tree_dump_color(r, true) : r->parent == TREE_NONE ? s_tree.color : tree_dump_color(&s_tree.n[r->parent], false);   /* an image's is the text colour around it, its tint apart */
    row->parent = r->parent == TREE_NONE ? -1 : tree_dump_rows(r->parent, false);
    row->hidden = !tree_shown(r);
    tree_dump_press(r, row, node);
    tree_dump_value(r, row, node);
    const tree_lay_t *lay = tree_lay(r);   /* layout: a grid's columns, a grid child's span */
    row->cols = lay ? lay->columns : 0;
    row->span = lay && r->parent != TREE_NONE && tree_grid(&s_tree.n[r->parent]) ? lay->cell & 15 : 0;
    row->enabled = !(r->state & TST_DISABLED);
    row->checked = (r->state & TST_CHECKED) != 0;
    row->pressed = at == s_tree.press;   /* the press is the tree's, not a record bit */
    row->focused = (r->state & TST_FOCUSED) != 0;   /* focus: the states the keys set, and the ring an object's row shows */
    row->edited = (r->state & TST_EDITED) != 0;
    row->dragging = (r->state & TST_DRAGGING) != 0;
    row->ring = tree_focus_ringed((uint16_t) at) ? ring_width(row->edited) : 0;
    row->note = tree_dump_note(&c, node);
    const tree_virt_t *v = tree_virt_of((uint16_t) at);   /* a list realised as it scrolls: its window, and the item each of its rows stands for */
    row->virt = v ? &v->pub : NULL;
    row->item = tree_virt_item((uint16_t) at);
    if (record_get_press_kind(r) & TREE_PLACEHOLDER) tree_dump_placeholder(r, row, name);
}

/* The ground at the two ends of `area` along a two-stop ramp over `ground_box` (`from_color` to `ramp->to`, horizontal
 * or vertical); `*near_colour` and `*far_colour` are left as given when the ramp is flat. Resolved here because
 * the dump carries neither the painting record's box nor its stops, so no consumer could. lumilang/TREEDUMP.md. @req UI-40 */
static void tree_dump_ramp(const lv_area_t *ground_box, const ramp_t *ramp, lv_color_t from_color,
                           const lv_area_t *area, lv_color_t *near_colour, lv_color_t *far_colour)
{
    bool horizontal = ramp->direction == LV_GRAD_DIR_HOR;
    if (!horizontal && ramp->direction != LV_GRAD_DIR_VER) return;
    int32_t low = horizontal ? ground_box->x1 : ground_box->y1, high = horizontal ? ground_box->x2 : ground_box->y2;
    int32_t near_end = horizontal ? area->x1 : area->y1, far_end = horizontal ? area->x2 : area->y2;
    int32_t span = high - low;
    if (span <= 0) return;
    near_end = LV_CLAMP(low, near_end, high);
    far_end = LV_CLAMP(low, far_end, high);
    *near_colour = lv_color_mix(ramp->to, from_color, (uint8_t) (255 * (near_end - low) / span));
    *far_colour = lv_color_mix(ramp->to, from_color, (uint8_t) (255 * (far_end - low) / span));
}

/* paint: the ground `ground` gives the row of `r`: a fill's two end stops (tree_fill_ends()), else its colour at the two
 * ends of `r` along an LVGL ramp (tree_dump_ramp). False: `ground` does not hide what is under it. */
static bool tree_dump_grounds(const tree_node_t *ground, const tree_node_t *record, lumilang_dump_record_t *row)
{
    if (!tree_fill_ends(ground, &row->ground, &row->ground_far)) return false;
    const tree_paint_t *keys = tree_paint_of(ground);
#if FILL_KEYS_READ
    if (keys && keys->fill) {   /* a fill's ends are its own stops, as tree_fill_ends() gives them; the record's `bg` is the colour under it */
        row->ground = keys->fill->stop[0];
        row->ground_far = keys->fill->recipe.stops > 1 ? keys->fill->stop[2] : keys->fill->stop[0];
        return true;
    }
#endif
    if (keys && keys->ramp.direction != LV_GRAD_DIR_NONE) {
        lv_area_t ground_box, box;
        tree_area(ground, &ground_box);
        tree_area(record, &box);
        tree_dump_ramp(&ground_box, &keys->ramp, record_get_background(ground), &box, &row->ground, &row->ground_far);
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
        row->ground = row->ground_far = record_get_background_opacity(r) > LV_OPA_MIN ? record_get_background(r) : token_by_id(LUMIVV_SURFACE_3);
    } else if (tree_dump_grounds(r, r, row)) {   /* a record that paints is its own ground, as an object is */
        row->grounded = true;
    }
}

/* A button's row turned into the row of its text: the label the objects' button holds, where tree_draw_text() centres it. */
/* @cost O(nodes x depth) per row; as tree_dump_rows */
static void tree_dump_label(const tree_node_t *r, int at, lumilang_dump_record_t *row)
{
    ctx_t c = tree_ctx();   /* values: a text that is no string leaves the objects' caption hidden (build_text()) */
    lumiv_t text = P(&c, lumiv_at_scope(c.doc, r->node, r->scope), LUMIK_TEXT);
    char buffer[LUMILANG_TEXT_MAX];
    bool reads = false;
    repeat_scope_t frame = tree_dump_enter(&c, (uint16_t) at);
    row->hidden = lumiv_ok(text) && !node_text(&c, LUMIVV_BUTTON, text, buffer, sizeof buffer, &reads);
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
    row->scroll_at = row->scroll_max = row->down_at = row->down_max = 0;
    row->scrolling = false;
    row->parent = tree_dump_rows(at, false);
    row->depth++;
    row->clickable = row->checked = row->pressed = row->focused = row->edited = row->dragging = false;
    row->ring = 0;
    row->enabled = true;
    row->tap = row->hold = row->change = NULL;   /* values: the verbs are the button's */
    row->grab_pad = -1;
    row->cols = row->span = 0;   /* layout: no grid child */
    if (tree_dump_captioned(r)) {
        row->text = tree_dump_caption_shown(r, &row->area);   /* kinds: image_placeholder()'s caption, one line, no scroll */
        row->font = font_role_v(LUMIVV_CAPTION);
        row->color = token_by_id(LUMIVV_MUTED);
        row->scroll = "";
        row->scrollbar = false;
    }
    row->text_font = row->font;
}

/* layers: a scrim's two rows as the objects give them, the hold's (`hold`: the panel less the bar, named by the layer's
 * whole id, taking no press) and its own, beside the sheet under the hold; both unstyled objects (LVGL's default text
 * colour, no font); the scrim reports its layer's `on.dismiss` with the note layer_dismiss() gives it. */
/* @cost O(keys + bytes) per row; as tree_scrim_verb */
static void tree_dump_scrim(const tree_node_t *r, bool hold, lumilang_dump_record_t *row)
{
    static char verb[LUMILANG_TEXT_MAX], name[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    row->color = lv_color_black();
    row->font = NULL;
    row->depth = hold ? 1 : 2;
    ctx_t c = tree_ctx();
    scope_read_in(&c, r->scope);
    lumiv_t layer = lumiv_at_scope(c.doc, r->node, r->scope);
    if (hold) {
        const char *given = node_id_of(&c, layer, NULL);
        strlcpy(name, given ? given : "", sizeof name);
        row->id = name;
        row->clickable = row->grounded = false;
        row->tap = row->note = NULL;
        return;
    }
    const char *tap = tree_scrim_verb(&c, layer);
    if (tap) strlcpy(verb, tap, sizeof verb);
    row->tap = tap ? verb : NULL;
    lumiv_t dismiss = lumiv_get(layer, LUMIK_DISMISS);
    row->note = tree_scrim_acts(&c, layer) ? "layer scrim: modal, tap outside runs the dismiss action"
              : lumiv_is_str(dismiss) && lumiv_vocab(dismiss) == LUMIVV_BUTTON ? "layer scrim: modal, dismiss by a button in the sheet"
                                                                      : "layer scrim: modal, dismiss none";
}

/* layers: a row of the top plane: its parent row there (-1 for a hold). Nothing under the plane paints: where no record
 * above paints, a scrim, a sheet and a button are their own ground. */
/* @cost O(nodes x depth + keys + bytes) per row; as tree_dump_rows and tree_dump_scrim */
static void tree_dump_layer(int at, int part, lumilang_dump_record_t *row)
{
    const tree_node_t *r = &s_tree.n[at];
    row->parent = part == TREE_ROW_HOLD ? -1 : tree_dump_rows(part != TREE_ROW_OWN || tree_scrim(r) ? at : r->parent, true);
    if (part != TREE_ROW_LABEL && !row->grounded && (tree_scrim(r) || tree_sheet(r) || r->kind == TK_BUTTON)) {
        row->grounded = true;
        row->ground = row->ground_far = tree_sheet(r) ? token_by_id(LUMIVV_BG) : record_get_background(r);
    }
    if (tree_scrim(r)) tree_dump_scrim(r, part == TREE_ROW_HOLD, row);
}

/* layout: a weight its parent's flow takes that resolved to no box, as flex_grow is read; not TF_GROW, which an
 * instance of a repeat is measured without. */
static bool tree_dump_starved(const tree_node_t *r)
{
    const tree_node_t *flow = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent];
    return flow && record_get_grow(r) && tree_flows_along(flow, flow->kind == TK_ROW) && (r->w <= 0 || r->h <= 0);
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
    row->starved = tree_dump_starved(r);
    const tlook_t *look = record_get_look(r) ? s_tree.look[record_get_look(r) - 1] : NULL;
    row->transformed = look && tlook_layer_scale(look) != LV_SCALE_NONE;
}

/* controls: the keyboard's holder (`part` 0) and sheet as keyboard_show()'s objects give them, after `rows` top rows. */
static bool tree_dump_keyboard(int part, int rows, lumilang_dump_record_t *row)
{
    if (part < 0 || part > 1 || !lumilang_keyboard_open()) return false;
    memset(row, 0, sizeof *row);
    row->type = "obj";
    row->id = part ? "sys_kb.sheet" : "sys_kb";
    row->text = row->scroll = "";
    row->color = lv_color_black();
    row->clickable = row->enabled = true;
    row->parent = part ? rows : -1;
    row->depth = 1 + part;
    row->grab_pad = row->item = row->record = -1;
    row->area = surface_area();
    if (!part) return true;
    row->parent_box = row->area;
    keyboard_sheet_box(&row->area);
    row->grounded = row->keys = true;
    row->ground = row->ground_far = token_by_id(LUMIVV_BG);
    return true;
}

/* Part `part` of record `at` of the entered tree as a dump row, on the screen or (`top`) the top plane. */
/* @cost O(nodes x depth + classes) per row; as tree_dump_fields */
static void tree_dump_fill(int at, int part, bool top, lumilang_dump_record_t *row)
{
    tree_dump_fields(at, row);
    tree_dump_ground(&s_tree.n[at], row);
    if (part == TREE_ROW_LABEL) {
        tree_dump_label(&s_tree.n[at], at, row);
        row->virt = NULL;   /* a row's item is its root's, as the objects mark it */
        row->item = -1;
    }
    if (top) tree_dump_layer(at, part, row);
    tree_dump_layout(&s_tree.n[at], at, part, top, row);
}

/* Row `index` of the host's layers (lumilang_layers_name()) under the top layer's object, after its `base` rows, bottom to
 * top: each layer up as a hold row named by its label, as the keyboard's holder is given, then its document's rows. */
/* @cost O(layers x (trees + nodes x depth + classes)) per row; layers <= LUMILANG_LAYERS, as tree_dump_record and tree_dump_fill */
static bool tree_dump_layers(int index, int base, lumilang_dump_record_t *row)
{
    for (int layer = 0; layer < s_layers.count && index >= 0; layer++) {
        tree_t *tree = layer_tree(layer);
        if (!tree) continue;
        if (!index) {
            memset(row, 0, sizeof *row);
            row->type = "obj";
            row->id = s_layers.label[layer];
            row->text = row->scroll = "";
            row->color = lv_color_black();
            row->enabled = true;
            row->parent = -1;
            row->depth = 1;
            row->grab_pad = row->item = row->record = -1;
            tree_t *was = tree_enter(tree);
            tree_face(0, &row->area);   /* what the layer shows, not the glass it may place it on */
            tree_leave(was);
            return true;
        }
        tree_t *was = tree_enter(tree);
        int part = TREE_ROW_OWN, rows = tree_dump_rows(-1, false), at = tree_dump_record(index - 1, false, &part);
        if (at >= 0) {
            tree_dump_fill(at, part, false, row);
            row->parent = row->parent < 0 ? base : base + 1 + row->parent;
            row->depth++;
        }
        tree_leave(was);
        if (at >= 0) return true;
        index -= rows + 1;
        base += rows + 1;
    }
    return false;
}

/* @lv-obj-del DP1 ground_at,ground_of: lv_obj_get_parent lv_obj_get_style_bg_opa lv_obj_get_style_bg_color*2 -> lumilang_dump_plane */
/* The row of the screen or the `top` plane, which no record draws: the ground, text colour and font a screen is drawn
 * with (tree_ground(), the theme's body text); neither plane takes a press (lumilang_input's), and the top plane paints
 * nothing and lets the layers it holds pass its box, so a row it grounds is on the screen's ground, the theme's bg. */
/* @cost O(1) per call; bounded: one font lookup */
void lumilang_dump_plane(bool top, lumilang_dump_record_t *row)
{
    memset(row, 0, sizeof *row);
    row->type = "obj";
    row->id = row->text = row->snap = "";
    row->scroll = top ? "xy" : "";
    row->area = surface_area();
    row->parent = -1;
    row->grab_pad = row->item = row->record = -1;
    row->enabled = row->grounded = true;
    row->ground = row->ground_far = token_by_id(LUMIVV_BG);
    row->color = top ? lv_color_black() : token_by_id(LUMIVV_FG);
    row->font = top ? NULL : font_role_v(scaled_role_v(LUMIVV_BODY));
}

/* @cost O(keys x (names + keys)) per call; keys = the keys the document wrote, as local_get and lumiv_get_name */
uint32_t lumilang_dump_local(void)
{
    lumiv_t server = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
    uint32_t digest = 0;
    for (const local_t *local = s_local; local < s_local + s_local_count; local++) {
        unsigned length = (unsigned) strlen(local->key);
        if (local_equal(lumiv_get_name(server, local->key, length), local_get(local->key, length))) continue;
        digest += lumim_fnv(lumim_fnv(LUMIM_FNV0, local->key, length + 1), local->literal, strlen(local->literal));
    }
    return digest;
}

/* lumilang_dump.c's question per plane: its `index`th record as a dump row. The screen's first row is its document's root
 * record; the top plane's are the layers that are up, then the keyboard's, then the host's layers (tree_dump_layers()). */
/* @cost O(layers x (trees + nodes x depth + classes)) per row; layers <= LUMILANG_LAYERS, as tree_dump_record, tree_dump_fields and tree_dump_layers */
bool lumilang_dump_row(bool top, int index, lumilang_dump_record_t *row)
{
    tree_t *tree = surface_tree();   /* the layers up are records of the screen's tree */
    if (index < 0) return false;
    if (!tree) return top && tree_dump_layers(index, 0, row);
    tree_t *was = tree_enter(tree);
    int part = TREE_ROW_OWN;
    int at = tree_dump_record(index, top, &part);
    bool more = false;
    if (at >= 0) {
        tree_dump_fill(at, part, top, row);
    } else if (top) {
        int rows = tree_dump_rows(-1, true);
        more = tree_dump_keyboard(index - rows, rows, row);
        rows += lumilang_keyboard_open() ? 2 : 0;
        if (!more) {
            tree_leave(was);
            return tree_dump_layers(index - rows, rows, row);
        }
    }
    tree_leave(was);
    return at >= 0 || more;
}

/* What list record `list` of the entered tree builds its item 0 from: the item, its one child node, the list's id in
 * `of`, its content box and kind, read in the state as tree_virt_window() reads it, and in `under` the ground its
 * items are drawn on. False: no item, or no such list. */
/* @cost O(LUMILANG_VIRT_MAX + keys + depth) per list; as tree_virt_of, the `each`'s binding and tree_dump_ground */
static bool tree_dump_item_zero(int list, ctx_t *c, lumiv_t *item, lumiv_t *child, char *of, size_t room, tree_flow_t *box,
                                lumilang_dump_record_t *under)
{
    if (list < 0 || list >= s_tree.count || !tree_virt_of((uint16_t) list)) return false;
    const tree_node_t *r = &s_tree.n[list];
    c->state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
    surface_classes(&c->active);
    lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
    scope_read_in(c, r->scope);
    lumiv_t items = bound(c, lumiv_get_out(node, LUMIK_EACH)), kids = P(c, node, LUMIK_CHILDREN);
    if (!lumiv_is_arr(items) || !lumiv_len(items) || !lumiv_is_arr(kids) || lumiv_len(kids) != 1) return false;
    *item = lumiv_at(items, 0);
    *child = lumiv_at(kids, 0);
    tree_node_id(c, r, of, room);
    *box = tree_content_flow(r);
    box->row = r->kind == TK_ROW;
    memset(under, 0, sizeof *under);
    tree_dump_ground(r, under);
    return true;
}

/* lumilang_dump.c's template of the screen tree's list record `list`: its item 0 built as a tree of its own on no object, as
 * virt_template() builds it in a holder on the screen (no look, no focus stop), laid out at its own origin in the
 * list's content box, its rows handed to `emit` after its head, then the tree dropped. False: no item, or no build. */
/* @cost O(nodes x classes x items x keys + nodes x nodes x depth) per list; nodes = item 0's records, as tree_add, tree_layout_twice and tree_dump_fill */
bool lumilang_dump_template(int list, lumilang_dump_emit_fn emit)
{
    tree_t *tree = surface_tree();   /* layers: a sheet's list is the screen tree's */
    if (!tree) return false;
    tree_t *was = tree_enter(tree);
    ctx_t c = tree_ctx();
    char of[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    lumiv_t item = lumiv_none(), child = lumiv_none();
    tree_flow_t box;
    lumilang_dump_record_t row, under;
    bool listed = tree_dump_item_zero(list, &c, &item, &child, of, sizeof of, &box, &under);
    tree_leave(was);
    tree_t *scratch = listed ? tree_new(c.doc, false) : NULL;
    if (!scratch) return false;
    if (LUMILANG_LARGE_TEXT) scratch->by_length = c.scopes->by_length;
    was = tree_enter(scratch);
    c.scope = item;
    c.scope_idx = 0;
    bool built = tree_open() && tree_add(&c, child, TREE_NONE, box.row ? TK_ROW : TK_COL) >= 0;
    if (built) {
        tree_node_t *root = &s_tree.n[0];
        root->x = root->y = 0;
        root->w = (int16_t) tree_measure(0, true, box.cw);
        root->h = (int16_t) tree_measure(0, false, box.ch);
        tree_layout_twice(false);
        emit(of, NULL);
        s_dump_item = item;
        for (uint16_t at = 0; at != TREE_NONE; at = tree_dump_after(at))
            for (int part = 0, parts = tree_dump_own(at); part < parts; part++) {
                tree_dump_fill(at, part, false, &row);
                if (!row.grounded && under.grounded) {   /* paint: on what its items are drawn on, not the holder's screen */
                    row.grounded = true;
                    row.ground = under.ground;
                    row.ground_far = under.ground_far;
                }
                emit(of, &row);
            }
        s_dump_item = lumiv_none();
    }
    tree_drop(scratch);
    tree_leave(was);
    return built;
}

/* A test's finger by name: the box of the record the document calls `id`, in any tree alive; false: no such record. */
/* @cost O(trees x nodes x (depth + len)) per lookup; as tree_find_record */
/* @lv-obj-del D2b lumilang_text_run: lv_obj_get_style_text_color -> lumilang_tree_find_debug */
/* @lv-obj-del D2b lumilang_text_run_find: lv_obj_get_child_count lv_obj_get_child -> lumilang_tree_find_debug */
/* @lv-obj-del FD1 hold_of,hold_move,hold_walk: lv_obj_get_user_data lv_obj_set_user_data lv_obj_tree_walk*3 -> lumilang_tree_find_debug */
/* @lv-obj-del FU1 lumilang_obj_id: lv_obj_get_user_data -> lumilang_tree_find_debug */
bool lumilang_tree_find_debug(const char *id, size_t len, lv_area_t *box)
{
    tree_t *was;
    int at = tree_find_record(id, len, &was);
    if (at < 0) return false;
    tree_area(&s_tree.n[at], box);
    tree_leave(was);
    return true;
}

/* values: a test's finger held on the record the document calls `id` and let go (--press, --release), as
 * lv_obj_set_state(LV_STATE_PRESSED) holds an object: its pressed state and the looks that read it; false: no such record. */
/* @cost O(trees x nodes x (depth + len) + looks x entries x tracks x entries x sets) per call; as tree_find_record and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
bool lumilang_tree_press_debug(const char *id, size_t len, bool down)
{
    tree_t *was;
    int at = tree_find_record(id, len, &was);
    if (at < 0) return false;
    tree_pressed((int16_t) (down ? at : -1));
    tree_leave(was);
    return true;
}

/* Record `at`'s id and tap verb as its dump row spells them; a NULL `verb` skips the verb. */
/* @cost O(nodes x depth + classes + children) per call; as tree_dump_fields */
static void tree_debug_names(int at, char *id, size_t id_room, char *verb, size_t verb_room)
{
    lumilang_dump_record_t row;
    tree_dump_fields(at, &row);
    snprintf(id, id_room, "%s", row.id);
    if (verb) snprintf(verb, verb_room, "%s", row.tap ? row.tap : "");
}

/* A test's finger read back: the record holding the pointer's press, its id and tap verb, or the keyboard's row while it
 * is up (it takes every press: tree_keyboard_press()); false: nothing holds it. */
/* @cost O(nodes x depth + classes + children) per call; as tree_debug_names */
bool lumilang_tree_pressed_debug(char *id, size_t id_room, char *verb, size_t verb_room)
{
    lumilang_dump_record_t keyboard;
    if (tree_dump_keyboard(s_tree_keys.on_sheet, 0, &keyboard)) {
        snprintf(id, id_room, "%s", keyboard.id);
        snprintf(verb, verb_room, "%s", "");
        return true;
    }
    if (!s_tree_pointer || s_tree_input.target < 0) return false;
    tree_t *was = tree_enter(s_tree_pointer);
    tree_debug_names(s_tree_input.target, id, id_room, verb, verb_room);
    tree_leave(was);
    return true;
}

/* The record scroller the pointer's press is scrolling, its id; false: none. */
/* @cost O(nodes x depth + classes + children) per call; as tree_debug_names */
bool lumilang_tree_scrolling_debug(char *id, size_t id_room)
{
    if (!s_tree_pointer) return false;
    tree_t *was = tree_enter(s_tree_pointer);
    int scroller = s_tree.dragging ? s_tree.scroller : -1;
    if (scroller >= 0) tree_debug_names(scroller, id, id_room, NULL, 0);
    tree_leave(was);
    return scroller >= 0;
}

/* The record the keypad's focus is on, its id; false: none (an object of the group may hold it). */
/* @cost O(nodes x depth + classes + children) per call; as tree_debug_names */
bool lumilang_tree_focused_debug(char *id, size_t id_room)
{
    focus_stop_t stop = tree_focus_focused();
    if (!stop.tree) return false;
    tree_t *was = tree_enter(stop.tree);
    tree_debug_names(stop.record, id, id_room, NULL, 0);
    tree_leave(was);
    return true;
}

/* A test's scroll_to: lumilang_node_reveal() into view, and the innermost scroller that moved ("" none). */
/* @cost O(trees x nodes x (depth + len) + depth x (nodes + areas x areas)) per call; as tree_find_record and tree_reveal */
bool lumilang_tree_reveal_debug(const char *id, size_t length, lv_area_t *box, lv_area_t *seen, char *scrolled, size_t scrolled_room)
{
    tree_t *was;
    int at = tree_find_record(id, length, &was);
    if (at < 0) return false;
    int moved = tree_reveal(&s_tree.n[at], LUMILANG_INTO_VIEW, box, seen);
    scrolled[0] = 0;
    if (moved >= 0) tree_debug_names(moved, scrolled, scrolled_room, NULL, 0);
    tree_leave(was);
    return true;
}

/* A test's scroller by name: the record the document calls `id` if it scrolls, for lumilang_tree_scroll_debug(); NULL none. */
/* @cost O(trees x nodes x (depth + len)) per lookup; as tree_find_record */
void *lumilang_tree_scroller_debug(const char *id, size_t length)
{
    tree_t *was;
    int at = tree_find_record(id, length, &was);
    if (at < 0) return NULL;
    tree_node_t *record = &s_tree.n[at];
    bool scrolls = tree_scrolls(record);
    tree_leave(was);
    return scrolls ? record : NULL;
}

/* A bench's scroller with no name asked: the screen tree's first record that scrolls and has somewhere to go; NULL none. */
/* @cost O(trees x nodes) per lookup */
void *lumilang_tree_first_scroller_debug(void)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        tree_node_t *found = NULL;
        for (uint16_t at = 0; at < s_tree.count && !found; at++)
            if (tree_scrolls(&s_tree.n[at])) found = &s_tree.n[at];
        tree_leave(was);
        if (found) return found;
    }
    return NULL;
}

/* A test's check of a scroll step: the screen tree's boxes against a full layout of the same state, which it leaves in
 * their place. How many records the layout moved (-1 with no room to compare), so a carry that left a box off the
 * layout's fixed point shows at once. */
/* @cost O(nodes x depth) per call; as tree_layout_twice */
int32_t lumilang_tree_carry_audit_debug(void)
{
    const tree_t *tree = s_tree_list;
    while (tree && !tree_live(tree)) tree = tree->next;
    if (!tree) return -1;
    tree_t *was = tree_enter((tree_t *) tree);
    int32_t moved = -1;
    lv_area_t *boxes = malloc(sizeof *boxes * s_tree.count);
    if (boxes) {
        for (uint16_t at = 0; at < s_tree.count; at++)
            boxes[at] = (lv_area_t) { s_tree.n[at].x, s_tree.n[at].y, s_tree.n[at].w, s_tree.n[at].h };
        tree_layout_twice(true);
        moved = 0;
        for (uint16_t at = 0; at < s_tree.count; at++) {
            const tree_node_t *record = &s_tree.n[at];
            moved += boxes[at].x1 != record->x || boxes[at].y1 != record->y || boxes[at].x2 != record->w || boxes[at].y2 != record->h;
        }
        free(boxes);
    }
    tree_leave(was);
    return moved;
}

/* A test's glide: the scroller swept to `to` as a lift or a focus sweeps it, by LVGL's animation timer; INT32_MIN only asks.
 * *offset is where the scroller stands; 1 while a sweep still runs. */
/* @cost O(nodes + areas x areas) per call; as tree_sweep */
int32_t lumilang_tree_sweep_debug(void *scroller, int32_t to, int32_t *offset)
{
    tree_t *was = tree_enter_of(scroller);
    tree_node_t *record = scroller;
    if (to != INT32_MIN) tree_sweep(record, to);
    if (offset) *offset = record_get_scroll(record);
    int32_t running = lv_anim_get(record, tree_sweep_step) != NULL;
    tree_leave(was);
    return running;
}

/* tree_scroll_to() for a test: the farthest the scroller goes, its list's window in *window if asked (NULL none). */
/* @cost O(nodes + areas x areas) per call; as tree_scroll_to */
int32_t lumilang_tree_scroll_debug(void *scroller, int32_t offset, const lumilang_virt_t **window)
{
    tree_t *was = tree_enter_of(scroller);
    tree_node_t *record = scroller;
    int32_t end = tree_scroll_to(record, offset);
    const tree_virt_t *list = tree_virt_of((uint16_t) (record - s_tree.n));
    if (window) *window = list ? &list->pub : NULL;
    tree_leave(was);
    return end;
}

/* The records of every tree alive. */
/* @cost O(trees) per call */
uint32_t lumilang_tree_records_debug(void)
{
    uint32_t records = 0;
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree_live(tree)) records += tree->count;
    return records;
}
