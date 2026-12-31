#pragma once
/* The icon store a name is asked of, lumilang's own RAM store, and the reclaim a
 * short reserve asks for on the UI task. A part of lumilang.c. @req UI-71 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------ the RAM store --- */

/* The image first, so its pixels are as aligned as malloc's block; the key after it. */
typedef struct ram_icon {
    struct ram_icon *next;
    lv_image_dsc_t dsc;
    size_t len, got;
    lumilang_icon_t id;
    uint32_t idle_since;   /* when its last holder let go: reclaim takes the oldest first */
    uint16_t holds, key_len;
    uint8_t flags;
    bool whole;
    uint8_t mem[];
} ram_icon_t;
static ram_icon_t *s_ram_icons;
static lumilang_icon_t s_ram_ids;
static uint32_t s_ram_clock;

/* @cost O(icons) per call; icons = entries held, one per name; no cap but the heap */
static ram_icon_t *ram_icon_of(lumilang_icon_t h)
{
    ram_icon_t *e = s_ram_icons;
    while (e && e->id != h) e = e->next;
    return e;
}

/* @cost O(icons) per call; as ram_icon_of */
static size_t ram_icon_free(ram_icon_t *e)
{
    ram_icon_t **at = &s_ram_icons;
    while (*at != e) at = &(*at)->next;
    *at = e->next;
    if (e->whole) image_dropped(&e->dsc);
    size_t bytes = sizeof *e + e->len + e->key_len;
    free(e);
    return bytes;
}

/* The entry `h` is still being put into, or NULL. */
/* @cost O(icons) per call; as ram_icon_of */
static ram_icon_t *ram_put_of(lumilang_icon_t h)
{
    ram_icon_t *e = ram_icon_of(h);
    return e && !e->whole ? e : NULL;
}

/* @cost O(icons x name) per get; name = a key's bytes; icons as ram_icon_of */
static const lv_image_dsc_t *ram_get(const char *name, size_t n, lumilang_icon_t *held)
{
    for (ram_icon_t *e = s_ram_icons; e; e = e->next) {
        if (!e->whole || e->key_len != n || memcmp(e->mem + e->len, name, n) || e->holds == UINT16_MAX)
            continue;
        e->holds++;
        *held = e->id;
        return &e->dsc;
    }
    return NULL;
}

static lumilang_icon_t ram_put_begin(const char *name, size_t n, size_t len, unsigned flags)
{
    size_t bytes = sizeof(ram_icon_t) + len + n;
    ram_icon_t *e = len > IMAGE_HEADER && n <= UINT16_MAX && len < SIZE_MAX / 2 ? luminode_mem(NULL, bytes, true) : NULL;
    if (!e) return 0;
    if (!++s_ram_ids) s_ram_ids = 1;
    *e = (ram_icon_t) { .next = s_ram_icons, .len = len, .id = s_ram_ids, .holds = 1,
                        .key_len = (uint16_t) n, .flags = (uint8_t) flags };
    memcpy(e->mem + len, name, n);
    s_ram_icons = e;   /* first, so a key put again is found before the one it replaces */
    return e->id;
}

/* @cost O(icons + n) per chunk; n = the chunk's bytes; icons as ram_icon_of */
static bool ram_put_write(lumilang_icon_t h, const uint8_t *chunk, size_t n)
{
    ram_icon_t *put = ram_put_of(h);
    bool fits = put && n <= put->len - put->got;
    if (fits) memcpy(put->mem + put->got, chunk, n);
    if (fits) put->got += n;
    return fits;
}

/* @cost O(icons) per call; as ram_icon_free */
static void ram_put_abort(lumilang_icon_t h)
{
    ram_icon_t *put = ram_put_of(h);
    if (put) ram_icon_free(put);
}

/* Whole, and the header promises exactly the bytes put: filed; else aborted. */
/* @cost O(icons) per call; as ram_put_of */
static bool ram_put_end(lumilang_icon_t h)
{
    ram_icon_t *put = ram_put_of(h);
    lv_image_header_t hd = put && put->got == put->len ? header_of(put->mem) : (lv_image_header_t) { 0 };
    size_t px = image_bytes(&hd);
    if (!px || px != put->len - IMAGE_HEADER) {
        ram_put_abort(h);
        return false;
    }
    put->dsc = (lv_image_dsc_t) { .header = hd, .data_size = (uint32_t) px, .data = put->mem + IMAGE_HEADER };
    put->whole = true;
    return true;
}

/* Unheld, it stays until reclaimed; a pinned one was its holder's alone and goes now. */
/* @cost O(icons) per release; as ram_icon_of */
static void ram_release(lumilang_icon_t h)
{
    ram_icon_t *e = ram_icon_of(h);
    if (!e || !e->holds || --e->holds) return;
    if (e->flags & LUMILANG_ICON_PINNED || !e->whole) ram_icon_free(e);
    else e->idle_since = ++s_ram_clock;
}

/* @cost O(icons^2) per reclaim; each pass scans the list for the oldest idle entry and frees it */
static size_t ram_reclaim(size_t need)
{
    size_t freed = 0;
    while (freed < need) {
        ram_icon_t *oldest = NULL;
        for (ram_icon_t *e = s_ram_icons; e; e = e->next)
            if (!e->holds && !(e->flags & LUMILANG_ICON_PINNED) && (!oldest || e->idle_since < oldest->idle_since))
                oldest = e;
        if (!oldest) break;
        freed += ram_icon_free(oldest);
    }
    return freed;
}

const lumilang_icon_store_t lumilang_icons_ram = {
    .get = ram_get, .put_begin = ram_put_begin, .put_write = ram_put_write, .put_end = ram_put_end,
    .put_abort = ram_put_abort, .release = ram_release, .reclaim = ram_reclaim,
};

/* ------------------------------------------------------- the store asked --- */

/* No ops, so no icons: the RAM store is linked only where a firmware names it. */
static const lumilang_icon_store_t icons_none;
static const lumilang_icon_store_t *s_icons = &icons_none;

void lumilang_icons_set(const lumilang_icon_store_t *s)
{
    s_icons = s ? s : &icons_none;
    luminode_pack_points = true;
}

#if LUMILANG_LARGE_TEXT
/* The firmware's own icon at twice its size on a dense panel, made once and kept as the table is. @req UI-237 */
typedef struct icon_copy { struct icon_copy *next; const lv_image_dsc_t *from; lv_image_dsc_t dsc; uint8_t px[]; } icon_copy_t;
/* @cost O(icons) per call; icons = the firmware's own drawn since boot */
static const lv_image_dsc_t *icon_sized(const lv_image_dsc_t *one)
{
    static icon_copy_t *made;
    const uint32_t side = one->header.w, to = 2 * side;
    if (!s_by_length || !lumilang_digits_twice() || one->header.cf != LV_COLOR_FORMAT_A8 || one->header.h != side || side > 48) return one;
    for (icon_copy_t *c = made; c; c = c->next) if (c->from == one) return &c->dsc;
    icon_copy_t *c = luminode_mem(NULL, sizeof *c + to * to, true);
    if (!c) return one;
    *c = (icon_copy_t) { .next = made, .from = one, .dsc = *one };
    c->dsc.header.w = c->dsc.header.h = c->dsc.header.stride = to;
    c->dsc.data_size = to * to;
    c->dsc.data = c->px;
    lumilang_twice(one->data, one->header.stride, (int32_t) side, (int32_t) side, c->px, (int32_t) to, 0, (int32_t) to);
    return &(made = c)->dsc;
}
#else
#define icon_sized(one) (one)
#endif

/* `v`'s picture, held until icon_release(*held); NULL when the store has none. */
/* @cost O(icons) per call; as icon_sized */
static const lv_image_dsc_t *icon_get(const char *key, unsigned len, lumilang_icon_t *held)
{
    *held = 0;
    const lv_image_dsc_t *pic = key && s_icons->get ? s_icons->get(key, len, held) : NULL;
    return pic && !*held ? icon_sized(pic) : pic;
}

static void icon_release(lumilang_icon_t h)
{
    if (h && s_icons->release) s_icons->release(h);
}

/* The icon `key` names where nothing need hold it, or NULL - not logged. A fade lands only these. */
/* @cost O(icons) per call; as icon_sized */
static const lv_image_dsc_t *image_icon_static(const char *key, unsigned len)
{
    lumilang_icon_t held;
    const lv_image_dsc_t *pic = icon_get(key, len, &held);
    if (!held) return pic;
    icon_release(held);
    return NULL;
}

/* An image `src` that is a link, not an icon name or inline data. */
static bool image_is_link(const char *s, unsigned len)
{
    return (len > 7 && !memcmp(s, "http://", 7)) || (len > 8 && !memcmp(s, "https://", 8));
}

/* ------------------------------------------------------------- reclaim --- */

/* The task that builds widgets; a worker short of memory is refused, never reclaimed for. */
static void *s_ui_task;

static size_t icons_reclaim(size_t need)
{
    return s_icons->reclaim && s_ui_task == lumilang_port_thread_id() ? s_icons->reclaim(need) : 0;
}

/* Called by each build: this task is the UI task, and luminode's reserve checks reclaim through it. */
static void icons_on_ui_task(void)
{
    s_ui_task = lumilang_port_thread_id();
    luminode_heap_reclaim = icons_reclaim;
}
