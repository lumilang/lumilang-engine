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

static const lv_event_cb_t s_tree_root_hook;   /* tree_root_cb(), set below it: it calls tree_drop(), which takes it off */

/* The callbacks a tree hung on its screen taken off, and with `own` those on its object, which lives on without its
 * records; an object being deleted drops its own. */
/* @cost O(events) per unhook; events = the object's and its screen's callbacks */
static void tree_unhook(tree_t *tree, bool own)
{
    lv_event_cb_t hook = s_tree_root_hook;
    while (own && lv_obj_remove_event_cb_with_user_data(tree->root, hook, tree)) {}
#ifndef LUMILANG_LVGL_MOCK
    lv_obj_t *screen = lv_obj_get_screen(tree->root);
    while (screen != tree->root && lv_obj_remove_event_cb_with_user_data(screen, hook, tree)) {}
#endif
}

/* A tree's records, texts, looks and icons freed and the refresh handed back; the tree itself goes when no entry
 * point is still running on it. `unhook`: its object lives on. */
/* @cost O(nodes + looks + icons + events + trees + hosts x dyn x ptx) per drop; nodes <= TREE_MAX, as tree_kinds_free */
static void tree_drop(tree_t *tree, bool unhook)
{
    if (tree->dead) return;
    tree_t *was = tree_enter(tree);
    tree_refr_own(false);
    tree_kinds_free();
    tree_shapes_free();   /* shapes: the repeat frames */
    tlook_swaps_drop();
    tree_input_free();
    tree_focus_dropped(tree);   /* focus: off this tree's record */
    for (int list = 0; list < LUMILANG_VIRT_MAX; list++)
        if (s_tree_virt[list].tree == tree) s_tree_virt[list].tree = NULL;   /* its lists' windows */
    for (uint16_t at = 0; s_tree.n && at < s_tree.count; at++) free(s_tree.n[at].text);
    free(s_tree.n);
    for (uint16_t at = 0; at < s_tree.n_look; at++) free(s_tree.look[at]);
    free(s_tree.look);
    for (uint16_t at = 0; at < s_tree.n_icons; at++) icon_release(s_tree.icons[at]);
    for (uint16_t at = 0; at < s_tree.n_blocks; at++) image_block_release(s_tree.blocks[at]);
    free(s_tree.blocks);
    s_tree.blocks = NULL;
    free(s_tree.icons);
    free(s_tree.lay);
    tree_paint_free();   /* paint: the paint blocks and their fills */
    tree_compose_free();   /* compose: the `cache` records' surfaces, the `clip` records */
    if (s_tree.root) tree_unhook(tree, unhook);
    s_tree.n = NULL;
    s_tree.look = NULL;
    s_tree.icons = NULL;
    s_tree.lay = NULL;
    s_tree.n_lay = s_tree.cap_lay = 0;
    s_tree.count = s_tree.cap = s_tree.n_look = s_tree.cap_look = s_tree.n_icons = s_tree.cap_icons = s_tree.n_blocks = s_tree.cap_blocks = 0;
    s_tree.n_inv = s_tree.n_sync = 0;
    s_tree.press = s_tree.scroller = -1;
    s_tree.root = NULL;
    s_tree.dead = true;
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

/* The entered tree's lists beside its records with no room past them, once its build is done, unless a part of it was
 * left unread. The repeat frames are the repeat part's. */
static void tree_lists_fit(void)
{
    if (s_tree.unbuilt) return;   /* a part shown later would grow them again in a patch */
    tree_list_fit(&s_tree.look, s_tree.n_look, &s_tree.cap_look, sizeof *s_tree.look);
    tree_list_fit(&s_tree.lay, s_tree.n_lay, &s_tree.cap_lay, sizeof *s_tree.lay);
    tree_list_fit(&s_tree.paint, s_tree.n_paint, &s_tree.cap_paint, sizeof *s_tree.paint);
    tree_list_fit(&s_tree.grab, s_tree.n_grab, &s_tree.cap_grab, sizeof *s_tree.grab);
    tree_list_fit(&s_tree.kinds.host, s_tree.kinds.count, &s_tree.kinds.cap, sizeof *s_tree.kinds.host);
    tree_list_fit(&s_tree.kinds.reading, s_tree.kinds.readings, &s_tree.kinds.readings_cap, sizeof *s_tree.kinds.reading);
    tree_list_fit(&s_tree.icons, s_tree.n_icons, &s_tree.cap_icons, sizeof *s_tree.icons);
    tree_list_fit(&s_tree.blocks, s_tree.n_blocks, &s_tree.cap_blocks, sizeof *s_tree.blocks);
    tree_list_fit(&s_tree.copy, s_tree.copy_count, &s_tree.copy_room, sizeof *s_tree.copy);
    tree_list_fit(&s_tree.clip, s_tree.clip_count, &s_tree.clip_room, sizeof *s_tree.clip);
    tree_list_fit(&s_tree.shadow, s_tree.shadow_count, &s_tree.shadow_room, sizeof *s_tree.shadow);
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

/* The entered tree's records with no room past them, and its looks started: one on at the build snaps, nothing was on
 * the glass before. */
/* @cost O(nodes + looks x entries x tracks x entries x sets) per build; as tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_settle(ctx_t *c)
{
    tree_records_fit();
    tree_lists_fit();
    uint32_t now = lv_tick_get();
    for (uint16_t at = 0; at < s_tree.count; at++)
        if (s_tree.n[at].look) tlook_binds(c, &s_tree.n[at], now);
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
/* The codes tree_root_cb acts on: its one descriptor hears every code of its object, as a descriptor each took 12 B of the pool. */
static bool tree_root_hears(lv_event_code_t code)
{
    switch (code) {
    case LV_EVENT_DELETE: case LV_EVENT_DRAW_MAIN: case LV_EVENT_PRESSED: case LV_EVENT_PRESSING: case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST: case LV_EVENT_SCREEN_LOADED: case LV_EVENT_SCREEN_UNLOADED: return true;
    default: return false;
    }
}
#endif

/* The one object of a whole document's tree, and its screen: gone, shown, hidden, drawn and pressed. */
/* @cost O(trees x areas + nodes x tracks + nodes x depth) per event; as tlook_carry_going, tree_drop, tree_refr_take, tree_draw_cb and tree_press_cb; bounded: a press walks its own record's verbs and looks, held by the input section's limits */
static void tree_root_event(tree_t *tree, lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
#ifndef LUMILANG_LVGL_MOCK
    if (!tree_root_hears(code)) return;
#endif
    if (code == LV_EVENT_DELETE) {
        tlook_carry_going(tree);   /* looks: for the build that replaces it */
        tree_drop(tree, false);
        s_tree_screen_gone(e);   /* after the records: the document's forgetting frees what they read */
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
        if (code == LV_EVENT_DRAW_MAIN) tree_draw_cb(e);
        else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST)
            tree_press_cb(e);
    }
    tree_leave(was);
}

/* @cost O(trees x areas + nodes x tracks + nodes x depth) per event; as tree_root_event */
static void tree_root_cb(lv_event_t *e) { tree_root_event(lv_event_get_user_data(e), e); }

static const lv_event_cb_t s_tree_root_hook = tree_root_cb;

#ifndef LUMILANG_LVGL_MOCK
/* A screen LumiLang makes for a document: its tree hears it here, after the object's own class, where a descriptor would
 * hear it, so the screen keeps no event list (a 12 B descriptor, its 4 B list and a 56 B spec_attr of the pool). */
/* @cost O(trees + nodes x tracks + nodes x depth) per event; as tree_root_event; bounded: trees <= 2, and tree_root_event runs for the one whose root it is */
static void tree_screen_event(const lv_obj_class_t *class_p, lv_event_t *e)
{
    if (lv_obj_event_base(class_p, e) != LV_RESULT_OK || e->stop_processing) return;
    const lv_obj_t *screen = lv_event_get_current_target(e);
    for (tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree->root == screen) { tree_root_event(tree, e); return; }
}

static const lv_obj_class_t s_tree_screen_class = {
    .base_class = &lv_obj_class,
    .event_cb = tree_screen_event,
    .instance_size = sizeof(lv_obj_t),
    .name = "lumilang_screen",
};

/* An empty screen for a document, which its tree hears in its class (tree_root_hook()). */
static lv_obj_t *tree_screen_new(void)
{
    lv_obj_t *screen = lv_obj_class_create_obj(&s_tree_screen_class, NULL);
    lv_obj_class_init_obj(screen);
    return screen;
}
#endif

/* The entered tree hung on its one object; shown already, it takes the refresh, else when its screen loads. */
/* @cost O(trees x areas) per build; as tree_refr_take */
static void tree_root_hook(tree_t *tree, lv_obj_t *parent)
{
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_PRESS_LOCK);   /* input: a finger that leaves the screen keeps its press, as an object's does */
#ifndef LUMILANG_LVGL_MOCK
    if (lv_obj_get_class(parent) != &s_tree_screen_class) lv_obj_add_event_cb(parent, tree_root_cb, LV_EVENT_ALL, tree);   /* a LumiLang screen hears it in its class */
    lv_obj_t *screen = lv_obj_get_screen(parent);
    if (screen != parent) {   /* the screen is the object: its load and unload reach the one descriptor */
        lv_obj_add_event_cb(screen, tree_root_cb, LV_EVENT_SCREEN_LOADED, tree);
        lv_obj_add_event_cb(screen, tree_root_cb, LV_EVENT_SCREEN_UNLOADED, tree);
    }
    if (screen == lv_screen_active()) tree_refr_take(tree);
#else
    tree_refr_take(tree);
#endif
}
