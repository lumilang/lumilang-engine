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

