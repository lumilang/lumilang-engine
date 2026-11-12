#pragma once
/* A document's overlays: a sheet on lv_layer_top() with a scrim behind it. A
 * part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------- layers ------- */

/* A document's overlays: a sheet on lv_layer_top() with a scrim behind it, the
 * construction ui_settings.c uses - it survives the screen being replaced.
 * UI-8's `need` says what a layer promises; two consequences are decided HERE.
 *
 * A layer is MODAL, not the document's to choose, and showing and dismissing
 * are STATE CHANGES - a layer that hid itself locally would be a screen the
 * state does not describe. UI-8's "a modal never blocks the system's way out"
 * holds by CONSTRUCTION: the recogniser wraps the pointer BELOW LVGL. */
#define LUMILANG_MAX_LAYERS 4
static lv_obj_t *s_layer_objs[LUMILANG_MAX_LAYERS];
static int s_n_layers;

static bool s_layers_clearing;

/* Deleted by anything but layers_clear(): the patch table may still name its widgets, so the next change rebuilds. */
/* @cost O(eases) per delete; eases <= 16 (LUMILANG_EASE_SLOTS) */
static void on_layer_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < LUMILANG_MAX_LAYERS; i++) {
        if (s_layer_objs[i] == o) s_layer_objs[i] = NULL;
    }
    if (!s_layers_clearing && s_lumip_describes_screen) {
        lumip_anims_stop();
        s_lumip_describes_screen = false;
    }
}

/* Every caller rebuilds or forgets the screen next, so the patch table's layer entries go with it. */
static void layers_clear(void)
{
    s_layers_clearing = true;
    for (int i = 0; i < LUMILANG_MAX_LAYERS; i++) {
        if (s_layer_objs[i]) { lv_obj_delete(s_layer_objs[i]); batch_rearm(NULL); }
        s_layer_objs[i] = NULL;
    }
    s_layers_clearing = false;
    s_n_layers = 0;
}

/* For the tree dump, so uicheck can tell a modal's deliberate blocking from a
 * row that swallows a tap. */
static const char *SCRIM_NOTE_NONE   = "layer scrim: modal, dismiss none";
static const char *SCRIM_NOTE_BUTTON = "layer scrim: modal, dismiss by a button in the sheet";
static const char *SCRIM_NOTE_TAP    = "layer scrim: modal, tap outside emits the dismiss verb";

/* The glass a layer may use - the panel minus the navigation bar, not inset
 * for the gesture strips. Its id from the name arena: the dump reads it later. */
/* @cost O(1) per call; bounded: a name lookup over a node's keys */
static lv_obj_t *layer_hold(ctx_t *c, lumiv_t idv, int32_t disp_w, int32_t disp_h)
{
    lv_obj_t *hold = batch_rearm(lv_obj_create(lv_layer_top()));
    lv_obj_remove_style_all(hold);
    lv_obj_set_pos(hold, 0, 0);
    lv_obj_set_size(hold, disp_w, disp_h - s_bar_inset);
    lv_obj_remove_flag(hold, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    const char *hid_name = name_of(c, idv);
    if (hid_name) lv_obj_set_user_data(hold, (void *) hid_name);
    lv_obj_add_event_cb(hold, on_layer_deleted, LV_EVENT_DELETE, NULL);
    batch_finish(hold);
    s_layer_objs[s_n_layers++] = hold;
    return hold;
}

/* The scrim's verb and its note for the dump, from `dismiss`. */
/* @cost O(1) per call; bounded: a node's keys */
static const char *layer_dismiss(ctx_t *c, lv_obj_t *scrim, lumiv_t l, int dismiss, const char *lid)
{
    if (dismiss == LUMIVV_BUTTON) return SCRIM_NOTE_BUTTON;
    if (dismiss != LUMIVV_TAP_OUTSIDE) return SCRIM_NOTE_NONE;
    lumiv_t on = lumiv_get(l, LUMIK_ON);
    const char *verb = lumiv_ok(on) ? action_verb(c, scrim, lumiv_get(on, LUMIK_DISMISS)) : NULL;
    if (verb) {
        lv_obj_add_event_cb(scrim, on_tap, LV_EVENT_CLICKED, (void *) verb);
        return SCRIM_NOTE_TAP;
    }
    LUMILOG(W, 41, "layer '%s': dismiss tap-outside with no on.dismiss verb", lid);
    c->rep->ignored_props++;
    return SCRIM_NOTE_NONE;
}

/* @cost O(1) per build; bounded: a node's keys */
static void layer_scrim(ctx_t *c, lv_obj_t *hold, lumiv_t l, int dismiss, const char *lid,
                        int32_t disp_w, int32_t disp_h)
{
    lv_obj_t *scrim = batch_rearm(lv_obj_create(hold));
    lv_obj_remove_style_all(scrim);
    lv_obj_set_pos(scrim, 0, 0);
    lv_obj_set_size(scrim, disp_w, disp_h - s_bar_inset);
    lv_obj_set_style_bg_color(scrim, token_by_id(LUMIVV_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_60, LV_PART_MAIN);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(scrim, LV_OBJ_FLAG_SCROLLABLE);
    const char *note = layer_dismiss(c, scrim, l, dismiss, lid);
    lv_obj_add_event_cb(scrim, note_carrier, LV_EVENT_DELETE, (void *) note);
    /* Named after its layer so the dump ties the two together. */
    lv_obj_set_user_data(scrim, (void *) names_printf(c->names, "%.*s.scrim", LUMILANG_LAYER_ID_KEEP, lid));
    batch_finish(scrim);
}

/* A centred sheet takes 80% of the width: a hugging sheet with a filling root is
 * a circular size LVGL resolves to nothing. */
/* @cost O(1) per build; bounded: a node's keys */
static lv_obj_t *layer_sheet(ctx_t *c, lv_obj_t *hold, int anchor, const char *lid)
{
    lv_obj_t *sheet = batch_rearm(lv_obj_create(hold));
    style_ground(sheet);
    /* Paints nothing: the layer's root carries its own fill, radius and edge. */
    lv_obj_set_style_bg_opa(sheet, LV_OPA_TRANSP, LV_PART_MAIN);
    /* Clickable, unlike every other container: a press on the sheet's padding
     * must stop AT the sheet, not fall through to the scrim and dismiss it. */
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_user_data(sheet, (void *) names_printf(c->names, "%.*s.sheet", LUMILANG_LAYER_ID_KEEP, lid));
    if (anchor == LUMIVV_TOP) {
        lv_obj_set_size(sheet, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_align(sheet, LV_ALIGN_TOP_MID, 0, 0);
    } else if (anchor == LUMIVV_BOTTOM) {
        lv_obj_set_size(sheet, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_align(sheet, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else if (anchor == LUMIVV_FILL) {
        lv_obj_set_size(sheet, lv_pct(100), lv_pct(100));
        lv_obj_align(sheet, LV_ALIGN_TOP_MID, 0, 0);
    } else {
        lv_obj_set_size(sheet, lv_pct(80), LV_SIZE_CONTENT);
        lv_obj_align(sheet, LV_ALIGN_CENTER, 0, 0);
    }
    lv_obj_set_style_max_height(sheet, lv_pct(100), LV_PART_MAIN);
    batch_finish(sheet);
    return sheet;
}

/* One layer, or a refusal: hidden, no id or root, or over LUMILANG_MAX_LAYERS. */
/* @cost O(nodes x (cls x keys + pts x count x instr)) per build; the layer's subtree, layers <= 4 */
static void build_layer(ctx_t *c, lumiv_t l, int32_t disp_w, int32_t disp_h)
{
    lumiv_t hid = lumiv_get(l, LUMIK_HIDDEN);
    bool hidden = lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid));
    /* Outside every gate: showing or dismissing a layer rebuilds, any other change patches. */
    if (state_binding(hid) || expr_reads(c, hid)) lumip_add(c, NULL, hid, LUMIP_COND, hidden);
    if (hidden) return;
    lumiv_t root = lumiv_get(l, LUMIK_ROOT);
    lumiv_t idv = lumiv_get(l, LUMIK_ID);
    if (!lumiv_is_obj(root) || !lumiv_is_str(idv)) {
        LUMILOG(W, 42, "a layer needs an id and a root");
        c->rep->ignored_props++;
        return;
    }
    char lid[32];
    lumiv_text(idv, lid, sizeof lid);
    if (s_n_layers >= LUMILANG_MAX_LAYERS) {
        LUMILOG(W, 43, "layer '%s' not built; %d is the bound", lid, LUMILANG_MAX_LAYERS);
        c->rep->ignored_props++;
        return;
    }
    lumiv_t av = lumiv_get(l, LUMIK_ANCHOR), dv = lumiv_get(l, LUMIK_DISMISS);
    int anchor  = lumiv_is_str(av) ? lumiv_vocab(av) : (int) LUMIVV_CENTER;
    int dismiss = lumiv_is_str(dv) ? lumiv_vocab(dv) : (int) LUMIVV_NONE;
    lv_obj_t *hold = layer_hold(c, idv, disp_w, disp_h);
    layer_scrim(c, hold, l, dismiss, lid, disp_w, disp_h);
    build(c, layer_sheet(c, hold, anchor, lid), root, FLOW_NONE);
    c->rep->layers++;
}

/* Back on a layer (UI-111): the topmost one shown goes as a tap on its scrim would - its `on.dismiss` reported - when
 * its `dismiss` is `tap-outside`; false for any other, whose way out is the app's, and for none up. */
/* @cost O(layers) per back; layers <= LUMILANG_MAX_LAYERS */
static bool layers_back(void)
{
    for (int index = LUMILANG_MAX_LAYERS - 1; index >= 0; index--) {
        lv_obj_t *hold = s_layer_objs[index];
        if (!hold || lv_obj_has_flag(hold, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_obj_t *scrim = lv_obj_get_child_count(hold) ? lv_obj_get_child(hold, 0) : NULL;
        if (!scrim || !event_dsc_of(scrim, on_tap)) return false;
        lv_obj_send_event(scrim, LV_EVENT_CLICKED, NULL);
        return true;
    }
    return false;
}

/* @req UI-8 */
/* @cost O(4 x nodes x (cls x keys + pts x count x instr)) per build; layers <= 4 (LUMILANG_MAX_LAYERS); bounded: build_layer() of each is the one priced above, past the 4th it returns at once */
static void build_layers(ctx_t *c, lumiv_t doc, int32_t disp_w, int32_t disp_h)
{
    lumiv_t layers = lumiv_get(doc, LUMIK_LAYERS);
#if LUMILANG_RECORDS
    layers = lumiv_none();   /* the screen's tree holds the layers that are up as records (tree_layers_add()): no object is built for one */
#endif
    if (!lumiv_is_arr(layers)) return;
    /* Recorded like the screen's: the layers live and die with it (layers_clear()). @req UI-8 */
    LUMIV_FOREACH(l, layers) build_layer(c, l, disp_w, disp_h);
}

