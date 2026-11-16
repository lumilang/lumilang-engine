/* POC, not for merge. The record path, refresh: the invalid areas and their join; then the display's frame,
 * the band loop and the flush, and the looks' clock, a timer of its own while one moves.
 * Included twice by lumilang_tree.inc: the invalid areas (TREE_REFRESH_AREAS) before paint, the loop after the looks. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_REFRESH_AREAS
/* ------------------------------------------------------------------------------------------ invalid areas (refr) -- */

/* The list's policy, lv_inv_area()'s with patches 0012 and 0014: an area inside a kept one is dropped; with every slot
 * taken, first the kept areas another holds go (the same pixels in fewer areas), then, still full, every kept area and
 * the new one join into the box that holds them all, never the whole screen for a change inside one card. Whether the
 * area was kept. The list is none until its first area and grows to the areas kept at once (tree_inv_room). */
static bool s_tree_inv_joined;   /* this screen's full list was joined into one box, which is logged the first time */
static uint16_t s_tree_inv_at = TREE_NONE;   /* the record whose paint area tree_inv() was last handed (tree_invalidate()); TREE_NONE: LVGL's */

/* The deepest record holding records `a` and `b`, TREE_NONE (LVGL's) for the root: records come after their ancestors,
 * so the later of two is never the other's ancestor and climbs. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static uint16_t tree_common(uint16_t a, uint16_t b)
{
    while (a != b && a < s_tree.count && b < s_tree.count) {   /* TREE_NONE, a record a cut let go of, or another tree's */
        if (a > b) a = s_tree.n[a].parent;
        else b = s_tree.n[b].parent;
    }
    return a == b ? a : TREE_NONE;
}

/* Room for one more area in the entered tree's list: none until its first area, TREE_INV_FIRST then, doubled as it fills
 * up to TREE_INV_MAX. False: no memory for more, the list as it was. */
static bool tree_inv_room(void)
{
    if (s_tree.n_inv < s_tree.cap_inv) return true;
    uint8_t room = (uint8_t) (s_tree.cap_inv ? LV_MIN(s_tree.cap_inv * 2u, TREE_INV_MAX) : TREE_INV_FIRST);
    lv_area_t *more = room > s_tree.cap_inv ? lumilang_realloc(s_tree.inv, sizeof(lv_area_t) * room) : NULL;
    if (!more) return false;
    s_tree.inv = more;
    s_tree.cap_inv = room;
    return true;
}

/* The kept areas joined with `*area` into the box that holds them all, the list emptied for it. */
/* @cost O(areas) per call; areas <= TREE_INV_MAX */
static void tree_inv_as_one(lv_area_t *area)
{
    for (uint16_t kept = 0; kept < s_tree.n_inv; kept++) lv_area_join(area, area, &s_tree.inv[kept]);
    s_tree.n_inv = 0;
}

/* A slot for one more area: the list's room, or with no memory for more (counted by the allocator) the kept areas and
 * `*area` as one box in the room there is. False: the tree has no list yet and no memory for one. */
/* @cost O(areas) per call; as tree_inv_as_one */
static bool tree_inv_slot(lv_area_t *area)
{
    if (tree_inv_room()) return true;
    if (!s_tree.cap_inv) return false;
    tree_inv_as_one(area);
    return true;
}

/* @cost O(areas x areas) per invalidation; areas <= TREE_INV_MAX */
static bool tree_inv_keep(const lv_area_t *area)
{
    lv_area_t a = *area;
    for (uint16_t kept = 0; kept < s_tree.n_inv; kept++)
        if (lv_area_is_in(&a, &s_tree.inv[kept], 0)) return false;
    uint16_t from = s_tree.n_inv ? tree_common(s_tree.inv_from, s_tree_inv_at) : s_tree_inv_at;   /* also the joined box's */
    if (s_tree.n_inv >= TREE_INV_MAX) {
        uint8_t count = 0;
        for (uint16_t one = 0; one < s_tree.n_inv; one++) {
            bool held = lv_area_is_in(&s_tree.inv[one], &a, 0);
            for (uint16_t other = 0; !held && other < s_tree.n_inv; other++)
                held = other != one && lv_area_is_in(&s_tree.inv[one], &s_tree.inv[other], 0) &&
                       (!lv_area_is_in(&s_tree.inv[other], &s_tree.inv[one], 0) || other < one);
            if (!held) s_tree.inv[count++] = s_tree.inv[one];
        }
        s_tree.n_inv = count;
    }
    if (s_tree.n_inv >= TREE_INV_MAX) {
        tree_inv_as_one(&a);
        if (!s_tree_inv_joined) LUMILOG(W, 204, "tree POC: more than %u invalid areas at once, joined into one box", TREE_INV_MAX);
        s_tree_inv_joined = true;
    }
    if (!tree_inv_slot(&a)) return false;
    s_tree.inv_from = from;
    s_tree.inv[s_tree.n_inv++] = a;
    return true;
}

/* An area of a record's, taken as lv_inv_area() takes an object's: cut to the screen, on whole bytes across on a 1-bit
 * display, the whole screen on a display that draws full frames (an e-paper), shown to the port, which may round it
 * (LV_EVENT_INVALIDATE_AREA: a DMA chunk, an even window, a strip under rotation), kept, and the refresh asked for:
 * LV_EVENT_REFR_REQUEST wakes the display's refresh timer, which sleeps while nothing is owed. */
/* @cost O(areas x areas) per invalidation; as tree_inv_keep */
static void tree_inv_add(const lv_area_t *area)
{
    lv_display_t *d = lv_display_get_default();
    if (!d || !lv_display_is_invalidation_enabled(d)) return;
    if (!s_tree.cap_inv && !tree_inv_room()) {   /* no memory for this tree's list: LVGL's keeps the area, and LVGL's walk draws it */
        lv_inv_area(d, area);
        return;
    }
    lv_area_t screen = { 0, 0, lv_display_get_horizontal_resolution(d) - 1, lv_display_get_vertical_resolution(d) - 1 }, a;
    if (!lv_area_intersect(&a, area, &screen)) return;
    if (d->color_format == LV_COLOR_FORMAT_I1) {
        a.x1 &= ~0x7;
        a.x2 |= 0x7;
    }
    if (d->render_mode == LV_DISPLAY_RENDER_MODE_FULL) {
        s_tree.inv[0] = screen;
        s_tree.inv_from = TREE_NONE;
        s_tree.n_inv = 1;
    } else if (lv_display_send_event(d, LV_EVENT_INVALIDATE_AREA, &a) != LV_RESULT_OK || !tree_inv_keep(&a)) return;
    lv_display_send_event(d, LV_EVENT_REFR_REQUEST, NULL);
}

/* What a record's repaint marks: the display's list, or this file's under an owned refresh. */
/* @cost O(areas x areas) per call; as tree_inv_add */
static void tree_inv(const lv_area_t *a)
{
    if (s_tree.refr_owned) tree_inv_add(a);
    else lv_inv_area(NULL, a);
}

/* @lv-obj-del SG1 style_ground: lv_obj_set_style_bg_color lv_obj_set_style_bg_opa lv_obj_set_style_text_color -> tree_ground */
/* @lv-obj-del SG1 style_ground: lv_obj_set_style_text_font lv_obj_get_parent lv_obj_set_style_border_width -> tree_ground */
/* @lv-obj-del SG1 style_ground: lv_obj_set_style_radius lv_obj_set_style_pad_all lv_obj_remove_flag -> tree_ground */
/* @lv-obj-del SG1 tree_ground.arm: lv_obj_get_style_bg_color lv_obj_get_coords lv_obj_get_style_bg_opa -> tree_ground */
/* The ground under the tree's records, its colour, box and opacity: the theme's background over the glass for a
 * screen, none for the layers' plane. No object holds it. */
static lv_opa_t tree_ground(lv_color_t *colour, lv_area_t *box)
{
    *colour = token_by_id(LUMIVV_BG);
    *box = surface_area();
    return tree_contained(&s_tree) ? LV_OPA_TRANSP : LV_OPA_COVER;
}

/* How far a slider's knob stands past its box beside the grow of its press look: its padding and half its thickness,
 * and the 2 px lv_slider reserved beyond them: at the low end the knob sits a pixel before the track.
 * An arc's knob blends 2 px past its box, less its padding (arc_event()'s REFR_EXT_DRAW_SIZE answer). */
static int32_t tree_knob_draw_reach(const tree_node_t *r)
{
    if (r->kind == TK_ARC) return LV_MAX(2 - record_get_padding(r), 0);
    return r->kind == TK_SLIDER ? LUMILANG_PX(lv_dpx(6)) + LV_MIN(r->w, r->h) / 2 + 2 : 0;
}

/* @cost O(tracks) per call; tracks <= TLP__N */
static int32_t tlook_grow_of(const tree_node_t *r)
{
    if (!record_get_look(r)) return 0;
    const tlook_t *l = s_tree.look[record_get_look(r) - 1];
    for (uint8_t i = 0; i < l->n_tracks; i++)
        if (tlook_nat(l)->track[i].lp == TLP_GROW) return tlook_nat(l)->track[i].drawn.num;
    return 0;
}

/* How far record `at` draws past its box: by `grow`, which holds a shape's reach where the caller passes it in
 * (tree_shape_reach()), by a slider's or an arc's knob and a fitted or turned picture's overhang, or by its shadow's
 * room where that is more, as its object's ext draw size has it. The draw clips to it (tree_reach()), and every repaint
 * of the record is grown by it. */
/* @cost O(log shadows) per call; as tree_shadow_reach */
static int32_t tree_reach_past(uint16_t at, int32_t grow)
{
    const tree_node_t *record = &s_tree.n[at];
    switch (record->kind) {   /* every draw and repaint asks: only the kinds that draw past their box look further */
    case TK_IMAGE: grow += tree_fit_reach(record); break;
    case TK_SLIDER: case TK_ARC: grow += tree_knob_draw_reach(record); break;
    default: break;
    }
    return s_tree.shadow_count ? LV_MAX(grow, s_tree_compose.shadow_reach(at)) : grow;   /* compose: with its shadow's room */
}

/* A record's box grown by what its press look may add, by `grow` and by what it draws past its box. */
/* @cost O(tracks + log shadows) per call; as tlook_grow_of and tree_reach_past */
static void tree_paint_area(const tree_node_t *record, int32_t grow, lv_area_t *area)
{
    tree_area(record, area);
    grow = tree_reach_past((uint16_t) (record - s_tree.n), grow + tlook_grow_of(record));
    lv_area_increase(area, grow, grow);
}

/* A record's paint area repainted, the copies holding it stale. */
/* @cost O(tracks + areas x areas) per call; as tree_paint_area and tree_inv */
static void tree_invalidate(const tree_node_t *record, int32_t grow)
{
    lv_area_t area;
    tree_paint_area(record, grow, &area);
    if (s_tree.copy_count) s_tree_compose.copy_touch((uint16_t) (record - s_tree.n));   /* compose: the copies holding it are stale */
    s_tree_inv_at = (uint16_t) (record - s_tree.n);   /* the area's record, whose ancestors may hide it (tree_hider() asks each again) */
    tree_inv(&area);
}

/* looks: `area` as record `r`'s transform layer draws it at `scale` (of LV_SCALE_NONE), or with `back` the part of
 * the record the layer must hold to cover it: its corners scaled about the box's centre, as
 * lv_obj_get_transformed_area() scales an object's, where a look's pivot of 50 % lies (lv_point_array_transform()). */
static void tree_scaled_area(const tree_node_t *r, int32_t scale, bool back, lv_area_t *area)
{
    lv_point_t pivot = { r->x + r->w / 2, r->y + r->h / 2 };
    if (back) scale = (LV_SCALE_NONE * LV_SCALE_NONE + scale - 1) / scale;
    lv_point_t p[4] = { { area->x1, area->y1 }, { area->x1, area->y2 + 1 }, { area->x2 + 1, area->y1 }, { area->x2 + 1, area->y2 + 1 } };
    lv_point_array_transform(p, 4, 0, scale, scale, &pivot, !back);
    area->x1 = LV_MIN(LV_MIN(p[0].x, p[1].x), LV_MIN(p[2].x, p[3].x));
    area->x2 = LV_MAX(LV_MAX(p[0].x, p[1].x), LV_MAX(p[2].x, p[3].x));
    area->y1 = LV_MIN(LV_MIN(p[0].y, p[1].y), LV_MIN(p[2].y, p[3].y));
    area->y2 = LV_MAX(LV_MAX(p[0].y, p[1].y), LV_MAX(p[2].y, p[3].y));
}

/* looks: a record its transform layer draws at `scale` repaints its box, grown as tree_invalidate() grows it, scaled
 * about its centre; a scale that shrinks stays inside the box tree_invalidate() repaints. */
/* @cost O(tracks + areas x areas) per call; as tree_invalidate */
static void tree_scale_invalidate(const tree_node_t *r, int32_t scale)
{
    if (scale <= LV_SCALE_NONE) return;
    lv_area_t a;
    tree_area(r, &a);
    int32_t grow = tree_reach_past((uint16_t) (r - s_tree.n), tlook_grow_of(r));
    lv_area_increase(&a, grow, grow);
    tree_scaled_area(r, scale, false, &a);
    tree_inv(&a);
}
#else
/* -------------------------------------------------------------------------------------------------- refresh loop -- */

/* The live tree of the document up in `layer`, or NULL. */
/* @cost O(trees) per call; trees = the trees alive */
static tree_t *layer_tree(int layer)
{
    for (tree_t *tree = layer_up(layer) ? s_tree_list : NULL; tree; tree = tree->next)
        if (tree->doc == s_sheets[layer].p.doc && tree_live(tree)) return tree;
    return NULL;
}

/* layers: the topmost layer whose root fills the whole glass opaquely, under which nothing shows and nothing is drawn
 * (UI-22); -1 with none. A tree that fades or scales anything never covers: its root may show the glass through. */
/* @cost O(layers x trees) per call; layers <= LUMILANG_LAYERS, as layer_tree */
static int layer_cover(void)
{
    for (int layer = s_layers.count - 1; layer >= 0; layer--) {
        tree_t *tree = layer_tree(layer), *was = tree ? tree_enter(tree) : NULL;
        if (!tree) continue;
        const tree_node_t *root = s_tree.n;
        lv_area_t box;
        tree_area(root, &box);
        bool covers = !s_tree.fades && tree_shown(root) && tree_fill_covers(root) && lv_area_is_in(&s_sheets[layer].room, &box, 0);   /* a layer's room is the glass */
        tree_leave(was);
        if (covers) return layer;
    }
    return -1;
}

/* The entered layer's room, the glass, changed since its records were laid out (a turned display): laid out again. */
/* @cost O(nodes x depth) per move; as tree_layout_all, only when the box moved */
static void tree_container_follow(void)
{
    /* @lv-obj-del SF1 tree_container_follow.arm: lv_obj_get_content_coords -> surface_area */
    lv_area_t now = surface_area(), *room = sheet_room(s_tree.doc);
    if (!room || !memcmp(&now, room, sizeof now)) return;
    *room = now;
    tree_layout_all();
    s_tree_compose.copy_moved();   /* compose: every copy is stale */
}

/* The layers over the screen, bottom to top from the one that covers the glass (layer_cover()), each laid out again
 * where its room moved, into the band. */
/* @lv-obj-del RF1 tree_refr_band.arm,tree_layer_draws: lv_obj_refr*3 lv_obj_get_child_count lv_obj_get_event_count -> layers_draw */
/* @cost O(layers x (trees + nodes x tracks + shapes x pts x rows x w)) per band; layers <= LUMILANG_LAYERS, as tree_draw_all */
static void layers_draw(lv_layer_t *layer)
{
    for (int index = LV_MAX(layer_cover(), 0); index < s_layers.count; index++) {
        tree_t *tree = layer_tree(index);
        if (!tree) continue;
        tree_t *was = tree_enter(tree);
        tree_container_follow();
        ctx_t c = tree_ctx();
        tree_draw_all(layer, &c, &layer->_clip_area, TREE_NONE);
        tree_leave(was);
    }
}

_Static_assert(TREE_INV_MAX <= LV_INV_BUF_SIZE, "the joined areas are shown in the display's own list while they are drawn");

/* The bands LumiLang's frame draws `area` in: one per draw buffer of the area's width in partial mode, else one. */
static int32_t tree_bands(const lv_display_t *d, const lv_area_t *area)
{
    if (d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL || !d->buf_1) return 1;
    uint32_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(area), d->color_format);
    int32_t rows = stride ? (int32_t) (d->buf_1->data_size / stride) : 0;
    return rows < 1 ? 1 : (lv_area_get_height(area) + rows - 1) / rows;
}

/* Whether `extra` pixels, none negative, cost less than `bands` bands at `slack` px a band: extra < slack x bands, as the
 * quotient against the slack, so in 32 bits with no product to overflow (FMT-30); no band saved pays for nothing. */
static bool tree_inv_worth(int32_t extra, uint32_t slack, int32_t bands)
{
    return bands > 0 && (uint32_t) extra / (uint32_t) bands < slack;
}

/* Whether `from` joins into `into`: their union is smaller than both, or, with a slack, the pixels it adds cost less
 * than the bands it saves; joined, `into` is the union and its bands are counted again. The areas lie on the screen
 * (tree_inv_add), whose pixels are far under 2^30: the sizes' difference is exact in 32 bits. */
static bool tree_inv_pair(const lv_display_t *d, uint32_t slack, int32_t bands[TREE_INV_MAX], uint16_t into, uint16_t from)
{
    if (slack == 0 && !lv_area_is_on(&s_tree.inv[into], &s_tree.inv[from])) return false;
    lv_area_t u;
    lv_area_join(&u, &s_tree.inv[into], &s_tree.inv[from]);
    int32_t extra = (int32_t) (lv_area_get_size(&u) - lv_area_get_size(&s_tree.inv[into]) - lv_area_get_size(&s_tree.inv[from]));
    bool join = extra < 0;
    int32_t joined_bands = 0;
    if (!join && slack && tree_inv_worth(extra, slack, LV_MIN(bands[into], bands[from]))) {
        joined_bands = tree_bands(d, &u);
        join = tree_inv_worth(extra, slack, bands[into] + bands[from] - joined_bands);
    }
    if (!join) return false;
    s_tree.inv[into] = u;
    if (slack) bands[into] = joined_bands ? joined_bands : tree_bands(d, &u);
    return true;
}

static uint32_t s_join_slack;   /* what a band costs the port, in px (lumilang_set_join_slack) */

void lumilang_set_join_slack(uint32_t px) { s_join_slack = px; }

/* Two areas join when their union is smaller than both, or when the pixels it adds cost less than the bands it saves at
 * the port's slack. Joined areas are marked, not removed, so the display's list shows them while they are drawn. */
/* @cost O(areas x areas) per refresh; areas <= TREE_INV_MAX */
static void tree_inv_join(const lv_display_t *d, bool joined[TREE_INV_MAX])
{
    const uint32_t slack = s_join_slack;
    int32_t bands[TREE_INV_MAX];
    if (slack)
        for (uint16_t area = 0; area < s_tree.n_inv; area++) bands[area] = tree_bands(d, &s_tree.inv[area]);
    for (uint16_t into = 0; into < s_tree.n_inv; into++) {
        if (joined[into]) continue;
        for (uint16_t from = 0; from < s_tree.n_inv; from++)
            if (!joined[from] && from != into && tree_inv_pair(d, slack, bands, into, from)) joined[from] = true;
    }
}

#if LV_DRAW_TRANSFORM_USE_MATRIX
#error "LumiLang's frame turns no band by LVGL's matrix: a port turns the glass (panel_rotation.c)"
#endif

/* Whether the display has a buffer to draw a frame into. */
static bool tree_refr_drawable(const lv_display_t *d) { return d->buf_act && d->buf_act->data && d->layer_head; }

/* Whether this refresh draws the entered tree's records: the whole screen is one record tree, shown, on a display with a
 * buffer. False, the frame is the ground's (tree_refr_ground), with every area this file was owed handed to it. Every
 * pixel of either is drawn opaque, so a display format with alpha needs no clearing first. */
static bool tree_refr_whole_screen(const lv_display_t *d)
{
    return tree_active() && s_doc_owned && s_tree.root && d->act_scr == s_tree.root && tree_refr_drawable(d);
}

/* wait_for_flushing() without its two events, which no port hears: the port's last flush done before its buffer is reused. */
/* @cost O(spins) per band; spins = the turns until the port reports its flush done, where it gave no wait callback; bounded: the port ends its flush from an interrupt or a task */
static void tree_refr_wait(lv_display_t *d)
{
    if (d->flush_wait_cb) {
        if (d->flushing) {
            d->flush_wait_cb(d);
            d->flushing = 0;
        }
    } else {
        while (d->flushing) {}
    }
    d->flushing_last = 0;
}

/* The display's layer made ready for one band: refr_area()'s and refr_configured_layer()'s set-up of lv_refr.c. */
static lv_layer_t *tree_refr_layer(lv_display_t *d, const lv_area_t *band, int32_t y_off)
{
    lv_layer_t *layer = d->layer_head;
    layer->draw_buf = d->buf_act;
    layer->_clip_area = *band;
    layer->phy_clip_area = *band;
    layer->partial_y_offset = y_off;
    layer->all_tasks_added = false;
    bool partial = d->render_mode == LV_DISPLAY_RENDER_MODE_PARTIAL;
    if (partial) layer->buf_area = *band;
    else lv_area_set(&layer->buf_area, 0, 0, lv_display_get_horizontal_resolution(d) - 1, lv_display_get_vertical_resolution(d) - 1);
    lv_draw_buf_reshape(layer->draw_buf, layer->color_format, lv_area_get_width(&layer->buf_area), lv_area_get_height(&layer->buf_area),
                        partial || d->stride_is_auto ? LV_STRIDE_AUTO : layer->draw_buf->header.stride);
    lv_layer_reset(layer);
    return layer;
}

/* A drawn band handed to the port: draw_buf_flush() and call_flush_cb() of lv_refr.c. The flush callback gets what
 * LVGL hands it (the area moved by the display's offset, the buffer's start, whether it is the frame's last), so a
 * port that turns the area and the pixels there (panel_rotation.c) needs nothing more. */
/* @cost O(spins) per band; as tree_refr_wait */
static void tree_refr_flush(lv_display_t *d, const lv_layer_t *layer, const lv_area_t *band, bool last)
{
    bool double_buffered = lv_display_is_double_buffered(d);
    d->refreshed_area = *band;
    if (double_buffered) tree_refr_wait(d);
    d->flushing = 1;
    d->flushing_last = last;
    lv_area_t offset = { band->x1 + d->offset_x, band->y1 + d->offset_y, band->x2 + d->offset_x, band->y2 + d->offset_y };
    PIXEL_METER_FLUSHED(&offset);
    if (d->flush_cb) d->flush_cb(d, &offset, layer->draw_buf->data);
    if (double_buffered && (d->render_mode != LV_DISPLAY_RENDER_MODE_DIRECT || last))
        d->buf_act = d->buf_act == d->buf_1 ? d->buf_2 : d->buf_act == d->buf_2 && d->buf_3 ? d->buf_3 : d->buf_1;
}

/* What every area of one refresh draws alike, asked once a refresh (tree_refresh()); the ground at the first area
 * that shows it (tree_refr_area()). */
typedef struct {
    bool covered;                      /* a layer covers the glass (layer_cover()): no record draws */
    bool grounded;                     /* `ground` and `screen` are read */
    lv_draw_rect_dsc_t ground;         /* the screen's ground */
    lv_area_t screen;
} tree_refr_t;

static char *s_said;   /* what the ground says with no record screen up, in the pool: kept for the next one, freed by lumilang_resume() */

/* @lv-obj-del FN1 ground_label: lv_obj_set_width lv_obj_set_style_text_align lv_obj_center -> ground_words */
/* The ground's words, if it says any, centred and wrapping in 90 % of the glass, in its body font and ink. */
/* @cost O(bytes) per band; as lv_text_get_size and lv_draw_label */
static void ground_words(lv_layer_t *layer)
{
    if (!s_said) return;
    lv_area_t glass = surface_area();
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.base.layer = layer;
    label.font = font_role_v(scaled_role_v(LUMIVV_BODY));
    label.color = token_by_id(LUMIVV_FG);
    label.align = LV_TEXT_ALIGN_CENTER;
    label.text = s_said;
    label.text_static = 1;
    int32_t width = lv_area_get_width(&glass) * 90 / 100;
    lv_text_get_size(&label.text_size, s_said, label.font, 0, 0, width, LV_TEXT_FLAG_NONE);
    lv_area_t box;
    box.x1 = glass.x1 + lv_area_get_width(&glass) / 2 - width / 2;   /* centred as LVGL centres a child: each half truncated */
    box.y1 = glass.y1 + lv_area_get_height(&glass) / 2 - label.text_size.y / 2;
    box.x2 = box.x1 + width - 1;
    box.y2 = box.y1 + label.text_size.y - 1;
    lv_draw_label(layer, &label, &box);
}

/* One band of an area drawn into the display's buffer and flushed: unless a layer covers the glass (`covered`), white
 * where the screen's ground does not cover it (LVGL's bottom layer) and the ground unless a record's fill hides the area
 * (`hider`, tree_hider(); TREE_NONE: none), then the records from the hider on, or the ground's words when no record
 * screen is up; then the layers over them. */
/* @cost O(nodes x tracks + shapes x pts x rows x w) per band; as tree_draw and layers_draw; bounded: layers <= LUMILANG_LAYERS */
static void tree_refr_band(lv_display_t *d, ctx_t *c, const lv_area_t *band, int32_t y_off, bool last, const tree_refr_t *f, uint16_t hider)
{
    lv_layer_t *layer = tree_refr_layer(d, band, y_off);
    if (!lv_display_is_double_buffered(d)) tree_refr_wait(d);   /* one buffer: not drawn into while it is still being sent */
    if (!f->covered) {
        if (hider == TREE_NONE) {
            lv_draw_rect_dsc_t white;
            lv_draw_rect_dsc_init(&white);   /* white and opaque: the bottom layer's */
            if (f->ground.bg_opa < LV_OPA_MAX || !lv_area_is_in(band, &f->screen, 0)) lv_draw_rect(layer, &white, band);
            if (f->ground.bg_opa > LV_OPA_MIN) lv_draw_rect(layer, &f->ground, &f->screen);
        }
        if (tree_active()) tree_draw_all(layer, c, band, hider);
        else ground_words(layer);
    }
    if (s_layers.plane) layers_draw(layer);
    layer->all_tasks_added = true;
    while (layer->draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    tree_refr_flush(d, layer, band, last);
}

/* The rows one draw buffer holds of an area this wide, brought down to a height the port's rounding of an area
 * keeps (get_max_row(): LV_EVENT_INVALIDATE_AREA on a band that tall must not grow it past the buffer). */
/* @cost O(rows) per area; rows = the lines one draw buffer holds; bounded: the port's rounding is to a few lines, so the walk down ends within them */
static int32_t tree_max_rows(lv_display_t *d, const lv_area_t *area)
{
    uint32_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(area), d->color_format);
    uint32_t palette = LV_COLOR_INDEXED_PALETTE_SIZE(d->color_format) * sizeof(lv_color32_t);
    int32_t rows = stride && d->buf_act->data_size > palette ? (int32_t) ((d->buf_act->data_size - palette) / stride) : 1;
    rows = LV_CLAMP(1, rows, lv_area_get_height(area));
    for (int32_t tall = rows; tall > 0; tall--) {
        lv_area_t rounded = { 0, 0, 0, tall - 1 };
        lv_display_send_event(d, LV_EVENT_INVALIDATE_AREA, &rounded);
        if (lv_area_get_height(&rounded) <= rows) return rounded.y2 + 1;
    }
    return 1;
}

static bool tree_refr_syncs(const lv_display_t *d)
{
    return d->render_mode == LV_DISPLAY_RENDER_MODE_DIRECT && lv_display_is_double_buffered((lv_display_t *) d);
}

/* Room for `areas` in the entered tree's sync list, which only a double-buffered direct display's refresh asks for: none
 * before the first such refresh, then as many as one refresh drew at most. False: no memory for them. */
static bool tree_sync_room(uint8_t areas)
{
    if (areas <= s_tree.cap_sync) return true;
    lv_area_t *more = lumilang_realloc(s_tree.sync, sizeof(lv_area_t) * areas);
    if (!more) return false;
    s_tree.sync = more;
    s_tree.cap_sync = areas;
    return true;
}

/* A double-buffered direct display: what the last refresh drew, this tree's or the ground's, copied into the buffer about
 * to be drawn (refr_sync_areas()). */
/* @cost O(areas) per refresh; areas <= TREE_INV_MAX, and the areas the ground's last frame left */
static void tree_refr_sync_owed(lv_display_t *d)
{
    tree_refr_wait(d);
    lv_draw_buf_t *other = d->buf_act == d->buf_1 ? d->buf_2 : d->buf_1;
    for (uint16_t owed = 0; owed < s_tree.n_sync; owed++) lv_draw_buf_copy(d->buf_act, &s_tree.sync[owed], other, &s_tree.sync[owed]);
    for (lv_area_t *owed = lv_ll_get_head(&d->sync_areas); owed; owed = lv_ll_get_next(&d->sync_areas, owed))
        lv_draw_buf_copy(d->buf_act, owed, other, owed);
    lv_ll_clear(&d->sync_areas);
    s_tree.n_sync = 0;
}

/* tree_refr_sync_owed(), then this refresh's areas kept for the next: in this tree's list, or with no memory for it in
 * LVGL's own, which the next refresh reads as well. */
/* @cost O(areas) per refresh; as tree_refr_sync_owed */
static void tree_refr_sync(lv_display_t *d, const bool joined[TREE_INV_MAX])
{
    tree_refr_sync_owed(d);
    uint8_t drawn = 0;
    for (uint16_t area = 0; area < s_tree.n_inv; area++) drawn += !joined[area];
    bool room = tree_sync_room(drawn);   /* counted by the allocator where there is none */
    for (uint16_t area = 0; area < s_tree.n_inv; area++) {
        if (joined[area]) continue;
        lv_area_t *kept = room ? &s_tree.sync[s_tree.n_sync++] : lv_ll_ins_tail(&d->sync_areas);
        if (kept) *kept = s_tree.inv[area];
    }
}

/* Invalid area `area` of refresh `f`: in partial mode band by band, as many rows as the draw buffer holds; else at once. */
/* @cost O(bands x (nodes x tracks + shapes x pts x rows x w)) per area; as tree_refr_band and tree_hider */
static void tree_refr_area(lv_display_t *d, ctx_t *c, tree_refr_t *f, const lv_area_t *area, bool last)
{
    uint16_t hider = f->covered || !tree_active() ? TREE_NONE : tree_hider(area);   /* hides each band; the root: all of it draws */
    if (hider == TREE_NONE && !f->covered && !f->grounded) {
        lv_draw_rect_dsc_init(&f->ground);
        f->ground.bg_opa = tree_ground(&f->ground.bg_color, &f->screen);
        f->grounded = true;
    }
    if (d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL) { tree_refr_band(d, c, area, 0, last, f, hider); return; }
    int32_t rows = tree_max_rows(d, area), y_off = 0;   /* before the first band: the port sees the areas of its rounding */
    for (int32_t y = area->y1; y <= area->y2; y += rows) {
        lv_area_t band = { area->x1, y, area->x2, LV_MIN(y + rows - 1, area->y2) };
        tree_refr_band(d, c, &band, y_off, last && band.y2 == area->y2, f, hider);
        y_off += lv_area_get_height(&band);
    }
}

/* The areas of this refresh: what objects asked LVGL for (the one object, and whatever its layers hold) and this
 * file's, joined; the last one to draw, -1 when there is nothing. The display's own list shows them while they are
 * drawn, as it does under LVGL's walk, to a host that reads it at the frame's first flush (host_inval.inc). */
/* @cost O(areas x areas) per refresh; as tree_inv_keep for each area LVGL kept and tree_inv_join; bounded: both lists hold at most TREE_INV_MAX areas */
static int tree_refr_collect(lv_display_t *d, bool joined[TREE_INV_MAX])
{
    if (d->inv_p && !s_tree.cap_inv && !tree_inv_room()) return -1;   /* no memory for this tree's list: the areas wait in LVGL's */
    s_tree_inv_at = TREE_NONE;   /* LVGL's areas are no record's: the root alone may hide them */
    for (uint32_t kept = 0; kept < d->inv_p; kept++) tree_inv_keep(&d->inv_areas[kept]);
    d->inv_p = 0;
    if (!s_tree.n_inv) return -1;
    tree_inv_join(d, joined);
    int last = -1;
    for (uint16_t area = 0; area < s_tree.n_inv; area++) {
        d->inv_areas[area] = s_tree.inv[area];
        d->inv_area_joined[area] = joined[area];
        if (!joined[area]) last = area;
    }
    d->inv_p = s_tree.n_inv;
    return last;
}

/* `areas` up to `last` drawn band by band and flushed, the joined ones skipped, with no render or flush event, which no
 * port hears; LVGL's list is left empty. */
/* @cost O(areas x bands x (nodes x tracks + shapes x pts x rows x w)) per frame; areas <= TREE_INV_MAX, as tree_refr_area */
static void tree_refr_areas(lv_display_t *d, ctx_t *c, tree_refr_t *f, const lv_area_t *areas, const bool *joined, int last)
{
    d->rendering_in_progress = true;
    for (int area = 0; area <= last; area++)
        if (!joined[area]) tree_refr_area(d, c, f, &areas[area], area == last);
    d->rendering_in_progress = false;
    lv_memzero(d->inv_area_joined, sizeof(d->inv_area_joined));
    d->inv_p = 0;
}

/* One refresh of the record screen, in a frame of LumiLang's clock (refresh_frame_cb): the areas LVGL
 * was asked for and this file's, joined, each drawn band by band and flushed. */
/* @cost O(areas x areas + areas x bands x (nodes x tracks + shapes x pts x rows x w)) per refresh; areas <= TREE_INV_MAX, as tree_inv_join, layer_cover and tree_refr_area */
static void tree_refresh(lv_display_t *d)
{
    /* @lv-obj-del UL1 tree_refresh.arm: lv_obj_update_layout*4 -> none */
    bool joined[TREE_INV_MAX] = { false };
    int last = tree_refr_collect(d, joined);
    if (last < 0) return;
    ctx_t c = tree_ctx();
    if (tree_refr_syncs(d)) tree_refr_sync(d, joined);
    tree_refr_t f = { .covered = layer_cover() >= 0 };
    if (!s_tree.fill_from) tree_fill_scan();   /* first after a build or a cut */
    tree_refr_areas(d, &c, &f, s_tree.inv, joined, last);
    s_tree.n_inv = 0;
}

/* A frame with no record screen up (boot, the update's ground, a refused screen's reason): the areas in LVGL's list as one
 * box, drawn with no tree entered: the ground, its words and the layers. */
/* @cost O(areas + bands x layers x (nodes x tracks + shapes x pts x rows x w)) per frame; as tree_refr_area */
static void tree_refr_ground(lv_display_t *d)
{
    if (!d->inv_p || !tree_refr_drawable(d)) return;
    lv_area_t box = d->inv_areas[0];
    for (uint32_t kept = 1; kept < d->inv_p; kept++) lv_area_join(&box, &box, &d->inv_areas[kept]);
    if (tree_refr_syncs(d)) tree_refr_sync_owed(d);
    tree_t *was = tree_enter((tree_t *) &s_tree_none);   /* a caller inside a tree: its records are not the ground's */
    ctx_t none = { 0 };
    tree_refr_t f = { .covered = layer_cover() >= 0 };
    tree_refr_areas(d, &none, &f, &box, &(bool) { false }, 0);
    tree_leave(was);
    lv_area_t *drawn = tree_refr_syncs(d) ? lv_ll_ins_tail(&d->sync_areas) : NULL;
    if (drawn) *drawn = box;
}

/* Every area this file is owed, and on a double-buffered direct display what its last refresh drew, made LVGL's list's:
 * the ground draws this frame, or the screen is going. */
/* @cost O(areas) per call; areas <= TREE_INV_MAX */
static void tree_refr_hand_over(lv_display_t *d)
{
    for (uint16_t owed = 0; owed < s_tree.n_inv; owed++) lv_inv_area(d, &s_tree.inv[owed]);
    s_tree.n_inv = 0;
    for (uint16_t drawn = 0; tree_refr_syncs(d) && drawn < s_tree.n_sync; drawn++) {
        lv_area_t *kept = lv_ll_ins_tail(&d->sync_areas);
        if (kept) *kept = s_tree.sync[drawn];
    }
    s_tree.n_sync = 0;
}

/* ----------------------------------------------------------------------------------------- the display's frame -- */

/* LumiLang's frame runs on LVGL's refresh timer, its callback replaced (tree_frame_take(), tree_frame_clock()): period,
 * pause, the wake on LV_EVENT_REFR_REQUEST and the delete with the display stay LVGL's until the display is created
 * with no timer. */

/* The frame's records: the tree that owns the refresh, entered, draws its screen when the whole of it is up and says so;
 * any other frame gets this file's areas, which the ground draws. */
/* @cost O(trees + areas x areas + areas x bands x (nodes x tracks + shapes x pts x rows x w)) per frame; as tree_refresh; bounded: tree_leave walks the trees only for one dropped while entered */
static bool tree_frame_records(lv_display_t *d)
{
    tree_t *owner = s_tree_list;
    while (owner && !owner->refr_owned) owner = owner->next;
    if (!owner) return false;
    tree_t *was = tree_enter(owner);   /* LVGL calls outside every tree */
    tree_kinds_frame();   /* kinds: what `tick` or an ease moved in a hosted group, read again before the areas are collected */
    line_dirty_flush();   /* lines a patch moved, before the areas are collected: after them they cost a second refresh */
    bool whole = tree_refr_whole_screen(d);
    if (whole) {
        tlook_tick(lv_tick_get());   /* looks: sampled at the frame's start, as LVGL's refresh samples an object's transition */
        tree_refresh(d);
    } else {
        tree_refr_hand_over(d);
    }
    tree_leave(was);
    return whole;
}

/* One frame, bracketed by REFR_START and REFR_READY, whose listeners all run before it is drawn: a record screen's, else
 * the ground's. Paused first, as LVGL's walk pauses: an invalidation while drawing wakes the timer for the next frame. */
/* @cost O(trees + areas x areas + areas x bands x (nodes x tracks + shapes x pts x rows x w)) per frame; as tree_frame_records */
static void refresh_frame_cb(lv_timer_t *timer)
{
    lv_display_t *display = lv_timer_get_user_data(timer);
    lv_timer_pause(timer);
    lv_refr_set_disp_refreshing(display);
    if (lv_display_send_event(display, LV_EVENT_REFR_START, NULL) == LV_RESULT_INVALID) return;
    if (!tree_frame_records(display)) tree_refr_ground(display);
#if LV_DRAW_SW_COMPLEX
    extern void lv_draw_sw_mask_age(void);   /* patch 0007: the kept masks age at a frame's end, as LVGL's walk ages them */
    lv_draw_sw_mask_age();
#endif
    lv_display_send_event(display, LV_EVENT_REFR_READY, NULL);
}

/* The display's frame LumiLang's from the first screen it shows, records or ground: its timer runs refresh_frame_cb. */
static void tree_frame_take(void)
{
    lv_display_t *display = surface_display();
    lv_timer_t *timer = display ? lv_display_get_refr_timer(display) : NULL;
    if (timer) lv_timer_set_cb(timer, refresh_frame_cb);
}

/* The display's frame held back (FRAME lv_timer_pause, which each invalidation's wake runs: an e-paper key burst draws
 * once) or let go (refresh_frame_cb, and the frame held back comes). A screen that takes the refresh meanwhile draws at once. */
static void tree_frame_clock(lv_timer_cb_t frame)
{
    lv_display_t *display = surface_display();
    lv_timer_t *refresh = display ? lv_display_get_refr_timer(display) : NULL;
    if (!refresh) return;
    lv_timer_set_cb(refresh, frame);
    lv_timer_resume(refresh);
}

/* The display's refresh taken for a record screen, and given back when the screen goes. The area lists come with their
 * first area. Given back, the looks' clock stops, what this file was owed is LVGL's list's and the lists go. */
/* @cost O(areas) per call; as tree_refr_hand_over */
static void tree_refr_own(bool own)
{
    if (!own && s_tree.timer) {
        lv_timer_delete(s_tree.timer);
        s_tree.timer = NULL;
    }
    lv_display_t *d = lv_display_get_default();
    if (own && d && !s_tree.refr_owned) {
        tree_frame_take();
        s_tree.refr_owned = true;
        s_tree_inv_joined = false;
    } else if (!own && s_tree.refr_owned) {
        s_tree.refr_owned = false;
        if (d) tree_refr_hand_over(d);
    }
    if (!own) {
        free(s_tree.inv);
        free(s_tree.sync);
        s_tree.inv = s_tree.sync = NULL;
        s_tree.cap_inv = s_tree.cap_sync = 0;
    }
}

/* The looks' clock: a timer that lives only while a look moves, so a screen at rest adds nothing to an idle pass. Its
 * frame marks what moved, which wakes the display's refresh in the same pass of the timers, as an animation's does;
 * a refresh is counted (LV_EVENT_REFR_READY) only for a frame that changed the glass. */
/* @cost O(looks x entries x tracks x entries x sets) per frame; as tlook_tick; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_timer_cb(lv_timer_t *timer)
{
    bool moving = tlook_tick(lv_tick_get());   /* tree_beat_cb() entered a live tree */
    if (moving || s_tree.timer != timer) return;   /* not this one: the tree went under the tick, and its clock with it */
    lv_timer_delete(timer);
    s_tree.timer = NULL;
}

/* A tree's looks' clock (tree_timer_run), run on that tree. Its document not yet the held one, it waits: the build
 * that started it comes before the adoption. */
/* @cost O(trees + looks x entries x tracks x entries x sets) per frame; as tree_timer_cb */
static void tree_beat_cb(lv_timer_t *timer)
{
    tree_t *tree = s_tree_list;
    while (tree && tree->timer != timer) tree = tree->next;
    if (!tree || !tree_live(tree)) return;
    tree_t *was = tree_enter(tree);
    tree_timer_cb(timer);
    tree_leave(was);
}

/* The clock runs while a look moves, the first frame one period on, as an animation's first is; asked with every look
 * at rest (a build whose looks snapped) it starts nothing. */
/* @cost O(looks) per call; looks <= nodes <= TREE_MAX */
static void tree_timer_run(void)
{
    if (s_tree.timer) return;
    bool moving = s_tree.n_swap > 0;   /* looks: a picked text fading through moves too */
    for (uint16_t look = 0; look < s_tree.n_look && !moving; look++) moving = s_tree.look[look]->moving;
    if (moving) s_tree.timer = lv_timer_create(tree_beat_cb, LV_DEF_REFR_PERIOD, NULL);   /* island: entered in its tree, then tree_timer_cb */
}
#endif
