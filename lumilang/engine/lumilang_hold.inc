#pragma once
/* The records of LumiLang's own beside each object: its id and what its box re-places. A part of lumilang.c. @req UI-51 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* What a box's resize re-places: a `%` size's pixel and percent parts per axis and `at`, in a record of LumiLang's and
 * not in LVGL's pool. The object's user_data points at its record, the id inside: lumilang_obj_id() reads through it, and
 * the value dies with the object, so no delete hook. A record of a deleted object is dropped when the block fills. */
enum { HOLD_W, HOLD_H, HOLD_AT };
#define HOLD_NONE UINT32_MAX
typedef struct { const char *id; uint32_t v[3]; } hold_t;
static hold_t *s_hold;
static uint32_t s_hold_used, s_hold_cap;

static hold_t *hold_of(const lv_obj_t *o)
{
    uintptr_t p = (uintptr_t) lv_obj_get_user_data((lv_obj_t *) o), base = (uintptr_t) s_hold;
    return p >= base && p < base + s_hold_used * sizeof(hold_t) ? (hold_t *) p : NULL;
}

const char *lumilang_obj_id(const lv_obj_t *o)
{
#if LUMILANG_RECORDS
    (void) o;
    return NULL;   /* only the object build names an object (lumilang_obj_set_id); a record carries its own id */
#else
    hold_t *h = hold_of(o);
    return h ? h->id : lv_obj_get_user_data((lv_obj_t *) o);
#endif
}

void lumilang_obj_set_id(lv_obj_t *o, const char *id)
{
    hold_t *h = hold_of(o);
    if (h) h->id = id;
    else lv_obj_set_user_data(o, (void *) id);
}

typedef struct { hold_t *to; uint32_t live; } hold_move_t;

#ifndef LUMILANG_LVGL_MOCK
/* @cost O(1) per object */
static lv_obj_tree_walk_res_t hold_move(lv_obj_t *o, void *user)
{
    hold_move_t *move = user;
    hold_t *h = hold_of(o);
    if (!h) return LV_OBJ_TREE_WALK_NEXT;
    if (move->to) {
        move->to[move->live] = *h;
        lv_obj_set_user_data(o, &move->to[move->live]);
    }
    move->live++;
    return LV_OBJ_TREE_WALK_NEXT;
}

/* @cost O(objects) per walk; bounded: screens <= a few a display, every object once */
static void hold_walk(hold_move_t *move)
{
    for (lv_display_t *d = lv_display_get_next(NULL); d; d = lv_display_get_next(d)) {
        for (uint32_t k = 0; k < d->screen_cnt; k++) lv_obj_tree_walk(d->screens[k], hold_move, move);
        lv_obj_tree_walk(lv_display_get_layer_top(d), hold_move, move);
        lv_obj_tree_walk(lv_display_get_layer_sys(d), hold_move, move);
    }
}

#endif

/* The live records moved to a block half as large again; a failed allocation is refused by lumilang_mem(). */
/* @cost O(objects) per call; two walks, only when the block fills or the document goes */
static bool hold_compact(uint32_t least)
{
#ifdef LUMILANG_LVGL_MOCK   /* no display to walk: one block, as large as any suite needs */
    enum { MOCK_RECORDS = 4096 };
    if (least && s_hold) return false;
    if (least) s_hold = lumilang_malloc(MOCK_RECORDS * sizeof *s_hold);
    s_hold_cap = s_hold ? MOCK_RECORDS : 0;
    return s_hold != NULL;
#else
    hold_move_t move = {0};
    hold_walk(&move);
    uint32_t cap = LV_MAX(move.live + move.live / 2, least);
    hold_t *to = cap ? lumilang_malloc(cap * sizeof *to) : NULL;
    if (cap && !to) return false;
    move = (hold_move_t) { .to = to };
    if (to) hold_walk(&move);
    free(s_hold);
    s_hold = to;
    s_hold_used = move.live;
    s_hold_cap = cap;
    return true;
#endif
}

/* A failed allocation leaves `o` as it was placed: a build is refused for it (lumilang_mem()). */
/* @cost O(objects) per full block; O(1) per put else */
static void hold_put(lv_obj_t *o, int slot, uint32_t v)
{
    hold_t *h = hold_of(o);
    if (!h) {
        if (s_hold_used == s_hold_cap && !hold_compact(8)) return;
        h = &s_hold[s_hold_used++];
        *h = (hold_t) { lv_obj_get_user_data(o), { HOLD_NONE, HOLD_NONE, HOLD_NONE } };
        lv_obj_set_user_data(o, h);
    }
    h->v[slot] = v;
}

static bool hold_get(const lv_obj_t *o, int slot, uint32_t *v)
{
    hold_t *h = hold_of(o);
    if (!h || h->v[slot] == HOLD_NONE) return false;
    *v = h->v[slot];
    return true;
}
