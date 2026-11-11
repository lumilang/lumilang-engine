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

/* @cost O(masks) per delete; as image_block_release */
static void image_block_free(lv_event_t *e)
{
    image_block_release(lv_event_get_user_data(e));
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
#if LUMILANG_RECORDS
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

static const char B64_ALPHABET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* `len` bytes as padded base64 at `out`, NUL-terminated: the characters written, 0 when `cap` is short. */
/* @cost O(len) per call; len = a picture's bytes */
static size_t b64_write(const uint8_t *in, size_t len, char *out, size_t cap)
{
    size_t need = (len + 2) / 3 * 4;
    if (cap <= need) return 0;
    for (size_t i = 0, at = 0; i < len; i += 3, at += 4) {
        uint32_t group = (uint32_t) in[i] << 16 | (i + 1 < len ? (uint32_t) in[i + 1] << 8 : 0u) | (i + 2 < len ? in[i + 2] : 0u);
        out[at] = B64_ALPHABET[group >> 18 & 63];
        out[at + 1] = B64_ALPHABET[group >> 12 & 63];
        out[at + 2] = i + 1 < len ? B64_ALPHABET[group >> 6 & 63] : '=';
        out[at + 3] = i + 2 < len ? B64_ALPHABET[group & 63] : '=';
    }
    out[need] = '\0';
    return need;
}

/* An inline `src` for a host's own document: an indexed picture (`bits` 1, 2, 4 or 8 a pixel) of `w` x `h`; `data` is
 * its palette (4 << bits bytes, B G R A each) then its rows at the smallest stride, as image_inline() reads it back.
 * The characters written at `out`, 0 when `cap` is short or `bytes` is not that shape. */
/* @cost O(bytes) per call; as b64_write */
size_t lumilang_inline_indexed(unsigned bits, int32_t w, int32_t h, const uint8_t *data, size_t bytes, char *out, size_t cap)
{
    unsigned cf = bits == 1 ? LV_COLOR_FORMAT_I1 : bits == 2 ? LV_COLOR_FORMAT_I2 : bits == 4 ? LV_COLOR_FORMAT_I4 : LV_COLOR_FORMAT_I8;
    if ((bits != 1 && bits != 2 && bits != 4 && bits != 8) || w <= 0 || h <= 0 || w > 0xFFFF || h > 0xFFFF) return 0;
    uint32_t stride = ((uint32_t) w * bits + 7) / 8;
    if (bytes != (4u << bits) + (size_t) stride * (size_t) h) return 0;
    uint8_t head[IMAGE_HEADER] = { LV_IMAGE_HEADER_MAGIC, (uint8_t) cf, 0, 0, (uint8_t) w, (uint8_t) (w >> 8),
                                   (uint8_t) h, (uint8_t) (h >> 8), (uint8_t) stride, (uint8_t) (stride >> 8), 0, 0 };   /* header_of()'s bytes */
    size_t at = b64_write(head, sizeof head, out, cap);   /* 12 bytes: the 16 characters image_inline() checks first */
    size_t rest = at ? b64_write(data, bytes, out + at, cap - at) : 0;
    return rest ? at + rest : 0;
}
#else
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
#endif

/* A block for `bytes` of image, or NULL when that would cut into a reserve:
 * PSRAM's where the board has it, else internal RAM's. @req PLG-95 */
static image_block_t *block_new(size_t bytes)
{
    if (bytes > SIZE_MAX / 2) return NULL;
    image_block_t *blk = luminode_mem(NULL, sizeof(image_block_t) + bytes, true);
    if (blk) atomic_init(&blk->lent, 0);
    return blk;
}

/* Checked against its header before anything is allocated; NULL holds nothing. */
/* @cost O(len) per image; as b64_exact and fingerprint */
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

/* @cost O(slots) per image node; slots = the link images shown, <= the document's nodes */
static void image_slot_drop(image_slot_t *slot)
{
    image_slot_t **at = &s_slots;
    while (*at && *at != slot) at = &(*at)->next;
    if (*at) *at = slot->next;
    free(slot);
}

/* @cost O(slots) per deleted image node; as image_slot_drop */
static void image_slot_free(lv_event_t *e)
{
    image_slot_drop(lv_event_get_user_data(e));
}

/* `o`'s slot now names `src`, or has none when `src` is not a link. */
/* @cost O(slots) per image build; as image_slot_drop */
static void image_slot_set(lv_obj_t *o, const char *src, unsigned len)
{
    image_slot_t *had = event_user_data(o, image_slot_free);
    bool link = src && image_is_link(src, len);
    if (had && link && strlen(had->src) == len && !memcmp(had->src, src, len)) return;
    image_slot_t *slot = link ? lumilang_malloc(sizeof *slot + len + 1) : NULL;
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

/* The icon store's hold on what `o` shows, let go of with the widget. */
static void icon_hold_free(lv_event_t *e)
{
    icon_release((lumilang_icon_t) (uintptr_t) lv_event_get_user_data(e));
}

/* `o` holds `h` from now on, and lets go of what it held before. */
static void icon_hold(lv_obj_t *o, lumilang_icon_t h)
{
    lumilang_icon_t was = (lumilang_icon_t) (uintptr_t) event_user_data(o, icon_hold_free);
    if (was == h) return;
    if (was) {
        lv_obj_remove_event_cb(o, icon_hold_free);
        icon_release(was);
    }
    if (h) lv_obj_add_event_cb(o, icon_hold_free, LV_EVENT_DELETE, (void *) (uintptr_t) h);
}

/* Whether `o` shows such an icon: a picture, and neither a block nor a hold behind it. */
static bool image_shows_static(lv_obj_t *o)
{
    return picture_source(o) && !event_user_data(o, image_block_free) && !event_user_data(o, icon_hold_free);
}

/* The static icon a patch's `src` names, where a swap may land it: NULL cuts. */
static const lv_image_dsc_t *trig_swap_pic(const char *str, unsigned len)
{
    bool fades = str && !image_is_link(str, len) && !s_local_pass && trig_state_motion().ms > 1;
    return fades ? image_icon_static(str, len) : NULL;
}

/* An image's bound `src` on a patch: a fade-through from the static icon on glass to another, retargeted by every later patch - to a new one it lands instead, to anything else it stops and the caller cuts. False: cut. */
/* @cost O(slots + memories) per patch; as trig_swap_of and trig_mem */
static bool trig_swap_image(lv_obj_t *o, const char *str, unsigned len)
{
    trig_slot_t *s = trig_swap_of(o);
    trig_mem_t *m = s ? slot_mem(s) : NULL;
    bool running = m && m->phase == TM_PLAY;
    const lv_image_dsc_t *pic = trig_swap_pic(str, len);
    if (!pic) {
        if (running) trig_settle(s, m);
        return false;
    }
    if (running) {
        s->swap_pic = pic;
        if (s->swapped) picture_set_source(o, pic);
        return true;
    }
    if (!image_shows_static(o) || picture_source(o) == pic) return false;
    if (!s) {
        m = trig_mem((uint32_t) (uintptr_t) o * 2654435761u | TRIG_PICK, true);
        s = trig_swap_slot(o, m);
        if (!s) return false;
    }
    s->swap_pic = pic;
    s->swapped = false;
    m->flags |= MEM_SEEN;
    trig_start(s, m, lv_tick_get());
    return true;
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

/* `alt` on the panel's surface, in the box the picture will take. */
static void image_placeholder(lv_obj_t *o, lumiv_t altv)
{
    char alt[IMAGE_ALT_MAX];
    lumiv_text(altv, alt, sizeof alt);
    LUMILOG(D, 96, "image '%s' has no picture yet; placeholder", alt);
    lv_obj_set_style_bg_color(o, token_by_id(LUMIVV_SURFACE_2), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_t *caption = batch_rearm(text_create(o));
    text_set(caption, alt);
    lv_obj_remove_flag(caption, LV_OBJ_FLAG_SCROLLABLE);
    text_mode_set(caption, LUMIVV_ELLIPSIS);
    const lv_font_t *font = font_role_v(LUMIVV_CAPTION);
    lv_obj_set_size(caption, lv_pct(100), lv_font_get_line_height(font));   /* one line, cut with dots */
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(caption, token_by_id(LUMIVV_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(caption, font, LV_PART_MAIN);
    lv_obj_center(caption);
    batch_finish(caption);
}

/* A picture for `v` (an icon's name, a link or `{"data"}`); `*blk` is set when
 * it is held: inline, or the last frame a link's slot was given; `*held` for a held icon. */
/* @cost O(len) per image; as image_inline */
static const lv_image_dsc_t *image_resolve(lumiv_t v, const char *s, unsigned len, image_block_t *had, image_block_t **blk,
                                           lumilang_icon_t *held)
{
    *blk = NULL;
    *held = 0;
    if (s && image_is_link(s, len)) {
        *blk = had && had->frame ? had : NULL;   /* a rotated link keeps its frame */
        return *blk ? &had->dsc : NULL;
    }
    if (s) return image_icon(s, len, held);
    if (lumiv_is_obj(v)) *blk = image_inline(lumiv_get(v, LUMIK_DATA), had);
    else if (lumiv_ok(v)) kind_refused();
    return *blk ? &(*blk)->dsc : NULL;
}

/* `pic` on `o` in place of what it showed; the old block is freed only once LVGL lets go of it. */
/* @cost O(masks) per picture shown; as image_block_release */
static void image_attach(lv_obj_t *o, const lv_image_dsc_t *pic, image_block_t *had, image_block_t *blk,
                         lumiv_t altv)
{
    const void *shown = picture_source(o);
    bool was_placeholder = lv_obj_get_child_count(o) > 0;
    if (pic || shown) picture_set_source(o, pic);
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
/* @cost O(slots + len) per image; as image_slot_set, image_resolve */
static const lv_image_dsc_t *image_show(lv_obj_t *o, lumiv_t v, const char *s, unsigned len, lumiv_t altv)
{
    image_block_t *had = event_user_data(o, image_block_free), *blk;
    image_slot_set(o, s, len);
    lumilang_icon_t held;
    const lv_image_dsc_t *pic = image_resolve(v, s, len, had, &blk, &held);
    if (pic && pic == picture_source(o)) {
        icon_release(held);   /* `o` holds it already */
        return pic;
    }
    image_attach(o, pic, had, blk, altv);
    icon_hold(o, held);
    return pic;
}

/* ---------------------------------------------------- delivery (PLG-95) --- */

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

static image_block_t *shown_of(const image_slot_t *s)
{
    return s ? event_user_data(s->obj, image_block_free) : NULL;
}

/* @cost O(slots) per frame; as slot_of */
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
/* @cost O(masks) per fetched frame; as image_dropped */
static bool image_put_in_place(image_slot_t *s, image_block_t *blk, size_t bytes)
{
    if (!image_block_return(blk)) return false;
    lv_image_header_t h = header_of(blk->px);
    bool same = !memcmp(&h, &blk->dsc.header, sizeof h) && bytes == IMAGE_HEADER + blk->dsc.data_size;
    image_dropped(&blk->dsc);
    if (same) lv_obj_invalidate(s->obj);
    else image_attach(s->obj, NULL, blk, NULL, lumiv_none());
    return same;
}

/* @cost O(slots) per frame; as slot_of */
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
static int32_t image_radius(ctx_t *context, lumiv_t node, int32_t otherwise)
{
    lumiv_t corner = P(context, node, LUMIK_RADIUS);
    int32_t radius = lumiv_ok(corner) ? length_of(context, corner, LUMIK_RADIUS, "image", 0) : 0;
    return radius ? radius : otherwise;
}

/* Before the source: LVGL lays the screen out when both are set. */
static void image_fit(ctx_t *c, lv_obj_t *img, lumiv_t node)
{
    picture_set_align(img, image_fit_of(P(c, node, LUMIK_FIT)));
    int32_t radius = image_radius(c, node, 0);
    if (radius) lv_obj_set_style_radius(img, radius, LV_PART_MAIN);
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

/* 1 if the colour changed; an absent value keeps the last one. @req UI-60 */
/* @cost O(texts + instr) per call; as tint_read */
static int tint_set(ctx_t *c, lv_obj_t *o, lumiv_t tint)
{
    lv_style_value_t was;
    lv_color_t now;
    if (!tint_read(c, tint, &now)) return 0;
    if (lv_obj_get_local_style_prop(o, LV_STYLE_IMAGE_RECOLOR, &was, LV_PART_MAIN) == LV_STYLE_RES_FOUND &&
        lv_color_eq(was.color, now))
        return 0;
    lv_obj_set_style_image_recolor(o, now, LV_PART_MAIN);
    look_patched(o, LP_TINT, (lv_style_value_t) { .color = now });   /* @req UI-66: a look over the tint stays on it */
    return 1;
}

/* After the classes, so the node's own `tint` beats theirs; a state read is patched.
 * @req UI-60 @lumilang-cap tint_state */
/* @cost O(texts + instr) per node; as expr_reads, tint_set and lumip_add */
static bool image_tint(ctx_t *c, lv_obj_t *o, lumiv_t node)
{
    lumiv_t tint = P(c, node, LUMIK_TINT);
    if (!lumiv_ok(tint)) return false;
    if (state_binding(tint) || expr_reads(c, tint)) lumip_add(c, o, tint, LUMIP_TINT, false);
    tint_set(c, o, tint);
    return true;
}

/* A picture's side in document px: a 2x icon (LUMILANG_DENSITY) covers half its pixels. */
#if LUMILANG_DENSITY
#define PIC_SIDE(pic, f) ((int32_t) (pic)->header.f / ((pic)->header.flags & LV_IMAGE_FLAGS_USER1 ? 2 : 1))
#else
#define PIC_SIDE(pic, f) (int32_t) (pic)->header.f
#endif

/* A repeat's bound image: its `alt` handle, its entry's anim_target being its instance. @req UI-60 */
static void alt_carrier(lv_event_t *e) { (void) e; }

/* Whether LVGL may draw this image at a scale, so its draws are worth a scaled copy's two event handlers (LVGL pool):
 * not with the cache policy off or `fit: none`, nor in a box of fixed pixels its picture's own size
 * (one still coming arrives converted to its box). A box that grows or is clamped later is missed: LVGL scales it.
 * @req UI-94 */
static bool image_may_scale(ctx_t *context, lumiv_t node, lumiv_t width_value, lumiv_t height_value,
                            const lv_image_dsc_t *picture, int32_t width, int32_t height)
{
    lumiv_t fit = P(context, node, LUMIK_FIT);
    if (!cache_enabled() || (lumiv_ok(fit) && lumiv_vocab(fit) == LUMIVV_NONE)) return false;
    if (width == LV_SIZE_CONTENT && height == LV_SIZE_CONTENT) return false;   /* its picture's own size */
    if (LV_COORD_IS_SPEC(width) || LV_COORD_IS_SPEC(height) || lumiv_is_obj(width_value) || lumiv_is_obj(height_value)) return true;
    return picture && (width != (int32_t) picture->header.w || height != (int32_t) picture->header.h);
}

/* @cost O(slots + len + texts + instr) per image build; as image_show, image_tint */
static void image_build(ctx_t *c, lv_obj_t *o, lumiv_t node, lumiv_t wv, lumiv_t hv, int32_t *w, int32_t *h)
{
    lumiv_t altv = P(c, node, LUMIK_ALT), src = P(c, node, LUMIK_SRC);
    /* After the classes (apply_size()): `fg` where neither they nor the node set a tint. Opacity stays 0: A8 only. */
    lv_style_value_t had;
    if (!image_tint(c, o, node) &&
        lv_obj_get_local_style_prop(o, LV_STYLE_IMAGE_RECOLOR, &had, LV_PART_MAIN) != LV_STYLE_RES_FOUND)
        lv_obj_set_style_image_recolor(o, token_by_id(LUMIVV_FG), LV_PART_MAIN);
    image_fit(c, o, node);
    char line[LUMILANG_TEXT_MAX];
    const char *s;
    unsigned len;
    lumiv_t v = image_src(c, src, line, sizeof line, &s, &len);
    const lv_image_dsc_t *pic = image_show(o, v, s, len, altv);
    if (!pic) c->rep->image_placeholders++;
    /* Fixed now, so an arrival moves no sibling. */
    size_default(wv, hv, LUMILANG_PX(pic ? PIC_SIDE(pic, w) : IMAGE_SIDE),
                 LUMILANG_PX(pic ? PIC_SIDE(pic, h) : IMAGE_SIDE), w, h);
    if (image_may_scale(c, node, wv, hv, pic, *w, *h)) scaled_watch(o);   /* @req UI-94 */
    lumip_entry_t *e = state_binding(src) || (value_is(src) && expr_reads(c, src)) ? lumip_add(c, o, src, LUMIP_IMAGE, false) : NULL;
    if (e && !repeat_bound(c, src)) e->anim_target = altv.h;
    else if (e) lv_obj_add_event_cb(o, alt_carrier, LV_EVENT_DELETE, (void *) (uintptr_t) altv.h);   /* anim_target: its instance */
}

/* 1 if the picture changed. */
/* @cost O(slots + len) per patch; as image_show */
static int image_patch(lv_obj_t *img, lumiv_t now, const char *s, unsigned len, lumiv_t alt)
{
    const void *was = picture_source(img);
    return image_show(img, now, s, len, alt) != was;
}
