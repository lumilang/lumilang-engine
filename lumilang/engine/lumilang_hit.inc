#pragma once
/* A node's hit shape: a union of convex pieces that replaces its box as the area a press lands in. A part of lumilang.c. @req UI-88 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_hit_math.h"

static lv_obj_t *s_poly_pad;   /* the polygon the pad redirect chose for this press (lumilang_zone.inc) */

#define HIT_WORDS_MAX (1 + HIT_MAX_PIECES * (1 + 2 * HIT_MAX_VERTS))

/* LVGL asks whether a point is on this node; the blob is the user data. HIT_TEST never bubbles, so it is the node's own. */
static void hit_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    lv_hit_test_info_t *info = lv_event_get_param(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    info->res = hit_test(lv_event_get_user_data(e), lv_area_get_width(&a), lv_area_get_height(&a), info->point->x - a.x1, info->point->y - a.y1);
}

/* A polygon that takes a press is touchable where it is drawn (UI-88): its own laid-out points, even-odd, and the pad
 * around the outline when the pad redirect chose it for this press. Points and the pixel are doubled, so a pixel is its centre. */
/* @cost O(pts) per press; pts <= LUMILANG_LINE_MAX_POINTS */
static bool polygon_covers(lv_obj_t *o, int32_t x, int32_t y, int32_t pad)
{
    const line_draw_t *ld = line_draw_of(o);
    hit_pt_t p[LUMILANG_LINE_MAX_POINTS];
    int n = ld ? LV_MIN(ld->n, LUMILANG_LINE_MAX_POINTS) : 0;
    for (int k = 0; k < n; k++) p[k] = (hit_pt_t) { 2 * (int32_t) ld->pt[k].x, 2 * (int32_t) ld->pt[k].y };
    return n >= 3 && hit_outline(p, n, (hit_pt_t) { 2 * x + 1, 2 * y + 1 }, 2 * pad);
}

/* @cost O(pts) per hit test; as polygon_covers */
static void polygon_hit_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_current_target_obj(e);
    lv_hit_test_info_t *info = lv_event_get_param(e);
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    info->res = polygon_covers(o, info->point->x - a.x1, info->point->y - a.y1, o == s_poly_pad ? zone_pad(o) : 0);
}

static bool hit_is_polygon(lv_obj_t *o)
{
    return event_dsc_of(o, polygon_hit_cb) != NULL;
}

/* The pad redirect chose o for this press: its pad ring is now part of the click area. */
static void polygon_pad_for(lv_obj_t *o)
{
    s_poly_pad = o;
    lv_obj_set_ext_click_area(o, zone_pad(o));
}

/* A polygon target: its outline in px of its box, and the pad round it. */
/* @cost O(pts) per dump; pts <= LUMILANG_LINE_MAX_POINTS */
static void outline_json(lv_obj_t *obj, const line_draw_t *ld, FILE *out)
{
    fprintf(out, ",\"outline\":[");
    for (int i = 0; i < ld->n; i++) fprintf(out, "%s%d,%d", i ? "," : "", (int) ld->pt[i].x, (int) ld->pt[i].y);
    fprintf(out, "],\"pad\":%d", (int) zone_pad(obj));
}

static void hit_free_cb(lv_event_t *e)
{
    lv_free(lv_event_get_user_data(e));
}

/* A node's blob, if it has one: the proof it is shaped. */
static const int16_t *hit_blob_of(lv_obj_t *o)
{
    lv_event_dsc_t *d = event_dsc_of(o, hit_cb);
    return d ? lv_event_dsc_get_user_data(d) : NULL;
}

/* A number in percent as box units, rounded the way lumilangcheck rounds. */
static bool hit_units(lumiv_t v, int32_t *out)
{
    if (!lumiv_is_num(v)) return false;
    double u = floor(lumiv_dbl(v) * 100.0 + 0.5);
    if (u < HIT_MIN || u > HIT_MAX) return false;
    *out = (int32_t) u;
    return true;
}

/* One position through the polygon code's own reader (UI-50): `[x, y]` or `{x, y}`, never polar. */
static bool hit_pair(lumiv_t v, hit_pt_t *out)
{
    lumiv_t c[2];
    return !line_pt_comps(v, c) && hit_units(c[0], &out->x) && hit_units(c[1], &out->y);
}

/* Why a hit shape was refused, the one F100 code: 1 no press, 2 zone beside it, 3 pieces not 1 to 8, 4 points not 3 to 8,
 * 5 a number out of -100 to 200 or a pair that is not [x, y] or a radius not above 0, 6 not a poly, circle or ellipse, 7 no pool. */
typedef struct { int code, piece; } hit_fault_t;

static int hit_fail(hit_fault_t *f, int code, int piece)
{
    f->code = code;
    f->piece = piece;
    return 0;
}

/* A poly into w[]: its points, which lumilangcheck holds convex; the words it took, or 0 with the fault set. */
/* @cost O(pts^2) per piece; pts <= HIT_MAX_VERTS, lumiv_at walks i siblings */
static int hit_poly(lumiv_t sh, int idx, int16_t *w, hit_fault_t *f)
{
    lumiv_t pts = lumiv_get(sh, LUMIK_POINTS);
    unsigned n = lumiv_is_arr(pts) ? lumiv_len(pts) : 0;
    if (n < 3 || n > HIT_MAX_VERTS) return hit_fail(f, 4, idx);
    w[0] = (int16_t) (HIT_POLY | (int) n << 4);
    for (unsigned i = 0; i < n; i++) {
        hit_pt_t p;
        if (!hit_pair(lumiv_at(pts, i), &p)) return hit_fail(f, 5, idx);
        w[1 + 2 * i] = (int16_t) p.x;
        w[2 + 2 * i] = (int16_t) p.y;
    }
    return 1 + 2 * (int) n;
}

/* A circle or an ellipse into w[], likewise. */
static int hit_conic(lumiv_t sh, bool circle, int idx, int16_t *w, hit_fault_t *f)
{
    hit_pt_t at, r = { 0, 0 };
    lumiv_t rad = lumiv_get(sh, LUMIK_RADIUS);
    if (!(hit_pair(lumiv_get(sh, LUMIK_AT), &at) && (circle ? hit_units(rad, &r.x) : hit_pair(rad, &r))) || r.x <= 0 || (!circle && r.y <= 0))
        return hit_fail(f, 5, idx);
    w[0] = (int16_t) (circle ? HIT_CIRCLE : HIT_ELLIPSE);
    w[1] = (int16_t) at.x;
    w[2] = (int16_t) at.y;
    w[3] = (int16_t) r.x;
    if (circle) return 4;
    w[4] = (int16_t) r.y;
    return 5;
}

/* `hit`'s blob in w[HIT_WORDS_MAX]: the words it took, or 0 with the fault set. */
/* @cost O(pieces x pts^2) per build; pieces <= HIT_MAX_PIECES, pts as hit_poly */
static int hit_compile(lumiv_t hit, int16_t *w, hit_fault_t *f)
{
    unsigned n = lumiv_is_arr(hit) ? lumiv_len(hit) : 1;
    if (n < 1 || n > HIT_MAX_PIECES) return hit_fail(f, 3, 0);
    int at = 1;
    for (unsigned i = 0; i < n; i++) {
        lumiv_t sh = lumiv_is_arr(hit) ? lumiv_at(hit, i) : hit;
        int kind = lumiv_is_obj(sh) ? lumiv_vocab(lumiv_get(sh, LUMIK_SHAPE)) : -1;
        int took = kind == LUMIVV_POLY ? hit_poly(sh, (int) i, w + at, f)
                 : kind == LUMIVV_CIRCLE || kind == LUMIVV_ELLIPSE ? hit_conic(sh, kind == LUMIVV_CIRCLE, (int) i, w + at, f)
                 : hit_fail(f, 6, (int) i);
        if (!took) return 0;
        at += took;
    }
    w[0] = (int16_t) n;
    return at;
}

#ifndef LUMILANG_LVGL_MOCK
/* A target on 3D items (`hit_items`: an id or a list): the press lands where one shows. @req UI-104 */
/* @cost O(scenes x items x faces x pts) per press; as s3_hit; bounded: each face once a scene */
static void s3_hit_cb(lv_event_t *e)
{
    lv_hit_test_info_t *info = lv_event_get_param(e);
    info->res = s_scene_hit && s_scene_hit(*(lumiv_t *) lv_event_get_user_data(e), info->point->x, info->point->y);
}

/* `hit_items`: pressed where a named 3D item shows; false when the node states none or does not answer a press. */
static bool hit_items_attach(lv_obj_t *object, lumiv_t node)
{
    lumiv_t items = lumiv_get(node, LUMIK_HIT_ITEMS), *keep = (lumiv_is_str(items) || lumiv_is_arr(items)) && press_answers(object) ? lv_malloc(sizeof *keep) : NULL;
    if (!keep) return false;
    *keep = items;
    lv_obj_add_flag(object, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_add_event_cb(object, s3_hit_cb, LV_EVENT_HIT_TEST, keep);
    lv_obj_add_event_cb(object, hit_free_cb, LV_EVENT_DELETE, keep);
    return true;
}
#endif

/* @cost O(pieces x pts^2) per node build; as hit_compile */
static void apply_hit(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t hit = lumiv_get(node, LUMIK_HIT);
#ifndef LUMILANG_LVGL_MOCK
    if (hit_items_attach(o, node)) return;
#endif
    if (!lumiv_ok(hit)) {
        if (lumiv_vocab(lumiv_get(node, LUMIK_TYPE)) == LUMIVV_POLYGON && press_answers(o) && line_draw_of(o)) {
            lv_obj_add_flag(o, LV_OBJ_FLAG_ADV_HITTEST);
            lv_obj_add_event_cb(o, polygon_hit_cb, LV_EVENT_HIT_TEST, NULL);
        }
        return;
    }
    hit_fault_t f = { 0, 0 };
    int16_t w[HIT_WORDS_MAX], *blob = NULL;
    int words = 0;
    if (!press_answers(o)) hit_fail(&f, 1, 0);
    else if (lumiv_ok(lumiv_get(node, LUMIK_ZONE)) || lumiv_ok(lumiv_get(lumiv_get(node, LUMIK_DRAG), LUMIK_ZONE))) hit_fail(&f, 2, 0);
    else if ((words = hit_compile(hit, w, &f)) && !(blob = lv_malloc((size_t) words * 2))) hit_fail(&f, 7, 0);
    if (f.code || !words) {
        LUMILOG(W, 100, "hit area refused (fault %d at piece %d), so the node keeps its box", f.code, f.piece);
        c->rep->ignored_props++;
        return;
    }
    memcpy(blob, w, (size_t) words * 2);
    lv_obj_add_flag(o, LV_OBJ_FLAG_ADV_HITTEST);
    lv_obj_add_event_cb(o, hit_cb, LV_EVENT_HIT_TEST, blob);
    lv_obj_add_event_cb(o, hit_free_cb, LV_EVENT_DELETE, blob);
}

/* A shaped node's pieces for the tree dump, in box units: [{"poly":[x,y,...]},{"circle":[cx,cy,r]},{"ellipse":[cx,cy,rx,ry]}]. */
/* @cost O(pieces x pts) per dump; pieces <= HIT_MAX_PIECES, pts <= HIT_MAX_VERTS */
void lumilang_node_hit_json(lv_obj_t *obj, FILE *out)
{
    const int16_t *q = hit_blob_of(obj);
    const line_draw_t *ld = hit_is_polygon(obj) ? line_draw_of(obj) : NULL;
    if (ld) outline_json(obj, ld, out);
    if (ld || !q) return;
    fputs(",\"hit\":[", out);
    for (int k = 0, left = *q++; k < left; k++) {
        int kind = q[0] & 15, n = q[0] >> 4, len = kind == HIT_POLY ? 2 * n : kind == HIT_CIRCLE ? 3 : 4;
        fprintf(out, "%s{\"%s\":[", k ? "," : "", kind == HIT_POLY ? "poly" : kind == HIT_CIRCLE ? "circle" : "ellipse");
        for (int i = 0; i < len; i++) fprintf(out, "%s%d", i ? "," : "", q[1 + i]);
        fputs("]}", out);
        q += 1 + len;
    }
    fputc(']', out);
}
