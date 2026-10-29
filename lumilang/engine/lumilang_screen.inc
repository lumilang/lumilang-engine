#pragma once
/* The size classes a resolution resolves to, and what survives one screen
 * being replaced by the next. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------- entry ------ */

/* A size class is a physical size in units of TOUCH.md rule 1's 7 mm floor (UI-5 `need`); a panel told no density gets lumilang.h's default. @req UI-5 @req UI-7 */
#define CLASS_COMPACT_MM  42.0
#define CLASS_WIDE_MM    100.0

/* The size classes `w`x`h` device pixels resolve to at this panel's dpi and shape, in CLASS_NAMES order. */
static void classes_of(int32_t w, int32_t h, bool active[N_CLASSES])
{
    int32_t lo = LUMILANG_UNPX(w < h ? w : h), hi = LUMILANG_UNPX(w > h ? w : h);
    /* `round` is not a function of the resolution: the panel tells it, or a 466x466 round one comes out regular,landscape. */
    active[0] = s_round;                     /* round    */
    double lo_mm = lo * 25.4 / s_dpi, hi_mm = hi * 25.4 / s_dpi;
    active[1] = lo_mm < CLASS_COMPACT_MM;                     /* compact  */
    active[2] = lo_mm >= CLASS_COMPACT_MM && lo_mm <= CLASS_WIDE_MM;
    active[3] = hi_mm > CLASS_WIDE_MM;                        /* wide     */
    active[4] = h > w;                       /* portrait */
    active[5] = w >= h;                      /* landscape*/
}

/* `active` as the report and the announce write it: "round,compact,landscape". */
static void classes_text(const bool active[N_CLASSES], char *out, size_t n)
{
    out[0] = '\0';
    for (int i = 0; i < N_CLASSES; i++) {
        if (!active[i]) continue;
        if (out[0]) strncat(out, ",", n - strlen(out) - 1);
        strncat(out, CLASS_NAMES[i], n - strlen(out) - 1);
    }
}

static void resolve_classes(ctx_t *c, int32_t w, int32_t h)
{
    classes_of(w, h, c->active);
    classes_text(c->active, c->rep->classes, sizeof(c->rep->classes));
}

/* The width of the system gesture strips, in device pixels. Not applied to any
 * document root - see lumilang.h's comment on lumilang_set_safe_inset(). @req UI-4 */
static int32_t s_safe_inset;

/* ------------------------------------------- what survives a rebuild ------ */

/* Each scrolling view kept as the item it showed and the pixels into it. A key
 * is the node's id, else an `each` item's `key`/`id` in state, else its index
 * path qualified by type (holds only for adds after it). A fixed table, never
 * per node. @req HA-2 */
#define LUMILANG_MAX_SCROLL_KEEP 8
#define KEY_BY_INDEX 1u           /* an `each` item with no key in state: its index */
typedef struct { uint32_t box, item; int32_t idx, off, x, y; } scroll_pos_t;
static scroll_pos_t s_keep[LUMILANG_MAX_SCROLL_KEEP];
static int s_n_keep;

/* A node's id, else its place `at` under the parent keyed `up`, with its type. */
static uint32_t scroll_key(lv_obj_t *o, uint32_t up, uint32_t at)
{
    const char *id = (const char *) lv_obj_get_user_data(o);
    if (id && *id) return lumim_fnv(LUMIM_FNV0, id, strlen(id));
    const lv_obj_class_t *cls = lv_obj_get_class(o);
    return lumim_fnv(lumim_fnv(up, &at, sizeof at), &cls, sizeof cls);
}

/* A list item's `key`, else `id`, in state; 0 for none. */
/* @cost O(keys) per call; bounded: an item's keys */
static uint32_t virt_key_at(lumiv_t item)
{
    lumiv_t k = lumiv_get_name(item, "key", 3);
    if (!lumiv_ok(k)) k = lumiv_get_name(item, "id", 2);
    unsigned len = 0;
    const char *s = lumiv_span(k, &len);
    return s && len ? lumim_fnv(LUMIM_FNV0 ^ 0x5a, s, len) | 2u : 0;
}

static bool scrolls_x(lv_obj_t *o)
{
    lv_dir_t d = lv_obj_get_scroll_dir(o);
    return (d & LV_DIR_HOR) && !(d & LV_DIR_VER);
}

static bool keeps(lv_obj_t *o)
{
    /* a list's holder or sizer, not a node; a parked gate's root, which a build would not make */
    return !lv_obj_has_flag_any(o, LV_OBJ_FLAG_USER_2 | LV_OBJ_FLAG_HIDDEN);
}

/* The first child in view along the axis, its place and how far the view starts into it. */
/* @cost O(children) per call; children = a container's */
static lv_obj_t *first_in_view(lv_obj_t *o, bool x, uint32_t *at, int32_t *off)
{
    lv_area_t view, a;
    lv_obj_get_content_coords(o, &view);
    int32_t start = x ? view.x1 : view.y1, best_at = INT32_MAX;
    lv_obj_t *best = NULL;
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0, k = 0; i < n; i++) {
        lv_obj_t *ch = lv_obj_get_child(o, i);
        if (!keeps(ch)) continue;
        uint32_t here = k++;
        lv_obj_get_coords(ch, &a);
        if ((x ? a.x2 : a.y2) < start || (x ? a.x1 : a.y1) >= best_at) continue;
        best = ch;
        best_at = x ? a.x1 : a.y1;
        *at = here;
    }
    if (best) *off = start - best_at;
    return best;
}

/* A list's item in view is its own logical one, not what its window's coordinates say (#186). */
/* @cost O(items) per call; items = the list's, lumiv_at walks view_first siblings */
static void keep_virt(const lumilang_virt_state_t *vt, scroll_pos_t *k)
{
    int32_t px = vt->scroll_x ? k->x : k->y;
    k->idx = vt->pub.view_first;
    k->off = vt->pub.paged ? 0 : px - k->idx / vt->items_per_line * vt->pitch;
    uint32_t s = k->idx < vt->pub.items ? virt_key_at(lumiv_at(vt->arr, (unsigned) k->idx)) : 0;
    k->item = s ? s : KEY_BY_INDEX;
}

/* @cost O(children + items) per scroller; as first_in_view, keep_virt */
static void keep_one(lv_obj_t *o, uint32_t key)
{
    if (!lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) || s_n_keep >= LUMILANG_MAX_SCROLL_KEEP) return;
    int32_t x = lv_obj_get_scroll_x(o), y = lv_obj_get_scroll_y(o);
    if (!x && !y && lv_obj_get_scroll_bottom(o) <= 0 && lv_obj_get_scroll_right(o) <= 0) return;
    scroll_pos_t *k = &s_keep[s_n_keep++];
    *k = (scroll_pos_t) { .box = key, .idx = -1, .x = x, .y = y };
    const lumilang_virt_state_t *vt = event_user_data(o, virt_scroll_cb);
    if (vt) {
        if (vt->measured && vt->pub.items > 0) keep_virt(vt, k);
        return;
    }
    uint32_t at = 0;
    lv_obj_t *ch = first_in_view(o, scrolls_x(o), &at, &k->off);
    if (ch) k->item = scroll_key(ch, key, at);
}

/* Where a list's kept item sits now: by its key, else the index it had (negative: none). */
/* @cost O(items x keys) per call; items = the list's, keys as virt_key_at */
static int list_anchor_index(const lumilang_virt_state_t *list, const scroll_pos_t *keep)
{
    int position = 0;
    if (keep->item != KEY_BY_INDEX)
        LUMIV_FOREACH(item, list->arr) {
            if (virt_key_at(item) == keep->item) return position;
            position++;
        }
    return keep->idx;
}

/* Where a list's kept item starts now; false before the list measured, or when the item is gone. */
/* @cost O(items x keys) per call; as list_anchor_index */
static bool list_anchor_px(const lumilang_virt_state_t *list, const scroll_pos_t *keep, int32_t *px)
{
    int index = list_anchor_index(list, keep);
    if (index < 0 || index >= list->pub.items || !list->measured) return false;
    *px = list->pub.paged ? (list->page_items ? index / list->page_items : 0) * list->viewport
                          : index / list->items_per_line * list->pitch + keep->off;
    return true;
}

/* Where the kept item starts now, as this container's scroll offset. */
/* @cost O(children + items x keys) per scroller; items = the list's, keys as virt_key_at */
static bool anchor_px(lv_obj_t *o, const scroll_pos_t *k, bool x, int32_t *px)
{
    const lumilang_virt_state_t *vt = event_user_data(o, virt_scroll_cb);
    if (vt) return list_anchor_px(vt, k, px);
    lv_area_t view, a;
    lv_obj_get_content_coords(o, &view);
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0, at = 0; i < n; i++) {
        lv_obj_t *ch = lv_obj_get_child(o, i);
        if (!keeps(ch) || scroll_key(ch, k->box, at++) != k->item) continue;
        lv_obj_get_coords(ch, &a);
        *px = (x ? lv_obj_get_scroll_x(o) + a.x1 - view.x1 : lv_obj_get_scroll_y(o) + a.y1 - view.y1) + k->off;
        return true;
    }
    return false;
}

/* @cost O(children + items x keys) per scroller; as anchor_px; bounded: s_keep holds <= LUMILANG_MAX_SCROLL_KEEP */
static void restore_one(lv_obj_t *o, uint32_t key)
{
    if (!lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE)) return;
    for (int i = 0; i < s_n_keep; i++) {
        const scroll_pos_t *k = &s_keep[i];
        if (k->box != key) continue;
        bool x = scrolls_x(o);
        int32_t px;
        if (k->item && anchor_px(o, k, x, &px)) {
            if (x) lv_obj_scroll_to_x(o, px, LV_ANIM_OFF);
            else   lv_obj_scroll_to_y(o, px, LV_ANIM_OFF);
        } else {   /* the item is gone: the pixels, bounded by LVGL at a shorter list's end */
            lv_obj_scroll_to_x(o, k->x, LV_ANIM_OFF);
            lv_obj_scroll_to_y(o, k->y, LV_ANIM_OFF);
        }
        return;
    }
}

/* `fn` on `o` and every node under it, each with its key. */
/* @cost O(nodes) per screen replace, plus fn at each node (a pointer, not scanned): keep_one, restore_one */
static void walk_keys(lv_obj_t *o, uint32_t key, void (*fn)(lv_obj_t *, uint32_t))
{
    fn(o, key);
    uint32_t n = lv_obj_get_child_count(o);
    for (uint32_t i = 0, at = 0; i < n; i++) {
        lv_obj_t *ch = lv_obj_get_child(o, i);
        if (keeps(ch)) walk_keys(ch, scroll_key(ch, key, at++), fn);
    }
}

/* @cost O(nodes) per screen replace; as walk_keys */
static void collect_scroll(lv_obj_t *scr) { walk_keys(scr, 0, keep_one); }
/* @cost O(nodes) per screen replace; as walk_keys */
static void restore_scroll(lv_obj_t *scr) { walk_keys(scr, 0, restore_one); }

/* ------------------------------------- a refresh that changed nothing ----- */

/* What produced the screen that is up, so rendering it again is nothing: a rebuild between a press and its release loses the tap; DEV-9 rebuilds from the retained document. */
static lv_obj_t *s_tracked_scr;        /* NULL when this file has no screen */
static int32_t s_key_w, s_key_h, s_key_bar;
static int s_key_dpi;
static float s_key_scale;
static bool s_key_round;

static void layers_clear(void);

static void forget_document(void);

/* A tracked screen deleted by somebody but lumilang_load() (a render clears s_tracked_scr first): no DELETE callback reads the document, so freeing it is safe; s_last_report stays. */
static void on_screen_deleted(lv_event_t *e)
{
    if (lv_event_get_target(e) == s_tracked_scr) {
        s_tracked_scr = NULL;
        /* A layer left on the top layer over a screen the core loaded would be
         * an overlay with nothing under it. */
        layers_clear();
        forget_document();
    }
}

/* A copy, not the caller's pointer: that is a stack variable, gone by the time a dump is taken. */
static lumilang_report_t s_last_report;
static bool s_have_last_report;

const lumilang_report_t *lumilang_last_report(void)
{
    return s_have_last_report ? &s_last_report : NULL;
}

void lumilang_set_safe_inset(int px)
{
    s_safe_inset = px > 0 ? px : 0;
}

int lumilang_safe_inset(void)
{
    return (int) s_safe_inset;
}

static int32_t s_bar_inset;

void lumilang_set_bar_inset(int px)
{
    s_bar_inset = px > 0 ? px : 0;
}

int lumilang_bar_inset(void)
{
    return (int) s_bar_inset;
}

/* Told, like the shape: the renderer cannot derive whether the bottom of the glass is a bar, a pill or strips. */
static const char *const NAV_MODES[] = { "gesture", "buttons", "edge" };
static uint8_t s_nav;

void lumilang_set_nav(const char *mode)
{
    for (uint8_t i = 0; mode && i < sizeof NAV_MODES / sizeof *NAV_MODES; i++)
        if (!strcmp(mode, NAV_MODES[i])) s_nav = i;
}

const char *lumilang_nav(void)
{
    return NAV_MODES[s_nav];
}

uint64_t lumilang_doc_id(void)
{
    return s_doc_owned && s_tracked_scr && s_tracked_scr == lv_screen_active()
         ? s_doc_fingerprint : 0;
}
