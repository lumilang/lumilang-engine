/* A `button`: a plain object that hosts its children and carries LumiLang's press look, darkened and grown while held
 * and eased back after, with no LVGL button widget or theme behind it. A part of lumilang.c. @req UI-124 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no object classes: there a button is the mock's */

static const lv_style_const_prop_t BUTTON_CHECKED[] = {   /* the secondary colour, white text */
    LV_STYLE_CONST_BG_COLOR(LV_COLOR_MAKE(0xF4, 0x43, 0x36)), LV_STYLE_CONST_TEXT_COLOR(LV_COLOR_MAKE(0xFF, 0xFF, 0xFF)),
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER), LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_button_checked, BUTTON_CHECKED);

/* Added, not local, styles: a class or `while` look must still outrank each. */
static void button_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    native_look_made();
    lv_obj_add_style(object, &s_native_back, 0);
    lv_obj_add_style(object, &s_native_pressed, LV_STATE_PRESSED);
    lv_obj_add_style(object, &s_native_look.grow, LV_STATE_PRESSED);
    lv_obj_add_style(object, &s_button_checked, LV_STATE_CHECKED);
    lv_obj_add_style(object, &s_native_disabled, LV_STATE_DISABLED);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_scroll_on_focus(object, true);
}

static const native_kind_t lumilang_button_kind = {
    .object_class = {
        .base_class = &lv_obj_class,
        .constructor_cb = button_init,
        .event_cb = native_event,
        .width_def = LV_SIZE_CONTENT,
        .height_def = LV_SIZE_CONTENT,
        .group_def = LV_OBJ_CLASS_GROUP_DEF_TRUE,
        .instance_size = sizeof(lv_obj_t),
        .name = "button",
    },
};

static lv_obj_t *button_create(lv_obj_t *parent) { return native_create(&lumilang_button_kind, parent); }

#else

static lv_obj_t *button_create(lv_obj_t *parent) { return lv_button_create(parent); }

#endif
