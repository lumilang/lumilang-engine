#pragma once
/* What a key means to the panel, whichever key it is (the board's key scheme decides); no LVGL. @req FMT-12 */

typedef enum {
    LUMILANG_KEY_NONE, LUMILANG_KEY_NEXT, LUMILANG_KEY_PREV, LUMILANG_KEY_JUMP_NEXT, LUMILANG_KEY_JUMP_PREV, LUMILANG_KEY_ACT,
    LUMILANG_KEY_BACK, LUMILANG_KEY_HOME, LUMILANG_KEY_UP, LUMILANG_KEY_DOWN, LUMILANG_KEY_LEFT, LUMILANG_KEY_RIGHT,
} lumilang_key_role_t;
