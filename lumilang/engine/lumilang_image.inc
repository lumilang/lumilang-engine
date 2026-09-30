#pragma once
/* The `image` node, or a placeholder naming `alt`. A part of lumilang.c. @req UI-60 @lumilang-cap image */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif
#include "images/lumilang_img_pause.c"
#include "images/lumilang_img_play.c"
#include "images/lumilang_img_skip_back.c"
#include "images/lumilang_img_skip_forward.c"
#include "lumilang_mdi.h"   /* images/mdigen.py's output, in the build tree @req UI-63 @lumilang-cap mdi */
#include <stdatomic.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

/* The manifest's `images`; test_lumilang.py holds the two equal. */
static const struct { const char *name; const lv_image_dsc_t *dsc; } IMAGE_BUILTIN[] = {
    { "pause", &lumilang_img_pause },
    { "play", &lumilang_img_play },
    { "skip_back", &lumilang_img_skip_back },
    { "skip_forward", &lumilang_img_skip_forward },
    LUMILANG_MDI_ENTRIES
};

#if LUMILANG_DENSITY
/* The same icons drawn at 2x (mdigen.py), for --density 2 (lumilang.h). */
#include "lumilang_mdi_2x.h"
static const struct { const char *name; const lv_image_dsc_t *dsc; } IMAGE_BUILTIN_2X[] = { LUMILANG_MDI_2X_ENTRIES };
#endif

/* The manifest's `image_formats`, with their bits per pixel. */
static const struct { uint8_t cf, bpp; } IMAGE_CF[] = {
    { LV_COLOR_FORMAT_RGB565, 16 }, { LV_COLOR_FORMAT_RGB565A8, 16 }, { LV_COLOR_FORMAT_A8, 8 },
    { LV_COLOR_FORMAT_I1, 1 }, { LV_COLOR_FORMAT_I2, 2 }, { LV_COLOR_FORMAT_I4, 4 },
};

#define IMAGE_SIDE 48          /* a side the node leaves unstated, with no picture */
#define IMAGE_HEADER 12        /* LVGL's binary header, and the 16 base64 characters of it */
#define IMAGE_ALT_MAX 128      /* the schema's 120 characters of `alt`, truncated whole */

/* `key` is the base64's: the same data patched in again decodes nothing.
 * A `frame` came through a slot (PLG-95) and `px` starts with its header. */
typedef struct {
    lv_image_dsc_t dsc;
    uint64_t key;
    bool frame;
    atomic_uchar lent;   /* IMAGE_LENT while a fetch writes into it; IMAGE_ORPHAN once no node holds it */
    uint8_t px[];
} image_block_t;
#define IMAGE_LENT 1
#define IMAGE_ORPHAN 2

/* An image node whose `src` is a link: a plugin fetches it into the slot. @req PLG-95 */
typedef struct image_slot {
    struct image_slot *next;
    lv_obj_t *obj;
    uint32_t id;
    char src[];
} image_slot_t;
static image_slot_t *s_slots;
static uint32_t s_slot_ids;

/* No node draws it any more: freed now, or by the fetch writing into it when that ends. UI task. */
static void image_block_release(image_block_t *blk)
{
    lv_image_cache_drop(&blk->dsc);
    if (!(atomic_fetch_or(&blk->lent, IMAGE_ORPHAN) & IMAGE_LENT)) free(blk);
}

/* A fetch is done with a lent block; false when no node held it any more and it is freed. Any task. */
static bool image_block_return(image_block_t *blk)
{
    if (!(atomic_fetch_and(&blk->lent, (unsigned char) ~IMAGE_LENT) & IMAGE_ORPHAN)) return true;
    free(blk);
    return false;
}

static void image_block_free(lv_event_t *e)
{
    image_block_release(lv_event_get_user_data(e));
}

static uint32_t image_bpp(uint32_t cf)
{
    for (size_t k = 0; k < sizeof IMAGE_CF / sizeof IMAGE_CF[0]; k++)
        if (IMAGE_CF[k].cf == cf) return IMAGE_CF[k].bpp;
    return 0;
}

/* The bytes a header promises, palette included; 0 refuses it. */
static size_t image_bytes(const lv_image_header_t *h)
{
    uint32_t bpp = image_bpp(h->cf);
    uint32_t max_w = 2u * (uint32_t) lv_display_get_horizontal_resolution(NULL);
    uint32_t max_h = 2u * (uint32_t) lv_display_get_vertical_resolution(NULL);
    if (!bpp || h->magic != LV_IMAGE_HEADER_MAGIC || h->flags || !h->w || !h->h
        || h->w > max_w || h->h > max_h || h->stride < (h->w * bpp + 7) / 8) return 0;
    uint64_t bytes = (uint64_t) h->stride * h->h + (bpp < 8 ? 4u << bpp : 0);
    if (h->cf == LV_COLOR_FORMAT_RGB565A8) bytes += (uint64_t) (h->stride / 2) * h->h;
    return bytes < SIZE_MAX / 2 ? (size_t) bytes : 0;
}

static int b64_val(unsigned char ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    return ch == '+' ? 62 : ch == '/' ? 63 : -1;
}

/* Padded base64 into exactly `cap` bytes; false for any other length or a stray character. */
static bool b64_exact(const char *in, unsigned len, uint8_t *out, size_t cap)
{
    unsigned pad = (len > 0 && in[len - 1] == '=') + (len > 1 && in[len - 1] == '=' && in[len - 2] == '=');
    if (len % 4 || (size_t) len / 4 * 3 - pad != cap) return false;
    uint32_t acc = 0;
    for (unsigned i = 0; i < len - pad; i++) {
        int v = b64_val((unsigned char) in[i]);
        if (v < 0) return false;
        acc = acc << 6 | (uint32_t) v;
        if (i % 4 == 3) {
            *out++ = (uint8_t) (acc >> 16);
            *out++ = (uint8_t) (acc >> 8);
            *out++ = (uint8_t) acc;
            acc = 0;
        }
    }
    if (pad == 1) { out[0] = (uint8_t) (acc >> 10); out[1] = (uint8_t) (acc >> 2); }
    if (pad == 2) out[0] = (uint8_t) (acc >> 4);
    return true;
}

static uint16_t le16(const uint8_t *p) { return (uint16_t) (p[0] | p[1] << 8); }

static lv_image_header_t header_of(const uint8_t *hd)
{
    return (lv_image_header_t) { .magic = hd[0], .cf = hd[1], .flags = le16(hd + 2),
                                 .w = le16(hd + 4), .h = le16(hd + 6), .stride = le16(hd + 8) };
}

/* Room for `need` bytes: in PSRAM above its reserve where the board has it,
 * else in internal RAM above LUMINODE_HEAP_RESERVE. @req PLG-95 */
static bool image_room(size_t need)
{
#if defined(ESP_PLATFORM) && defined(CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL)
    if (need > CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL
        && heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) >= need + LUMINODE_HEAP_RESERVE) return true;
#endif
    size_t free_now = luminode_heap_free();
    return free_now > need && free_now - need >= LUMINODE_HEAP_RESERVE;
}

/* A block for `bytes` of image, or NULL when that would cut into the reserve. */
static image_block_t *block_new(size_t bytes)
{
    image_block_t *blk = image_room(sizeof(image_block_t) + bytes) ? malloc(sizeof(image_block_t) + bytes) : NULL;
    if (blk) atomic_init(&blk->lent, 0);
    return blk;
}

/* Checked against its header before anything is allocated; NULL holds nothing. */
static image_block_t *image_inline(lumiv_t data, image_block_t *have)
{
    uint8_t hd[IMAGE_HEADER];
    unsigned len = 0;
    const char *b64 = lumiv_is_str(data) ? lumiv_span(data, &len) : NULL;
    if (!b64 || len <= 16 || !b64_exact(b64, 16, hd, sizeof hd)) {
        LUMILOG(W, 92, "image data is not an LVGL binary image in base64; placeholder");
        return NULL;
    }
    uint64_t key = fingerprint(b64, len);
    if (have && have->key == key) return have;
    lv_image_header_t h = header_of(hd);
    size_t px = image_bytes(&h);
    image_block_t *blk = px ? block_new(px) : NULL;
    if (!blk) {
        LUMILOG(W, 93, "image %ux%u format %u: refused (%u bytes, %u free); placeholder",
             (unsigned) h.w, (unsigned) h.h, (unsigned) h.cf, (unsigned) px, (unsigned) luminode_heap_free());
        return NULL;
    }
    if (!b64_exact(b64 + 16, len - 16, blk->px, px)) {
        LUMILOG(W, 94, "image data does not match its %ux%u header; placeholder",
             (unsigned) h.w, (unsigned) h.h);
        free(blk);
        return NULL;
    }
    blk->dsc = (lv_image_dsc_t) { .header = h, .data_size = (uint32_t) px, .data = blk->px };
    blk->key = key;
    blk->frame = false;
    return blk;
}

static bool image_is_link(const char *s, unsigned len)
{
    return (len > 7 && !memcmp(s, "http://", 7)) || (len > 8 && !memcmp(s, "https://", 8));
}

static void image_slot_drop(image_slot_t *slot)
{
    image_slot_t **at = &s_slots;
    while (*at && *at != slot) at = &(*at)->next;
    if (*at) *at = slot->next;
    free(slot);
}

static void image_slot_free(lv_event_t *e)
{
    image_slot_drop(lv_event_get_user_data(e));
}

/* `o`'s slot now names `src`, or has none when `src` is not a link. */
static void image_slot_set(lv_obj_t *o, const char *src, unsigned len)
{
    image_slot_t *had = event_user_data(o, image_slot_free);
    bool link = src && image_is_link(src, len);
    if (had && link && strlen(had->src) == len && !memcmp(had->src, src, len)) return;
    image_slot_t *slot = link ? malloc(sizeof *slot + len + 1) : NULL;
    uint32_t id = had ? had->id : ++s_slot_ids;
    if (had) {
        lv_obj_remove_event_cb(o, image_slot_free);
        image_slot_drop(had);
    }
    if (!slot) return;
    *slot = (image_slot_t) { .next = s_slots, .obj = o, .id = id };
    memcpy(slot->src, src, len);
    slot->src[len] = '\0';
    s_slots = slot;
    lv_obj_add_event_cb(o, image_slot_free, LV_EVENT_DELETE, slot);
}

/* A built-in by name; `sha256:` is not delivered (PLG-95) and draws its placeholder quietly. */
/* The built-in `v` names, or NULL - not logged. */
static const lv_image_dsc_t *image_builtin_find(lumiv_t v)
{
    unsigned len;
    const char *want = lumiv_span(v, &len);
#if LUMILANG_DENSITY
    for (size_t k = 0; want && lumilang_density_d == 2 && k < sizeof IMAGE_BUILTIN_2X / sizeof IMAGE_BUILTIN_2X[0]; k++)
        if (strlen(IMAGE_BUILTIN_2X[k].name) == len && !memcmp(IMAGE_BUILTIN_2X[k].name, want, len))
            return IMAGE_BUILTIN_2X[k].dsc;
#endif
    for (size_t k = 0; want && k < sizeof IMAGE_BUILTIN / sizeof IMAGE_BUILTIN[0]; k++)
        if (strlen(IMAGE_BUILTIN[k].name) == len && !memcmp(IMAGE_BUILTIN[k].name, want, len))
            return IMAGE_BUILTIN[k].dsc;
    return NULL;
}

static bool image_is_builtin(const void *src)
{
#if LUMILANG_DENSITY
    for (size_t k = 0; src && k < sizeof IMAGE_BUILTIN_2X / sizeof IMAGE_BUILTIN_2X[0]; k++)
        if (IMAGE_BUILTIN_2X[k].dsc == src) return true;
#endif
    for (size_t k = 0; src && k < sizeof IMAGE_BUILTIN / sizeof IMAGE_BUILTIN[0]; k++)
        if (IMAGE_BUILTIN[k].dsc == src) return true;
    return false;
}

static const lv_image_dsc_t *image_builtin(lumiv_t v)
{
    const lv_image_dsc_t *pic = image_builtin_find(v);
    if (pic) return pic;
    unsigned len;
    const char *want = lumiv_span(v, &len);
    if (len < 7 || memcmp(want, "sha256:", 7))
        LUMILOG(W, 95, "image '%.*s' is not built in; placeholder", (int) len, want);
    return NULL;
}

/* `alt` on the panel's surface, in the box the picture will take. */
static void image_placeholder(lv_obj_t *o, lumiv_t altv)
{
    char alt[IMAGE_ALT_MAX];
    lumiv_text(altv, alt, sizeof alt);
    LUMILOG(D, 96, "image '%s' has no picture yet; placeholder", alt);
    lv_obj_set_style_bg_color(o, lumilang_token("surface_2"), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_t *l = batch_rearm(lv_label_create(o));
    lv_label_set_text(l, alt);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_SCROLLABLE);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    const lv_font_t *font = font_role_v(LUMIVV_CAPTION);
    lv_obj_set_size(l, lv_pct(100), lv_font_get_line_height(font));   /* one line, cut with dots */
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lumilang_token("muted"), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
    lv_obj_center(l);
    batch_finish(l);
}

/* A picture for `v` (a built-in name, a link or `{"data"}`); `*blk` is set when
 * it is held: inline, or the last frame a link's slot was given. */
static const lv_image_dsc_t *image_resolve(lumiv_t v, image_block_t *had, image_block_t **blk)
{
    *blk = NULL;
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    if (s && image_is_link(s, len)) {
        *blk = had && had->frame ? had : NULL;   /* a rotated link keeps its frame */
        return *blk ? &had->dsc : NULL;
    }
    if (s) return image_builtin(v);
    if (lumiv_is_obj(v)) *blk = image_inline(lumiv_get(v, LUMIK_DATA), had);
    return *blk ? &(*blk)->dsc : NULL;
}

/* `pic` on `o` in place of what it showed; the old block is freed only once LVGL lets go of it. */
static void image_attach(lv_obj_t *o, const lv_image_dsc_t *pic, image_block_t *had, image_block_t *blk,
                         lumiv_t altv)
{
    const void *shown = lv_image_get_src(o);
    bool was_placeholder = lv_obj_get_child_count(o) > 0;
    if (pic || shown) lv_image_set_src(o, pic);
    if (blk != had) {
        if (had) lv_obj_remove_event_cb(o, image_block_free);
        if (blk) lv_obj_add_event_cb(o, image_block_free, LV_EVENT_DELETE, blk);
    }
    if (pic && was_placeholder) {
        lv_obj_clean(o);
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
    } else if (!pic && !was_placeholder) {
        image_placeholder(o, altv);
    }
    if (had && had != blk) image_block_release(had);
}

/* NULL when it drew the placeholder. */
static const lv_image_dsc_t *image_show(lv_obj_t *o, lumiv_t v, lumiv_t altv)
{
    image_block_t *had = event_user_data(o, image_block_free), *blk;
    unsigned len = 0;
    const char *s = lumiv_is_str(v) ? lumiv_span(v, &len) : NULL;
    image_slot_set(o, s, len);
    const lv_image_dsc_t *pic = image_resolve(v, had, &blk);
    if (pic && pic == lv_image_get_src(o)) return pic;
    image_attach(o, pic, had, blk, altv);
    return pic;
}

/* ---------------------------------------------------- delivery (PLG-95) --- */

bool lumilang_image_want(size_t i, lumilang_image_want_t *out)
{
    image_slot_t *slot = s_slots;
    while (slot && i--) slot = slot->next;
    if (!slot) return false;
    int32_t w = lv_obj_get_width(slot->obj), h = lv_obj_get_height(slot->obj);
    *out = (lumilang_image_want_t) { .slot = slot->id, .src = slot->src, .w = (uint16_t) w, .h = (uint16_t) h,
                                 .full = w >= lv_display_get_horizontal_resolution(NULL)
                                         && h >= lv_display_get_vertical_resolution(NULL) };
    return true;
}

void *lumilang_image_begin(size_t bytes)
{
    image_block_t *blk = bytes > IMAGE_HEADER ? block_new(bytes) : NULL;
    return blk ? blk->px : NULL;
}

static image_block_t *block_of(void *image)
{
    return image ? (image_block_t *) ((uint8_t *) image - offsetof(image_block_t, px)) : NULL;
}

static image_slot_t *slot_of(uint32_t slot)
{
    image_slot_t *s = s_slots;
    while (s && s->id != slot) s = s->next;
    return s;
}

static image_block_t *shown_of(const image_slot_t *s)
{
    return s ? event_user_data(s->obj, image_block_free) : NULL;
}

void *lumilang_image_lend(uint32_t slot, size_t *bytes)
{
    image_slot_t *s = slot_of(slot);
    image_block_t *blk = shown_of(s);
    if (!blk || !blk->frame) return NULL;
    atomic_fetch_or(&blk->lent, IMAGE_LENT);
    *bytes = IMAGE_HEADER + blk->dsc.data_size;
    return blk->px;
}

void lumilang_image_abandon(void *image)
{
    image_block_t *blk = block_of(image);
    if (blk && !(atomic_load(&blk->lent) & IMAGE_LENT)) free(blk);
    else if (blk) image_block_return(blk);
}

/* A lent frame written in place: redrawn once whole, or dropped to the placeholder if it lies. */
static bool image_put_in_place(image_slot_t *s, image_block_t *blk, size_t bytes)
{
    if (!image_block_return(blk)) return false;
    lv_image_header_t h = header_of(blk->px);
    bool same = !memcmp(&h, &blk->dsc.header, sizeof h) && bytes == IMAGE_HEADER + blk->dsc.data_size;
    lv_image_cache_drop(&blk->dsc);
    if (same) lv_obj_invalidate(s->obj);
    else image_attach(s->obj, NULL, blk, NULL, lumiv_none());
    return same;
}

bool lumilang_image_put(uint32_t slot, void *image, size_t bytes)
{
    image_slot_t *s = slot_of(slot);
    image_block_t *blk = block_of(image);
    if (blk && blk == shown_of(s)) return image_put_in_place(s, blk, bytes);
    if (blk && atomic_load(&blk->lent) & IMAGE_LENT) {   /* lent by a node that has since let it go */
        lumilang_image_abandon(image);
        return false;
    }
    lv_image_header_t h = blk && bytes > IMAGE_HEADER ? header_of(blk->px) : (lv_image_header_t) { 0 };
    size_t px = blk && bytes > IMAGE_HEADER ? image_bytes(&h) : 0;
    if (!s || !px || px != bytes - IMAGE_HEADER) {
        LUMILOG(W, 97, "frame of %u bytes for slot %u refused: %s", (unsigned) bytes, (unsigned) slot,
             s ? "its header disagrees" : "no such slot");
        lumilang_image_abandon(image);
        return false;
    }
    blk->dsc = (lv_image_dsc_t) { .header = h, .data_size = (uint32_t) px, .data = blk->px + IMAGE_HEADER };
    blk->key = 0;
    blk->frame = true;
    image_attach(s->obj, &blk->dsc, shown_of(s), blk, lumiv_none());
    return true;
}

/* What `src` names now: a binding's value, or itself. */
static lumiv_t image_src(const ctx_t *c, lumiv_t src)
{
    return lumiv_ok(lumiv_get(src, LUMIK__)) ? bound(c, src) : src;
}

/* Before the source: LVGL lays the screen out when both are set. */
static void image_fit(ctx_t *c, lv_obj_t *img, lumiv_t node)
{
    lumiv_t fit = P(c, node, LUMIK_FIT), corner = P(c, node, LUMIK_RADIUS);
    int voc = lumiv_ok(fit) ? lumiv_vocab(fit) : LUMIVV_CONTAIN;
    lv_image_set_inner_align(img, voc == LUMIVV_COVER ? LV_IMAGE_ALIGN_COVER
                                : voc == LUMIVV_FILL ? LV_IMAGE_ALIGN_STRETCH
                                : voc == LUMIVV_NONE ? LV_IMAGE_ALIGN_CENTER
                                : LV_IMAGE_ALIGN_CONTAIN);
    int32_t r = lumiv_ok(corner) ? length_of(c, corner, LUMIK_RADIUS, "image", 0) : 0;
    if (r) lv_obj_set_style_radius(img, r, LV_PART_MAIN);
}

/* A `tint`'s colour now: a condition's branch, else the literal or the bound value. */
static lumiv_t tint_value(ctx_t *c, lumiv_t tint)
{
    if (lumiv_is_pick(tint)) return lumiv_get(tint, truthy(c, tint) ? LUMIK_THEN : LUMIK_ELSE);
    return bound(c, tint);
}

/* 1 if the colour changed; an absent value keeps the last one. @req UI-60 */
static int tint_set(ctx_t *c, lv_obj_t *o, lumiv_t tint)
{
    lumiv_t v = tint_value(c, tint);
    if (!lumiv_ok(v)) return 0;
    lv_style_value_t was;
    lv_color_t now = token_of(v);
    if (lv_obj_get_local_style_prop(o, LV_STYLE_IMAGE_RECOLOR, &was, LV_PART_MAIN) == LV_STYLE_RES_FOUND &&
        lv_color_eq(was.color, now))
        return 0;
    lv_obj_set_style_image_recolor(o, now, LV_PART_MAIN);
    look_patched(o, LP_TINT, (lv_style_value_t) { .color = now });   /* @req UI-66: a look over the tint stays on it */
    return 1;
}

/* After the classes, so the node's own `tint` beats theirs; a state read is patched.
 * @req UI-60 @lumilang-cap tint_state */
static bool image_tint(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t tint = P(c, node, LUMIK_TINT);
    if (!lumiv_ok(tint)) return false;
    if (state_binding(tint) || expr_reads(c, tint)) lumip_add(c, o, tint, LUMIP_TINT, false);
    tint_set(c, o, tint);
    return true;
}

/* A picture's side in document px: a 2x built-in (LUMILANG_DENSITY) covers half its pixels. */
#if LUMILANG_DENSITY
#define PIC_SIDE(pic, f) ((int32_t) (pic)->header.f / ((pic)->header.flags & LV_IMAGE_FLAGS_USER1 ? 2 : 1))
#else
#define PIC_SIDE(pic, f) (int32_t) (pic)->header.f
#endif

static void image_build(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t wv, lumiv_t hv, int32_t *w, int32_t *h)
{
    lumiv_t altv = P(c, node, LUMIK_ALT), src = P(c, node, LUMIK_SRC);
    /* After the classes (apply_size()): `fg` where neither they nor the node set a tint. Opacity stays 0: A8 only. */
    lv_style_value_t had;
    if (!image_tint(c, o, node) &&
        lv_obj_get_local_style_prop(o, LV_STYLE_IMAGE_RECOLOR, &had, LV_PART_MAIN) != LV_STYLE_RES_FOUND)
        lv_obj_set_style_image_recolor(o, lumilang_token("fg"), LV_PART_MAIN);
    image_fit(c, o, node);
    bool picked = lumiv_is_pick(src);
    if (picked) src = trig_pick(c, o, node, src, true);   /* @req UI-66 */
    const lv_image_dsc_t *pic = image_show(o, image_src(c, src), altv);
    if (!pic) c->rep->image_placeholders++;
    /* Fixed now, so an arrival moves no sibling. */
    size_default(wv, hv, LUMILANG_PX(pic ? PIC_SIDE(pic, w) : IMAGE_SIDE),
                 LUMILANG_PX(pic ? PIC_SIDE(pic, h) : IMAGE_SIDE), w, h);
    lumip_entry_t *e = !picked && state_binding(src) ? lumip_add(c, o, src, LUMIP_IMAGE, false) : NULL;
    if (e) e->anim_target = altv.h;
}

/* 1 if the picture changed. */
static int image_patch(lv_obj_t *img, lumiv_t now, lumiv_t alt)
{
    const void *was = lv_image_get_src(img);
    return image_show(img, now, alt) != was;
}
