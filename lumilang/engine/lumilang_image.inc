#pragma once
/* The `image` node, or a placeholder naming `alt`. A part of lumilang.c. @req UI-60 @lumilang-cap image */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif
#include <stdatomic.h>

#define IMAGE_SIDE 48          /* a side the node leaves unstated, with no picture */
#define IMAGE_ALT_MAX 128      /* the schema's 120 characters of `alt`, truncated whole */

/* `key` is the base64's: the same data patched in again decodes nothing.
 * A `frame` came through a slot (PLG-95) and `px` starts with its header. */
typedef struct {
    lv_image_dsc_t dsc;
#if LUMILANG_RECORDS
    uint16_t span;       /* records: 1 + its base64's pool offset in the tree's document (image_inline_held); 0 none */
#endif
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
#if LUMILANG_RECORDS
    uint16_t record;   /* the image record of the tree whose root is `obj` */
#endif
    char src[];
} image_slot_t;
static image_slot_t *s_slots;
static uint32_t s_slot_ids;

/* No node draws it any more: freed now, or by the fetch writing into it when that ends. UI task. */
/* @cost O(masks) per release; as image_dropped */
static void image_block_release(image_block_t *blk)
{
    image_dropped(&blk->dsc);
    if (!(atomic_fetch_or(&blk->lent, IMAGE_ORPHAN) & IMAGE_LENT)) free(blk);
}

/* A fetch is done with a lent block; false when no node held it any more and it is freed. Any task. */
static bool image_block_return(image_block_t *blk)
{
    if (!(atomic_fetch_and(&blk->lent, (unsigned char) ~IMAGE_LENT) & IMAGE_ORPHAN)) return true;
    free(blk);
    return false;
}

static int b64_val(unsigned char ch)
{
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    return ch == '+' ? 62 : ch == '/' ? 63 : -1;
}

/* Padded base64 into exactly `cap` bytes; false for any other length or a stray character. */
/* @cost O(len) per image; len = the base64 text, <= the document's bytes (16 for the header check) */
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

/* A block for `bytes` of image, or NULL when that would cut into a reserve:
 * PSRAM's where the board has it, else internal RAM's. @req PLG-95 */
static image_block_t *block_new(size_t bytes)
{
    if (bytes > SIZE_MAX / 2) return NULL;
    image_block_t *blk = luminode_mem(NULL, sizeof(image_block_t) + bytes, true);
    if (blk) atomic_init(&blk->lent, 0);
    return blk;
}

/* `data` as base64 of an LVGL binary image, its header decoded into `hd`: its text, or NULL (logged). */
/* @cost O(1) per image; bounded: b64_exact reads only the 16-character header */
static const char *image_b64(lumiv_t data, unsigned *len, uint8_t *hd)
{
    const char *b64 = lumiv_is_str(data) ? lumiv_span(data, len) : NULL;
    if (!b64 || *len <= 16 || !b64_exact(b64, 16, hd, IMAGE_HEADER)) {
        LUMILOG(W, 92, "image data is not an LVGL binary image in base64; placeholder");
        return NULL;
    }
    return b64;
}

/* Base64 `b64` (header `hd` read) decoded into a new block keyed `key`, checked against its header before anything is
 * allocated; NULL (logged) holds nothing. */
/* @cost O(len) per image; as b64_exact */
static image_block_t *image_decode(const char *b64, unsigned len, const uint8_t *hd, uint64_t key)
{
    lv_image_header_t h = header_of(hd);
    size_t px = image_bytes(&h);
    image_block_t *blk = px ? block_new(px) : NULL;
    if (!blk) {
        LUMILOG(W, 93, "image %ux%u format %u: refused (%u bytes, %u free); placeholder",
             (unsigned) h.w, (unsigned) h.h, (unsigned) h.cf, (unsigned) px, (unsigned) luminode_mem_free());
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

#if LUMILANG_RECORDS
/* 1 + the pool offset of a base64 string of document `own` (the pool holds each string once: the same offset is the
 * same text), 0 for one of another document. */
static uint16_t image_span(lumiv_t data, const luminode_doc_t *own)
{
    const luminode_t *string = data.d == own ? luminode_at(data.d, data.h) : NULL;
    return string && (luminode_mt(string) & LUMINODE_TYPE_MASK) != LUMINODE_STRING_WORD ? (uint16_t) (string->pl + 1u) : 0;
}

/* As image_inline(), over the blocks a records tree holds: one whose base64 is the same pool string of the tree's
 * document `own`, else (a state's, a library's) one with the same fingerprint, is the picture, so a tree decodes a
 * picture once however many of its images show it. NULL holds nothing. */
/* @cost O(len + held) per image; as image_inline, no fingerprint for a pool string held; held = the tree's inline pictures */
static image_block_t *image_inline_held(lumiv_t data, const luminode_doc_t *own, image_block_t *const *held, unsigned n)
{
    uint8_t hd[IMAGE_HEADER];
    unsigned len = 0;
    const char *b64 = image_b64(data, &len, hd);
    if (!b64) return NULL;
    uint16_t span = image_span(data, own);
    for (unsigned at = 0; span && at < n; at++)
        if (held[at]->span == span) return held[at];
    uint64_t key = fingerprint(b64, len);
    for (unsigned at = 0; at < n; at++)
        if (held[at]->key == key) return held[at];
    image_block_t *blk = image_decode(b64, len, hd, key);
    if (blk) blk->span = span;
    return blk;
}
#endif

/* @cost O(slots) per image node; slots = the link images shown, <= the document's nodes */
static void image_slot_drop(image_slot_t *slot)
{
    image_slot_t **at = &s_slots;
    while (*at && *at != slot) at = &(*at)->next;
    if (*at) *at = slot->next;
    free(slot);
}

/* The static icon a patch's `src` names, where a swap may land it: NULL cuts. */
static const lv_image_dsc_t *trig_swap_pic(const char *str, unsigned len)
{
    bool fades = str && !image_is_link(str, len) && !s_local_pass && trig_state_motion().ms > 1;
    return fades ? image_icon_static(str, len) : NULL;
}

/* An icon by name; `sha256:` is not delivered (PLG-95) and draws its placeholder quietly. */
static const lv_image_dsc_t *image_icon(const char *want, unsigned len, lumilang_icon_t *held)
{
    const lv_image_dsc_t *pic = icon_get(want, len, held);
    if (pic) return pic;
    if (len < 7 || memcmp(want, "sha256:", 7))
        LUMILOG(W, 95, "image '%.*s' is not in the icon store; placeholder", (int) len, want);
    return NULL;
}

/* ---------------------------------------------------- delivery (PLG-95) --- */

#if !LUMILANG_RECORDS   /* records: lumilang_tree_values_bound.inc */
/* @cost O(slots) per call; as image_slot_drop, the host asks index by index */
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
#endif

void *lumilang_image_begin(size_t bytes)
{
    image_block_t *blk = bytes > IMAGE_HEADER ? block_new(bytes) : NULL;
    return blk ? blk->px : NULL;
}

static image_block_t *block_of(void *image)
{
    return image ? (image_block_t *) ((uint8_t *) image - offsetof(image_block_t, px)) : NULL;
}

/* @cost O(slots) per call; as image_slot_drop */
static image_slot_t *slot_of(uint32_t slot)
{
    image_slot_t *s = s_slots;
    while (s && s->id != slot) s = s->next;
    return s;
}

#if !LUMILANG_RECORDS   /* the object path's shown_of, unused without an object build */
static image_block_t *shown_of(const image_slot_t *s)
{
    return s ? event_user_data(s->obj, image_block_free) : NULL;
}
#endif

/* `blk`, a shown frame, lent to a fetch that writes the next one in place; NULL when it is no frame. */
static void *image_frame_lend(image_block_t *blk, size_t *bytes)
{
    if (!blk || !blk->frame) return NULL;
    atomic_fetch_or(&blk->lent, IMAGE_LENT);
    *bytes = IMAGE_HEADER + blk->dsc.data_size;
    return blk->px;
}

#if !LUMILANG_RECORDS   /* records: lumilang_tree_values_bound.inc */
/* @cost O(slots) per frame; as slot_of */
void *lumilang_image_lend(uint32_t slot, size_t *bytes)
{
    return image_frame_lend(shown_of(slot_of(slot)), bytes);
}
#endif

void lumilang_image_abandon(void *image)
{
    image_block_t *blk = block_of(image);
    if (blk && !(atomic_load(&blk->lent) & IMAGE_LENT)) free(blk);
    else if (blk) image_block_return(blk);
}

/* A lent frame written in place and given back: false when no node held it any more (freed); `*same` whether it is
 * still the picture it was, redrawn once whole, else its holder drops to the placeholder. */
/* @cost O(masks) per fetched frame; as image_dropped */
static bool image_frame_back(image_block_t *blk, size_t bytes, bool *same)
{
    if (!image_block_return(blk)) return false;
    lv_image_header_t h = header_of(blk->px);
    *same = !memcmp(&h, &blk->dsc.header, sizeof h) && bytes == IMAGE_HEADER + blk->dsc.data_size;
    image_dropped(&blk->dsc);
    return true;
}

/* A fetched frame for slot `entry` taken as a picture once its header agrees with its size; refused, logged and given
 * back otherwise, and when a node lent it and has since let it go. */
static bool image_frame_take(const image_slot_t *entry, uint32_t slot, image_block_t *blk, void *image, size_t bytes)
{
    if (blk && atomic_load(&blk->lent) & IMAGE_LENT) {   /* lent by a node that has since let it go */
        lumilang_image_abandon(image);
        return false;
    }
    lv_image_header_t h = blk && bytes > IMAGE_HEADER ? header_of(blk->px) : (lv_image_header_t) { 0 };
    size_t px = blk && bytes > IMAGE_HEADER ? image_bytes(&h) : 0;
    if (!entry || !px || px != bytes - IMAGE_HEADER) {
        LUMILOG(W, 97, "frame of %u bytes for slot %u refused: %s", (unsigned) bytes, (unsigned) slot,
             entry ? "its header disagrees" : "no such slot");
        lumilang_image_abandon(image);
        return false;
    }
    blk->dsc = (lv_image_dsc_t) { .header = h, .data_size = (uint32_t) px, .data = blk->px + IMAGE_HEADER };
    blk->key = 0;
    blk->frame = true;
    return true;
}

#if !LUMILANG_RECORDS   /* records: lumilang_tree_values_bound.inc */
/* A lent frame written in place: redrawn once whole, or dropped to the placeholder if it lies. */
/* @cost O(masks) per fetched frame; as image_dropped */
static bool image_put_in_place(image_slot_t *s, image_block_t *blk, size_t bytes)
{
    bool same;
    if (!image_frame_back(blk, bytes, &same)) return false;
    if (same) lv_obj_invalidate(s->obj);
    else image_attach(s->obj, NULL, blk, NULL, lumiv_none());
    return same;
}

/* @cost O(slots) per frame; as slot_of; bounded: the areas loop loopscan adds is the records' lumilang_image_put's (tree_invalidate) */
bool lumilang_image_put(uint32_t slot, void *image, size_t bytes)
{
    image_slot_t *s = slot_of(slot);
    image_block_t *blk = block_of(image);
    if (blk && blk == shown_of(s)) return image_put_in_place(s, blk, bytes);
    if (!image_frame_take(s, slot, blk, image, bytes)) return false;
    image_attach(s->obj, &blk->dsc, shown_of(s), blk, lumiv_none());
    return true;
}
#endif

/* What `src` names now: a binding's value, or itself; `*s` its text (a value string's in `line`), NULL for none. */
/* @cost O(keys + prog) per call; as bound and value_name */
static lumiv_t image_src(const ctx_t *c, lumiv_t src, char *line, size_t cap, const char **s, unsigned *len)
{
    lumiv_t v = lumiv_ok(lumiv_get(src, LUMIK__)) ? bound(c, src) : src;
    *len = 0;
    *s = value_is(src) ? value_name(c, src, line, cap) : lumiv_is_str(v) ? lumiv_span(v, len) : NULL;   /* @req FMT-29 */
    if (*s && !*len) *len = (unsigned) strlen(*s);
    return value_is(src) ? lumiv_none() : v;
}

/* A `fit` that is absent or no known word is contain. */
static lv_image_align_t image_fit_of(lumiv_t fit)
{
    int word = lumiv_ok(fit) ? lumiv_vocab(fit) : LUMIVV_CONTAIN;
    return word == LUMIVV_COVER ? LV_IMAGE_ALIGN_COVER
           : word == LUMIVV_FILL ? LV_IMAGE_ALIGN_STRETCH
           : word == LUMIVV_NONE ? LV_IMAGE_ALIGN_CENTER
           : LV_IMAGE_ALIGN_CONTAIN;
}

/* `otherwise` also for a stated radius of 0, which leaves the class's. */
/* @cost O(program) per call; as length_of */
static int32_t image_radius(ctx_t *context, lumiv_t node, int32_t otherwise)
{
    lumiv_t corner = P(context, node, LUMIK_RADIUS);
    int32_t radius = lumiv_ok(corner) ? length_of(context, corner, LUMIK_RADIUS, "image", 0) : 0;
    return radius ? radius : otherwise;
}

/* False for an absent value, and `*now` is then not written. */
/* @cost O(texts + instr) per call; as value_name and bound */
static bool tint_read(const ctx_t *context, lumiv_t tint, lv_color_t *now)
{
    char line[48];
    const char *name = value_is(tint) ? value_name(context, tint, line, sizeof line) : NULL;   /* a value names it @req FMT-29 */
    lumiv_t value = bound(context, tint);
    if (!name && (value_is(tint) || !lumiv_ok(value))) return false;
    *now = name ? lumilang_token(name) : token_of(value);
    return true;
}

/* A picture's side in document px: a 2x icon (LUMILANG_DENSITY) covers half its pixels. */
#if LUMILANG_DENSITY
#define PIC_SIDE(pic, f) ((int32_t) (pic)->header.f / ((pic)->header.flags & LV_IMAGE_FLAGS_USER1 ? 2 : 1))
#else
#define PIC_SIDE(pic, f) (int32_t) (pic)->header.f
#endif

