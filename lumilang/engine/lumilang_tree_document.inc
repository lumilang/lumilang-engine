/* The record path, a document's tree: built whole or refused, laid out again, patched on a state change and freed.
 * Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- build, patch, free -- */

/* The held document's trees go: their records are about to lose what they read. A layer's or a sheet's tree reads the
 * document its slot holds, so it stays up over a screen swap until its layer closes or its container goes (UI-162). */
/* @cost O(trees x (nodes + looks + icons + events + hosts x dyn x ptx)) per free; as tree_drop; nodes <= TREE_MAX */
static void tree_free(void)
{
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (tree->doc == s_doc_owned) tree_drop(tree);
    }
}

/* layers: whether the tree holds `layer` as records: not hidden now, with an id and a root, and room among the
 * LUMILANG_MAX_LAYERS (`count`: how many are up before it). `said`: at the build, where a layer left out for want of an id,
 * a root or room is named and counted. */
/* @cost O(texts + instr) per layer; as truthy */
static bool tree_layer_up(ctx_t *c, lumiv_t layer, int count, bool said)
{
    lumiv_t hidden = lumiv_get(layer, LUMIK_HIDDEN), id = written_id(layer);
    scope_read_in(c, layer.s);
    if (lumiv_ok(hidden) && (lumiv_is_true(hidden) || truthy(c, hidden))) return false;
    bool whole = lumiv_is_obj(lumiv_get(layer, LUMIK_ROOT)) && lumiv_is_str(id);
    if (whole && count < LUMILANG_MAX_LAYERS) return true;
    if (!said) return false;
    char name[32] = "";
    if (whole) lumiv_text(id, name, sizeof name);
    if (whole) LUMILOG(W, 223, "layer '%s' not built; %d is the bound", name, LUMILANG_MAX_LAYERS);
    else LUMILOG(W, 222, "a layer needs an id and a root");
    c->rep->ignored_props++;
    return false;
}

/* layers: one of a layer's own two records, a box `w` by `h` (TS_* or px) that takes the press on it and reads its
 * layer's node for its name alone. -1: tree_record_add()'s. */
/* @cost O(reasons x len) per record; as tree_record_add */
static int tree_layer_part(lumiv_t layer, uint16_t parent, int16_t w, int16_t h)
{
    int at = tree_record_add(layer, parent, TK_BOX);
    if (at < 0) return -1;
    tree_node_t *r = &s_tree.n[at];
    r->flags = TF_TAP;
    r->w_spec = w;
    r->h_spec = h;
    record_set_max_width(r, INT16_MAX);
    record_set_max_height(r, INT16_MAX);
    record_set_align(r, 0xFF);
    record_set_color(r, s_tree.color);
    return at;
}

/* layers: the layers that are up as records beside the root, in the document's order (SPEC.md section 11): a scrim over
 * the panel less the bar, `bg` at 60 %, which takes every press its sheet does not; its sheet, which paints nothing and
 * takes a press on its padding (the panel's width at an edge, the panel for `fill`, else 80 % wide; as high as its
 * content); the layer's root under that. False: a record refused the build. */
/* @cost O(layers x count x nodes x classes x items x keys) per build; layers <= LUMILANG_MAX_LAYERS, as tree_add_child */
static bool tree_layers_add(ctx_t *c)
{
    int16_t width = (int16_t) surface_width(), height = (int16_t) (surface_height() - s_bar_inset);
    if (!LUMILANG_DOC_LAYERS) {   /* the part is left out: a document with layers is refused @req UI-208 */
        lumiv_t layers = lumiv_get(lumiv_of(c->doc, luminode_root(c->doc)), LUMIK_LAYERS);
        if (lumiv_is_arr(layers) && lumiv_len(layers)) return tree_reason_once("part", "layers"), false;
        return true;
    }
    uint16_t beside = 0;
    int count = 0;
    LUMIV_FOREACH(layer, lumiv_get(lumiv_of(c->doc, luminode_root(c->doc)), LUMIK_LAYERS)) {
        if (!tree_layer_up(c, layer, count, true)) continue;
        lumiv_t word = lumiv_get(layer, LUMIK_ANCHOR);
        int anchor = lumiv_is_str(word) ? lumiv_vocab(word) : (int) LUMIVV_CENTER;
        bool edge = anchor == LUMIVV_TOP || anchor == LUMIVV_BOTTOM || anchor == LUMIVV_FILL;
        int scrim = tree_layer_part(layer, TREE_NONE, width, height);
        int sheet = scrim < 0 ? -1 : tree_layer_part(layer, (uint16_t) scrim, (int16_t) (TS_PCT - (edge ? 10000 : 8000)), (int16_t) (anchor == LUMIVV_FILL ? TS_PCT - 10000 : TS_HUG));
        if (sheet < 0) return false;
        tree_node_t *over = &s_tree.n[scrim];
        over->w = width;
        over->h = height;
        record_set_background(over, token_by_id(LUMIVV_BG));
        record_set_background_opacity(over, LV_OPA_60);
        over->first = (uint16_t) sheet;
        record_set_max_height(&s_tree.n[sheet], height);
        record_set_justify(&s_tree.n[sheet], (uint8_t) (anchor == LUMIVV_BOTTOM ? ALIGN_END : edge ? ALIGN_START : ALIGN_CENTER));   /* its anchor, for tree_layers_layout() */
        s_tree.n[beside].next = (uint16_t) scrim;
        beside = (uint16_t) scrim;
        if (tree_scrim_asked(layer) && !tree_scrim_acts(c, layer)) {
            char name[32];
            lumiv_text(written_id(layer), name, sizeof name);
            LUMILOG(W, 224, "layer '%s': dismiss tap-outside with no on.dismiss action", name);
            c->rep->ignored_props++;
        }
        uint16_t last = TREE_NONE;
        if (!tree_add_child(c, lumiv_get(layer, LUMIK_ROOT), (uint16_t) sheet, TK_BOX, &last)) return false;
        count++;
    }
    c->rep->layers += count;
    return true;
}

/* layers: whether the layers that are up are no longer the ones the tree holds. Showing or dismissing a layer is a
 * state change only a build takes (SPEC.md section 11: a layer is shown and dismissed by the state). */
/* @cost O(layers x (texts + instr)) per patch; as tree_layer_up */
static bool tree_layers_moved(ctx_t *c)
{
    if (!LUMILANG_DOC_LAYERS) return false;
    uint16_t scrim = s_tree.n[0].next;
    int count = 0;
    LUMIV_FOREACH(layer, lumiv_get(lumiv_of(c->doc, luminode_root(c->doc)), LUMIK_LAYERS)) {
        if (!tree_layer_up(c, layer, count, false)) continue;
        if (scrim == TREE_NONE || s_tree.n[scrim].node != layer.h) return true;
        scrim = s_tree.n[scrim].next;
        count++;
    }
    return scrim != TREE_NONE;
}

/* ------------------------------------------------------------------------------------------- a list's window -- */

/* List record `list`'s view and window where it is scrolled to, as virt_resync() works them out from its measured
 * lines (tree_virt_state()), line by line or a page at a time, into its `pub`. False: none is measured. */
/* @cost O(1) per call; bounded: the view's arithmetic, virt_view_lines() or virt_view_pages() and virt_clamp() */
static bool tree_virt_view(tree_virt_t *v)
{
    if (!v || !v->pitch) return false;
    const tree_node_t *r = &s_tree.n[v->record];
    lumilang_virt_state_t vt = tree_virt_state(v, r);
    int32_t px = LV_ABS(record_get_scroll(r));
    virt_view_t view = v->pub.items > 0 ? (v->pub.paged ? virt_view_pages(&vt, px) : virt_view_lines(&vt, px)) : (virt_view_t) { 0 };
    int real_first = LV_MAX(0, view.first - v->pub.margin), real_end = LV_MIN(v->pub.items, view.first + view.n + v->pub.margin);
    real_first -= real_first % vt.items_per_line;   /* the window starts on a line */
    int real_n = virt_clamp(&vt, view.n, LV_MAX(0, real_end - real_first));
    v->logged = vt.underfill_logged;
    /* A list longer than a scroll offset holds (int16 px), said at its build and as it grows: its end is out of reach. */
    if (v->pub.items > v->said && vt.total_extent > INT16_MAX)
        LUMILOG(W, 246, "each: %d items span %d px; a list scrolls %d px, the rest is out of reach", v->pub.items, vt.total_extent, INT16_MAX);
    v->said = (uint16_t) v->pub.items;
    v->pub = (lumilang_virt_t) { .paged = v->pub.paged, .items = v->pub.items, .margin = v->pub.margin, .real_first = real_first, .real_n = real_n,
                              .view_first = view.first, .view_n = view.n, .offset = view.offset, .offset_max = view.offset_max };
    return true;
}

/* List `v`'s slots past its window hidden, the others shown. True: one came or went. */
/* @cost O(slots) per call; slots <= virt_window(LUMILANG_EACH_MARGIN_MAX), a list's rows */
static bool tree_virt_park(const tree_virt_t *v)
{
    bool moved = false;
    int slot = 0;
    for (uint16_t row = s_tree.n[v->record].first; row != TREE_NONE; row = s_tree.n[row].next, slot++) {
        bool parked = slot >= v->pub.real_n, was = s_tree.n[row].flags & TF_HIDDEN;
        s_tree.n[row].flags = (uint8_t) (parked ? s_tree.n[row].flags | TF_HIDDEN : s_tree.n[row].flags & ~TF_HIDDEN);
        moved |= was != parked;
    }
    return moved;
}

/* After a build's first layout: each list realised as it scrolls measured from its first row, its window worked out at
 * its start (slot k holds item k, as built) and the tree laid out again where a slot went. The records its parked slots
 * hold, which no node counts: a build realises the window alone. */
/* @cost O(lists x slots x frames + nodes x depth) per build; as tree_virt_park and tree_virt_frame over the tree's lists, tree_layout_all once */
static unsigned tree_virt_settle(void)
{
    bool moved = false;
    unsigned parked = 0;
    for (uint16_t list = 0; list < s_tree.virt_count; list++) {
        tree_virt_t *v = &s_tree.virt[list];
        if (s_tree.n[v->record].first == TREE_NONE) continue;
        const tree_node_t *r = &s_tree.n[v->record], *first = &s_tree.n[r->first];
        bool row = r->kind == TK_ROW;
        int32_t along = LV_MAX(1, (row ? first->w : first->h) + tree_margin_sum(first, row));
        v->row = (int16_t) (v->wrap ? LV_MAX(1, first->h + tree_margin_sum(first, false)) : along);   /* a wrapping list: its line's height */
        int32_t gap = record_get_gap(r);   /* may be negative past an item's size: both divisors stay at least 1 */
        v->ipl = (uint8_t) (v->wrap ? LV_CLAMP(1, (r->w - tree_pad_sum(r, true) + gap) / LV_MAX(1, along + gap), 255) : 1);
        v->pitch = (int16_t) LV_MAX(1, v->row + gap);
        v->frame0 = (uint16_t) (tree_virt_frame(r->first) - s_tree.shapes.frame);
        tree_virt_view(v);
        moved |= tree_virt_park(v);
        for (uint16_t slot = r->first; slot != TREE_NONE; slot = s_tree.n[slot].next) {
            const tree_frame_t *frame = (s_tree.n[slot].flags & TF_HIDDEN) ? tree_virt_frame(slot) : NULL;
            parked += frame ? (unsigned) (frame->end - frame->first) : 0;
        }
    }
    if (moved) tree_layout_all();
    return parked;
}
/* ------------------------------------------------------------------------------- the views a new tree keeps -- */

/* Record `at`'s key: the document's id for it, else `place` with its kind (a scroller's order among the scrollers, a
 * child's among its scroller's shown children). */
/* @cost O(bytes) per call; as tree_node_id */
static uint32_t tree_keep_key(ctx_t *context, uint16_t at, uint32_t place)
{
    char composed[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    names_t *names = context->names, before = names ? *names : (names_t) { 0 };
    const char *id = tree_node_id(context, &s_tree.n[at], composed, sizeof composed);
    uint32_t key = id && *id ? lumim_fnv(LUMIM_FNV0, id, strlen(id)) : 0;
    if (names && names->buf != before.buf) free(names->buf);
    if (names) *names = before;   /* only the hash is kept: the name's room is given back */
    if (key) return key;
    uint8_t kind = s_tree.n[at].kind;
    return lumim_fnv(lumim_fnv(LUMIM_FNV0, &place, sizeof place), &kind, sizeof kind);
}

/* An `each` item's `key`, else its `id`, in state; 0 none. */
/* @cost O(keys) per call; bounded: an item's keys */
static uint32_t tree_item_key(lumiv_t item)
{
    lumiv_t key = lumiv_get_name(item, "key", 3);
    if (!lumiv_ok(key)) key = lumiv_get_name(item, "id", 2);
    unsigned length = 0;
    const char *text = lumiv_span(key, &length);
    return text && length ? lumim_fnv(LUMIM_FNV0 ^ 0x5a, text, length) | 2u : 0;
}

/* List record `at`'s items in the state the tree is held with. */
/* @cost O(texts + instr) per call; as bound */
static lumiv_t tree_list_items(ctx_t *context, uint16_t at)
{
    const tree_node_t *record = &s_tree.n[at];
    return bound(context, lumiv_get_out(lumiv_at_scope(context->doc, record->node, record->scope), LUMIK_EACH));
}

/* Where the item keyed `key` is among `items`; `otherwise` when none is (or the key is KEY_BY_INDEX, 0). */
/* @cost O(items x keys) per call; as tree_item_key over the items */
static int tree_key_index(lumiv_t items, uint32_t key, int otherwise)
{
    int position = 0;
    if (key > KEY_BY_INDEX)
        LUMIV_FOREACH(item, items) {
            if (tree_item_key(item) == key) return position;
            position++;
        }
    return otherwise;
}

/* Where `list`'s view starts led by `item`, `into` pixels into its line (paged: its page's start), held to the
 * list's range. */
/* @cost O(1) per call; as tree_virt_state and virt_lead */
static int32_t tree_list_lead(const tree_virt_t *list, const tree_node_t *record, int item, int32_t into)
{
    lumilang_virt_state_t view = tree_virt_state(list, record);
    int32_t lead = virt_lead(&view, item, item) + (list->pub.paged ? 0 : into);
    return tree_clamp(0, lead, LV_MAX(0, view.total_extent - view.viewport));
}

/* List `at`, realised as it scrolls, put at `offset` with its slots read in `reading`'s state (tree_virt_window()). */
/* @cost O(slots x nodes x (classes + len + entries x tracks x entries x sets)) per call; as tree_virt_window */
static void tree_list_put(ctx_t *reading, uint16_t at, int32_t offset)
{
    record_set_scroll(&s_tree.n[at], (int16_t) tree_clamp(INT16_MIN, offset, INT16_MAX));
    s_tree_looks.window(reading, at);
}

/* `scroller`'s first shown child in view along its axis: its place among the shown children, and how far the view
 * starts into it in `*into`; TREE_NONE none. */
/* @cost O(children) per call; children = the scroller's */
static uint16_t tree_first_in_view(const tree_node_t *scroller, uint32_t *place, int32_t *into)
{
    bool down = tree_scroll_down(scroller);
    int32_t start = tree_scroll_line(scroller), best = INT32_MAX;
    uint16_t found = TREE_NONE;
    uint32_t shown = 0;
    for (uint16_t child_at = scroller->first; child_at != TREE_NONE; child_at = s_tree.n[child_at].next) {
        const tree_node_t *child = &s_tree.n[child_at];
        if (child->flags & TF_HIDDEN) continue;
        int32_t low = down ? child->y : child->x, high = low + (down ? child->h : child->w);
        if (high > start && low < best) {
            best = low;
            found = child_at;
            *place = shown;
        }
        shown++;
    }
    if (found != TREE_NONE) *into = start - best;
    return found;
}

/* @lv-obj-del SK1 scroll_key,scrolls_x: lv_obj_get_child*3 lv_obj_get_child_count*3 lv_obj_get_class lv_obj_get_content_coords*2 -> tree_scroll_keep */
/* @lv-obj-del SK1 keeps,first_in_view: lv_obj_get_coords*2 lv_obj_get_scroll_bottom lv_obj_get_scroll_dir lv_obj_get_scroll_right -> tree_scroll_keep */
/* @lv-obj-del SK1 keep_one,anchor_px: lv_obj_get_scroll_x*2 lv_obj_get_scroll_y*2 lv_obj_has_flag*2 lv_obj_has_flag_any -> tree_scroll_keep */
/* @lv-obj-del SK1 restore_one,walk_keys,collect_scroll,restore_scroll: lv_obj_scroll_to_x*2 lv_obj_scroll_to_y*2 -> tree_scroll_keep */
/* @lv-obj-del SW1 fresh_screen: lv_obj_create -> tree_scroll_keep */
/* Before a new tree replaces the screen's (SCREEN_VIEWS) or the one up in `layer`: each scroller with room kept in s_keep as
 * the item it shows and the pixels into it, a list realised as it scrolls as its logical item, not its window's slot (#186).
 * What an earlier build left unspent is dropped. @req HA-2 */
#define SCREEN_VIEWS (-1)
/* @cost O(nodes + scrollers x (children + bytes + keeps)) per screen or layer replace; as tree_first_in_view, tree_keep_key and scroll_keep_slot */
static void tree_scroll_keep(int layer)
{
    s_n_keep = 0;
    if (!LUMILANG_SCROLL) return;   /* the part is left out */
    tree_t *tree = layer <= SCREEN_VIEWS ? surface_tree() : layer_tree(layer);
    if (!tree) return;
    tree_t *was = tree_enter(tree);
    ctx_t context = tree_ctx();
    uint32_t scrollers = 0;
    for (uint16_t at = 0; at < s_tree.count; at++) {
        const tree_node_t *record = &s_tree.n[at];
        if (!tree_scrolls(record)) continue;
        uint32_t box = tree_keep_key(&context, at, scrollers++);
        int32_t before, after;
        tree_scroll_room(record, &before, &after);
        if (!before && after <= 0) continue;
        scroll_pos_t *kept = scroll_keep_slot();
        if (!kept) break;   /* refused: counted by lumilang_mem */
        *kept = (scroll_pos_t) { .box = box, .idx = -1 };
        *(tree_scroll_down(record) ? &kept->y : &kept->x) = before;
        const tree_virt_t *list = tree_virt_measured(record);
        if (list && list->pub.items > 0) {
            lumilang_virt_state_t view = tree_virt_state(list, record);
            kept->idx = list->pub.view_first;
            kept->off = list->pub.paged ? 0 : before - kept->idx / view.items_per_line * view.pitch;
            uint32_t key = tree_item_key(lumiv_at(tree_list_items(&context, at), (unsigned) kept->idx));
            kept->item = key ? key : KEY_BY_INDEX;
        } else if (!list) {
            uint32_t place = 0;
            uint16_t child_at = tree_first_in_view(record, &place, &kept->off);
            if (child_at != TREE_NONE) kept->item = tree_keep_key(&context, child_at, place);
        }
    }
    tree_leave(was);
}

/* A toggle's TST_CHECKED, a slider's or arc's value as shown, or the tick a flowing line's loop began, and the node it
 * was built from. */
typedef struct { uint16_t node; int32_t value; } theme_kept_t;

/* Whether record `at` carries a value across a theme's build: in `*reading` a slider's or arc's, in `*flow` a flowing
 * line's animation, neither a toggle's. */
/* @cost O(log hosts + anims) per record; as tree_reading_of, tree_line_of and lv_anim_get */
static bool tree_carries(uint16_t at, tree_reading_t **reading, lv_anim_t **flow)
{
    uint8_t kind = s_tree.n[at].kind;
    *reading = kind == TK_SLIDER || kind == TK_ARC ? tree_reading_of(at) : NULL;
    line_draw_t *line = kind == TK_TOGGLE || *reading ? NULL : tree_line_of(at);
    *flow = line && line->flow_active ? lv_anim_get(line, line_flow_anim_exec_cb) : NULL;
    return kind == TK_TOGGLE || *reading || *flow;
}

/* Across a theme's build, in record order (the same document and state build the same records from the same nodes):
 * each control as shown, each flow on in its loop (kept as the tick its loop began: its last run less its place).
 * `put` false: the surface's tree read into `*kept` before the build, returning how many (a refused block keeps those
 * before it, counted by lumilang_mem); true: the `n` kept put on the new tree, up to a record from another node.
 * @req UI-61 */
/* @cost O(nodes x (log hosts + anims + kept) + kept x areas x areas) per retheme; as tree_carries and tree_reading_moved, a slot grown per record kept; bounded: kept <= nodes, one per record */
static uint32_t tree_theme_carry(theme_kept_t **kept, uint32_t n, bool put)
{
    tree_t *tree = surface_tree();
    if (!tree) return 0;
    tree_t *was = tree_enter(tree);
    uint32_t done = 0;
    bool moved = false;
    for (uint32_t at = 0; at < s_tree.count && (!put || done < n); at++) {
        tree_node_t *record = &s_tree.n[at];
        tree_reading_t *reading;
        lv_anim_t *flow;
        if (!tree_carries((uint16_t) at, &reading, &flow)) continue;
        if (!put) {
            theme_kept_t *grown = lumilang_realloc(*kept, (done + 1u) * sizeof *grown);
            if (!grown) break;
            *kept = grown;
            grown[done++] = (theme_kept_t) { record->node, reading ? reading->value
                                             : flow ? (int32_t) (flow->last_timer_run - (uint32_t) flow->start_value - (uint32_t) flow->act_time)
                                             : record->state & TST_CHECKED };
            continue;
        }
        const theme_kept_t *shown = &(*kept)[done++];
        if (shown->node != record->node) break;
        if (reading) {
            reading->value = shown->value;
            tree_reading_moved(record);
        } else if (flow) flow->act_time = (int32_t) ((flow->last_timer_run - (uint32_t) shown->value) % (uint32_t) flow->duration);   /* from its start, as LVGL runs it on */
        else {
            uint8_t before = record->state;
            record->state = (uint8_t) ((record->state & ~TST_CHECKED) | shown->value);   /* at rest: a build eases nothing */
            moved |= before != record->state && record_get_look(record);   /* its looks were settled at the state the build read: they follow the state shown */
        }
    }
    if (moved) tlook_states(lv_tick_get());
    tree_leave(was);
    return done;
}

/* What a text field held when its screen's records went, from the node it was built from. */
typedef struct typed_kept_s { struct typed_kept_s *next; uint16_t node; bool typed; char text[]; } typed_kept_t;

/* The first of `*list` taken off it, wiped as a field's block is. */
static void typed_kept_drop(typed_kept_t **list)
{
    typed_kept_t *kept = *list;
    *list = kept->next;
    lv_memzero(kept, sizeof *kept + strlen(kept->text));
    free(kept);
}

/* The surface's fields read into `*list`, in record order; a refused block is counted by lumilang_mem and its field starts anew. */
/* @cost O(nodes x log hosts + fields x chars) per call; as tree_field_of; bounded: log hosts is a binary search */
static void tree_typed_keep(typed_kept_t **list)
{
    tree_t *tree = surface_tree(), *was = tree ? tree_enter(tree) : NULL;
    if (!tree) return;
    for (uint16_t at = 0; at < s_tree.count; at++) {
        const input_field_t *field = tree_field_of(at);
        typed_kept_t *kept = field ? lumilang_mem(NULL, sizeof *kept + strlen(field->text) + 1) : NULL;
        if (!kept) continue;
        *kept = (typed_kept_t) { .node = s_tree.n[at].node, .typed = field->typed };
        strcpy(kept->text, field->text);
        *list = kept;
        list = &kept->next;
    }
    tree_leave(was);
}

/* The fields of the surface's new tree given back what `*list` holds, which is emptied; after a `newer` state only what
 * was typed and not entered, as a patch leaves it (tree_field_patch()). */
/* @cost O(nodes x log hosts + fields x fields + chars) per call; as tree_field_of */
static void tree_typed_put(typed_kept_t **list, bool newer)
{
    tree_t *tree = surface_tree(), *was = tree ? tree_enter(tree) : NULL;
    for (uint16_t at = 0; tree && *list && at < s_tree.count; at++) {
        input_field_t *field = tree_field_of(at);
        typed_kept_t **kept = list;
        while (field && *kept && (*kept)->node != s_tree.n[at].node) kept = &(*kept)->next;
        if (!field || !*kept) continue;
        if ((*kept)->typed || !newer) {
            strlcpy(field->text, (*kept)->text, sizeof field->text);
            field->typed = (*kept)->typed;
        }
        typed_kept_drop(kept);
    }
    if (tree) tree_leave(was);
    while (*list) typed_kept_drop(list);
}

/* Where view `kept` starts in scroller `at`, no list realised as it scrolls: its item's start plus the pixels into
 * it, else the pixels kept. */
/* @cost O(children x bytes) per scroller; as tree_keep_key over its children */
static int32_t tree_kept_offset(ctx_t *context, uint16_t at, const scroll_pos_t *kept)
{
    const tree_node_t *scroller = &s_tree.n[at];
    bool down = tree_scroll_down(scroller);
    if (kept->item) {
        int32_t content = tree_scroll_line(scroller) - record_get_scroll(scroller);
        uint32_t place = 0;
        for (uint16_t child_at = scroller->first; child_at != TREE_NONE; child_at = s_tree.n[child_at].next) {
            const tree_node_t *child = &s_tree.n[child_at];
            if (child->flags & TF_HIDDEN) continue;
            if (tree_keep_key(context, child_at, place++) == kept->item) return (down ? child->y : child->x) - content + kept->off;
        }
    }
    return down ? kept->y : kept->x;
}

/* A new tree, entered, as its build ends: each scroller that kept a view (tree_scroll_keep(), run before every build) put
 * back on it, a list realised as it scrolls led by its item again, read with the build's own document and state. @req HA-2 */
/* @cost O(nodes + scrollers x (keeps + children x bytes + items x keys + slots x nodes + nodes + areas x areas)) per build; as tree_kept_offset, tree_key_index, tree_list_put and tree_scroll_to; bounded: keeps <= scrollers, one view kept for each scroller with room */
static void tree_scroll_restore(ctx_t *context)
{
    uint32_t scrollers = 0;
    for (uint16_t at = 0; at < s_tree.count; at++) {
        tree_node_t *record = &s_tree.n[at];
        if (!tree_scrolls(record)) continue;
        uint32_t box = tree_keep_key(context, at, scrollers++);
        const scroll_pos_t *kept = s_keep;
        while (kept < s_keep + s_n_keep && kept->box != box) kept++;
        if (kept == s_keep + s_n_keep) continue;
        const tree_virt_t *list = tree_virt_measured(record);
        if (list && kept->item) {
            tree_list_put(context, at, tree_list_lead(list, record, tree_key_index(tree_list_items(context, at), kept->item, kept->idx), kept->off));
            tree_layout(at);
        } else tree_scroll_to(record, tree_kept_offset(context, at, kept));
    }
}

/* Whether record `at` paints anything itself, as tree_draw() draws it: a kind other than a box, row, col, spacer or
 * group (its shapes are tree_ink()'s), a look, a fill or border, a shadow, a scrollbar, a placeholder's bars or a focus ring. */
/* @cost O(log shadows + scenes x flows) per call; as tree_shadow_reach */
static bool tree_paints_self(uint16_t at)
{
    const tree_node_t *record = &s_tree.n[at];
    return (record->kind > TK_SPACER && record->kind != TK_SHAPES) || record_get_look(record) || tree_box_paints(record)
        || (record_get_press_kind(record) & TREE_PLACEHOLDER) || (record->flags & (TF_SCROLL_X | TF_SCROLL_Y)) || tree_shadow_reach(at)
        || tree_focus_ringed(at);
}

/* A flip's repaint: more areas than a group's four, which fold a screen-filling panel's into most of the screen, and
 * well under LVGL's 32, past which it repaints the screen whole. */
#define TREE_INK_AREAS 8
typedef struct { lv_area_t area[TREE_INK_AREAS]; int count; } tree_ink_t;

/* The shapes of `group`, record `at`'s, inside `within`, added to `ink`; false: a scene's items. */
/* @cost O(scenes + shapes x pts x instr) per call; as shapes_layout_in and shapes_painted */
static TREE_LEAF bool tree_group_ink(uint16_t at, shapes_t *group, const lv_area_t *within, tree_ink_t *ink)
{
    shapes_dirty_t drawn = { .n = 0 };
    lv_area_t coords, content;
    if (s_tree_scene.owns(group)) return false;
    tree_group_coords_in(&s_tree.n[at], &coords, &content);
    shapes_layout_in(group, &coords, &content);   /* shown before it ever drew: laid out as its draw would, which repaints its shapes */
    shapes_painted(group, false, &drawn);
    content = coords;
    shapes_kept_in(group, &content);
    for (int area_index = 0; area_index < drawn.n; area_index++) {
        lv_area_t area = area_on_screen(&drawn.a[area_index], &content);
        if (line_area_clip(&area, within)) areas_add(ink->area, &ink->count, TREE_INK_AREAS, &area, AREAS_LOOSE);
    }
    return true;
}

/* What record `at`'s subtree paints inside `clip`, added to `ink`: a record that paints nothing itself is what its
 * group's shapes and its shown children paint inside its box, as the shipped subtree_ink(); false: not known (a part
 * not built yet, a scene). */
/* @cost O(nodes x (tracks + areas) + shapes x pts x instr) per call; nodes = the subtree, depth <= LUMILANG_MAX_DEPTH, as tree_paint_area, areas_add and tree_group_ink; bounded: each record's group is read once, so a shape counts once over the subtree @req UI-92 */
static bool tree_ink(uint16_t at, const lv_area_t *clip, tree_ink_t *ink)
{
    const tree_node_t *record = &s_tree.n[at];
    lv_area_t in;
    if (record->bound & TREE_UNBUILT) return false;
    if (tree_paints_self(at)) {
        tree_paint_area(record, tree_shape_reach(at), &in);
        if (lv_area_intersect(&in, &in, clip)) areas_add(ink->area, &ink->count, TREE_INK_AREAS, &in, AREAS_LOOSE);
        return true;
    }
    tree_area(record, &in);
    int32_t reach = tree_shape_reach(at);   /* a group's `overflow` */
    lv_area_increase(&in, reach, reach);
    if (!lv_area_intersect(&in, &in, clip)) return true;
    shapes_t *group = tree_group_of(at);
    if (group && !tree_group_ink(at, group, &in, ink)) return false;
    for (uint16_t child = record->first; child != TREE_NONE; child = s_tree.n[child].next)
        if (tree_shown(&s_tree.n[child]) && !tree_ink(child, &in, ink)) return false;
    return true;
}

/* What record `at`'s subtree paints repainted, the copies holding it stale; its paint area where that is not known. */
/* @cost O(nodes x (tracks + areas) + shapes x pts x instr + areas x areas) per call; as tree_ink, tree_invalidate and tree_inv; bounded: <= TREE_INK_AREAS areas, each through tree_inv once */
static void tree_ink_repaint(uint16_t at)
{
    static const lv_area_t everywhere = { LV_COORD_MIN, LV_COORD_MIN, LV_COORD_MAX, LV_COORD_MAX };
    tree_ink_t ink = { .count = 0 };
    if (!tree_ink(at, &everywhere, &ink)) {
        tree_invalidate(&s_tree.n[at], tree_shape_reach(at));
        return;
    }
    tree_copy_touch(at);   /* compose: the copies holding it are stale */
    for (int area_index = 0; area_index < ink.count; area_index++) tree_inv(&ink.area[area_index]);
}

/* Whether record `at`, which moved, drew where it was and draws where it is: neither when it or a record above it is
 * hidden (a hide repaints at its flip, before the layout), nor when one of them showed in this patch (its ink repaints
 * once laid out). */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_moved_drew(uint16_t at)
{
    for (; at != TREE_NONE; at = s_tree.n[at].parent)
        if (!tree_shown(&s_tree.n[at]) || (record_get_press_kind(&s_tree.n[at]) & TREE_JUST_SHOWN)) return false;
    return true;
}

/* Whether edge_strips() of a box moved `from` to `to`, `reach` in from each moved edge, cover fewer pixels than the
 * two boxes and than the one box holding both, which areas that overlap are joined into. */
/* @cost O(1) per call; bounded: four sides */
static bool tree_strips_pay(const lv_area_t *from, const lv_area_t *to, int32_t reach)
{
    const int32_t *was = &from->x1, *now = &to->x1;
    uint32_t span[2] = { (uint32_t) (LV_MAX(from->x2, to->x2) - LV_MIN(from->x1, to->x1) + 1),
                         (uint32_t) (LV_MAX(from->y2, to->y2) - LV_MIN(from->y1, to->y1) + 1) };
    uint32_t across[2] = { 0, 0 };   /* the x strips' widths, the y strips' heights: each spans the joined box */
    for (int side = 0; side < 4; side++)
        if (was[side] != now[side]) across[side & 1] += (uint32_t) (LV_ABS(was[side] - now[side]) + reach + 1);
    if (across[0] >= span[0] || across[1] >= span[1]) return false;   /* one axis's strips hold the joined box */
    uint32_t swept = lumim_area_px(across[0], span[1]) + lumim_area_px(span[0], across[1]);
    return swept < lumim_area_px(span[0], span[1]) && swept < area_px(from) + area_px(to);
}

/* How far in from an edge that moved record `at`'s own pixels follow it, `was` to `now` as drawn, where repainting
 * only those strips costs less (tree_strips_pay()): a box, row, col or spacer whose fill holds (no paint kernel fill,
 * a ramp across the edges that held, a corner radius both boxes clamp alike) changes only there, its corner and its
 * border; 0 where it repaints whole, as where a shadow's room moves with it. @req UI-92 */
/* @cost O(log shadows + scenes x flows) per call; as tree_shadow_reach and tree_strips_pay */
static int32_t tree_edge_reach(uint16_t at, const lv_area_t *was, const lv_area_t *now)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind > TK_SPACER || tree_scrolls(r) || (record_get_press_kind(r) & TREE_PLACEHOLDER) || tree_focus_ringed(at)
        || (s_tree.fades & TREE_SCALES) || tree_shadow_reach(at)) return 0;
    const tree_paint_t *keys = tree_paint_of(r);
#if FILL_KEYS_READ
    if (keys && keys->fill) return 0;
#endif
    if (keys && !grad_holds(keys->ramp.direction, was, now)) return 0;
    int32_t reach = edge_reach(record_get_radius(r), tree_border_width(r), was, now);
    return reach && tree_strips_pay(was, now, reach) ? reach : 0;
}

/* How far record `at` paints past its box, wherever that stands: tree_reach_past(), its shape's reach with it. */
/* @cost O(tracks + log shadows + hosts + scenes x flows) per call; as tlook_grow_of, tree_reach_past and tree_shape_reach */
static int32_t tree_reach_drawn(uint16_t at)
{
    return tree_reach_past(at, tlook_grow_of(&s_tree.n[at]) + tree_shape_reach(at));
}

/* Whether what record `at` paints in its box `box`, or where it stands when NULL, reaches out of `holder`, a box above it,
 * which cuts it there. */
/* @cost O(tracks + log shadows + hosts + scenes x flows) per call; as tree_reach_drawn */
static bool tree_reaches_out(uint16_t at, const lv_area_t *box, const lv_area_t *holder)
{
    lv_area_t reach;
    if (box) reach = *box;
    else tree_area(&s_tree.n[at], &reach);   /* here, not in tree_shift's frame: it is one level of a recursion */
    int32_t past = tree_reach_drawn(at);
    lv_area_increase(&reach, past, past);
    return !lv_area_is_in(&reach, holder, 0);
}

/* Record `at`, which kept its size and paints nothing itself, stands (dx, dy) from where it was: what its group's shapes paint
 * repaints in both places, its children each repaint themselves; false: it repaints whole (it paints, its rounding may cut
 * what it holds, a look may scale it, or its ink is not known, as of a group yet to be laid out in its box). @req UI-92 */
/* @cost O(shapes x pts x instr + areas x areas) per call; as tree_paints_self, tree_group_ink and tree_inv; bounded: <= TREE_INK_AREAS areas, each through tree_inv twice */
static bool tree_moved_ink(uint16_t at, int32_t dx, int32_t dy)
{
    const tree_node_t *record = &s_tree.n[at];
    if (!LUMILANG_SHAPES || (s_tree.fades & TREE_SCALES) || (record->bound & TREE_UNBUILT) || record_get_radius(record) || tree_paints_self(at)) return false;
    shapes_t *group = tree_group_of(at);
    lv_area_t within;
    if (group && !shapes_laid_out(group, &within)) return false;
    tree_ink_t ink = { .count = 0 };
    if (group) {
        tree_area(record, &within);
        int32_t reach = tree_shape_reach(at);
        lv_area_increase(&within, reach, reach);
        if (!tree_group_ink(at, group, &within, &ink)) return false;
    }
    tree_copy_touch(at);   /* compose: the copies holding what moved are stale */
    for (int area_index = 0; area_index < ink.count; area_index++) {
        tree_inv(&ink.area[area_index]);
        lv_area_move(&ink.area[area_index], -dx, -dy);
        tree_inv(&ink.area[area_index]);
    }
    return true;
}

/* Record `at` moved from `was` (NULL: not known) to `now`, its box: the copies holding it are stale, and both places
 * repaint, each grown by what it draws past its box at that size; of a plain box (tree_edge_reach()) only the strip
 * each moved edge swept, where the strips cost less than the boxes (tree_strips_pay()), unless a box above that repainted
 * nothing itself (tree_moved_ink()) cuts it (`cut`). @req UI-92 */
/* @cost O(tracks + log shadows + depth + areas x areas) per record; as tree_reach_drawn, tree_edge_reach and tree_inv; areas <= TREE_INV_MAX; bounded: at most four strips, each through tree_inv once */
static __attribute__((noinline)) void tree_moved_inv(uint16_t at, lv_area_t *was, lv_area_t *now, bool cut)
{
    tree_copy_touch(at);   /* compose: the copies holding what moved are stale */
    tree_node_t *record = &s_tree.n[at];
    int32_t reach = tree_reach_drawn(at);
    lv_area_increase(now, reach, reach);
    if (was) {
        int16_t width = record->w, height = record->h;
        if (lv_area_get_width(was) != width || lv_area_get_height(was) != height) {   /* resized: the reach it drew `was` with */
            record->w = (int16_t) lv_area_get_width(was);
            record->h = (int16_t) lv_area_get_height(was);
            reach = tree_reach_drawn(at);
            record->w = width;
            record->h = height;
        }
        lv_area_increase(was, reach, reach);
        bool apart = was->x1 > now->x2 || now->x1 > was->x2 || was->y1 > now->y2 || now->y1 > was->y2;   /* strips >= both boxes */
        int32_t edge = apart || cut ? 0 : tree_edge_reach(at, was, now);
        lv_area_t strip[4];
        int strips = edge ? edge_strips(was, now, edge, strip) : 0;
        for (int i = 0; i < strips; i++) tree_inv(&strip[i]);
        if (strips) return;
        tree_inv(was);
    }
    tree_inv(now);
}

/* tree_relayout()'s mark in a record's content length once read: it moved and repainted only its shapes (tree_moved_ink()), so
 * what it holds repaints itself; `CUT`: a box above it did as well and cuts it. */
enum { TREE_MOVED = INT16_MIN, TREE_MOVED_CUT };

/* The entered tree laid out again; what moved and drew repaints where it was and where it is, and what showed in this
 * patch what it paints where it now stands. */
/* @cost O(nodes x (depth + areas x areas + shapes x pts x instr) + inks) per relayout; as tree_layout_all, tree_moved_drew, tree_moved_ink and tree_moved_inv on every record, tree_ink_repaint on each shown; areas <= TREE_INV_MAX */
static void tree_relayout(void)
{
    lv_area_t *was = lumilang_malloc((sizeof(lv_area_t) + sizeof(int16_t)) * s_tree.count);
    int16_t *length_was = was ? (int16_t *) (was + s_tree.count) : NULL;   /* behind the areas: each scroller's content length */
    for (uint16_t at = 0; was && at < s_tree.count; at++) {
        tree_area(&s_tree.n[at], &was[at]);
        length_was[at] = record_get_extent(&s_tree.n[at]);
    }
    tree_layout_all();
    if (!was) tree_copy_moved();   /* compose: nothing to compare, every copy is stale */
    for (uint16_t at = 0; at < s_tree.count; at++) {
        lv_area_t now;
        tree_area(&s_tree.n[at], &now);
        uint16_t parent = s_tree.n[at].parent;
        bool cut = false;   /* by a box above it that moved and repainted only its shapes: elsewhere than it was, though it stood still */
        if (LUMILANG_SHAPES && was && parent != TREE_NONE && length_was[parent] <= TREE_MOVED_CUT) {
            lv_area_t holder;
            tree_area(&s_tree.n[parent], &holder);
            cut = length_was[parent] == TREE_MOVED_CUT || tree_reaches_out(at, &was[at], &was[parent]) || tree_reaches_out(at, &now, &holder);
        }
        if (was && !cut && !memcmp(&was[at], &now, sizeof now)) {
            if (length_was[at] != record_get_extent(&s_tree.n[at])) tree_bar_invalidate(&s_tree.n[at]);   /* a scroller whose content grew or shrank where it stands: its bar's length */
            continue;
        }
        if (!was) {
            tree_moved_inv(at, NULL, &now, false);   /* no room to compare: the root's box, the whole screen */
            break;
        }
        bool kept_size = lv_area_get_width(&was[at]) == lv_area_get_width(&now) && lv_area_get_height(&was[at]) == lv_area_get_height(&now);
        if (!tree_moved_drew(at)) tree_copy_touch(at);   /* compose: the copies holding it are stale all the same */
        else if (kept_size && tree_moved_ink(at, now.x1 - was[at].x1, now.y1 - was[at].y1)) length_was[at] = cut ? TREE_MOVED_CUT : TREE_MOVED;
        else tree_moved_inv(at, &was[at], &now, cut);
    }
    free(was);
    for (uint16_t at = 0; at < s_tree.count; at++) {
        tree_node_t *record = &s_tree.n[at];
        if (!(record_get_press_kind(record) & TREE_JUST_SHOWN)) continue;
        record_set_press_kind(record, (uint8_t) (record_get_press_kind(record) & ~TREE_JUST_SHOWN));
        if (tree_shown_up(at)) tree_ink_repaint(at);
    }
}

/* ------------------------------------------------------------------------------------------ a page hidden again -- */

/* Record `at` about to show: a page (page_of()) marks where the lists end (tree_cut cuts back to it); any other part
 * ends the mark of the page shown last unless it is one of that page's records. */
/* @cost O(len + marks) per show; as page_of, marks = the 14 counts */
static void tree_page_note(uint16_t at, lumiv_t node, bool grown)
{
    page_t page;
    if (s_tree.page && at >= s_tree.page_mark.mark.count) return;
    s_tree.page = 0;
    if (grown || !page_of(node, &page)) return;
    s_tree.page = (uint16_t) (at + 1u);
    for (unsigned list = 0; list < sizeof s_tree_marked / sizeof s_tree_marked[0]; list++)
        s_tree.page_mark.count[list] = *(const uint16_t *) (const void *) ((const char *) s_tree_now + s_tree_marked[list]);
}

/* ------------------------------------------------------------------------------------------------ a first show -- */

/* What tree_show() reads in: record `at`'s own node, the entry it adds to a side list kept in record order moved to
 * its place there (its record lies before those of later records), then its children at the records' end. */
/* @cost O(nodes x classes x items x keys + hosts + readings + copies + clips) per show; nodes = the record's subtree, as tree_read, tree_children and tree_side_place */
static bool tree_show_read(ctx_t *c, uint16_t at, lumiv_t node)
{
    uint16_t hosts = s_tree_kinds.count, readings = s_tree_kinds.readings, clips = s_tree.clip_count;
#if LUMILANG_CACHE_PART   /* an image with no cache part keeps no copy (tree_copy_read) */
    uint16_t copies = s_tree.copy_count;
#endif
    bool read = tree_read(c, at, node, s_tree.n[s_tree.n[at].parent].kind);
    if (s_tree_kinds.count > hosts) tree_side_place(s_tree_kinds.host, sizeof s_tree_kinds.host[0], s_tree_kinds.count);
    if (s_tree_kinds.readings > readings) tree_side_place(s_tree_kinds.reading, sizeof s_tree_kinds.reading[0], s_tree_kinds.readings);
#if LUMILANG_CACHE_PART
    if (s_tree.copy_count > copies) tree_side_place(s_tree.copy, sizeof s_tree.copy[0], s_tree.copy_count);
#endif
    if (s_tree.clip_count > clips) tree_side_place(s_tree.clip, sizeof s_tree.clip[0], s_tree.clip_count);
    return read && tree_children(c, at, node);
}

/* The records from the tree's root down to `at`, itself counted: the depth what a later show adds nests under. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH records */
static uint8_t tree_depth_of(uint16_t at)
{
    uint8_t depth = 0;
    for (; at != TREE_NONE; at = s_tree.n[at].parent) depth++;
    return depth;
}

/* Record `at`, hidden since the build, shows for the first time (`grown`: its list in place reads its new rows,
 * tree_rows_more): read as the build would have (tree_show_read) in the scope and repeat instance `patch` holds, with
 * the size classes a later build has on the object path (gate_build()); then the records are fitted, its looks stand
 * and its stops are marked. False: a limit, a picture or an eased value turned it back, counted by name; the record
 * stays hidden on this tree, the patch fails and the document is built again. */
/* @cost O(nodes x classes x items x keys + records x anims + looks x entries x tracks x entries x sets) per show; nodes = the record's subtree, records = the tree's, as tree_show_read, tlook_binds and tree_scrolls_moved; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_show(const ctx_t *patch, uint16_t at, lumiv_t node, uint32_t now, bool grown)
{
    ctx_t context = *patch, *c = &context;
    c->record = true;   /* a tree is a screen's */
    c->cls_valid = false;
    surface_classes(&c->active);
    const tree_node_t *was = s_tree.n;
    uint16_t records = s_tree.count;
    unsigned refused = s_memory_refused;
    tree_page_note(at, node, grown);
    s_tree_showing = true;
    s_tree.n[at].bound &= (uint16_t) ~TREE_UNBUILT;
    s_ease_missed = false;
    s_tree_depth = tree_depth_of(at);   /* what it adds nests under its records: LUMILANG_MAX_DEPTH holds here too */
    s_tree_read = 0;
    bool shown = grown ? tree_rows_more(c, at, node) : tree_show_read(c, at, node);
    s_tree_depth = 0;
#if !TREE_PARTS_ALL_KEPT   /* not a C test: the statement alone moves tree_show()'s code on esp32s3 */
    shown = tree_parts_kept() && shown;   /* asked whatever turned it back, as tree_build() asks */
#endif
    if (shown && s_ease_missed) {   /* kinds: an eased value's slot is made by a build alone (gate_build()'s "ease") */
        tree_refused("ease");
        shown = false;
    }
    if (shown && c->in_repeat && s_tree.count > records) shown = tree_frame_note(c, records, s_tree.count);   /* shapes: what came is read in the record's instance */
    s_tree_showing = false;
    tree_records_fit();
    if (s_tree.n != was) tree_scrolls_moved(was, records);
    if (s_memory_refused != refused) {
        if (shown) tree_refused("memory");
        shown = false;
    }
    if (!shown) {
        s_tree.n[at].flags |= TF_HIDDEN;
        s_tree.n[at].bound |= TREE_UNBUILT | TREE_SHOW_REFUSED;
        s_tree.page = 0;
        return false;
    }
    if (record_get_look(&s_tree.n[at]) && !grown) tlook_binds(c, &s_tree.n[at], now);
    for (uint16_t added = records; added < s_tree.count; added++) {
        if (!record_get_look(&s_tree.n[added])) continue;
        uint32_t noted = tree_keys_open();   /* the keys a look reads are its record's, not the page's that shows */
        tlook_binds(c, &s_tree.n[added], now);
        tree_keys_close(added, noted);
    }
    tree_focus_shown(c, at, records);   /* focus: the stops among what came */
    return true;
}

/* A label's or a button's text read again; a label whose size moved lays the tree out again. */
/* @cost O(program + len + nodes x areas x areas) per record; as tree_text and tree_text_size */
static bool tree_patch_text(ctx_t *c, tree_node_t *r, lumiv_t node, bool *relayout)
{
    lv_point_t was = { 0, 0 };
    if (!tree_text(c, r, node, r->kind == TK_LABEL ? &was : NULL)) return false;
    if (r->kind == TK_LABEL) {
        lv_point_t size = tree_text_size(r);
        *relayout |= was.x != size.x || was.y != size.y;
    }
    return true;
}

/* Whether what the layout reads of `r` differs from `was` and its layout block from `lay_was`. */
static bool tree_box_differs(const tree_node_t *r, const tree_node_t *was, const tree_lay_t *lay_was)
{
    if (memcmp(&r->w_spec, &was->w_spec, 6 * sizeof r->w_spec) || memcmp(&r->padding, &was->padding, 2 * sizeof r->padding + 2)) return true;   /* the sizes and their bounds; the padding, gap, border and grow */
    if (record_get_justify(r) != record_get_justify(was) || record_get_align(r) != record_get_align(was) || record_get_font(r) != record_get_font(was)) return true;
    if (((r->flags ^ was->flags) & (TF_WRAP | TF_SCROLL_X | TF_SCROLL_Y)) || record_get_layout(r) != record_get_layout(was)) return true;   /* a lane comes or goes with its scroll */
    return record_get_layout(r) && memcmp(&s_tree.lay[record_get_layout(r) - 1], lay_was, sizeof *lay_was) != 0;
}
_Static_assert(offsetof(tree_node_t, max_h) == offsetof(tree_node_t, w_spec) + 5 * sizeof(int16_t) && offsetof(tree_node_t, grow) == offsetof(tree_node_t, padding) + 2 * sizeof(int16_t) + 1,
               "tree_box_differs compares these fields as two spans: a field moved out of either needs its own compare");

/* Whether what `r` paints differs from `was` and its paint block from `keys_was`; a fill's recipe is read in place and
 * is not compared: it counts as moved. */
static bool tree_keys_differ(const tree_node_t *r, const tree_node_t *was, const tree_paint_t *keys_was)
{
    if (tree_paint_differs(r, record_get_background(was), record_get_color(was), record_get_background_opacity(was), record_get_font(was), record_get_radius(was)) || record_get_paint(r) != record_get_paint(was)) return true;
    if (!record_get_paint(r)) return false;
#if FILL_KEYS_READ
    if (s_tree.paint[record_get_paint(r) - 1].fill) return true;
#endif
    return memcmp(&s_tree.paint[record_get_paint(r) - 1], keys_was, sizeof *keys_was) != 0;
}

/* A box's, a label's or a button's paint read from nothing, as a build reads it into a new record. */
/* @cost O(classes + nodes x tracks) per read; as tree_paint */
static void tree_repaint(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    r->state &= (uint8_t) ~TST_OWN_COLOR;
    record_set_background_opacity(r, LV_OPA_TRANSP);
    record_set_font(r, 0);
    tree_paint(c, r, node);
}

/* Record `at`'s own keys read again as its build read them (tree_read), all but what its kind keeps beside it: its
 * sizes, spacing, paint and what layout reads, from the classes it has now. `*relayout`: a box input moved; `*painted`:
 * what it draws did. False: a kind whose build keeps more beside it (a picture, a value, a group, a ring), or a
 * layout the records do not lay out; the caller builds the document again. */
/* @cost O(classes x keys + children x (texts + instr)) per record; as tree_sizes, tree_paint and tree_layout_read */
static bool tree_reread(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout, bool *painted)
{
    tree_node_t *r = &s_tree.n[at], was = *r;
    bool boxed = r->kind <= TK_BUTTON;   /* a line's or a polygon's paint is its line's (tree_line_patch) */
    if (!boxed && (!TK_SHAPE_KIND(r->kind) || (s_tree.marks & TREE_BOX_PAINT))) return false;   /* paint: one a class paints a box under is built again */
    tree_paint_t keys_was = record_get_paint(r) ? s_tree.paint[record_get_paint(r) - 1] : (tree_paint_t) { 0 };
    tree_lay_t lay_was = record_get_layout(r) ? s_tree.lay[record_get_layout(r) - 1] : (tree_lay_t) { 0 };
    if (record_get_layout(r)) {   /* a two-way scroller keeps where it is on its other axis, as on the slot's */
        tree_lay_t *lay = &s_tree.lay[record_get_layout(r) - 1];
        *lay = (tree_lay_t) { .wrap_w = lay_was.wrap_w };
        if (tree_scrolls_both(r)) lay->other = lay_was.other;
    }
    int pkind = r->parent == TREE_NONE ? -1 : tree_flow_kind(c, r->parent);
    r->flags &= (uint8_t) ~(TF_WRAP | TF_SCROLL_X | TF_SCROLL_Y | TF_SCROLL_LEFT_OUT);   /* a scroll a patch takes away takes its lane with it, as in a build */
    c->cls_valid = false;
    lumiv_t size[2];
    tree_sizes(c, r, node, pkind, size);
    tree_spacing(c, r, node);
    if (r->flags & TF_SCROLL_LEFT_OUT) return false;   /* it scrolls now and the part is left out: built again, and refused */
    if ((r->flags ^ was.flags) & (TF_SCROLL_X | TF_SCROLL_Y)) {
        tree_scroll_off(r);
        if (r->kind == TK_BUTTON) memset(&r->slot, 0, sizeof r->slot);   /* a button's slot turns between its scroller and an empty caption */
    }
    if (tree_scrolls_both(r)) r->justify = (uint8_t) ((r->justify & ~TREE_SLOT_ACROSS) | (was.justify & TREE_SLOT_ACROSS));   /* the axis its slot holds */
    if (boxed) tree_repaint(c, r, node);
#if LUMILANG_FILL && !FILL_PARTS_KEPT
    if (s_part_left_out) return false;   /* a class it has now states a fill part the image leaves out: built again, and refused */
#endif
    if (!tree_layout_read(c, r, node, pkind, size)) return false;
    r = &s_tree.n[at];
    bool moved = tree_box_differs(r, &was, &lay_was);
    *relayout |= moved;
    *painted = moved || tree_keys_differ(r, &was, &keys_was);
    return true;
}

/* Record `at`, whose `class` names another class by the state than it was read with: read again from the classes it
 * has now (tree_reread), its picks kept anew, its shadow and its line's classes with them; repainted where what it draws
 * moved. False: it is not read again in place (a kind that keeps more beside it, a class that can bring a `while`, whose
 * looks only a build reads), and the document is built again. */
/* @cost O(classes x keys + refs x (program + keys) + children x texts) per record; as tree_reread, tree_picks_read, tree_pick_looks and tree_line_patch */
static bool tree_pick_reread(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout)
{
    bool painted = false;
    if (tree_route_up() || tree_pick_looks(c, patched(c, node, LUMIK_CLASS), 0) || !tree_reread(c, at, node, relayout, &painted)) return false;   /* motion: a route keeps the elements it found */
    tree_picks_read(c, &s_tree.n[at], node);
    tree_compose_patch(c, at, node);   /* compose: the shadow the classes it has now state */
    if (TK_SHAPE_KIND(s_tree.n[at].kind)) tree_line_patch(c, at, node, true, false);   /* shapes: its line's classes */
    if (painted) tree_invalidate(&s_tree.n[at], 0);
    c->cls_valid = false;
    return true;
}

/* Record `at`'s `hidden` read again; where it moved the tree is laid out again, and the record's flows stop as it hides
 * and start over as it shows (motion). False: a route is up, which keeps the elements it found: only a build routes
 * again. */
/* @cost O(texts + instr + nodes x log hosts) per record; as tree_hidden and tree_flows_gate */
static bool tree_hidden_patch(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout)
{
    if (!(s_tree.n[at].bound & TREE_READS_HIDDEN)) return true;   /* a `hidden` that reads no state stays */
    if (tree_parked(at)) return true;   /* a list's row past its array's end or its window stays hidden */
    if (!tree_hidden(c, &s_tree.n[at], node)) return true;
    *relayout = true;
    if (tree_route_up()) return false;
    tree_flows_gate(at);
    return true;
}

/* A state change at a record not read yet: its `hidden` alone is read; turned off, the record shows for the first time
 * (tree_show), read from the classes it has now, and the tree is laid out again; a `grown` list's new rows likewise.
 * False: that show was turned back, or a route is up and only a build shows it. */
/* @cost O(texts + instr + nodes x classes x items x keys + records x anims) per record; as tree_hidden and tree_show; bounded: tree_show's looks are the shown subtree's */
static bool tree_patch_unbuilt(ctx_t *context, uint16_t at, lumiv_t node, uint32_t now, bool *relayout, bool grown)
{
    if (!grown && !tree_hidden(context, &s_tree.n[at], node)) return true;
    *relayout = true;
    if (s_tree.n[at].bound & TREE_SHOW_REFUSED) {
        s_tree.n[at].flags |= TF_HIDDEN;   /* a show turned back once stays hidden on this tree */
        return false;
    }
    if (tree_route_up()) {   /* motion: with a route up only a build routes again */
        if (!grown) s_tree.n[at].flags |= TF_HIDDEN;   /* hidden still, so the pass that builds again finds `hidden` moved */
        return false;
    }
    if (!grown && tree_page_queue(at, node)) {
        s_tree.n[at].flags |= TF_HIDDEN;   /* read as the walk's last steps (tree_patch_one): what it grows lies before its records */
        return true;
    }
    if (!tree_show(context, at, node, now, grown)) return false;
    if (!grown) record_set_press_kind(&s_tree.n[at], (uint8_t) (record_get_press_kind(&s_tree.n[at]) | TREE_JUST_SHOWN));   /* a grown list drew before: its rows repaint as moved */
    return true;
}

/* A state change at record `at`, what it reads of its classes. With no pick, or a pick held to the figure the record
 * was read with, its classes are the ones it was read with (`*held`): nothing to read. Another figure: a pick that
 * moves in place has its paint read again (`*moved`), a reshaping one its box too (tree_reread); any other, and the
 * record is read again (tree_pick_reread). False: only a build takes it. */
/* @cost O(refs x (program + keys) + classes x keys + children x texts) per record; as tree_picks_fold, tree_pick_reread, tree_paint and tree_reread */
static bool tree_patch_classes(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout, bool *held, bool *moved)
{
    tree_node_t *r = &s_tree.n[at];
    uint16_t picks = record_get_picks(r), fold = picks ? tree_picks_fold(c, patched(c, node, LUMIK_CLASS)) : 0;
    if (TREE_PICKS_LIVE(picks)) {
        fold = picks_live(fold);
        if (fold == picks) {   /* the same classes: their colours, the shadow's among them, read again */
            *moved = tree_paint(c, r, node);
            tree_compose_patch(c, at, node);
            return true;
        }
    }
    *held = fold == picks || !(r->bound & (TREE_PICK_RESHAPE | TREE_PICK_PAINT));
    if (fold == picks) return true;
    if (*held) return tree_pick_reread(c, at, node, relayout);
    record_set_picks(r, fold);
    if (r->bound & TREE_PICK_RESHAPE) return tree_reread(c, at, node, relayout, moved);
    bool hairline_was = tree_hairline(r);
    c->cls_valid = false;   /* a picked class reads the state: resolved again */
    *moved = tree_paint(c, r, node);
    if (tree_hairline(r) != hairline_was) tree_border_read(c, r, node);   /* a paint that brings or drops the hairline moves the border */
    return true;
}

/* controls: a field reads its bound value again; a slider's knob repaints through its reading (tree_reading_moved()). */
/* @cost O(names + chars + areas x areas) per record; as tree_field_patch */
static void tree_control_patch(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (s_tree.n[at].kind == TK_INPUT) tree_field_patch(c, at, node);
}

/* Record `at` hid or showed at a state change: what it paints repaints (a record that paints nothing itself, what its
 * children paint: a screen-filling col swapped for another is its texts, not the screen), on a hide before the patch and
 * on a show once laid out; its looks read the state, and on a show they stand as on a node new to the glass (tlook_reshown()). */
/* @cost O(nodes x tracks + entries x tracks x entries x sets + areas x areas) per flip; as tree_ink_repaint, tlook_binds and tlook_reshown */
static void tree_record_flipped(ctx_t *c, uint16_t at, bool hidden_was, uint32_t now)
{
    tree_node_t *record = &s_tree.n[at];
    if (hidden_was) record_set_press_kind(record, (uint8_t) (record_get_press_kind(record) | TREE_JUST_SHOWN));
    if (!record_get_look(record)) return;
    tlook_binds(c, record, now);
    if (hidden_was) tlook_reshown(s_tree.look[record_get_look(record) - 1], now);
}

/* A state change at record `at`, whose node is `node`: what it reads of the state read again; what moved repaints, a
 * size or a hidden that moved asks for the tree to be laid out again (`*relayout`). */
/* @cost O(classes + len + entries x tracks x entries x sets) per record; as tree_paint, tree_text and tlook_binds; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch_record(ctx_t *c, uint16_t at, lumiv_t node, lumiv_t state, uint32_t now, bool *relayout)
{
    tree_node_t *r = &s_tree.n[at];
    bool hidden_was = r->flags & TF_HIDDEN;   /* kinds: a record that hides or shows where it stays repaints */
    if (!tree_hidden_patch(c, at, node, relayout)) {   /* a route is up, and here only a build routes again */
        s_bound_refused = true;
        return;
    }
    if (record_get_press_kind(r) & TREE_PLACEHOLDER) {   /* kinds: a placeholder reads its `hidden` and nothing else */
        if (hidden_was != (bool) (r->flags & TF_HIDDEN)) tree_invalidate(r, 0);
        return;
    }
    if (!hidden_was && (r->flags & TF_HIDDEN)) tree_ink_repaint(at);   /* before the patch moves what it hides: the glass holds the old places */
    bool held = false, moved = false;
    if (!tree_patch_classes(c, at, node, relayout, &held, &moved)) {
        s_bound_refused = true;
        return;
    }
    r = &s_tree.n[at];
    if (r->bound) moved |= tree_bound_patch(c, r, node, relayout);   /* values: the bound keys read again */
    if (r->bound & TREE_READS_TEXT) moved |= tree_patch_text(c, r, node, relayout);   /* a label's or a caption's text that reads the state */
    tree_control_patch(c, at, node);
    tree_kind_patch(c, at, node, state, !held);   /* kinds: a group's bindings, a bar's or a slider's value */
    arc_look_rebase(r, held);
    if ((r->bound & TREE_READS_STATES) && tree_states(c, r, node, true)) {
        moved = true;
        tlook_wake(r);   /* a built-in's state moved: its block, if it has none */
    }
    if (tree_layout_patch(c, r, node)) *relayout = true;
    if (hidden_was != (bool) (r->flags & TF_HIDDEN)) tree_record_flipped(c, at, hidden_was, now);
    else if (record_get_look(r) && s_ease_mode != EASE_FRAME) tlook_binds(c, r, now);   /* a sweep's frame moves no look: looks read the state at a patch */
    if (moved) tree_invalidate(r, 0);
}

/* Whether a finger's or a server's pass (s_wr_on) moved none of the key buckets `record` is known to read. */
/* @cost O(members + unknowns) per record; as write_mask, at a pass's first call */
static bool tree_keys_missed(const tree_node_t *record)
{
    uint32_t keys = s_wr_on ? record_get_keys(record) : 0u;
    return keys && !(keys & write_mask());
}

/* Whether a finger's or a server's pass (s_wr_on) passes record `at` over: the key buckets its patches read (`keys`,
 * as patch_keyed() has an entry's) miss every bucket the pass moved; its hosted group alone reads on, by its own keys.
 * Never a record whose keys are not known (0), nor a control a finger moves (a slider, a toggle, an arc), which the
 * state puts back whatever moved (kind_read_by_server()). Verifying (a test) reads it anyway. @req UI-57 */
/* @cost O(members + unknowns + log hosts + shapes x ptx x instr) per record; as write_mask, at a pass's first call, and tree_group_patch */
static bool tree_passed_over(uint16_t at, lumiv_t state)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!tree_keys_missed(r)) return false;
    if (r->kind == TK_SLIDER || r->kind == TK_TOGGLE || r->kind == TK_ARC) return false;
    const line_draw_t *line = r->kind == TK_LINE && s_server_pass ? tree_line_of(at) : NULL;
    if (line && line->trend_val) return false;   /* a trend samples every server pass (kind_read_by_server()) */
    LUMILANG_COUNT(s_keys_skipped++);
    if (s_keys_verify) return false;
    if (r->kind == TK_SHAPES) tree_group_patch(at, state);
    return true;
}

/* List `at`, realised as it scrolls, patched in place: its length read anew, and the item that led its view in `was`
 * (the state replaced) leads it again, found by its `key` or `id` (else by index), as a new tree keeps it
 * (tree_scroll_keep()); its slots read in the patch's state. True: its window moved. @req HA-2 */
/* @cost O(items x keys + slots x nodes x (classes + len + entries x tracks x entries x sets)) per list patched; as tree_key_index and tree_list_put */
static bool tree_list_follow(ctx_t *context, lumiv_t was, uint16_t at, lumiv_t node)
{
    tree_virt_t *list = tree_virt_of(at);
    if (!list || !list->pitch) return false;
    const tree_node_t *record = &s_tree.n[at];
    lumiv_t each = lumiv_get_out(node, LUMIK_EACH), items = bound(context, each);
    ctx_t before = *context;
    before.state = was;
    bool paged;
    int margin, count = LV_MIN(lumiv_is_arr(items) ? (int) lumiv_len(items) : 0, each_params(each, &paged, &margin));
    int first = list->pub.view_first, counted = list->pub.items;
    lumilang_virt_state_t view = tree_virt_state(list, record);
    int32_t at_px = LV_ABS(record_get_scroll(record)), into = at_px - first / view.items_per_line * view.pitch;
    list->pub.items = count;
    int32_t lead = tree_list_lead(list, record, tree_key_index(items, tree_item_key(lumiv_at(bound(&before, each), (unsigned) first)), first), into);
    if (lead == at_px && count == counted) return false;
    tree_list_put(context, at, lead);
    return true;
}

/* Whether a list's entry `at` (its record first), the first past a page's mark, is none or one of the page's records':
 * the repeat frames, appended and never filed in record order. */
static bool tree_side_past(const void *list, size_t stride, uint16_t at, uint16_t count, uint16_t before)
{
    return at >= count || *(const uint16_t *) (const void *) ((const char *) list + at * stride) >= before;
}

/* Whether a side list kept in record order holds, of the records before `before`, only `mark` entries besides those of
 * the page record `page`, which its show filed in record order (tree_side_place); `cut`: those moved past the others,
 * where the page's cut takes them with its records' own. */
/* @cost O(own x count x stride) per list; own <= count <= TREE_MAX, stride <= 24 B; bounded: own is the page record's entries only, each moved once past the others */
static bool tree_side_own(void *list, size_t stride, uint16_t mark, uint16_t count, uint16_t page, uint16_t before, bool cut)
{
    uint16_t older = 0, own = 0, first = 0;
    for (; older < count; older++) {
        uint16_t record = *(const uint16_t *) (const void *) ((const char *) list + older * stride);
        if (record >= before) break;
        if (record == page && !own++) first = older;
    }
    if (older - own != mark) return false;
    for (; cut && own; own--)
        for (uint16_t at = (uint16_t) (first + 1u); at < older; at++) tree_side_swap((char *) list + at * stride, stride);
    return true;
}

/* Where a tree holds each side list kept in record order, its count, and its count in a page's mark. */
typedef struct { uint16_t list, count, mark, stride; } tree_side_t;
static const tree_side_t s_tree_sides[] = {
    { offsetof(tree_t, kinds.host), offsetof(tree_t, kinds.count), offsetof(tree_page_t, hosts), sizeof(tree_host_t) },
    { offsetof(tree_t, kinds.reading), offsetof(tree_t, kinds.readings), offsetof(tree_page_t, mark.readings), sizeof(tree_reading_t) },
#if LUMILANG_CACHE_PART
    { offsetof(tree_t, copy), offsetof(tree_t, copy_count), offsetof(tree_page_t, copies), sizeof(struct tree_copy) },
#endif
#if LUMILANG_SHADOW
    { offsetof(tree_t, shadow), offsetof(tree_t, shadow_count), offsetof(tree_page_t, shadows), sizeof(struct tree_shadow) },
#endif
    { offsetof(tree_t, clip), offsetof(tree_t, clip_count), offsetof(tree_page_t, clips), sizeof(uint16_t) },
};

/* Whether all past `mark` is page `page`'s, once its own side entries are past it (`cut`: moved there): the records and
 * blocks past it are, as only the page's show grew a list since (tree_page_note, tree_block_add). */
/* @cost O(own x count x stride) per page; as tree_side_own, over the side lists of s_tree_sides */
static bool tree_page_owns(const tree_page_t *mark, uint16_t page, bool cut)
{
    uint16_t before = mark->mark.count;
    const char *tree = (const char *) s_tree_now, *marks = (const char *) mark;
    for (unsigned at = 0; at < sizeof s_tree_sides / sizeof s_tree_sides[0]; at++) {
        const tree_side_t *side = &s_tree_sides[at];
        if (!tree_side_own(*(void *const *) (const void *) (tree + side->list), side->stride, *(const uint16_t *) (const void *) (marks + side->mark),
                           *(const uint16_t *) (const void *) (tree + side->count), page, before, cut))
            return false;
    }
    return tree_side_past(s_tree_shapes.frame, sizeof *s_tree_shapes.frame, mark->frames, s_tree_shapes.frames, before);
}

/* The page shown last, hidden now, back to unbuilt (UI-15: a page is not kept): what it painted repaints, its records and
 * all they hold go (tree_cut), and its next show reads it as the first did. False: a side entry of another record came
 * past its marks, and it stays built, its mark kept. @req UI-15 */
/* @cost O(nodes x anims + looks + hosts x (dyn x ptx) + icons + blocks x masks) per page; as tree_ink_repaint and tree_cut */
static bool tree_unbuild(void)
{
    tree_page_t mark = s_tree.page_mark;
    uint16_t at = (uint16_t) (s_tree.page - 1u);
    mark.mark.lay = (uint16_t) LV_MAX(record_get_layout(&s_tree.n[at]), mark.mark.lay);   /* its own box, which its parent's layout asks */
    if (!tree_page_owns(&mark, at, false)) return false;
    tree_ink_repaint(at);   /* before the cut reorders the hosts its groups are found in */
    tree_page_owns(&mark, at, true);
    s_tree.page = 0;
    tree_node_t *page = &s_tree.n[at];
    if (record_get_look(page) > mark.look) record_set_look(page, 0);   /* its own block, which the cut then frees */
    tree_cut(&mark);
    if (record_get_paint(page) > mark.paint) record_set_paint(page, 0);
    if (page->zone > mark.grab) page->zone = 0;
    if (page->keys >= TREE_KEYS_SLOT && page->keys - TREE_KEYS_SLOT >= mark.key_sets) page->keys = 0;   /* its slot went: read again */
    page->first = TREE_NONE;
    page->bound |= TREE_UNBUILT;
    const tree_node_t *was = s_tree.n;
    tree_records_fit();
    if (s_tree.n != was) tree_scrolls_moved(was, s_tree.count);
    tree_lists_fit();
    return true;
}

/* Before the walk: the page shown last, hidden by this state, goes (tree_unbuild), so the page the walk shows in its
 * place takes the records' end again; a pass that moved none of its keys keeps it unread. Kept, it hides in the walk
 * as any part does. True: it went. */
/* @cost O(texts + instr + frames + nodes x anims + looks + hosts x (dyn x ptx) + icons + blocks x masks) per patch; as tree_hidden, tree_frame_enter and tree_unbuild */
static bool tree_page_leave(ctx_t *c)
{
    if (!s_tree.page || tree_route_up()) return false;   /* motion: a route keeps the elements it found */
    uint16_t at = (uint16_t) (s_tree.page - 1u);
    tree_node_t *r = &s_tree.n[at];
    if (tree_keys_missed(r)) return false;   /* its `hidden` reads no key the pass moved */
    scope_read_in(c, r->scope);
    repeat_scope_t frame = tree_frame_enter(c, at);
    bool went = tree_hidden(c, r, lumiv_at_scope(c->doc, r->node, r->scope)) && tree_unbuild();
    repeat_scope_swap(c, &frame);
    if (!went) s_tree.n[at].flags &= (uint8_t) ~TF_HIDDEN;
    return went;
}

/* The record a walk over `records` reads at step `step`: past the last, the `*pages` pages it showed, in turn (then
 * full, so each shows); TREE_NONE past those. */
static uint16_t tree_walk_at(uint16_t step, uint16_t records, uint16_t *pages)
{
    if (step == records) {
        *pages = s_page_show_count;
        s_page_show_count = TREE_PAGE_SHOWS;
    }
    return step < records ? step : step < records + *pages ? s_page_shows[step - records] : TREE_NONE;
}

/* The pages the build met shown (tree_hidden), shown now as a walk's last steps show them, so the last is at the
 * records' end and marked (tree_page_note); tree_build puts the scope back. False: a show turned back, which refuses
 * the build. @req UI-15 */
/* @cost O(pages x nodes x classes x items x keys + pages x records x anims + pages x looks x entries x tracks x entries x sets) per build; as tree_show, once per page; bounded: pages <= TREE_PAGE_SHOWS, entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_pages_show(ctx_t *context)
{
    if (!s_page_show_count) return true;
    uint32_t now = lv_tick_get();
    bool shown = true;
    for (uint8_t page = 0; page < s_page_show_count && shown; page++) {
        uint16_t at = s_page_shows[page];
        tree_node_t *record = &s_tree.n[at];
        record->flags &= (uint8_t) ~TF_HIDDEN;   /* as tree_hidden reads it: its build read it shown */
        record->bound |= TREE_READS_HIDDEN;
        scope_read_in(context, record->scope);
        uint32_t noted = tree_keys_open();   /* its own reads: no trial noted them */
        shown = tree_show(context, at, lumiv_at_scope(context->doc, record->node, record->scope), now, false);
        tree_keys_close(at, noted);
    }
    s_page_show_count = 0;
    return shown;
}

/* A build that turns back is counted by a name, whatever turned it: memory when the pool refused since `refused`. */
/* @cost O(reasons x len) per call; as tree_refused */
static void tree_turned_back(unsigned refused)
{
    if (!s_tree_reasons.count) tree_refused(s_memory_refused != refused ? "memory" : "unnamed");
}

/* A tree of its own on the layers (`layered`) or the screen: false when a limit refused the build, its
 * reason filed. The screen's tree takes the refresh at once and the whole glass is drawn again. */
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_add, tree_layout_all and tree_settle; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_build(ctx_t *c, bool layered, lumiv_t root, uint8_t marks)
{
    if (!LUMILANG_DIRECT_DISPLAY && lv_display_get_default() && tree_refr_double_direct(lv_display_get_default())) {   /* the part is left out: refused by name @req UI-208 */
        tree_reason_once("part", "direct-display");
        return false;
    }
    tree_t *tree = tree_new(c->doc, layered);
    if (!tree) {
        tree_refused("memory");
        return false;
    }
    tree->marks = marks;
    tree_t *was = tree_enter(tree);
    uint16_t scope = c->fs, read = 0;
    unsigned refused = s_memory_refused;
    s_tree_tried.record = s_tree_tried.dropped = 0;
    s_tree_read = 0;
    uint32_t layers = c->rep->layers;
    bool built = tree_open() && tree_add(c, root, TREE_NONE, -1) >= 0
        && (!c->record || tree_layers_add(c))   /* a sheet's layers: render_tree() names them unbuilt */
        && tree_pages_show(c);   /* last: the last page's records end the tree */
    built = tree_parts_kept() && built;   /* asked whatever turned it back: a part met stays filed for no later build */
    for (uint16_t at = 0; built && at < s_tree.count; at++) {
        read += tree_built(&s_tree.n[at]) && !(record_get_press_kind(&s_tree.n[at]) & TREE_PLACEHOLDER);   /* kinds: a placeholder is no node built, as build_placeholder() counts none */
        if (tree_built(&s_tree.n[at])) tree_percent_count(&s_tree.n[at]);   /* layout: SEC-22 */
    }
    c->fs = scope;
    c->cls_valid = false;
    if (!built) {
        tree_turned_back(refused);
        s_page_show_count = 0;
        tree_drop(tree);
        tree_leave(was);
        return false;
    }
    tree_layout_all();
    read -= tree_virt_settle();   /* a list's slots past its window: no row realised */
    c->rep->nodes += read - 2u * (c->rep->layers - layers);   /* a record not read yet is no node built, as a hidden node's object is none; layers: nor is a layer's scrim or sheet */
    tree_settle(c);
    c->fs = scope;
    c->cls_valid = false;
    if (s_n_keep) tree_scroll_restore(c);
    tree_screen_take(tree);
    tree_leave(was);
    return true;
}

/* render_tree()'s build in the records-only build: the document whole from records on the screen or the layers
 * (`layered`, `record` false), or false with its reasons filed (tree_refusal()): no root, a kind the records do not
 * draw, a limit. The document is walked once before a record is built (tree_walk_document()). A tree left from a
 * document no longer held, the screen's or a sheet's, or the screen's when the screen is built, goes first; the same screen built again first
 * keeps its looks as the glass shows them (tlook_carry_take). */
/* @cost O(trees x nodes + trees x looks x (node_sets + tracks) + nodes x (classes x items x keys) + looks x entries x tracks x entries x sets) per build; as tree_drop, tlook_carry_take, tree_walk_document and tree_build; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_whole(ctx_t *c, bool layered, lumiv_t doc, lumiv_t root, bool record)
{
    bool whole = lumiv_ok(root);
    if (whole && record && !s_trig_fresh) tlook_carry_take();
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if ((!layered && !tree->layered) || (tree->doc != s_doc_owned && !sheet_holding(tree->doc))) tree_drop(tree);
    }
    tree_reasons_reset();
    if (!whole) {
        tree_reason_once("doc", "no-root");
        return false;
    }
    if (!LUMILANG_COMPONENTS && lumiv_ok(lumiv_get(doc, LUMIK_COMPONENTS))) {   /* the part is left out @req UI-208 */
        tree_reason_once("part", "components");
        return false;
    }
#if !LUMILANG_GLOBALS
    if (lumiv_ok(lumiv_get(doc, LUMIK_GLOBALS))) return tree_reason_once("part", "globals"), false;   /* the part is left out @req UI-208 */
#endif
    s_kind_done = 0;   /* looks: the theme the built-ins' rows read may have moved */
    bool built = tree_build(c, layered, root, tree_walk_document(c, doc, root));
    if (s_n_carry) look_carry_drop();   /* looks: what the build did not take back is spent */
    return built;
}

/* Row `row` of a list in place parked past its array's end (`parked`), what it painted repainting now, or shown again
 * where the array grew back, repainting once laid out. True: it moved. */
/* @cost O(nodes x tracks + areas x areas) per row; as tree_ink_repaint */
static bool tree_row_park(uint16_t row, bool parked)
{
    tree_node_t *r = &s_tree.n[row];
    if (parked == (bool) (r->bound & TREE_ROW_PARKED)) return false;
    if (parked && tree_shown_up(row)) tree_ink_repaint(row);
    r->bound ^= TREE_ROW_PARKED;
    r->flags = (uint8_t) (parked ? r->flags | TF_HIDDEN : r->flags & ~TF_HIDDEN);
    if (!parked) record_set_press_kind(r, (uint8_t) (record_get_press_kind(r) | TREE_JUST_SHOWN));
    return true;
}

/* List `at`'s rows held to the `listed` its array asks (tree_rows_listed()): a list in place shows its first rows and
 * parks the rest (tree_row_park()), so a shorter array stays a patch (SPEC section 6, Lists: a length change is a state
 * update). 1: more items than rows, which a patch reads in (tree_rows_more); -1: a list realised as it scrolls whose
 * count moved, which only a build takes; 0: else, `*relayout` set where a row parked or showed. @req HA-2 */
/* @cost O(rows x (nodes x tracks + areas x areas)) per list; rows <= LUMILANG_EACH_ITEMS, as tree_row_park */
static int tree_rows_fit(uint16_t at, int listed, bool *relayout)
{
    if (listed < 0) return 0;
    bool scrolls = tree_virt_of(at);
    int rows = 0;
    for (uint16_t row = s_tree.n[at].first; row != TREE_NONE; row = s_tree.n[row].next, rows++)
        if (!scrolls) *relayout |= tree_row_park(row, rows >= listed);
    if (scrolls) return rows == listed ? 0 : -1;
    return rows < listed;
}

/* Every record of the entered tree that reads the state, read again (tree_patch_record); one not read yet reads its
 * `hidden` and is read whole when that turns off (tree_patch_unbuilt); one the pass moved no key of is passed over
 * (tree_passed_over) until a `hidden` has moved (`woke`), as what lies under a part that shows starts with it. The
 * pages it shows are its last steps, so the last is at the records' end. What a first show adds is as its build left
 * it, its looks snapped as a build's are. */
/* @cost O(nodes x (classes + len + entries x tracks x entries x sets)) per patch; nodes <= TREE_MAX, as tree_passed_over, tree_patch_record, tree_patch_unbuilt and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch_one(lumiv_t was)
{
    ctx_t context = tree_ctx(), *c = &context;
    lumiv_t state = context.state;   /* the pass's own: the screen and a sheet hold it from the pass's start */
    surface_classes(&context.active);   /* a key a `when` patches is read patched, as the build read it */
    uint32_t now = lv_tick_get();
    bool relayout = tree_page_leave(c), woke = false;   /* a page that went leaves no record to wake: only a hide in the walk wakes the rest */
    uint16_t records = s_tree.count, looks = s_tree.n_look, pages = 0;
    for (uint16_t step = 0, at; (at = tree_walk_at(step, records, &pages)) != TREE_NONE; step++) {
        if (!(s_tree.n[at].flags & TF_DYN) || (!woke && tree_passed_over(at, state))) continue;
        uint32_t noted = tree_keys_open();
        bool hidden = s_tree.n[at].flags & TF_HIDDEN;
        lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
        scope_read_in(c, s_tree.n[at].scope);
        repeat_scope_t frame = tree_frame_enter(c, at);   /* shapes: the repeat instance it was built in */
        int moved = s_tree.n[at].bound & TREE_LIST ? tree_rows_fit(at, tree_rows_listed(c, &s_tree.n[at], node), &relayout) : 0;
        bool built = tree_built(&s_tree.n[at]);
        if (moved < 0) s_bound_refused = true;   /* a list realised as it scrolls whose count moved: only a build takes it */
        else if (built) {
            tree_patch_record(c, at, node, state, now, &relayout);
            if (s_tree.n[at].flags & (TF_SCROLL_X | TF_SCROLL_Y)) relayout |= tree_list_follow(c, was, at, node);
        }
        if (moved >= 0 && (moved || !built) && !tree_patch_unbuilt(c, at, node, now, &relayout, moved > 0)) s_bound_refused = true;
        repeat_scope_swap(c, &frame);
        tree_keys_close(at, noted);
        woke |= hidden != (bool) (s_tree.n[at].flags & TF_HIDDEN);
    }
    s_page_show_count = 0;
    if (tree_layers_moved(c)) s_bound_refused = true;   /* layers: one came or went: only a build shows or dismisses it */
    tlook_test_arm();   /* looks: the host's test hook, once the first build has its states */
    tlook_states(now);
    tree_looks_snap(looks, s_tree.n_look);   /* what a first show added is new to the glass */
    if (relayout) tree_relayout();
}

/* ------------------------------------------------------------------------------------------- a list's window moved -- */

/* List slot `frame` bound to `item`: its frame says the item, every record of its run that reads the state reads it in
 * that item (tree_patch_record()), its looks stand as new to the glass and no focus stays: no state travels. */
/* @cost O(nodes x (classes + len + entries x tracks x entries x sets)) per slot; nodes = the slot's run, as tree_patch_record */
static void tree_virt_bind(ctx_t *c, tree_frame_t *frame, int item, uint32_t now, bool *relayout)
{
    if (frame->packed == tree_row_pack(item)) return;
    frame->packed = tree_row_pack(item);
    for (uint16_t at = frame->first; at < frame->end; at++) {
        tree_node_t *r = &s_tree.n[at];
        r->state &= (uint8_t) ~TST_FOCUSED;
        if (r->flags & TF_DYN) {
            lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
            scope_read_in(c, r->scope);
            repeat_scope_t entered = tree_frame_enter(c, at);
            tree_patch_record(c, at, node, c->state, now, relayout);
            repeat_scope_swap(c, &entered);
        }
        if (record_get_look(&s_tree.n[at])) tree_looks_snap((uint16_t) (record_get_look(&s_tree.n[at]) - 1), record_get_look(&s_tree.n[at]));
    }
}

/* List record `list`'s view and window where it is scrolled to (tree_virt_view()): item i of the window in slot i mod
 * slots, so an item that stays keeps its slot, its looks and its focus; a slot whose item left takes one that came.
 * Slots bind in `reading`'s state (a build's or patch's, not held yet; NULL: the held one), linked in window order, the
 * rest hidden. True: a slot came, went or moved; the caller lays the list out. */
/* @cost O(slots x nodes x (classes + len + entries x tracks x entries x sets)) per call; as tree_virt_bind over the slots */
static bool tree_virt_window(ctx_t *reading, uint16_t list)   // namecheck: ok virt, the prefix of every list-window function
{
    tree_virt_t *v = tree_virt_of(list);
    int was_first = v ? v->pub.real_first : 0;
    if (!tree_virt_view(v) || !v->slots) return false;
    ctx_t held;
    if (!reading) {   /* the screen's state, or a sheet's */
        held = tree_ctx();
        surface_classes(&held.active);   /* as tree_patch_one() reads */
        reading = &held;
    }
    bool relayout = false;
    uint32_t now = lv_tick_get();
    int first = v->pub.real_first, shown = v->pub.real_n, slots = v->slots;
    uint16_t *link = &s_tree.n[list].first, parked = TREE_NONE, *park_end = &parked;
    for (int step = 0; step < slots; step++) {   /* the window's items in order, from the slot of its first */
        int slot = (first + step) % slots;
        tree_frame_t *frame = &s_tree.shapes.frame[v->frame0 + slot];
        uint16_t **end = step < shown ? &link : &park_end;
        if (step < shown) tree_virt_bind(reading, frame, first + step, now, &relayout);
        **end = frame->first;
        *end = &s_tree.n[frame->first].next;
    }
    *park_end = TREE_NONE;
    *link = parked;
    tlook_states(now);
    return tree_virt_park(v) || relayout || was_first != first;
}

/* motion: record `at`, and what it holds, shifted by (dx, dy) where shown; each repaints where it was and where it is. `cut`: a
 * box above it shifted with it, repainted nothing itself and cuts it. */
/* @cost O(nodes x areas x areas) per shift; nodes = the record's subtree, as tree_moved_inv on each */
static void tree_shift(uint16_t at, int32_t dx, int32_t dy, bool cut)
{
    tree_node_t *r = &s_tree.n[at];
    lv_area_t was, now;
    tree_area(r, &was);
    r->x = (int16_t) (r->x + dx);
    r->y = (int16_t) (r->y + dy);
    tree_area(r, &now);
    bool inked = tree_moved_ink(at, dx, dy);
    if (!inked) tree_moved_inv(at, &was, &now, cut);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next)
        if (tree_shown(&s_tree.n[k])) tree_shift(k, dx, dy, inked && (cut || tree_reaches_out(k, NULL, &was)));
}

/* motion: record `at`, whose `at` moved, placed in its box's content as tree_place_box() places it, and what it holds
 * moved with it: an `at` takes it out of its box's flow and measure, so no other box moves (a layout would place every
 * other record where it stands). False for a root, whose box is the screen, and under a flow or a grid: the tree is
 * laid out again. */
/* @cost O(depth + nodes x areas x areas) per move; as tree_shown_up and tree_shift */
static bool tree_at_move(uint16_t at)
{
    tree_node_t *q = &s_tree.n[at];
    const tree_node_t *p = q->parent == TREE_NONE ? NULL : &s_tree.n[q->parent];
    if (!p || p->kind == TK_ROW || p->kind == TK_COL) return false;
    if (!tree_shown_up(at)) return true;   /* not laid out, as tree_layout() passes over it */
    tree_flow_t f = tree_content_flow(p);
    int16_t x = q->x, y = q->y;
    tree_at_place(q, &f);
    int32_t dx = q->x - x, dy = q->y - y;
    q->x = x;
    q->y = y;
    if (dx || dy) tree_shift(at, dx, dy, false);
    return true;
}

/* motion: a frame of the sweep of eased binding `binding` on a tree where an `at` reads one: each record whose `at`
 * names that binding reads it again, its eased coordinate where its slot stands (at_pos(), ease_live()), in its repeat
 * instance; what moved goes to its new place. */
/* @cost O(nodes x (frames + texts + instr) + nodes x areas x areas) per frame; as tree_frame_enter, at_pos, tree_at_move and tree_relayout; bounded: tree_relayout runs once, after the walk */
static void tree_at_eased(ctx_t *c, uint16_t binding)
{
    bool relayout = false;
    for (uint16_t at = 0; at < s_tree.count; at++) {
        tree_node_t *r = &s_tree.n[at];
        if (!tree_built(r) || !record_get_layout(r) || !(s_tree.lay[record_get_layout(r) - 1].flags & TL_AT_EASED)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
        scope_read_in(c, r->scope);
        repeat_scope_t frame = tree_frame_enter(c, at);
        lumiv_t comp[2];
        (void) line_pt_comps(P(c, node, LUMIK_AT), comp);
        bool named = (lumiv_ok(comp[0]) && comp[0].h == binding) || (lumiv_ok(comp[1]) && comp[1].h == binding);   /* else another binding's sweep moves it */
        bool moved = named && tree_layout_patch(c, r, node);
        repeat_scope_swap(c, &frame);
        if (moved && !relayout) relayout = !tree_at_move(at);
    }
    if (relayout) tree_relayout();
}

/* motion: a frame of the sweep of a `repeat.binding` entry read by name, in slot instance `instance` (ease_key()): each
 * record of that instance that reads the state reads it again (tree_patch_record()), so a height, a place or a share
 * reading the name follows the sweep. */
/* @cost O(nodes x (frames + classes + len)) per frame; as tree_frame_enter and tree_patch_record; bounded: a sweep's frame reads no look there */
static void tree_names_eased(ctx_t *context, uint16_t instance, bool *relayout)
{
    uint32_t now = lv_tick_get();
    for (uint16_t at = 0; at < s_tree.count; at++) {
        if (!(s_tree.n[at].flags & TF_DYN) || !tree_built(&s_tree.n[at])) continue;
        lumiv_t node = lumiv_at_scope(context->doc, s_tree.n[at].node, s_tree.n[at].scope);
        scope_read_in(context, s_tree.n[at].scope);
        repeat_scope_t frame = tree_frame_enter(context, at);
        if (context->in_repeat && (uint16_t) ease_key(LUMIS_INDEX(s_tree.n[at].scope), repeat_i_of(context)) == instance)
            tree_patch_record(context, at, node, context->state, now, relayout);
        repeat_scope_swap(context, &frame);
    }
}

/* motion: a frame of the sweep of the eased binding `binding` in slot instance `instance` (ease_exec_cb()): every line
 * record whose `rotate` is that binding reads its turn again, in its repeat instance; a line of another instance
 * reads its own slot and stays. A name's readers (tree_names_eased()) and an eased `at` (tree_at_eased()) move with it. */
/* @cost O(trees x hosts x frames + trees x hosts x ptx x instr + trees x hosts x texts + trees x nodes x (frames + classes + len + areas x areas + shapes x pts x instr)) per frame; hosts = each tree's hosted groups and lines, as tree_frame_enter and tree_line_patch, tree_names_eased and tree_at_eased */
static void tree_turns_eased(uint16_t binding, uint16_t instance)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (tree->dead || tree->layered) continue;   /* a layer has no sweep, and the state read here is the screen's @req SEC-32 */
        tree_t *was = tree_enter(tree);
        ctx_t context = tree_ctx(), *c = &context;
        context.state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
        surface_classes(&context.active);   /* as tree_patch_one() reads */
        for (uint16_t host = 0; host < s_tree_kinds.count; host++) {
            uint16_t at = s_tree_kinds.host[host].record;
            if (!TK_SHAPE_KIND(s_tree_kinds.host[host].kind)) continue;
            lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
            scope_read_in(c, s_tree.n[at].scope);
            if (P(c, node, LUMIK_ROTATE).h != binding) continue;
            repeat_scope_t frame = tree_frame_enter(c, at);
            tree_line_patch(c, at, node, false, false);
            repeat_scope_swap(c, &frame);
        }
        bool relayout = false;
        if (instance & EASE_NAME) tree_names_eased(c, (uint16_t) (instance & ~EASE_NAME), &relayout);
        if (s_tree.eased_at) tree_at_eased(c, binding);   /* layout: an eased `at` */
        if (relayout) tree_relayout();
        tree_leave(was);
    }
}

/* The screen's tree (`screen`), or the layers' trees of the documents no layer holds up, dropped. */
/* @cost O(trees x (hosts x dyn x ptx + layers + nodes + icons + events + looks x (node_sets + tracks))) per call; as layer_holds, tlook_carry_going and tree_drop */
static __attribute__((noinline)) void tree_drops(bool screen)
{
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (screen ? tree->dead || tree->layered : !tree->layered || layer_holds(tree->doc)) continue;
        if (screen) tlook_carry_going(tree);
        tree_drop(tree);
        if (screen) surface_dirty_glass();
    }
}

/* The layers' trees of the documents no layer holds up dropped: none reads the document freed next. */
/* @cost O(trees x (layers + nodes + looks + icons + events + hosts x dyn x ptx)) per call; as tree_drops */
static void tree_layers_drop(void) { tree_drops(false); }

/* @lv-obj-del FJ1 tree_root_hook: lv_obj_remove_flag -> tree_screen_drop */
/* @lv-obj-del SW1 tree_root_hook,tree_unhook: lv_obj_remove_flag lv_obj_add_event_cb lv_obj_remove_event_cb_with_user_data -> tree_screen_drop */
/* The screen's tree let go of by the entry part, which LVGL's DELETE told before: its looks kept for the build that
 * replaces it (tlook_carry_going), the glass owed to what comes next. A layer's tree stays (UI-162). */
/* @cost O(trees x (hosts x dyn x ptx + nodes + looks x (node_sets + tracks))) per call; as tree_drops */
static void tree_screen_drop(void) { tree_drops(true); }

/* @lv-obj-del OL1 layers_back: lv_obj_has_flag lv_obj_get_child_count lv_obj_get_child lv_obj_send_event -> tree_layers_back */
/* layers: Back on a layer (UI-111): the topmost one up goes as a tap on its scrim would, its `on.dismiss` reported, where
 * its `dismiss` is `tap-outside`; false for any other, whose way out is the document's, and with none up. */
/* @cost O(trees x (layers + keys + locals + fp x names + groups x shapes x ptx x instr + depth x sheets + frames)) per back; as tree_modal and tree_scrim_tap over the trees alive */
static bool tree_layers_back(void)
{
    if (!LUMILANG_DOC_LAYERS) return false;
    bool went = false;
    for (tree_t *tree = s_tree_list, *next; tree && !went; tree = next) {
        next = tree->next;
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        ctx_t context = tree_ctx();
        uint16_t modal = tree_modal();
        went = modal && tree_scrim_tap(&context, &s_tree.n[modal]);
        tree_leave(was);
    }
    return went;
}

/* A state change: every tree of `doc` (the screen's, or a layer's: lumilang_layer_patch()) patched in its turn from
 * `replaced` to the state `doc` holds. False: a record met a value only a build can take (values), or a first show was
 * turned back, and the caller builds the document again. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch_one over the trees alive */
static bool tree_patch(const luminode_doc_t *doc, const luminode_doc_t *replaced)
{
    lumiv_t from = replaced ? lumiv_of(replaced, luminode_root(replaced)) : lumiv_none();
    s_bound_refused = false;
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (!tree_live(tree) || tree->doc != doc) continue;
        tree_t *was = tree_enter(tree);
        tree_patch_one(from);
        tree_leave(was);
    }
    return !s_bound_refused;
}
