/* POC, not for merge. The record path, values and events: the forms of `on` and of `motion` a record reads, what a tap
 * or a hold on a record does (its `set` written, its verb reported as the objects report it), and a record's id and verbs
 * as a dump row and a report spell them. Included twice by lumilang_tree.inc: the forms ahead of
 * lumilang_tree_island_cover.inc (TREE_VALUES_COVER), the rest after the looks. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_VALUES_COVER

/* ------------------------------------------------------------------------------------------- the forms of `on` -- */

/* looks: a key of a tap's or a hold's action that belongs to its one-shot motion and not to what the press does: a look
 * (LOOK_KEY) or what times and repeats it. look_collect() makes the entry on both builds. */
/* @cost O(looks) per key; looks = LP__N, 11 */
static bool tree_action_look(int key)
{
    for (uint8_t look = 0; look < LP__N; look++)
        if (LOOK_KEY[look] == key) return true;
    return key == LUMIK_DURATION || key == LUMIK_TIMING_FUNCTION || key == LUMIK_REPEAT || key == LUMIK_ALTERNATE || key == LUMIK_FROM;
}

/* A key a tap's or a hold's action may carry beyond its `emit` and `set`: where to go, or its motion. */
/* @cost O(looks) per key; as tree_action_look */
static bool tree_action_tapped(int key) { return key == LUMIK_NAV || tree_action_look(key); }

/* A verb the drag gesture reports itself (lumilang_drag.inc's drag_verb()): while it moves, at its end, taken away, past its threshold. */
static bool tree_action_dragged(int verb) { return verb == LUMIK_DRAG || verb == LUMIK_DRAG_END || verb == LUMIK_DRAG_CANCEL || verb == LUMIK_THRESHOLD; }

/* What the records do with one action under `on.<verb>`: -1 all of it; else the first key they do not, 0 for a form
 * that is no action. A string is an emit (action_verb()). A tap or a hold writes its `set` and reports its `emit` or
 * `nav`, and plays the one-shot motion its other keys state (tlook_trigger()); a drag's `drag`, `drag-end` and `drag-cancel`
 * report their `emit` and its `threshold` sets and reports, all inside lumilang_drag.inc, which a record's drag runs as the
 * objects' does (lumilang_tree_input_drag.inc). */
/* @cost O(keys x looks) per action; keys <= 16, as tree_action_look */
static int tree_action_miss(int verb, lumiv_t action)
{
    bool tapped = verb == LUMIK_TAP || verb == LUMIK_HOLD, dragged = tree_action_dragged(verb);
    if (!tapped && !dragged && verb != LUMIK_REPEAT) return 0;   /* controls: a run's `set` and `emit` (tree_repeat()) */
    action = lumiv_val(action);   /* a param's value, as lumiv_get() hands it to the press */
    if (!lumiv_ok(action) || lumiv_is_str(action)) return -1;
    if (!lumiv_is_obj(action)) return 0;
    LUMIV_FOREACH(member, action) {
        int key = lumiv_key(member);
        if (key == LUMIK_NONE || key == LUMIK_UNKNOWN || key == LUMIK_EMIT) continue;
        if (key == LUMIK_SET) continue;   /* a tap's, a hold's and a threshold's is written; under a drag's own verbs neither build reads it (drag_verb()) */
        if (tapped && tree_action_tapped(key)) continue;
        return key;
    }
    return -1;
}

/* Whether an action under on.tap or on.hold makes the record take the press: a `set` to write or a verb to report. One
 * that is its motion alone takes none of its own: its one-shot is heard where the record's press goes (tlook_listen()),
 * as look_listen() hears an object's on its control. */
/* @cost O(keys x looks) per action; as tree_action_miss and tree_action_look */
static bool tree_action_fires(lumiv_t action)
{
    if (!lumiv_ok(action) || tree_action_miss(LUMIK_TAP, action) >= 0) return false;
    action = lumiv_val(action);
    bool motion = false;
    if (lumiv_is_obj(action)) LUMIV_FOREACH(member, action) {
        int key = lumiv_key(member);
        if (key == LUMIK_EMIT || key == LUMIK_SET || key == LUMIK_NAV) return true;
        motion |= tree_action_look(key);
    }
    return !motion;
}

/* Whether a node's `motion` names the four-letter kind `word`: `flow`, the one ambient kind a line's record runs, or
 * `none`, a value out of the value role; spelled out, as apply_ambient() reads `flow` (its vocabulary test of `none`
 * does not hold for this value). */
static bool tree_motion_is(lumiv_t motion, const char *word)
{
    unsigned length = 0;
    lumiv_t kind = lumiv_get(motion, LUMIK_KIND);
    const char *name = lumiv_is_obj(motion) && lumiv_is_str(kind) ? lumiv_span(kind, &length) : NULL;
    return name && length == 4 && !memcmp(name, word, 4);
}

#else

/* ------------------------------------------------------------------------------------------------ id and verbs -- */

/* The id a dump row and a report give record `r`: the one the objects' node carries (node_id_of(): the node's,
 * composed in its scope; an instance root's is the instance's); "" with none. Copied into `out`; the answer is the
 * arena's own name where nothing is composed, else `out`. */
/* @cost O(bytes) per call; as node_id_of */
static const char *tree_node_id(ctx_t *context, const tree_node_t *record, char *out, size_t capacity)
{
    scope_read_in(context, record->scope);
    char numbered[LUMILANG_INSTANCE_ID_LEN];
    const char *given = node_id_of(context, lumiv_at_scope(context->doc, record->node, record->scope), numbered);
    const char *part = tree_scrim(record) ? ".scrim" : tree_sheet(record) ? ".sheet" : NULL;   /* layers: named after their layer, as a report and a test's finger name them */
    size_t whole = strlcpy(out, given ? given : "", part ? LV_MIN(capacity, LUMILANG_LAYER_ID_KEEP + 1u) : capacity);
    if (part) strlcat(out, part, capacity);
    return part || !given || given == numbered || whole >= capacity ? out : given;   /* the arena's name lives as long as the document */
}

/* Record `at` if it is still the one that read `node` in `scope`, else NULL: a `set` between may move the records or
 * cut them (a page left). */
static const tree_node_t *tree_record_still(uint16_t at, uint32_t node, uint16_t scope)
{
    bool still = at < s_tree.count && s_tree.n[at].node == node && s_tree.n[at].scope == scope;
    return still ? &s_tree.n[at] : NULL;
}

/* @lv-obj-del FV1 on_tap: lv_obj_has_flag lv_obj_has_state -> tree_fire_report */
/* @lv-obj-del CF1 event_dsc_count,event_dsc_at: lv_obj_get_event_count lv_obj_get_event_dsc -> tree_fire_report */
/* @lv-obj-del FV1 event_dsc_of: lv_obj_get_event_count lv_obj_get_event_dsc -> tree_fire_report */
/* tree_fire()'s verb `name` reported from `from`, `node` its node, `now` its record (NULL: the `set` took it, `state`
 * as it last was): a node with `checked` asks for the flipped state. */
/* @cost O(bytes + depth x sheets) per report; as tree_reading_of and lumiev_report */
static void tree_fire_report(ctx_t *context, lumiv_t node, int verb, const char *name, const char *from, const tree_node_t *now, uint8_t state)
{
    int32_t want = !((now ? now->state : state) & TST_CHECKED);
    bool asks = verb == LUMIK_TAP && lumiv_ok(P(context, node, LUMIK_CHECKED));
    const tree_reading_t *reading = (LUMILANG_SLIDER || LUMILANG_BAR || LUMILANG_ARC) && verb == LUMIK_CHANGE && now ? tree_reading_of((uint16_t) (now - s_tree.n)) : NULL;   /* controls: a slider's change reports the whole number nearest its reading (on_change()) */
    if (reading) want = bound_whole(reading->value, reading->shift);
    double value = number_to_double(number_of_int(want));   /* FMT-30: exact under 2^24, past it rounded as a value-language number */
    lumiev_report(s_tree.doc, name, from, asks || reading ? &value : NULL);
}

/* A tap's or a submit's `set` written where its document keeps state: the screen's local keys (set_write()), or a
 * sheet's own state (sheet_set()). True: `name` reported what it wrote. */
/* @cost O(keys + fp x names + groups x shapes x ptx x instr + depth x sheets) per call; as set_write and set_reported, or sheet_set through s_patch_hooks, whose patch is stated as set_write's local_patch is */
static bool tree_set(const ctx_t *context, lumiv_t set, const char *name)
{
    if (context->doc != s_doc_owned) {
        return LUMILANG_SHEETS && s_patch_hooks.sheet_set(context, set, name);   /* no hook without the part */
    }
    set_write_in(context, set);   /* the record's repeat instance, entered by tree_fire(), binds `i` (UI-51) */
    return name && set_reported(set.h, set.s, name);
}

static bool s_tree_going;   /* the record that fires is being cut: it reports and writes nothing, as a patch would move the records under the cut */

/* A tap, a hold, a run's step or a field's enter (LUMIK_TAP, LUMIK_HOLD, LUMIK_REPEAT, LUMIK_SUBMIT) on record `r`, as the objects answer it: its `set` written (on_set()), then
 * its verb reported (on_tap()): each key the `set` wrote, from that key, else the verb from the record's id, a node
 * with `checked` asking for the flipped state. A toggle turns and reports its `change` with no value, a slider its
 * reading. A tap's or a hold's one-shot looks play. Read in the record's scope and `repeat` instance; the `set`'s
 * patch may move the records. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + depth x sheets + frames) per call; as set_write, set_reported, lumiev_report and tree_frame_enter */
static void tree_fire(ctx_t *context, const tree_node_t *record, int verb)
{
    uint16_t at = (uint16_t) (record - s_tree.n);
    if (record->kind == TK_INPUT && verb != LUMIK_SUBMIT) {   /* controls: a field opens the keyboard, a segmented one takes and reports its option (input_tapped()) */
        tree_field_tap(context, at);
        return;
    }
    if (record->kind == TK_TOGGLE) {   /* controls: a toggle's tap turns it, as LVGL checks a checkable object at the lift, and its change is what it reports (on_change()) */
        tree_toggle_turn(at, !(record->state & TST_CHECKED));
        verb = LUMIK_CHANGE;
    }
    repeat_scope_t frame = tree_frame_enter(context, at);
    scope_read_in(context, record->scope);
    lumiv_t node = lumiv_at_scope(context->doc, record->node, record->scope);
    lumiv_t action = lumiv_get(P(context, node, LUMIK_ON), verb), set = LUMILANG_KNOB && s_tree_going ? lumiv_none() : action_set(action);
    const char *name = verb == LUMIK_SUBMIT ? NULL : action_verb(context, action);   /* controls: enter reported the field's verb */
    /* the `set` may take this record: what a report needs of it is read ahead */
    uint32_t read_node = record->node;
    uint16_t read_scope = record->scope;
    uint8_t state = record->state;
    char id[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
    const char *from = name ? tree_node_id(context, record, id, sizeof id) : NULL;
    bool reported = lumiv_ok(set) && tree_set(context, set, name);
    record = tree_record_still(at, read_node, read_scope);
    if (name && !reported) tree_fire_report(context, node, verb, name, from, record, state);
    repeat_scope_swap(context, &frame);
    if (record && (verb == LUMIK_TAP || verb == LUMIK_HOLD)) tlook_trigger(record, verb == LUMIK_TAP ? LC_TAP : LC_HOLD);   /* looks: the one-shots of that trigger play */
}

/* Enter on `field`: the report first, then its `set`, which may rebuild the screen (input_submitted(), on_set()). @req UI-106 */
/* @cost O(chars + bytes + keys + locals + fp x names + groups x shapes x ptx x instr + depth x sheets + frames) per call; as tree_field_enter, tree_field_report and tree_fire */
static void tree_field_submitted(input_field_t *field)
{
    tree_t *was;
    int at = tree_field_enter(field, &was);
    if (at >= 0) {
        ctx_t c = doc_ctx(s_tree.doc ? s_tree.doc : s_doc_owned, 0);
        tree_field_report(&c, (uint16_t) at, field);
        tree_fire(&c, &s_tree.n[at], LUMIK_SUBMIT);
    }
    tree_leave(was);
}

/* layers: whether a tap on a layer's scrim is its way out: its `dismiss` is `tap-outside`. */
/* @cost O(keys) per call */
static bool tree_scrim_asked(lumiv_t layer)
{
    lumiv_t dismiss = lumiv_get(layer, LUMIK_DISMISS);
    return lumiv_is_str(dismiss) && lumiv_vocab(dismiss) == LUMIVV_TAP_OUTSIDE;
}

/* layers: the verb a tap on a layer's scrim reports: its `on.dismiss`'s where the tap is its way out; else NULL. */
/* @cost O(keys + bytes) per call; as action_verb */
static const char *tree_scrim_verb(ctx_t *context, lumiv_t layer)
{
    return tree_scrim_asked(layer) ? action_verb(context, lumiv_get(lumiv_get(layer, LUMIK_ON), LUMIK_DISMISS)) : NULL;
}

/* layers: whether a tap on a layer's scrim does anything: its `on.dismiss` states a verb or a `set`. @req UI-184 */
/* @cost O(keys + bytes) per call; as action_verb */
static bool tree_scrim_acts(ctx_t *context, lumiv_t layer)
{
    return tree_scrim_verb(context, layer) || (tree_scrim_asked(layer) && lumiv_ok(action_set(lumiv_get(lumiv_get(layer, LUMIK_ON), LUMIK_DISMISS))));
}

/* layers: a tap on a layer's scrim, or Back while it is the topmost (UI-111): its `on.dismiss` as a tap's action runs, the
 * `set` written and the verb reported from "<id>.scrim" (UI-184). False: the layer has another way out and the scrim only
 * takes the press. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + depth x sheets + frames) per call; as tree_fire */
static bool tree_scrim_tap(ctx_t *context, const tree_node_t *scrim)
{
    bool acts = tree_scrim_acts(context, lumiv_at_scope(s_doc_owned, scrim->node, scrim->scope));
    if (acts) tree_fire(context, scrim, LUMIK_DISMISS);
    return acts;
}

/* The record a dump goes on to after `at`: none past the last under the document's root. A layer's records are no rows
 * of the screen: the dump's flat list is the screen's, on either build; the console's top plane has them. */
/* @cost O(depth) per step; as tree_after */
static uint16_t tree_dump_after(uint16_t at)
{
    at = tree_after(at);
    return at != TREE_NONE && tree_scrim(&s_tree.n[at]) ? TREE_NONE : at;
}

/* The first record of the entered tree as it is drawn that the document calls `id` (a repeated record's instance by its
 * id_N): `shown` and before the layers, as the dump lists it, else any built, as a route anchors; TREE_NONE none. */
/* @cost O(nodes x (depth + frames + len)) per lookup; nodes <= TREE_MAX, as tree_after, tree_frame_enter and tree_node_id */
/* @lv-obj-del DC2 lumilang_obj_set_id: lv_obj_set_user_data -> tree_named */
static uint16_t tree_named(const char *id, size_t length, bool shown)
{
    ctx_t c = tree_ctx();
    for (uint16_t at = 0; at != TREE_NONE; at = shown ? tree_dump_after(at) : tree_after(at)) {
        if (shown ? !tree_shown_up(at) : !tree_built(&s_tree.n[at])) continue;
        char composed[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
        repeat_scope_t frame = tree_frame_enter(&c, at);
        const char *given = tree_node_id(&c, &s_tree.n[at], composed, sizeof composed);
        repeat_scope_swap(&c, &frame);
        if (strlen(given) == length && !memcmp(given, id, length)) return at;
    }
    return TREE_NONE;
}

/* The record the document calls `id`, shown, in any tree alive: its index, its tree left entered (*was to leave); -1
 * none, nothing entered. */
/* @cost O(trees x nodes x (depth + len)) per lookup; as tree_named */
static int tree_find_record(const char *id, size_t length, tree_t **was)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (!tree_live(tree)) continue;
        *was = tree_enter(tree);
        uint16_t at = tree_named(id, length, true);
        if (at != TREE_NONE) return at;
        tree_leave(*was);
    }
    return -1;
}

/* Record `record` brought into view at once (LUMILANG_INTO_VIEW) or, a scroller, put at `scroll` px held to its content;
 * its box and the part of it its ancestors leave in *seen (x2 < x1: none). The innermost scroller that moved; -1 none. */
/* @cost O(depth x (nodes + areas x areas)) per call; as tree_into_view and tree_scroll_to */
static int tree_reveal(tree_node_t *record, int32_t scroll, lv_area_t *box, lv_area_t *seen)
{
    int moved = -1;
    if (scroll == LUMILANG_INTO_VIEW) {
        moved = tree_into_view(record, true);
    } else if (tree_scrolls(record)) {
        tree_scroll_to(record, scroll);
    }
    lv_area_t reach;
    tree_area(record, box);
    if (!tree_press_box(record, &reach, seen)) *seen = (lv_area_t) { 0, 0, -1, -1 };
    return moved;
}

/* @cost O(trees x nodes x (depth + len) + depth x (nodes + areas x areas)) per call; as tree_find_record and tree_reveal */
bool lumilang_node_reveal(const char *id, int32_t scroll, lv_area_t *box, lv_area_t *seen)
{
    tree_t *was;
    int at = tree_find_record(id, strlen(id), &was);
    if (at < 0) return false;
    tree_reveal(&s_tree.n[at], scroll, box, seen);
    tree_leave(was);
    return true;
}

#endif
