/* The record path, its trees: more than one alive at a time (a screen and the one replacing it), each entered around
 * its entry points (`s_tree` is the one entered), and a document's tree hooked on its one object. A record island under
 * a host object is not built in the records-only build. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ---------------------------------------------------------------------------------------------------- instances -- */

/* A tree with no records yet, on the list; no clock until a look moves (tree_timer_run), no area list until an area
 * is kept, no fade slots until a text fades. NULL: no memory. */
static tree_t *tree_new(const luminode_doc_t *doc, lv_obj_t *root)
{
    tree_t *tree = lumilang_malloc(sizeof *tree);
    if (!tree) return NULL;
    memset(tree, 0, sizeof *tree);
    tree->press = tree->scroller = -1;
    tree->doc = doc;
    tree->root = root;
    tree->next = s_tree_list;
    s_tree_list = tree;
    return tree;
}

/* With `own`, the callback a tree hung on its object taken off: the object lives on without its records; an object
 * being deleted drops its own. */
/* @cost O(events) per unhook; events = the object's callbacks */
static void tree_unhook(tree_t *tree, bool own)
{
    if (!own) return;
    lv_obj_remove_event_cb_with_user_data(tree->root, NULL, tree);   /* NULL: tree_root_event or tree_sheet_event, whichever it has */
    if (lv_obj_is_adv_hittest(tree->root))   /* as its caller left it: empty and clickable, it swallows every press */
        lv_obj_remove_flag(tree->root, (lv_obj_flag_t) (LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_ADV_HITTEST));
}

/* The press and the focus let go of where they are on the records from `from` on (all, from 0). */
/* @cost O(parts x locals) per cut; as tree_drag_free */
static void tree_press_cut(uint16_t from)
{
    if (s_tree_pointer == s_tree_now && (!from || s_tree_input.target >= from || s_tree_input.host >= from)) {
        tree_drag_free();
        s_tree_input.top = s_tree_input.target = s_tree_input.host = -1;
        s_tree_input.n_candidates = 0;
        s_tree_input.hears = false;
        s_tree_pointer = NULL;
    }
    if (s_tree.press >= from) s_tree.press = -1;
    if (s_tree.scroller >= from) s_tree.scroller = -1;
    if (s_tree_focus.tree == s_tree_now && s_tree_focus.record >= from) {   /* given back as a deleted object's is (a sheet closed: to its opener) */
        s_tree_field.lost(tree_focus_focused());
        s_tree_focus.tree = NULL;
    }
}

/* All past `page`'s marks let go of, a trial's cut (tree_trial_cut) and what only a show makes: what refers to those
 * records from outside them (the press and the focus, a list's window, a link's slot, a text fading through, a
 * scroller's sweep), their texts, looks, hosts, paint and grab blocks, repeat runs and copies. From nothing, the
 * whole tree (tree_drop). */
/* @cost O(nodes x anims + slots + looks + hosts x (dyn x ptx) + icons + blocks x masks) per cut; as tree_hosts_cut and tree_trial_cut */
static void tree_cut(const tree_page_t *page)
{
    uint16_t from = page->mark.count;
    tree_press_cut(from);
    for (int list = 0; list < LUMILANG_VIRT_MAX; list++)
        if (s_tree_virt[list].tree == s_tree_now && s_tree_virt[list].record >= from) s_tree_virt[list].tree = NULL;
    tree_slots_cut(from);
    tlook_swaps_cut(from);
    for (uint16_t record = from; record < s_tree.count; record++) {
        tree_node_t *r = &s_tree.n[record];
        if (r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) {   /* this tree's sweeps and fades; another tree's run on */
            lv_anim_delete(r, tree_sweep_step);
            lv_anim_delete(r, tree_bar_step);
        }
        if (tree_holds_text(r)) free(record_get_text(r));
        if (r->kind == TK_REPEAT) s_tree_shapes.repeats--;
    }
    for (uint16_t look = page->look; look < s_tree.n_look; look++) {
        if (s_tree.look[look]->native) free(tlook_nat(s_tree.look[look])->move);
        free(s_tree.look[look]);
    }
    s_tree.n_look = page->look;
    tree_hosts_cut(page->hosts);
    tree_paint_cut(page->paint);
    for (uint16_t grab = page->grab; grab < s_tree.n_grab; grab++) free(s_tree.grab[grab]);
    s_tree.n_grab = page->grab;
    tree_compose_cut(page->copies, page->clips, page->shadows);
    s_tree.key_set_count = page->key_sets;
    s_tree_shapes.frames = page->frames;
    if (s_tree_shapes.unsorted > page->frames) s_tree_shapes.unsorted = 0;
    tree_trial_cut(&page->mark);
}

/* A tree's records and all they hold let go of (tree_cut from nothing) and the refresh handed back; the tree itself
 * goes when no entry point is still running on it. `unhook`: its object lives on. */
/* @cost O(nodes + looks + icons + events + trees + hosts x dyn x ptx) per drop; nodes <= TREE_MAX, as tree_cut */
static void tree_drop(tree_t *tree, bool unhook)
{
    if (tree->dead) return;
    tree_t *was = tree_enter(tree);
    tree_cut(&(tree_page_t) { 0 });   /* focus first, its id read while its records stand */
    tree_refr_own(false);
    free(s_tree.n);
    free(s_tree.look);
    free(s_tree.swap);
    free(s_tree.icons);
    free(s_tree.blocks);
    free(s_tree.lay);
    free(s_tree.grab);
    free(s_tree.paint);
    free(s_tree_kinds.host);
    free(s_tree_kinds.reading);
    free(s_tree_shapes.frame);
    free(s_tree.copy);
    free(s_tree.clip);
    free(s_tree.shadow);
    free(s_tree.key_sets);
    if (s_tree.root && s_tree.root != s_layers.plane) tree_unhook(tree, unhook);   /* layers: the plane's hook is layer_plane_event's */
    *tree = (tree_t) { .font = tree->font, .color = tree->color, .press = -1, .scroller = -1, .next = tree->next, .doc = tree->doc,
                       .entered = tree->entered, .dead = true };   /* its clock and areas went with the refresh */
    tree_leave(was);
}

/* The display's refresh taken by `tree`, the screen now shown: every other tree hands it back first. */
/* @cost O(trees x areas) per call; as tree_refr_own over the trees alive */
static void tree_refr_take(tree_t *tree)
{
#if LUMILANG_TREE_REFR
    for (tree_t *other = s_tree_list, *next; other; other = next) {
        next = other->next;
        if (other == tree || !other->refr_owned) continue;
        tree_t *was = tree_enter(other);
        tree_refr_own(false);
        tree_leave(was);
    }
    tree_t *was = tree_enter(tree);
    tree_refr_own(true);
    tree_timer_run();
    tree_leave(was);
#else
    (void) tree;
#endif
}

/* The theme's gap between a container's children, from the look the object path's containers keep: no object asked. */
static int16_t tree_theme_gap(void)
{
#ifndef LUMILANG_LVGL_MOCK
    box_look_made();
    return s_box.gap;
#endif
    return 0;
}

/* The entered tree's first records' room and what every record inherits from `from`. */
/* @cost O(reasons x len) per build; as tree_refused, when there is no room */
static bool tree_open(lv_obj_t *from)
{
    s_tree.cap = 16;   /* most documents' records: one doubling fewer, cut back by tree_records_fit */
    s_tree.n = lumilang_malloc(sizeof(tree_node_t) * s_tree.cap);
    if (!s_tree.n) {
        tree_refused("memory");
        return false;
    }
    (void) from;
    s_tree.font = font_role_v(scaled_role_v(LUMIVV_BODY));   /* focus: the theme's, as style_ground() gives a document's screen, no object asked */
    s_tree.color = token_by_id(LUMIVV_FG);
    s_tree.theme_gap = tree_theme_gap();
    return true;
}

/* The entered tree's records with no room past them. */
static void tree_records_fit(void)
{
    tree_node_t *fitted = lumilang_trim(s_tree.n, sizeof(tree_node_t) * s_tree.count);
    if (!fitted) return;
    s_tree.n = fitted;
    s_tree.cap = s_tree.count;
}

/* A list beside the records (tree_block_add, which doubles it) cut to its `count` blocks; as it was with no memory. */
static void tree_list_fit(void *list_address, uint16_t count, uint16_t *capacity, size_t size)
{
    void *list;
    memcpy(&list, list_address, sizeof list);
    if (!list || (size_t) (*capacity - count) * size < 32u) return;   /* a fit costs more than the room it frees */
    void *fitted = count ? lumilang_trim(list, size * count) : NULL;
    if (count && !fitted) return;
    if (!count) free(list);
    memcpy(list_address, &fitted, sizeof fitted);
    *capacity = count;
}

/* The entered tree's lists beside its records with no room past them. The repeat frames are the repeat part's. */
static void tree_lists_fit(void)
{
    tree_list_fit(&s_tree.look, s_tree.n_look, &s_tree.cap_look, sizeof *s_tree.look);
    tree_list_fit(&s_tree.lay, s_tree.n_lay, &s_tree.cap_lay, sizeof *s_tree.lay);
    tree_list_fit(&s_tree.paint, s_tree.n_paint, &s_tree.cap_paint, sizeof *s_tree.paint);
    tree_list_fit(&s_tree.grab, s_tree.n_grab, &s_tree.cap_grab, sizeof *s_tree.grab);
    tree_list_fit(&s_tree.kinds.host, s_tree.kinds.count, &s_tree.kinds.cap, sizeof *s_tree.kinds.host);
    tree_list_fit(&s_tree.kinds.reading, s_tree.kinds.readings, &s_tree.kinds.readings_cap, sizeof *s_tree.kinds.reading);
    tree_list_fit(&s_tree.icons, s_tree.n_icons, &s_tree.cap_icons, sizeof *s_tree.icons);
    tree_list_fit(&s_tree.key_sets, s_tree.key_set_count, &s_tree.key_set_room, sizeof *s_tree.key_sets);
    tree_list_fit(&s_tree.blocks, s_tree.n_blocks, &s_tree.cap_blocks, sizeof *s_tree.blocks);
#if LUMILANG_CACHE_PART   /* an image without the part has no copy record type (lumilang_tree_compose.inc) */
    tree_list_fit(&s_tree.copy, s_tree.copy_count, &s_tree.copy_room, sizeof *s_tree.copy);
#endif
    tree_list_fit(&s_tree.clip, s_tree.clip_count, &s_tree.clip_room, sizeof *s_tree.clip);
#if LUMILANG_SHADOW
    tree_list_fit(&s_tree.shadow, s_tree.shadow_count, &s_tree.shadow_room, sizeof *s_tree.shadow);
#endif
}

/* The look blocks from `from` to `to` shown where their native looks stand, no move played: they are new to the glass. */
/* @cost O(looks x tracks) per call; looks = the look blocks from `from` to `to`, tracks <= TLP__N; bounded: tlook_put writes one field, and a tint goes down a subtree only where the colour moved */
static void tree_looks_snap(uint16_t from, uint16_t to)
{
    for (uint16_t at = from; at < to; at++)
        for (uint8_t slot = 0; slot < s_tree.look[at]->n_tracks; slot++) {
            tlook_track_t *track = &tlook_nat(s_tree.look[at])->track[slot];
            track->tween = false;
            track->drawn = track->to;
            tlook_put(&s_tree.n[s_tree.look[at]->rec], track->lp, track->to);
        }
}

/* The entered tree's records with no room past them, and its looks started in the scope, `repeat` instance and `each`
 * item each record was built in, as a patch reads them (a look with no document entries reads nothing there and is
 * passed over): one on at the build snaps, nothing was on the glass before. */
/* @cost O(nodes + looks x (frames + items + entries x tracks x entries x sets)) per build; as tree_frame_enter, tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_settle(ctx_t *c)
{
    tree_records_fit();
    if (!s_tree.unbuilt) tree_lists_fit();   /* a part shown later would grow them again in a patch */
    uint32_t now = lv_tick_get();
    lumiv_t item = c->scope;
    int item_index = c->scope_idx;
    for (uint16_t at = 0; at < s_tree.count; at++) {
        tree_node_t *r = &s_tree.n[at];
        if (!record_get_look(r)) continue;
        const tlook_t *l = s_tree.look[record_get_look(r) - 1];
        if (l->fresh && !l->n_own) continue;
        scope_read_in(c, r->scope);
        repeat_scope_t frame = tree_frame_enter(c, at);
        uint32_t noted = tree_keys_open();   /* a look's binds join what its record's build read */
        tlook_binds(c, r, now);
        tree_keys_close(at, noted);
        repeat_scope_swap(c, &frame);
    }
    c->scope = item;
    c->scope_idx = item_index;
    tlook_test_arm();   /* looks: the host's test hook, once the first build has its states */
    tlook_states(now);
    tree_looks_snap(0, s_tree.n_look);
    tree_focus_stops(c, 0);   /* focus: which records the keys stop on */
}

/* ----------------------------------------------------------------------------------- a whole document's object -- */

/* A live tree hung on `screen`: its DELETE reaches the screen's tracker, so none is added there. */
/* @cost O(trees) per screen tracked; as tree_drop */
static bool tree_covers_delete(const lv_obj_t *screen)
{
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (!tree->dead && tree->root == screen) return true;
    return false;
}

/* What the tree asks of the entry part when its screen goes: forget the document (on_screen_deleted(), set in lumilang.c). */
static const lv_event_cb_t s_tree_screen_gone;

#ifndef LUMILANG_LVGL_MOCK
/* The codes tree_root_event acts on: its one descriptor hears every code of its object, as a descriptor each took 12 B of the pool. */
static inline __attribute__((always_inline)) bool tree_root_hears(lv_event_code_t code)   /* a call on every screen event costs more than the test */
{
    switch (code) {
    case LV_EVENT_DELETE: case LV_EVENT_DRAW_MAIN: case LV_EVENT_PRESSED: case LV_EVENT_PRESSING: case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST: case LV_EVENT_SCREEN_LOADED: case LV_EVENT_SCREEN_UNLOADED: case LV_EVENT_HIT_TEST: return true;
    default: return false;
    }
}
#endif

/* The entered sheet's container moved or resized since its records were laid out (a pane under its scrolled track, a
 * turned display): laid out again in its box. LVGL repaints the container's boxes, before and after, itself. */
/* @cost O(nodes x depth) per move; as tree_layout_all, only when the box moved */
static void tree_container_follow(void)
{
    lv_area_t now, *room = sheet_room(s_tree.doc);
    lv_obj_get_content_coords(s_tree.root, &now);
    if (!room || !memcmp(&now, room, sizeof now)) return;
    *room = now;
    tree_layout_all();
    tree_copy_moved();   /* compose: every copy is stale */
}

/* The one object of a whole document's tree, and its screen: gone, shown, hidden, drawn and pressed. */
/* @cost O(trees x areas + nodes x tracks + nodes x depth) per event; as tlook_carry_going, tree_drop, tree_refr_take, tree_draw_cb and tree_press_cb; bounded: a press walks its own record's verbs and looks, held by the input section's limits */
static void tree_root_on(tree_t *tree, lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
#ifndef LUMILANG_LVGL_MOCK
    if (!tree_root_hears(code)) return;
#endif
    if (code == LV_EVENT_DELETE) {
        if (!tree_contained(tree)) tlook_carry_going(tree);   /* looks: for the build that replaces a screen */
        tree_drop(tree, false);
        s_tree_screen_gone(event);   /* after the records: the document's forgetting frees what they read */
        return;
    }
    if (tree->dead) return;
#ifndef LUMILANG_LVGL_MOCK
    if (code == LV_EVENT_SCREEN_LOADED) {
        tree_refr_take(tree);
        return;
    }
#endif
    tree_t *was = tree_enter(tree);
#ifndef LUMILANG_LVGL_MOCK
    if (code == LV_EVENT_SCREEN_UNLOADED) tree_refr_own(false);
#endif
    if (tree_live(tree)) {
        if (code == LV_EVENT_DRAW_MAIN) tree_draw_cb(event);
        else if (code == LV_EVENT_HIT_TEST) tree_hit_test(event);
        else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST)
            tree_press_cb(event);
    }
    tree_leave(was);
}

/* @cost O(trees x areas + nodes x tracks + nodes x depth) per event; as tree_root_on */
static void tree_root_event(lv_event_t *event) { tree_root_on(lv_event_get_user_data(event), event); }

#ifndef LUMILANG_LVGL_MOCK
/* A sheet's container: laid out again when its box moved, then as a screen's object, whose events skip that test. */
/* @cost O(nodes x depth) per event; as tree_container_follow and tree_root_on */
static void tree_sheet_on(tree_t *tree, lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_DELETE && tree_root_hears(code) && tree_live(tree)) {
        tree_t *was = tree_enter(tree);
        tree_container_follow();
        tree_leave(was);
    }
    tree_root_on(tree, event);
}

/* @cost O(nodes x depth) per event; as tree_sheet_on */
static void tree_sheet_event(lv_event_t *event) { tree_sheet_on(lv_event_get_user_data(event), event); }
#endif

/* The entered tree hung on its one object; a screen shown already takes the refresh, else when it loads. A sheet's
 * container is drawn and pressed through LVGL's walk of the layer it is on, and the refresh stays the screen's. */
/* @cost O(trees x areas) per build; as tree_refr_take */
static void tree_root_hook(tree_t *tree, lv_obj_t *parent)
{
    if (parent == s_layers.plane) return;   /* layers: drawn and pressed through layer_plane_event() */
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    bool contained = tree_contained(tree);
    if (contained && !lv_obj_is_clickable(parent)) lv_obj_add_flag(parent, LV_OBJ_FLAG_ADV_HITTEST);   /* blank parts let a press through: tree_hit_test() */
    lv_obj_add_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_PRESS_LOCK);   /* input: a finger that leaves the screen keeps its press, as an object's does */
#ifndef LUMILANG_LVGL_MOCK
    lv_obj_add_event_cb(parent, contained ? tree_sheet_event : tree_root_event, LV_EVENT_ALL, tree);
    if (parent == lv_screen_active()) tree_refr_take(tree);
#else
    tree_refr_take(tree);
#endif
}
