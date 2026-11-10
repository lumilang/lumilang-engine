/* POC, not for merge. The record path, its trees: more than one alive at a time, each entered around its entry points
 * (`s_tree` is the one entered), a whole document's tree hooked on its one object, a record island under a host object
 * the object path built, and the report of what the cover table left on objects.
 * Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ---------------------------------------------------------------------------------------------------- instances -- */

static tree_t *s_tree_list;                      /* the trees alive, the newest first */
static const luminode_doc_t *s_tree_island_doc;     /* the document being built whose covered subtrees become islands */

static void tree_beat_cb(lv_timer_t *timer);
static void tree_root_cb(lv_event_t *e);
static void tree_host_cb(lv_event_t *e);

/* A tree with no records yet, on the list; its heartbeat waits paused. NULL: no memory. */
static tree_t *tree_new(const luminode_doc_t *doc, lv_obj_t *root, lv_obj_t *host)
{
    tree_t *tree = lumilang_malloc(sizeof *tree);
    if (!tree) return NULL;
    memset(tree, 0, sizeof *tree);
    tree->press = tree->scroller = -1;
    tree->doc = doc;
    tree->root = root;
    tree->host = host;
    tree->timer = lv_timer_create(tree_beat_cb, LV_DEF_REFR_PERIOD, NULL);
    if (!tree->timer) {
        free(tree);
        return NULL;
    }
    lv_timer_pause(tree->timer);
    tree->next = s_tree_list;
    s_tree_list = tree;
    return tree;
}

/* `tree` becomes `s_tree` until tree_leave(); what was `s_tree` is handed back for it. */
static tree_t *tree_enter(tree_t *tree)
{
    tree_t *was = s_tree_now;
    tree->entered++;
    s_tree_now = tree;
    return was;
}

/* @cost O(trees) per release; trees = the trees alive */
static void tree_release(tree_t *tree)
{
    for (tree_t **link = &s_tree_list; *link; link = &(*link)->next)
        if (*link == tree) {
            *link = tree->next;
            break;
        }
    if (tree->timer) lv_timer_delete(tree->timer);
    free(tree);
}

/* @cost O(trees) per leave; as tree_release, when the tree was dropped while entered */
static void tree_leave(tree_t *was)
{
    tree_t *tree = s_tree_now;
    s_tree_now = was;
    if (--tree->entered == 0 && tree->dead) tree_release(tree);
}

/* The callbacks a tree hung on its screen taken off, and with `own` those on its object, which lives on without its
 * records; an object being deleted drops its own. */
/* @cost O(events) per unhook; events = the object's and its screen's callbacks */
static void tree_unhook(tree_t *tree, bool own)
{
    lv_event_cb_t hook = tree->host ? tree_host_cb : tree_root_cb;
    while (own && lv_obj_remove_event_cb_with_user_data(tree->root, hook, tree)) {}
#ifndef LUMILANG_LVGL_MOCK
    lv_obj_t *screen = lv_obj_get_screen(tree->root);
    while (screen != tree->root && lv_obj_remove_event_cb_with_user_data(screen, hook, tree)) {}
#endif
}

/* A tree's records, texts, looks and icons freed and the refresh handed back; the tree itself goes when no entry
 * point is still running on it. `unhook`: its object lives on. */
/* @cost O(nodes + looks + icons + events + trees) per drop; nodes <= TREE_MAX */
static void tree_drop(tree_t *tree, bool unhook)
{
    if (tree->dead) return;
    tree_t *was = tree_enter(tree);
    tree_refr_own(false);
    for (uint16_t at = 0; s_tree.n && at < s_tree.count; at++) free(s_tree.n[at].text);
    free(s_tree.n);
    for (uint16_t at = 0; at < s_tree.n_look; at++) free(s_tree.look[at]);
    free(s_tree.look);
    for (uint16_t at = 0; at < s_tree.n_icons; at++) icon_release(s_tree.icons[at]);
    free(s_tree.icons);
    free(s_tree.lay);
    if (s_tree.timer) lv_timer_pause(s_tree.timer);
    if (s_tree.root) tree_unhook(tree, unhook);
    s_tree.n = NULL;
    s_tree.look = NULL;
    s_tree.icons = NULL;
    s_tree.lay = NULL;
    s_tree.n_lay = s_tree.cap_lay = 0;
    s_tree.count = s_tree.cap = s_tree.n_look = s_tree.cap_look = s_tree.n_icons = s_tree.cap_icons = 0;
    s_tree.n_inv = s_tree.n_sync = 0;
    s_tree.press = s_tree.scroller = -1;
    s_tree.root = s_tree.host = NULL;
    s_tree.dead = true;
    tree_leave(was);
}

/* Whether a tree's entry points may run: alive, and the document its records read is the one held. */
static bool tree_live(const tree_t *tree) { return !tree->dead && tree->n && tree->doc == s_doc_owned; }

/* A tree's heartbeat: the looks' frame and, owning the refresh, the display's, run on that tree. Its document not yet
 * the held one, it waits without pausing: the build that started it comes before the adoption. */
/* @cost O(trees + looks x entries x tracks x entries x sets + areas x areas + areas x bands x nodes x tracks) per frame; as tree_timer_cb */
static void tree_beat_cb(lv_timer_t *timer)
{
    tree_t *tree = s_tree_list;
    while (tree && tree->timer != timer) tree = tree->next;
    if (!tree || !tree_live(tree)) return;
    tree_t *was = tree_enter(tree);
    tree_timer_cb(timer);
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
    lv_style_value_t gap;
    if (lv_style_get_prop(&s_box.look, LV_STYLE_PAD_COLUMN, &gap) == LV_STYLE_RES_FOUND) return (int16_t) gap.num;
#endif
    return 0;
}

/* The entered tree's first records' room and what every record inherits from `from`. */
/* @cost O(reasons x len) per build; as tree_refused, when there is no room */
static bool tree_open(lv_obj_t *from)
{
    s_tree.cap = 8;
    s_tree.n = lumilang_malloc(sizeof(tree_node_t) * s_tree.cap);
    if (!s_tree.n) {
        tree_refused("memory");
        return false;
    }
    s_tree.font = lv_obj_get_style_text_font(from, LV_PART_MAIN);
    s_tree.color = lv_obj_get_style_text_color(from, LV_PART_MAIN);
    s_tree.theme_gap = tree_theme_gap();
    return true;
}

/* The one line a refused build logs, whatever refused it; the reason by name is in the report. */
static void tree_refusal_logged(void)
{
    LUMILOG(W, 194, "tree POC: a kind it does not draw, or more than %u nodes", TREE_MAX);
}

/* The entered tree's records with no room past them, and its looks started: one on at the build snaps, nothing was on
 * the glass before. */
/* @cost O(nodes + looks x entries x tracks x entries x sets) per build; as tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_settle(ctx_t *c)
{
    tree_node_t *fitted = lumilang_trim(s_tree.n, sizeof(tree_node_t) * s_tree.count);
    if (fitted) {
        s_tree.n = fitted;
        s_tree.cap = s_tree.count;
    }
    uint32_t now = lv_tick_get();
    for (uint16_t at = 0; at < s_tree.count; at++)
        if (s_tree.n[at].look) tlook_binds(c, &s_tree.n[at], now);
    tlook_states(now);
    for (uint16_t at = 0; at < s_tree.n_look; at++)
        for (uint8_t slot = 0; slot < s_tree.look[at]->n_tracks; slot++) {
            tlook_track_t *track = &s_tree.look[at]->track[slot];
            track->tween = false;
            track->drawn = track->to;
            tlook_put(&s_tree.n[s_tree.look[at]->rec], track->lp, track->to);
        }
}

/* A record that fills a side, or takes a percent of it, on which its parent hugs: the objects stretch it to its widest
 * sibling, the record layout gives it nothing. A build the cover table chose turns back on one. */
/* @cost O(nodes) per build; nodes = the entered tree's records */
static bool tree_fills_a_hug(void)
{
    for (uint16_t at = 1; at < s_tree.count; at++) {
        const tree_node_t *r = &s_tree.n[at], *parent = &s_tree.n[r->parent];
        bool wide = r->w_spec == TS_FILL || r->w_spec <= TS_PCT, high = r->h_spec == TS_FILL || r->h_spec <= TS_PCT;
        if ((wide && parent->w_spec == TS_HUG) || (high && parent->h_spec == TS_HUG)) return true;
    }
    return false;
}

/* ----------------------------------------------------------------------------------- a whole document's object -- */

/* The one object of a whole document's tree, and its screen: gone, shown, hidden, drawn and pressed. */
/* @cost O(trees x areas + nodes x tracks + nodes x depth) per event; as tree_drop, tree_refr_take, tree_draw_cb and tree_press_cb; bounded: a press walks its own record's verbs and looks, held by the input section's limits */
static void tree_root_cb(lv_event_t *e)
{
    tree_t *tree = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        tree_drop(tree, false);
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

/* The entered tree hung on its one object; shown already, it takes the refresh, else when its screen loads. */
/* @cost O(trees x areas) per build; as tree_refr_take */
static void tree_root_hook(tree_t *tree, lv_obj_t *parent)
{
    static const lv_event_code_t codes[] = { LV_EVENT_DELETE, LV_EVENT_DRAW_MAIN, LV_EVENT_PRESSED, LV_EVENT_PRESSING,
                                             LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST };
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    for (size_t at = 0; at < sizeof codes / sizeof codes[0]; at++) lv_obj_add_event_cb(parent, tree_root_cb, codes[at], tree);
#ifndef LUMILANG_LVGL_MOCK
    lv_obj_t *screen = lv_obj_get_screen(parent);
    lv_obj_add_event_cb(screen, tree_root_cb, LV_EVENT_SCREEN_LOADED, tree);
    lv_obj_add_event_cb(screen, tree_root_cb, LV_EVENT_SCREEN_UNLOADED, tree);
    if (screen == lv_screen_active()) tree_refr_take(tree);
#else
    tree_refr_take(tree);
#endif
}

/* ------------------------------------------------------------------------------------------------------ islands -- */

#ifndef LUMILANG_LVGL_MOCK

/* The host's text colour as it is now, handed down: a state or a look of the host or above moves it with no event here. */
/* @cost O(depth + nodes x tracks) per call; the host's ancestors for the style, then as tree_tint_children when the colour moved */
static void tree_island_tint(lv_obj_t *host, bool repaint)
{
    tree_node_t *root = &s_tree.n[0];
    lv_color_t color = lv_obj_get_style_text_color(host, LV_PART_MAIN);
    if (lv_color_eq(color, root->color)) return;
    s_tree.color = root->color = color;
    tree_tint_below(root, color, repaint);   /* a draw repaints nothing: it is the repaint */
}

/* A label of the island that its parent's box cuts: the objects end it in "...", a record draws it whole. Counted once. */
/* @cost O(nodes x len) per layout; nodes = the island's records, each label's text measured; bounded: the one reason is counted once per tree */
static void tree_island_cut(void)
{
    if (s_tree.cut) return;
    for (uint16_t at = 1; at < s_tree.count; at++) {
        const tree_node_t *r = &s_tree.n[at], *parent = &s_tree.n[r->parent];
        if (r->kind != TK_LABEL || !r->text || (r->flags & TF_HIDDEN) || (parent->flags & (TF_SCROLL_X | TF_SCROLL_Y))) continue;
        if (r->x + r->w <= parent->x + parent->w - parent->pad[1] && tree_text_size(r).x <= r->w) continue;
        s_tree.cut = true;
        tree_reason_once("host", "text-cut");
        return;
    }
}

/* What the island's records take from their host: the padding and gap its style computed, whether it hugs across its
 * flow (lv_flex places the tracks at the start then), and the text font and colour its children would inherit. */
/* @cost O(nodes x tracks) per read; as tree_tint_children, run only when the host's text colour moved */
static void tree_island_read(lv_obj_t *host)
{
    tree_node_t *root = &s_tree.n[0];
    root->pad[0] = (int16_t) lv_obj_get_style_space_top(host, LV_PART_MAIN);
    root->pad[1] = (int16_t) lv_obj_get_style_space_right(host, LV_PART_MAIN);
    root->pad[2] = (int16_t) lv_obj_get_style_space_bottom(host, LV_PART_MAIN);
    root->pad[3] = (int16_t) lv_obj_get_style_space_left(host, LV_PART_MAIN);
    root->gap = (int16_t) (root->kind == TK_ROW ? lv_obj_get_style_pad_column(host, LV_PART_MAIN) : lv_obj_get_style_pad_row(host, LV_PART_MAIN));
    root->w_spec = lv_obj_get_style_width(host, LV_PART_MAIN) == LV_SIZE_CONTENT && !host->w_layout ? TS_HUG : TS_FILL;
    root->h_spec = lv_obj_get_style_height(host, LV_PART_MAIN) == LV_SIZE_CONTENT && !host->h_layout ? TS_HUG : TS_FILL;
    s_tree.font = lv_obj_get_style_text_font(host, LV_PART_MAIN);
    tree_island_tint(host, true);
}

/* The island's records laid in the host's box as it is now. */
/* @cost O(nodes x len) per layout; as tree_layout and tree_island_cut */
static void tree_island_lay(void)
{
    tree_node_t *root = &s_tree.n[0];
    lv_obj_get_coords(s_tree.host, &s_tree.host_at);
    root->x = (int16_t) s_tree.host_at.x1;
    root->y = (int16_t) s_tree.host_at.y1;
    root->w = (int16_t) lv_area_get_width(&s_tree.host_at);
    root->h = (int16_t) lv_area_get_height(&s_tree.host_at);
    tree_layout(0);
    if (root->w > 0) tree_island_cut();
}

/* The host where its records were laid: a host an ancestor moved carries them along, one resized lays them again. */
/* @cost O(nodes x len) per sync; nodes = the island's records, each shifted once or laid again as tree_island_lay */
static void tree_island_sync(void)
{
    lv_area_t now;
    lv_obj_get_coords(s_tree.host, &now);
    if (!memcmp(&now, &s_tree.host_at, sizeof now)) return;
    if (lv_area_get_width(&now) != lv_area_get_width(&s_tree.host_at) || lv_area_get_height(&now) != lv_area_get_height(&s_tree.host_at)) {
        tree_island_lay();
        return;
    }
    int32_t right = now.x1 - s_tree.host_at.x1, down = now.y1 - s_tree.host_at.y1;
    for (uint16_t at = 0; at < s_tree.count; at++) {
        s_tree.n[at].x = (int16_t) (s_tree.n[at].x + right);
        s_tree.n[at].y = (int16_t) (s_tree.n[at].y + down);
    }
    s_tree.host_at = now;
}

/* What the island's records need inside the host's padding on one axis: the host's own size where it hugs. */
/* @cost O(nodes) per measure; as tree_measure */
static int32_t tree_island_content(bool horizontal)
{
    tree_node_t *root = &s_tree.n[0];
    int16_t *spec = horizontal ? &root->w_spec : &root->h_spec, stated = *spec;
    *spec = TS_HUG;
    int32_t content = tree_measure(0, horizontal, 0) - tree_pad_sum(root, horizontal);
    *spec = stated;
    return LV_MAX(content, 0);
}

/* The host measured, restyled or resized: what the island measures and lays out again. False: `code` is none of them. */
/* @cost O(nodes x tracks) per event; as tree_island_content and tree_island_lay */
static bool tree_host_sized(lv_event_t *e, lv_event_code_t code, lv_obj_t *host)
{
    if (code == LV_EVENT_GET_SELF_SIZE) {
        lv_point_t *size = lv_event_get_param(e);
        size->x = LV_MAX(size->x, tree_island_content(true));
        size->y = LV_MAX(size->y, tree_island_content(false));
    } else if (code == LV_EVENT_STYLE_CHANGED) {
        tree_island_read(host);
        tree_island_lay();
        lv_obj_refresh_self_size(host);
    } else if (code == LV_EVENT_SIZE_CHANGED) {
        tree_island_read(host);
        tree_island_lay();
    } else return false;
    return true;
}

/* The host drawn, hit and pressed, while its tree's entry points may run. */
/* @cost O(nodes x tracks + nodes x depth) per event; as tree_draw, tree_hit and tree_press_cb; bounded: a press walks its own record's verbs and looks, held by the input section's limits */
static void tree_host_shown(lv_event_t *e, lv_event_code_t code, lv_obj_t *host)
{
    if (code == LV_EVENT_DRAW_MAIN_END) {
        tree_island_sync();
        tree_island_tint(host, false);
        lv_layer_t *layer = lv_event_get_layer(e);
        lv_area_t clip;
        ctx_t c = tree_ctx();
        if (lv_area_intersect(&clip, &layer->_clip_area, &s_tree.host_at))
            for (uint16_t child = s_tree.n[0].first; child != TREE_NONE; child = s_tree.n[child].next)
                tree_draw(layer, &c, child, &clip, (tree_recolor_t) { lv_color_black(), 0 });
    } else if (code == LV_EVENT_HIT_TEST) {
        tree_island_sync();
        lv_hit_test_info_t *info = lv_event_get_param(e);
        info->res = tree_hit(*info->point) >= 0;
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        tree_island_sync();
        if (code == LV_EVENT_RELEASED && lv_indev_get_scroll_obj(lv_indev_active())) s_tree.dragging = true;   /* an ancestor scrolled: no tap */
        tree_press_cb(e);
    }
}

/* An island's host: gone, measured, restyled, resized, drawn, hit and pressed. */
/* @cost O(nodes x tracks + nodes x depth + trees) per event; as tree_host_sized, tree_host_shown and tree_drop */
static void tree_host_cb(lv_event_t *e)
{
    tree_t *tree = lv_event_get_user_data(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        tree_drop(tree, false);
        return;
    }
    if (tree->dead || !tree->n) return;
    lv_obj_t *host = tree->host;
    tree_t *was = tree_enter(tree);
    if (!tree_host_sized(e, code, host) && tree_live(tree)) tree_host_shown(e, code, host);
    tree_leave(was);
}

/* Why the place `host` is built in keeps its children on objects; NULL: it does not. */
static const char *tree_island_refusal_place(const ctx_t *c)
{
    if (c->in_repeat || c->keyed) return "repeat";
    if (c->template_mode) return "template";
    if (c->in_drag) return "drag";
    if (c->shapes) return "shapes";
    return NULL;
}

/* Why the host's own keys keep its children on objects; NULL: they do not. */
static const char *tree_island_refusal_keys(ctx_t *c, lumiv_t node)
{
    if (lumiv_ok(P(c, node, LUMIK_SCROLL))) return "scroll";
    if (lumiv_is_true(P(c, node, LUMIK_WRAP))) return "wrap";
    if (lumiv_ok(P(c, node, LUMIK_EACH))) return "each";
    if (lumiv_ok(P(c, node, LUMIK_CACHE))) return "cache";
    return NULL;
}

/* Why the object built for the host keeps its children on objects; NULL: it does not. */
static const char *tree_island_refusal_object(lv_obj_t *host)
{
    if (lv_obj_get_child_count(host) > 0) return "children";
    if (lv_obj_has_flag(host, LV_OBJ_FLAG_ADV_HITTEST)) return "hit";
    if (lv_obj_get_style_text_letter_space(host, LV_PART_MAIN) || lv_obj_get_style_text_line_space(host, LV_PART_MAIN)
        || lv_obj_get_style_text_opa(host, LV_PART_MAIN) < LV_OPA_COVER || lv_obj_get_style_text_decor(host, LV_PART_MAIN) != LV_TEXT_DECOR_NONE)
        return "text-style";
    lv_text_align_t align = lv_obj_get_style_text_align(host, LV_PART_MAIN);
    if (align != LV_TEXT_ALIGN_AUTO && align != LV_TEXT_ALIGN_LEFT) return "text-align";
    return NULL;
}

/* Why `host` cannot carry records in place of its children; NULL: it can. */
static const char *tree_island_refusal(ctx_t *c, lv_obj_t *host, lumiv_t node)
{
    const char *refusal = tree_island_refusal_place(c);
    if (!refusal) refusal = tree_island_refusal_keys(c, node);
    return refusal ? refusal : tree_island_refusal_object(host);
}

/* Record 0 of an island: the host itself, never drawn, its box the host's and its children the records. */
static void tree_island_root(ctx_t *c, lumiv_t node, int kind)
{
    tree_node_t *root = &s_tree.n[0];
    memset(root, 0, sizeof *root);
    s_tree.count = 1;
    root->node = node.h;
    root->scope = node.s;
    root->parent = root->first = root->next = TREE_NONE;
    root->kind = (uint8_t) kind;
    root->value = -1;
    root->max_w = root->max_h = INT16_MAX;
    root->color = s_tree.color;
    root->justify = tree_place(P(c, node, LUMIK_JUSTIFY), LV_FLEX_ALIGN_START);
    root->align = tree_place(P(c, node, LUMIK_ALIGN), 0xFF);
}

/* Whether a record of the entered tree takes a press. */
/* @cost O(nodes) per build; nodes = the island's records */
static bool tree_island_pressable(void)
{
    for (uint16_t at = 1; at < s_tree.count; at++)
        if (tree_takes_press(&s_tree.n[at])) return true;
    return false;
}

/* The host's record and its children's under it, in the entered tree. False: a child was refused, and it is logged. */
/* @cost O(nodes x classes x items x keys) per host; as tree_add; bounded: the children's subtrees together are the host's nodes, each added once */
static bool tree_island_children(ctx_t *c, lumiv_t node, int kind)
{
    tree_island_root(c, node, kind);
    uint16_t last = TREE_NONE;
    LUMIV_FOREACH(child, P(c, node, LUMIK_CHILDREN)) {
        int added = tree_add(c, child, 0, kind);
        if (added < 0) {
            tree_refusal_logged();
            return false;
        }
        if (last == TREE_NONE) s_tree.n[0].first = (uint16_t) added;
        else s_tree.n[last].next = (uint16_t) added;
        last = (uint16_t) added;
    }
    return true;
}

/* The children of `node` as records under `host`, in place of objects: false, and the object path builds them. */
/* @cost O(nodes x (keys x rows + classes x items x keys) + looks x entries x tracks x entries x sets) per host; as tree_cover_children, tree_add and tree_settle; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_island_build(ctx_t *c, lv_obj_t *host, lumiv_t node, int kind)
{
    tree_t *tree = tree_new(c->doc, host, host);
    if (!tree) {
        tree_refused("memory");
        return false;
    }
    tree_t *was = tree_enter(tree);
    uint16_t scope = c->fs;
    bool built = tree_open(host) && tree_island_children(c, node, kind);
    c->fs = scope;
    c->cls_valid = false;
    if (built) tree_island_read(host);
    if (built && tree_fills_a_hug()) {
        tree_reason_once("host", "fill-in-hug");
        built = false;
    }
    bool presses = built && tree_island_pressable();
    if (built && presses && lv_obj_has_flag(host, LV_OBJ_FLAG_CLICKABLE)) {
        tree_reason_once("host", "press");
        built = false;
    }
    if (!built) {
        tree_drop(tree, false);
        tree_leave(was);
        return false;
    }
    tree_settle(c);
    c->fs = scope;
    c->cls_valid = false;
    c->rep->nodes += s_tree.count - 1;
    tree_island_lay();
    if (!s_tree.n_look) {   /* nothing of it ever moves: no heartbeat */
        lv_timer_delete(s_tree.timer);
        s_tree.timer = NULL;
    }
    lv_obj_add_event_cb(host, tree_host_cb, LV_EVENT_ALL, tree);
    if (presses) lv_obj_add_flag(host, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_refresh_self_size(host);
    tree_leave(was);
    return true;
}

#endif

/* build_node()'s question after it built `host`: whether records draw its children. Only in a document the cover
 * table did not take whole, under a row, col or box whose every child the table covers and that itself does nothing
 * the records under it cannot follow; each host refused for its own doing is counted by name. */
/* @cost O(nodes x (keys x rows + classes x items x keys) + looks x entries x tracks x entries x sets) per host; as tree_island_build; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_island(ctx_t *c, lv_obj_t *host, lumiv_t node, flow_t flow)
{
#ifndef LUMILANG_LVGL_MOCK
    if (!s_tree_island_doc || c->doc != s_tree_island_doc || !c->record) return false;
    lumiv_t type = P(c, node, LUMIK_TYPE);
    int kind = lumiv_is_str(type) ? tree_kind(lumiv_vocab(type)) : -1;
    if (!(kind == TK_ROW && flow == FLOW_ROW) && !(kind == TK_COL && flow == FLOW_COL) && !(kind == TK_BOX && flow == FLOW_NONE)) return false;
    if (!tree_cover_children(c, node)) return false;
    const char *refusal = tree_island_refusal(c, host, node);
    if (refusal) {
        tree_reason_once("host", refusal);
        return false;
    }
    return tree_island_build(c, host, node, kind);
#else
    (void) c; (void) host; (void) node; (void) flow;
    return false;
#endif
}

/* ------------------------------------------------------------------------------------------------------- report -- */

/* @@TREE: what drew the held document, and what kept the rest of it on objects. */
/* @cost O(trees + reasons) per report; reasons <= TREE_REASONS */
void lumilang_tree_report_debug(FILE *out)
{
    unsigned whole = 0, islands = 0, records = 0;
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (!tree_live(tree)) continue;
        if (tree->host) islands++; else whole++;
        records += tree->count - (tree->host ? 1u : 0u);
    }
    fprintf(out, "@@TREE {\"mode\":%d,\"whole\":%u,\"islands\":%u,\"records\":%u,\"nodes\":%u,\"refused\":%u,\"lost\":%u,\"reasons\":[",
            tree_mode(), whole, islands, records, (unsigned) s_tree_cover.walked, (unsigned) s_tree_cover.refused, (unsigned) s_tree_cover.lost);
    for (uint16_t at = 0; at < s_tree_cover.count; at++)
        fprintf(out, "%s[\"%s\",%u,%u]", at ? "," : "", s_tree_cover.reason[at].name, (unsigned) s_tree_cover.reason[at].nodes,
                (unsigned) s_tree_cover.reason[at].sole);
    fputs("]}\n", out);
}
