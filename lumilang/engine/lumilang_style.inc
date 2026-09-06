#pragma once
/* What a style class paints onto a widget, and the
 * style-refresh batching a build runs inside.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------- styles --- */

/* Depth is a tint, and a panel with no `surface2` has none. The substitute is a
 * hairline, put on HERE because a document that had to know its panel would not
 * be a LumiLang document. Skipped if the document set a border. @req UI-11 */
static void hairline_if_no_ladder(const ctx_t *c, lv_obj_t *o, lumiv_t st,
                                  lumiv_t when, int bg_vocab)
{
    if (lumilang_theme_has_ladder()) return;
    if (bg_vocab == LUMIVV_FREE || bg_vocab == LUMIVV_HEX) return;
    if (bg_vocab == LUMIVV_BG) return;                  /* the page is not a card */
    /* A button with `text` gets its style applied twice, to the button and to
     * the label build() makes for it - so without this every digit gets a
     * frame. */
    if (lv_obj_check_type(o, &lv_label_class)) return;
    if (lumiv_ok(st) && lumiv_ok(patched_in(c, st, when, LUMIK_BORDER_W))) return;
    lv_obj_set_style_border_width(o, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(o, lumilang_token("outline"), LV_PART_MAIN);
    lv_obj_set_style_border_opa(o, LV_OPA_COVER, LV_PART_MAIN);
}

/* One list, so the writer below and count_ignored_styles() cannot disagree
 * about what a class may say. lumilang/test_lumilang.py holds them equal. @req UI-19
 */
static const unsigned char STYLE_PAINT_ID[] = {
    LUMIK_BG, LUMIK_COLOR, LUMIK_BORDER, LUMIK_BORDER_W, LUMIK_RADIUS, LUMIK_PAD, LUMIK_OPA, LUMIK_FONT,
};
#define N_STYLE_PAINT (sizeof(STYLE_PAINT_ID) / sizeof(STYLE_PAINT_ID[0]))

static bool is_style_paint_key(int key)
{
    for (unsigned i = 0; i < N_STYLE_PAINT; i++)
        if (STYLE_PAINT_ID[i] == key) return true;
    return false;
}

/* Every read goes through patched(), so a class carries its own breakpoints as
 * a node does. The LAYOUT half of a class reaches the object through P()
 * instead. @req UI-19 */
static void apply_style_obj(ctx_t *c, lv_obj_t *o, lumiv_t st)
{
    lumiv_t when = lumiv_get(st, LUMIK_WHEN);
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BG))) {
        lv_obj_set_style_bg_color(o, token_of(v), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
        hairline_if_no_ladder(c, o, st, when, lumiv_vocab(v));
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_COLOR)))
        lv_obj_set_style_text_color(o, token_of(v), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER)))
        lv_obj_set_style_border_color(o, token_of(v), LV_PART_MAIN);
    /* length_of(): device pixels or millimetres, never a percentage. #65. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_BORDER_W)))
        lv_obj_set_style_border_width(o, length_of(c, v, LUMIK_BORDER_W, "style", 0),
                                      LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_RADIUS)))
        lv_obj_set_style_radius(o, length_of(c, v, LUMIK_RADIUS, "style", 0),
                                LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_PAD)))
        lv_obj_set_style_pad_all(o, length_of(c, v, LUMIK_PAD, "style", 0),
                                 LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_OPA)))
        lv_obj_set_style_opa(o, (lv_opa_t) lumiv_int(v, 0), LV_PART_MAIN);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_FONT))) {
        const lv_font_t *f = font_role_v(scaled_role_v(lumiv_vocab(v)));
        if (f) lv_obj_set_style_text_font(o, f, LV_PART_MAIN);
    }
}

/* Structural, not a value: swapping `lit` for `dim` in place would mean
 * unsetting what the outgoing branch set, and a style does not record that.
 * ONCE PER BUILT OBJECT, not inside flatten_ref(), which runs under a memo a
 * build evicts and refills. @req UI-8 @req DEV-3 */
static void record_cond_refs(ctx_t *c, lv_obj_t *o, lumiv_t ref, int depth)
{
    if (!lumiv_ok(ref) || depth > LUMILANG_NODE_CLASSES) return;
    if (lumiv_is_arr(ref)) {
        LUMIV_FOREACH(r, ref) record_cond_refs(c, o, r, depth + 1);
    } else if (lumiv_is_obj(ref) && lumiv_ok(lumiv_get(ref, LUMIK__))) {
        bool on = truthy(c, ref);
        if (state_binding(ref)) lumip_add(c, o, ref, LUMIP_COND, on);
        record_cond_refs(c, o, lumiv_get(ref, on ? LUMIK_THEN : LUMIK_ELSE), depth + 1);
    }
}

/* Application order here so the last class named wins the paint, and in reverse
 * in P() so the same class wins a property. @req UI-8 @req UI-19 */
static void apply_styles(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    if (!lumiv_ok(c->styles)) return;
    resolve_node_classes(c, node);
    record_cond_refs(c, o, doc_node(c, c->cls_ref), 0);
    for (int i = 0; i < c->n_cls; i++)
        apply_style_obj(c, o, doc_node(c, c->cls[i]));
}

/* A class is where an unread key is least visible: nothing in the schema stands
 * between a typo and a screen that ignores it. @req FMT-1 @req UI-19 */
static void count_ignored_style_body(ctx_t *c, lumiv_t body, const char *name,
                                     int namelen, bool in_when, bool active,
                                     uint32_t *mask)
{
    LUMIV_FOREACH(v, body) {
        int key = lumiv_key(v);
        if (key == LUMIK_NONE) continue;
        if (key == LUMIK_WHEN) {
            /* Naming it beats reporting its contents as eighteen unknown keys.
             */
            if (in_when) {
                c->rep->ignored_props++;
                ESP_LOGW(TAG, "style '%.*s': a `when` inside a `when` is not read here",
                         namelen, name);
                continue;
            }
            LUMIV_FOREACH(patch, v) {
                if (!lumiv_is_obj(patch)) continue;
                /* Which size class a patch is for decides only whether its keys
                 * enter the mask, not whether they are READ at all. */
                int pk = lumiv_key(patch);
                bool on = false;
                if (pk >= LUMIK_CLASS_FIRST && pk < LUMIK_CLASS_FIRST + N_CLASSES)
                    on = c->active[pk - LUMIK_CLASS_FIRST];
                count_ignored_style_body(c, patch, name, namelen, true, on, mask);
            }
            continue;
        }
        int idx = class_key_index(key);
        bool known = idx >= 0;
        if (known) {
            /* A key inside an INACTIVE `when` counts as read - this panel is
             * simply not in that class - but must not enter the mask, which
             * describes what P()'s walk would find. */
            if (mask && !(in_when && !active)) *mask |= 1u << idx;
        } else {
            known = is_style_paint_key(key);
        }
        if (!known) {
            unsigned klen = 0;
            const char *ks = luminode_key_span(v.d, v.h, &klen);
            c->rep->ignored_props++;
            ESP_LOGW(TAG, "'%.*s' in style '%.*s' is not read here",
                     (int) klen, ks ? ks : "", namelen, name);
        }
    }
}

/* Both questions ask the same thing of the same key, so they are asked together
 * and the mask is kept for the render. @req UI-19 @req CAP-3 */
static void count_ignored_styles(ctx_t *c, lumiv_t styles)
{
    LUMIV_FOREACH(st, styles) {
        if (!lumiv_is_obj(st)) continue;
        uint32_t m = 0;
        unsigned nlen = 0;
        const char *nm = luminode_key_span(st.d, st.h, &nlen);
        count_ignored_style_body(c, st, nm ? nm : "?", nm ? (int) nlen : 1,
                                 false, true, &m);
        if (c->n_masks < LUMILANG_STYLE_MASKS) {
            c->masks[c->n_masks].of = st.h;
            c->masks[c->n_masks].keys = m;
            c->n_masks++;
        }
    }
}

/* ------------------------------------------------- one refresh per object --
 *
 * `lv_obj_set_style_*()` is a setter that is also a NOTIFICATION, and a build
 * throws every one away with the next - so refreshing is suppressed and done
 * once per object. ~/research/lumilang-style-batch.md.
 *
 * THREE FACTS ABOUT LVGL 9.4, read out of the pinned source:
 *
 * 1. `lv_obj_enable_style_refresh()` writes ONE GLOBAL BOOL (`style_refr`,
 *    lv_obj_style.c:22) with no getter, so s_batch_depth is this file's own.
 * 2. LVGL RE-ENABLES IT UNCONDITIONALLY at the end of
 *    `lv_obj_class_init_obj()` and `lv_obj_destructor()` - the complete list -
 *    so a batch is re-armed after every create and delete.
 * 3. `refresh_children_style()` only INVALIDATES a descendant; it does not call
 *    `lv_obj_refresh_ext_draw_size()` or `lv_obj_update_layer_type()` there.
 *
 * NOTHING IN THIS TREE CAN SEE A MISSED REFRESH - an arm with batch_finish()
 * stubbed out draws every framebuffer identically - so anything that writes a
 * transform, `opa_layered` or a `blend_mode` must bring its own pixel test.
 *
 * THE RULE THE REST OF THE FILE KEEPS: a batch is a span of style WRITES with
 * no geometry READ inside it. */

static int s_batch_depth;

/* A no-op outside a batch, where LVGL's own state must win. */
static inline lv_obj_t *batch_rearm(lv_obj_t *o)
{
    if (s_batch_depth) lv_obj_enable_style_refresh(false);
    return o;
}

static void batch_begin(void)
{
    s_batch_depth++;
    lv_obj_enable_style_refresh(false);
}

/* THE INVARIANT: a node's style writes all happen BEFORE its children are
 * built - `lv_obj_refresh_style()` walks the whole subtree, so from an ancestor
 * of a finished tree it runs once per level. */
static void batch_finish(lv_obj_t *o)
{
    if (!o) return;
    lv_obj_enable_style_refresh(true);
    lv_obj_refresh_style(o, LV_PART_ANY, LV_STYLE_PROP_ANY);
    batch_rearm(NULL);
}

/* NO SWEEP OF THE BUILT TREE: the only sweep the public API offers does not
 * call lv_obj_refresh_ext_draw_size() or lv_obj_update_layer_type() on a
 * descendant, which are exactly the two that go wrong when a batch_finish() is
 * missed. The depth counter stops an inner batch un-suppressing an outer one.
 */
static void batch_end(void)
{
    if (s_batch_depth > 0) s_batch_depth--;
    lv_obj_enable_style_refresh(true);
    batch_rearm(NULL);
}

static lv_obj_t *build(ctx_t *c, lv_obj_t *parent, lumiv_t node, flow_t pflow);

