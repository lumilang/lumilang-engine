/* POC, not for merge. The record path, refresh: the invalid areas and their join; then the band loop and the flush
 * (LUMILANG_TREE_REFR) and the heartbeat timer. Included twice by lumilang_tree.inc: the invalid areas (TREE_REFRESH_AREAS)
 * before paint, the loop after the looks. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_REFRESH_AREAS
/* ------------------------------------------------------------------------------------------ invalid areas (refr) -- */

/* lv_inv_area() with the policy of patches 0012 and 0014: an area inside a kept one is dropped; with every slot
 * taken, first the kept areas another holds go (the same pixels in fewer areas), then, still full, every kept area and
 * the new one join into the box that holds them all, never the whole screen for a change inside one card. */
/* @cost O(areas x areas) per invalidation; areas <= TREE_INV_MAX */
static void tree_inv_add(const lv_area_t *area)
{
    lv_area_t screen = { 0, 0, lv_display_get_horizontal_resolution(NULL) - 1, lv_display_get_vertical_resolution(NULL) - 1 }, a;
    if (!lv_area_intersect(&a, area, &screen)) return;
    if (lv_display_get_default()->render_mode == LV_DISPLAY_RENDER_MODE_FULL) a = screen;   /* island: such a display is flushed whole, as lv_inv_area() has it */
    for (uint16_t kept = 0; kept < s_tree.n_inv; kept++)
        if (lv_area_is_in(&a, &s_tree.inv[kept], 0)) return;
    if (s_tree.n_inv >= TREE_INV_MAX) {
        uint16_t count = 0;
        for (uint16_t i = 0; i < s_tree.n_inv; i++) {
            bool held = lv_area_is_in(&s_tree.inv[i], &a, 0);
            for (uint16_t j = 0; !held && j < s_tree.n_inv; j++)
                held = j != i && lv_area_is_in(&s_tree.inv[i], &s_tree.inv[j], 0) &&
                       (!lv_area_is_in(&s_tree.inv[j], &s_tree.inv[i], 0) || j < i);
            if (!held) s_tree.inv[count++] = s_tree.inv[i];
        }
        s_tree.n_inv = count;
    }
    if (s_tree.n_inv >= TREE_INV_MAX) {
        for (uint16_t i = 0; i < s_tree.n_inv; i++) lv_area_join(&a, &a, &s_tree.inv[i]);
        s_tree.n_inv = 0;
    }
    s_tree.inv[s_tree.n_inv++] = a;
}

/* The bands LVGL renders `area` in: one per draw buffer of the area's width in partial mode, else one (patch 0019). */
static int32_t tree_bands(const lv_display_t *d, const lv_area_t *area)
{
    if (d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL || !d->buf_1) return 1;
    uint32_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(area), d->color_format);
    int32_t rows = stride ? (int32_t) (d->buf_1->data_size / stride) : 0;
    return rows < 1 ? 1 : (lv_area_get_height(area) + rows - 1) / rows;
}

/* Whether `from` joins into `into`: their union is smaller than both, or, with a slack, the pixels it adds cost less
 * than the bands it saves; joined, `into` is the union and its bands are counted again. */
static bool tree_inv_pair(const lv_display_t *d, int64_t slack, int32_t bands[TREE_INV_MAX], uint16_t into, uint16_t from)
{
    if (slack == 0 && !lv_area_is_on(&s_tree.inv[into], &s_tree.inv[from])) return false;
    lv_area_t u;
    lv_area_join(&u, &s_tree.inv[into], &s_tree.inv[from]);
    int64_t extra = (int64_t) lv_area_get_size(&u) - (int64_t) lv_area_get_size(&s_tree.inv[into]) - (int64_t) lv_area_get_size(&s_tree.inv[from]);
    bool join = extra < 0;
    int32_t joined_bands = 0;
    if (!join && slack && extra < slack * LV_MIN(bands[into], bands[from])) {
        joined_bands = tree_bands(d, &u);
        join = extra < slack * (bands[into] + bands[from] - joined_bands);
    }
    if (!join) return false;
    s_tree.inv[into] = u;
    if (slack) bands[into] = joined_bands ? joined_bands : tree_bands(d, &u);
    return true;
}

/* lv_refr_join_area() with patch 0019's slack: two areas join when their union is smaller than both, or when the
 * pixels it adds cost less than the bands it saves (the port's slack, lv_refr_join_slack_px, a band's cost in px).
 * Joined areas are marked, not removed, as LVGL keeps them. */
/* @cost O(areas x areas) per refresh; areas <= TREE_INV_MAX */
static void tree_inv_join(const lv_display_t *d, bool joined[TREE_INV_MAX])
{
    extern uint32_t lv_refr_join_slack_px;
    const int64_t slack = lv_refr_join_slack_px;
    int32_t bands[TREE_INV_MAX];
    if (slack)
        for (uint16_t i = 0; i < s_tree.n_inv; i++) bands[i] = tree_bands(d, &s_tree.inv[i]);
    for (uint16_t into = 0; into < s_tree.n_inv; into++) {
        if (joined[into]) continue;
        for (uint16_t from = 0; from < s_tree.n_inv; from++)
            if (!joined[from] && from != into && tree_inv_pair(d, slack, bands, into, from)) joined[from] = true;
    }
}

/* What a record's repaint marks: the display's list, or this file's under an owned refresh. */
/* @cost O(areas x areas) per call; as tree_inv_add */
static void tree_inv(const lv_area_t *a)
{
    if (s_tree.refr_owned) tree_inv_add(a);
    else lv_inv_area(NULL, a);
}

static int32_t tlook_grow_of(const tree_node_t *r);

/* A record's box grown by what its press look may add, and by `grow`. */
/* @cost O(tracks + areas x areas) per call; as tlook_grow_of and tree_inv */
static void tree_invalidate(const tree_node_t *r, int32_t grow)
{
    lv_area_t a;
    tree_area(r, &a);
    grow += tlook_grow_of(r);
    lv_area_increase(&a, grow, grow);
    tree_inv(&a);
}
#else
/* -------------------------------------------------------------------------------------------------- refresh loop -- */

#if LUMILANG_TREE_REFR
/* One band of an area drawn into the display's buffer and flushed: refr_area(), draw_buf_flush() and call_flush_cb()
 * of lv_refr.c for a screen of records: the screen's own ground, then the records. */
/* @cost O(nodes x tracks) per band; as tree_draw */
static void tree_refr_band(lv_display_t *d, ctx_t *c, const lv_area_t *band, int32_t y_off, bool last)
{
    lv_layer_t *layer = d->layer_head;
    layer->draw_buf = d->buf_act;
    layer->_clip_area = *band;
    layer->phy_clip_area = *band;
    layer->partial_y_offset = y_off;
    layer->all_tasks_added = false;
    if (d->render_mode == LV_DISPLAY_RENDER_MODE_PARTIAL) {
        layer->buf_area = *band;
        lv_draw_buf_reshape(layer->draw_buf, layer->color_format, lv_area_get_width(band), lv_area_get_height(band), LV_STRIDE_AUTO);
    } else {
        lv_area_set(&layer->buf_area, 0, 0, lv_display_get_horizontal_resolution(d) - 1, lv_display_get_vertical_resolution(d) - 1);
        lv_draw_buf_reshape(layer->draw_buf, layer->color_format, lv_area_get_width(&layer->buf_area), lv_area_get_height(&layer->buf_area),
                            d->stride_is_auto ? LV_STRIDE_AUTO : layer->draw_buf->header.stride);
    }
    lv_layer_reset(layer);
    lv_draw_rect_dsc_t ground;
    lv_draw_rect_dsc_init(&ground);
    ground.bg_color = lv_obj_get_style_bg_color(s_tree.root, LV_PART_MAIN);
    ground.bg_opa = lv_obj_get_style_bg_opa(s_tree.root, LV_PART_MAIN);
    lv_area_t screen;
    lv_obj_get_coords(s_tree.root, &screen);
    if (ground.bg_opa > LV_OPA_MIN) lv_draw_rect(layer, &ground, &screen);
    tree_draw(layer, c, 0, band, (tree_recolor_t) { lv_color_black(), 0 });
    layer->all_tasks_added = true;
    while (layer->draw_task_head) {
        lv_draw_dispatch_wait_for_request();
        lv_draw_dispatch();
    }
    d->refreshed_area = *band;
    if (lv_display_is_double_buffered(d)) {
        while (d->flushing) {}
    }
    d->flushing = 1;
    d->flushing_last = last;
    lv_area_t offset = { band->x1 + d->offset_x, band->y1 + d->offset_y, band->x2 + d->offset_x, band->y2 + d->offset_y };
    lv_display_send_event(d, LV_EVENT_FLUSH_START, &offset);
    if (d->flush_cb) d->flush_cb(d, &offset, layer->draw_buf->data);
    lv_display_send_event(d, LV_EVENT_FLUSH_FINISH, &offset);
    if (lv_display_is_double_buffered(d) && (d->render_mode != LV_DISPLAY_RENDER_MODE_DIRECT || last))
        d->buf_act = d->buf_act == d->buf_1 ? d->buf_2 : d->buf_1;
    s_tree.bands++;
    s_tree.px += (uint32_t) lv_area_get_size(band);
}

/* The rows one draw buffer holds of an area this wide (get_max_row()). */
static int32_t tree_max_rows(const lv_display_t *d, const lv_area_t *area)
{
    uint32_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(area), d->color_format);
    int32_t rows = stride ? (int32_t) (d->buf_act->data_size / stride) : 1;
    return rows < 1 ? 1 : LV_MIN(rows, lv_area_get_height(area));
}

/* A double-buffered full or direct display: what the last refresh drew copied into the buffer about to be drawn
 * (refr_sync_areas()), and this refresh's areas kept for the next. */
/* @cost O(areas) per refresh; areas <= TREE_INV_MAX */
static void tree_refr_sync(lv_display_t *d, const bool joined[TREE_INV_MAX])
{
    while (d->flushing) {}
    lv_draw_buf_t *other = d->buf_act == d->buf_1 ? d->buf_2 : d->buf_1;
    for (uint16_t i = 0; i < s_tree.n_sync; i++) lv_draw_buf_copy(d->buf_act, &s_tree.sync[i], other, &s_tree.sync[i]);
    s_tree.n_sync = 0;
    for (uint16_t i = 0; i < s_tree.n_inv; i++) if (!joined[i]) s_tree.sync[s_tree.n_sync++] = s_tree.inv[i];
}

/* One invalid area: in partial mode band by band, as many rows as the draw buffer holds; else at once. */
/* @cost O(bands x nodes x tracks) per area; as tree_refr_band */
static void tree_refr_area(lv_display_t *d, ctx_t *c, const lv_area_t *area, bool last)
{
    if (d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL) { tree_refr_band(d, c, area, 0, last); return; }
    int32_t rows = tree_max_rows(d, area), y_off = 0;
    for (int32_t y = area->y1; y <= area->y2; y += rows) {
        lv_area_t band = { area->x1, y, area->x2, LV_MIN(y + rows - 1, area->y2) };
        tree_refr_band(d, c, &band, y_off, last && band.y2 == area->y2);
        y_off += lv_area_get_height(&band);
    }
}

/* The areas of this refresh: what the one object asked LVGL for and this file's, joined; the last one to draw, -1
 * when there is nothing or no buffer. */
/* @cost O(areas x areas) per refresh; as tree_inv_add for each area LVGL kept and tree_inv_join; bounded: both lists hold at most TREE_INV_MAX areas */
static int tree_refr_collect(lv_display_t *d, bool joined[TREE_INV_MAX])
{
    for (uint32_t i = 0; i < d->inv_p; i++) tree_inv_add(&d->inv_areas[i]);
    d->inv_p = 0;
    if (!s_tree.n_inv || !d->buf_act || !d->buf_act->data) return -1;
    lv_display_send_event(d, LV_EVENT_REFR_START, NULL);
    tree_inv_join(d, joined);
    int last = -1;
    for (uint16_t i = 0; i < s_tree.n_inv; i++) if (!joined[i]) last = i;
    return last;
}

/* One refresh of the record screen (lv_display_refr_timer()): the areas LVGL's own invalidations left and this file's,
 * joined, each drawn band by band and flushed. */
/* @cost O(areas x areas + areas x bands x nodes x tracks) per refresh; areas <= TREE_INV_MAX, as tree_inv_join and tree_refr_band */
static void tree_refresh(lv_display_t *d)
{
    if (!d || !tree_active() || !s_doc_owned || !s_tree.root) return;   /* between a document going and the next built */
    bool joined[TREE_INV_MAX] = { false };
    int last = tree_refr_collect(d, joined);
    if (last < 0) return;
    ctx_t c = tree_ctx();
    if (lv_display_is_double_buffered(d) && d->render_mode != LV_DISPLAY_RENDER_MODE_PARTIAL) tree_refr_sync(d, joined);
    d->rendering_in_progress = true;
    lv_refr_set_disp_refreshing(d);   /* lv_draw_dispatch() walks the refreshing display's layers */
    lv_display_send_event(d, LV_EVENT_RENDER_START, NULL);
    for (uint16_t i = 0; i < s_tree.n_inv; i++)
        if (!joined[i]) tree_refr_area(d, &c, &s_tree.inv[i], i == last);
    lv_display_send_event(d, LV_EVENT_RENDER_READY, NULL);
    lv_refr_set_disp_refreshing(NULL);
    d->rendering_in_progress = false;
    s_tree.n_inv = 0;
    s_tree.refreshes++;
#if LV_DRAW_SW_COMPLEX == 1
    lv_draw_sw_mask_cleanup();
#endif
    lv_display_send_event(d, LV_EVENT_REFR_READY, NULL);
}

/* LVGL's refresh timer stood down while a record screen is shown: paused with a period it never reaches (an
 * invalidation resumes it, so a deletion is not enough); lv_refr_now() still runs LVGL's walk of the one object, so a
 * tool that forces a frame gets one. Put back when the screen goes. */
/* @cost O(areas) per call; areas <= TREE_INV_MAX, handed back to LVGL */
static void tree_refr_own(bool own)
{
    lv_display_t *d = lv_display_get_default();
    if (!d || !d->refr_timer) return;
    if (own && !s_tree.refr_owned) {
        lv_timer_set_period(d->refr_timer, INT32_MAX);
        lv_timer_pause(d->refr_timer);
        s_tree.refr_owned = true;
    } else if (!own && s_tree.refr_owned) {
        lv_timer_set_period(d->refr_timer, LV_DEF_REFR_PERIOD);
        lv_timer_resume(d->refr_timer);
        s_tree.refr_owned = false;
        for (uint16_t i = 0; i < s_tree.n_inv; i++) lv_inv_area(d, &s_tree.inv[i]);   /* what was owed is LVGL's again */
        s_tree.n_inv = 0;
    }
}
#else
static void tree_refresh(lv_display_t *d) { (void) d; }
static void tree_refr_own(bool own) { (void) own; }
#endif

/* The heartbeat: the looks' frame, then (owning the refresh) the display's. Paused when nothing moves; owning the
 * refresh it runs on, as LVGL's own refresh timer does, so an invalidation from the one object is seen (toy: an idle
 * pass a frame, measured as the idle figure). */
/* @cost O(looks x entries x tracks x entries x sets + areas x areas + areas x bands x nodes x tracks) per frame; as tlook_tick and tree_refresh; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_timer_cb(lv_timer_t *t)
{
    if (!tree_active() || !s_doc_owned) { lv_timer_pause(t); return; }
    bool moving = tlook_tick(lv_tick_get());
    tree_kinds_frame();
    if (s_tree.refr_owned) tree_refresh(lv_display_get_default());
    if (!moving && !s_tree.refr_owned) lv_timer_pause(t);
}

static void tree_timer_run(void)
{
    if (!s_tree.timer) s_tree.timer = lv_timer_create(tree_timer_cb, LV_DEF_REFR_PERIOD, NULL);
    else lv_timer_resume(s_tree.timer);
}
#endif
