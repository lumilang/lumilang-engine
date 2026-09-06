#pragma once
/* A document's overlays: a sheet on lv_layer_top() with a
 * scrim behind it.
 *
 * A PART OF panel/main/lumilang.c, #included by it and never compiled on its own:
 * every symbol here is `static` and stays that way. `#pragma once` and the
 * guard below are what say so - a part reached any other way is a link-time
 * pile of duplicate symbols, and this turns that into one error here. */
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
static void style_ground(lv_obj_t *o);
static int s_n_layers;

static void on_layer_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < LUMILANG_MAX_LAYERS; i++) {
        if (s_layer_objs[i] == o) s_layer_objs[i] = NULL;
    }
}

static void layers_clear(void)
{
    for (int i = 0; i < LUMILANG_MAX_LAYERS; i++) {
        if (s_layer_objs[i]) { lv_obj_delete(s_layer_objs[i]); batch_rearm(NULL); }
        s_layer_objs[i] = NULL;
    }
    s_n_layers = 0;
}

/* For the tree dump, so uicheck can tell a modal's deliberate blocking from a
 * row that swallows a tap. */
static const char *SCRIM_NOTE_NONE   = "layer scrim: modal, dismiss none";
static const char *SCRIM_NOTE_BUTTON = "layer scrim: modal, dismiss by a button in the sheet";
static const char *SCRIM_NOTE_TAP    = "layer scrim: modal, tap outside emits the dismiss verb";

/* @req UI-8 */
static void build_layers(ctx_t *c, lumiv_t doc, int32_t disp_w, int32_t disp_h,
                         int32_t inset)
{
    lumiv_t layers = lumiv_get(doc, LUMIK_LAYERS);
    if (!lumiv_is_arr(layers)) return;
    /* Layers are off the patch path too: their widgets are on lv_layer_top()
     * and not on the screen, so "the screen we built is on the glass" says
     * nothing about whether they are still there. */
    if (c->record) lumip_stop_recording();
    LUMIV_FOREACH(l, layers) {
        lumiv_t hid = lumiv_get(l, LUMIK_HIDDEN);
        if (lumiv_ok(hid) && (lumiv_is_true(hid) || truthy(c, hid))) continue;
        lumiv_t root = lumiv_get(l, LUMIK_ROOT);
        lumiv_t idv = lumiv_get(l, LUMIK_ID);
        if (!lumiv_is_obj(root) || !lumiv_is_str(idv)) {
            ESP_LOGW(TAG, "a layer needs an id and a root");
            c->rep->ignored_props++;
            continue;
        }
        /* Used four times below, so decoded once. */
        char lid[32];
        lumiv_text(idv, lid, sizeof lid);
        if (s_n_layers >= LUMILANG_MAX_LAYERS) {
            ESP_LOGW(TAG, "layer '%s' not built; %d is the bound", lid,
                     LUMILANG_MAX_LAYERS);
            c->rep->ignored_props++;
            continue;
        }
        lumiv_t av = lumiv_get(l, LUMIK_ANCHOR), dv = lumiv_get(l, LUMIK_DISMISS);
        int anchor  = lumiv_is_str(av) ? lumiv_vocab(av) : (int) LUMIVV_CENTER;
        int dismiss = lumiv_is_str(dv) ? lumiv_vocab(dv) : (int) LUMIVV_NONE;

        /* The glass a layer may use - the panel minus the navigation bar - and
         * inside it the safe-area inset, so a sheet's controls land out of the
         * strips the way an app's do. */
        lv_obj_t *hold = batch_rearm(lv_obj_create(lv_layer_top()));
        lv_obj_remove_style_all(hold);
        lv_obj_set_pos(hold, 0, 0);
        lv_obj_set_size(hold, disp_w, disp_h - s_bar_inset);
        lv_obj_set_style_pad_all(hold, inset, LV_PART_MAIN);
        lv_obj_remove_flag(hold, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        /* From the name arena like a node's: the tree dump reads it back off
         * the widget long after this returns. */
        const char *hid_name = name_of(c, idv);
        if (hid_name) lv_obj_set_user_data(hold, (void *) hid_name);
        lv_obj_add_event_cb(hold, on_layer_deleted, LV_EVENT_DELETE, NULL);
        batch_finish(hold);
        s_layer_objs[s_n_layers++] = hold;

        lv_obj_t *scrim = batch_rearm(lv_obj_create(hold));
        lv_obj_remove_style_all(scrim);
        lv_obj_set_pos(scrim, -inset, -inset);
        lv_obj_set_size(scrim, disp_w, disp_h - s_bar_inset);
        lv_obj_set_style_bg_color(scrim, lumilang_token("bg"), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(scrim, LV_OPA_60, LV_PART_MAIN);
        lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(scrim, LV_OBJ_FLAG_SCROLLABLE);
        const char *note = SCRIM_NOTE_NONE;
        if (dismiss == LUMIVV_TAP_OUTSIDE) {
            lumiv_t on = lumiv_get(l, LUMIK_ON);
            const char *verb = lumiv_ok(on)
                ? action_verb(c, scrim, lumiv_get(on, LUMIK_DISMISS)) : NULL;
            if (verb) {
                lv_obj_add_event_cb(scrim, on_tap, LV_EVENT_CLICKED, (void *) verb);
                note = SCRIM_NOTE_TAP;
            } else {
                ESP_LOGW(TAG, "layer '%s': dismiss tap-outside with no on.dismiss verb",
                         lid);
                c->rep->ignored_props++;
            }
        } else if (dismiss == LUMIVV_BUTTON) {
            note = SCRIM_NOTE_BUTTON;
        }
        lv_obj_add_event_cb(scrim, note_carrier, LV_EVENT_DELETE, (void *) note);
        /* Named after its layer so the dump ties the two together. */
        static char scrim_ids[LUMILANG_MAX_LAYERS][32];
        snprintf(scrim_ids[s_n_layers - 1], 32, "%.25s.scrim", lid);
        lv_obj_set_user_data(scrim, scrim_ids[s_n_layers - 1]);
        batch_finish(scrim);

        /* A centred sheet takes 80% of the width, because a hugging sheet with
         * a filling root is a circular size LVGL resolves to nothing. */
        lv_obj_t *sheet = batch_rearm(lv_obj_create(hold));
        style_ground(sheet);
        /* Clickable, deliberately, against the rule for every other container:
         * a press on the sheet's own padding has to stop AT the sheet. Without
         * it a finger landing a few pixels beside a key, well inside the
         * sheet, fell through to the scrim and dismissed the whole thing. */
        lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
        static char sheet_ids[LUMILANG_MAX_LAYERS][32];
        snprintf(sheet_ids[s_n_layers - 1], 32, "%.25s.sheet", lid);
        lv_obj_set_user_data(sheet, sheet_ids[s_n_layers - 1]);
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
        build(c, sheet, root, FLOW_NONE);
        c->rep->layers++;
    }
}

