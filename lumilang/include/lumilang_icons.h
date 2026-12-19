#pragma once
/* The icon store: where an icon's bytes live is the firmware's to decide; lumilang
 * asks it by name and never frees what it returns. @req UI-71 */
#include "lvgl.h"

typedef uint32_t lumilang_icon_t;   /* a handle; 0 holds nothing and is never released */
#define LUMILANG_ICON_PINNED 1u     /* kept while its holder lives: reclaim() never drops it */

/* A put's bytes are one LVGL binary image, its 12-byte header first. An op left
 * NULL is one the store does not do: no puts, no use for hints, nothing to free. */
typedef struct {
    /* `key`'s picture, or NULL; unchanged and valid until release(*held), for ever when *held is 0. */
    const lv_image_dsc_t *(*get)(const char *key, size_t key_len, lumilang_icon_t *held);
    /* Room for `len` bytes filed as `key`, or 0; the handle holds it until put_abort() or release(). */
    lumilang_icon_t (*put_begin)(const char *key, size_t key_len, size_t len, unsigned flags);
    bool (*put_write)(lumilang_icon_t h, const uint8_t *chunk, size_t n);
    bool (*put_end)(lumilang_icon_t h);   /* whole and a valid image: get() finds it; false: aborted */
    void (*put_abort)(lumilang_icon_t h);
    void (*release)(lumilang_icon_t h);
    void (*hint)(lumilang_icon_t h, bool in_view);   /* a widget holding it came into view or left it */
    size_t (*reclaim)(size_t need);   /* bytes freed toward `need`; asked on the UI task only */
} lumilang_icon_store_t;

/* The store lumilang asks from now on; NULL, as before the first call, is none: no icons. Before the first render. */
void lumilang_icons_set(const lumilang_icon_store_t *store);

/* lumilang's own store: luminode_mem() (PSRAM where the board has it, else internal RAM above LUMINODE_HEAP_RESERVE), what no widget holds reclaimed oldest first.
 * Linked only where a firmware names it (pushed icons, UI-85, may). */
extern const lumilang_icon_store_t lumilang_icons_ram;
