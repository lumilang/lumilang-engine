/* The record path, the keys a state change reads again: one row per key (TREE_BOUND) with the
 * reader the build and the patch share, on each record a mask of the rows the state moves, and the one patch that runs
 * those readers again and says what moved: the record's paint, the layout, or a value only a build can take. Another
 * key joins with one row. Included by lumilang_tree.inc after the looks. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ----------------------------------------------------------------------------------------------- the bound keys -- */

/* What a reader answers, added up: the record's paint moved; the layout runs again; the state may move the key, so a
 * patch reads it again; the records cannot draw it (a build is refused, a patch falls back to a build). */
enum { TB_PAINT = 1, TB_LAYOUT = 2, TB_READS = 4, TB_REFUSED = 8 };
#define TREE_BOUND_HELD 0x8000u   /* on tree_node_t.bound: the icon store holds the picture shown, which never fades through */

typedef int (*tree_bound_read_t)(ctx_t *context, tree_node_t *record, lumiv_t node, bool build);
typedef struct { uint16_t kinds; tree_bound_read_t read; } tree_bound_row_t;

static bool s_bound_refused;   /* a patch met a value only a build can take: fast_patch() fails and its caller builds again */

/* ---------------------------------------------------------------------------------------------- width and height -- */

/* What a read size is held as on a record: px or a percent in hundredths. `carried` takes the hundredths of a percent that is
 * LumiLang's own (size_px() places it), 0 for px and for a bare 100 %. */
static int16_t tree_size_held(size_val_t size, int16_t *carried)
{
    bool percent = size.pct && size.pct100, whole = percent && !size.px && size.pct100 == 10000;
    *carried = percent && !whole ? to_i16(size.pct100) : 0;
    return percent ? (int16_t) (TS_PCT - tree_clamp(0, size.pct100, 32700)) : (int16_t) tree_clamp(0, size.px, INT16_MAX);
}

/* A read size put on its record's `axis` (0 its width, 1 its height), a carried percent and its px part in the layout
 * block. 1: it moved, 0: it is as it was, -1: no room for the block. */
static int tree_size_put(tree_node_t *record, int axis, int16_t held, int16_t carried, int16_t pixels)
{
    int16_t *stored = axis ? &record->h_spec : &record->w_spec;
    tree_lay_t *lay = carried || record_get_layout(record) ? tree_lay_make(record) : NULL;
    if (carried && !lay) return -1;
    bool moved = *stored != held || (lay && (lay->pct100[axis] != carried || lay->px[axis] != pixels));
    *stored = held;
    if (lay) {
        lay->pct100[axis] = carried;
        lay->px[axis] = pixels;
    }
    return moved;
}

/* A bound `width` or `height`, read by size_value() as the objects read it at a build and at a patch: px, or a percent
 * that is LumiLang's own (its hundredths and its px part carried in the layout block) but for a bare 100 %. */
/* @cost O(texts + instr + reasons x len) per read; as size_value; a refusal counted as tree_refused */
static int tree_bound_size(ctx_t *context, tree_node_t *record, lumiv_t node, bool horizontal)
{
    lumiv_t stated = P(context, node, horizontal ? LUMIK_WIDTH : LUMIK_HEIGHT);
    if (!h_binding(stated)) return 0;
    int reads = state_binding(stated) || expr_reads(context, stated) ? TB_READS : 0;
    size_val_t size = size_value(context, stated, repeat_i_of(context), repeat_total_of(context));
    int16_t carried, held = tree_size_held(size, &carried);
    int moved = tree_size_put(record, horizontal ? 0 : 1, held, carried, carried ? to_i16(size.px) : 0);
    if (moved < 0) {
        tree_refused("memory");
        return TB_REFUSED;
    }
    return (moved ? TB_LAYOUT : 0) | reads;
}

/* @cost O(texts + instr + reasons x len) per read; as tree_bound_size */
static int tree_bound_width(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    (void) build;
    return tree_bound_size(context, record, node, true);
}

/* @cost O(texts + instr + reasons x len) per read; as tree_bound_size */
static int tree_bound_height(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    (void) build;
    return tree_bound_size(context, record, node, false);
}

/* ---------------------------------------------------------------------------------------------------- a picture -- */

/* Whether `picture` lies in laid-out image record `record` at its own size: where the build keeps the transform, or
 * the record's fit only places it, or the box is the picture's size. A patch that brings any other is refused as
 * part:image-transform when the document is built again (tree_parts_kept()); a frame, by lumilang_image_put(). @req UI-208 */
static bool tree_picture_fits(const tree_node_t *record, const lv_image_dsc_t *picture)
{
    return LUMILANG_IMAGE_TRANSFORM || tree_fit(record) == LV_IMAGE_ALIGN_CENTER
           || (record->w == (int32_t) picture->header.w && record->h == (int32_t) picture->header.h);
}

static bool tree_picture_unscaled(const tree_node_t *record, const lv_image_dsc_t *picture)
{
    if (tree_picture_fits(record, picture)) return true;
    s_part_left_out = "image-transform";
    return false;
}

/* A patched `src` naming a static icon fades through to it: out, the picture lands, back in; a fade in flight takes
 * the new picture as its target. False: no fade, the caller cuts. */
/* @cost O(swaps + len + nodes x areas x areas + bytes) per call; swaps <= TREE_LOOK_SWAPS, as trig_swap_pic and tlook_swap_frame */
static bool tree_picture_swap(ctx_t *context, tree_node_t *record, const char *name, unsigned bytes)
{
    tswap_t *swap = tlook_swap_of(record);
    if (swap && !tlook_swap_frame(swap, lv_tick_get())) swap = NULL;   /* a fade whose time is over has ended, whichever clock saw it last */
    const lv_image_dsc_t *target = trig_swap_pic(name, bytes);
    if (!target) {
        if (swap) {
            tlook_swap_end(swap);
            tree_invalidate(record, 0);
        }
        return false;
    }
    if ((!LUMILANG_IMAGE_PICTURES && target->header.cf != LV_COLOR_FORMAT_A8) || !tree_picture_unscaled(record, target))
        return false;   /* a part is left out: tree_picture_put() refuses it @req UI-208 */
    if (!swap) {
        if (!tree_picture_of(record) || (record->bound & TREE_BOUND_HELD) || record_get_picture(record) == target) return false;
        swap = tlook_swap_start(record);
        if (!swap) {
            LUMILOG(W, 220, "tree POC: more than %u fades at once; a picture is set without its fade", TREE_LOOK_SWAPS);
            context->rep->ignored_props++;
            return false;
        }
    }
    swap->pic = target;
    if (swap->swapped) tlook_swap_land(swap);
    tlook_run();
    return true;
}

/* An icon held by the entered tree until the tree goes, the list doubled as it fills. False: no memory for one more. */
static bool tree_icon_hold(lumilang_icon_t held)
{
    lumilang_icon_t *slot = tree_block_add(&s_tree.icons, &s_tree.n_icons, &s_tree.cap_icons, sizeof *slot);
    if (slot) *slot = held;
    return slot != NULL;
}

/* The block of the picture `record` shows, inline or a link's frame: its index in the entered tree's list, -1 for none. */
/* @cost O(blocks) per call; blocks <= the document's image nodes */
static int tree_block_of(const tree_node_t *record)
{
    const lv_image_dsc_t *picture = LUMILANG_IMAGE_PICTURES ? tree_picture_of(record) : NULL;   /* the part is left out: no record holds a block */
    for (int at = 0; picture && at < s_tree.n_blocks; at++)
        if (&s_tree.blocks[at]->dsc == picture) return at;
    return -1;
}

/* A record's block picture, inline or a frame, let go of: its entry taken out of the list, the block released when no
 * other image shows it. The record keeps no pointer to it, which a fade would draw freed. @req UI-60 */
/* @cost O(blocks) per call; as tree_block_of */
static void tree_block_drop(tree_node_t *record)
{
    int at = tree_block_of(record);
    if (at < 0) return;
    record_set_picture(record, NULL);
    image_block_t *block = s_tree.blocks[at];
    s_tree.blocks[at] = s_tree.blocks[--s_tree.n_blocks];
    if (!tree_block_in(block, 0, s_tree.n_blocks)) image_block_release(block);
}

/* An image record with no picture shows its `alt`: the box filled with `surface-2`, the text kept on the record for
 * the caption tree_draw_alt() draws. Refused: no room for it. */
/* @cost O(len + reasons x len) per call; len <= IMAGE_ALT_MAX; a refusal counted as tree_refused */
static int tree_placeholder_put(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    tree_block_drop(record);   /* a list entry no image shows is kept until the tree goes */
    if (!(record_get_press_kind(record) & TREE_IMAGE_CAPTION)) record_set_picture(record, NULL);
    if (s_tree_trial) return 0;   /* a trial makes no text: its picture's size is all it asks */
    char alt[IMAGE_ALT_MAX];
    lumiv_text(P(context, node, LUMIK_ALT), alt, sizeof alt);
    size_t length = strlen(alt);
    char *text = lumilang_malloc(length + 1);
    if (!text) {
        tree_refused("memory");
        return TB_REFUSED;
    }
    memcpy(text, alt, length + 1);
    tree_caption_free(record);
    record_set_text(record, text);
    record_set_press_kind(record, (uint8_t) (record_get_press_kind(record) | TREE_IMAGE_CAPTION));
    record->bound &= (uint16_t) ~TREE_BOUND_HELD;
    record_set_background(record, token_by_id(LUMIVV_SURFACE_2));
    record_set_background_opacity(record, LV_OPA_COVER);
    if (build) context->rep->image_placeholders++;
    return TB_PAINT;
}

/* A picture arrived where the placeholder stood: its caption and fill go. */
static void tree_placeholder_drop(tree_node_t *record)
{
    if (!(record_get_press_kind(record) & TREE_IMAGE_CAPTION)) return;
    tree_caption_free(record);
    record_set_background_opacity(record, LV_OPA_TRANSP);
}

/* ------------------------------------------------------------------------------------------ links (PLG-95) -- */

/* The slot of image record `at` of the entered tree, NULL none. */
/* @cost O(slots) per call; slots = the link pictures shown, <= the nodes */
static image_slot_t *tree_slot_of(uint16_t at)
{
    image_slot_t *slot = s_slots;
    while (slot && (slot->tree != s_tree_now || slot->record != at)) slot = slot->next;
    return slot;
}

/* Record `at`'s slot names link `src`: the same link keeps it, another takes its id, `src` NULL drops it. False: no
 * memory for it. */
/* @cost O(slots + length) per call; as tree_slot_of and image_slot_drop */
static bool tree_slot_set(uint16_t at, const char *src, unsigned length)
{
    image_slot_t *had = tree_slot_of(at);
    if (had && src && strlen(had->src) == length && !memcmp(had->src, src, length)) return true;
    uint32_t id = had ? had->id : 0;
    if (had) image_slot_drop(had);
    if (!src) return true;
    image_slot_t *slot = lumilang_malloc(sizeof *slot + length + 1);
    if (!slot) return false;
    *slot = (image_slot_t) { .next = s_slots, .tree = s_tree_now, .id = id ? id : ++s_slot_ids, .record = at };
    memcpy(slot->src, src, length);
    slot->src[length] = '\0';
    s_slots = slot;
    return true;
}

/* A link's picture (image_resolve()): the last frame its slot was given, else the placeholder until one comes; the host
 * fetches into the slot (lumilang_image_want()). Refused: no memory for the slot. */
/* @cost O(slots + len + blocks + reasons x len) per call; as tree_slot_set, tree_block_of and tree_placeholder_put; a refusal counted as tree_refused */
static int tree_picture_link(ctx_t *context, tree_node_t *record, lumiv_t node, const char *name, unsigned bytes, bool build)
{
    if (!tree_slot_set((uint16_t) (record - s_tree.n), name, bytes)) {
        tree_refused("memory");
        return TB_REFUSED;
    }
    int at = tree_block_of(record);
    if (at >= 0 && s_tree.blocks[at]->frame) return 0;   /* a rotated link keeps its frame */
    return tree_placeholder_put(context, record, node, build);
}

/* The icon `name` (no link: tree_picture_link()) as a record's picture, at once; a name with no icon shows the
 * placeholder (tree_placeholder_put). A build holds a store's icon until the tree goes. Refused: no room to hold one
 * more icon, and at a patch a picture the store holds, which only a build takes under the tree's hold. */
/* @cost O(len + reasons x len) per call; as image_icon and tree_placeholder_put; a refusal counted as tree_refused */
static int tree_picture_put(ctx_t *context, tree_node_t *record, lumiv_t node, const char *name, unsigned bytes, bool build)
{
    lumilang_icon_t held = 0;
    const lv_image_dsc_t *picture = name ? image_icon(name, bytes, &held) : NULL;
    if (!build && picture == tree_picture_of(record) && (picture || (record_get_press_kind(record) & TREE_IMAGE_CAPTION))) {
        if (held) icon_release(held);
        return 0;
    }
    if (!build && held) {
        icon_release(held);
        LUMILOG(I, 221, "tree POC: a picture the icon store holds arrived by a patch; the document is built again");
        return TB_REFUSED;
    }
    if (held && !tree_icon_hold(held)) {   /* no room to hold it: never drawn from a released icon */
        icon_release(held);
        LUMILOG(W, 195, "tree POC: more than %d held icons; '%.*s' not drawn", (int) s_tree.cap_icons, (int) bytes, name);
        tree_refused("memory");
        return TB_REFUSED;
    }
    if (!picture) return tree_placeholder_put(context, record, node, build);
    if (!LUMILANG_IMAGE_PICTURES && picture->header.cf != LV_COLOR_FORMAT_A8) {   /* the part is left out: only an A8 icon draws @req UI-208 */
        if (build) tree_reason_once("part", "pictures");
        return TB_REFUSED;
    }
    if (!build && !tree_picture_unscaled(record, picture)) return TB_REFUSED;
    tree_placeholder_drop(record);
    record_set_picture(record, picture);
    record->bound = (uint16_t) (held ? record->bound | TREE_BOUND_HELD : record->bound & ~TREE_BOUND_HELD);
    return TB_PAINT;
}

/* `block` as the picture of `record`, in place of the block at `at` (-1: none), released unless another record shares
 * it; false: no room in the list, nothing taken. */
/* @cost O(blocks) per call; as tree_block_add and tree_block_in */
static bool tree_block_put(tree_node_t *record, int at, image_block_t *block)
{
    image_block_t *had = at < 0 ? NULL : s_tree.blocks[at];
    if (had) s_tree.blocks[at] = block;
    else {
        image_block_t **slot = tree_block_add(&s_tree.blocks, &s_tree.n_blocks, &s_tree.cap_blocks, sizeof *slot);
        if (!slot) return false;
        *slot = block;
    }
    tree_placeholder_drop(record);
    record_set_picture(record, &block->dsc);
    record->bound &= (uint16_t) ~TREE_BOUND_HELD;
    if (had && !tree_block_in(had, 0, s_tree.n_blocks)) image_block_release(had);
    return true;
}

/* An inline `{"data"}` picture as a record's, decoded by image_inline_held() once a tree: an image whose data another
 * of the tree's images shows takes that block. The tree holds a block until it goes or no image shows it. Data it
 * refuses shows the placeholder; refused: no room. */
/* @cost O(blocks + len + reasons x len) per read; as tree_block_of, image_inline_held and tree_placeholder_put */
static int tree_picture_inline(ctx_t *context, tree_node_t *record, lumiv_t node, lumiv_t value, bool build)
{
    int at = tree_block_of(record);
    image_block_t *had = at < 0 ? NULL : s_tree.blocks[at];
    image_block_t *block = image_inline_held(lumiv_get(value, LUMIK_DATA), s_tree.doc, s_tree.blocks, s_tree.n_blocks);
    if (!block) {
        tree_block_drop(record);
        return tree_placeholder_put(context, record, node, build);
    }
    if (block == had) return 0;
    if (!build && !tree_picture_unscaled(record, &block->dsc)) {
        if (!tree_block_in(block, 0, s_tree.n_blocks)) free(block);
        return TB_REFUSED;
    }
    bool shared = tree_block_in(block, 0, s_tree.n_blocks);
    if (!tree_block_put(record, at, block)) {
        if (!shared) free(block);
        tree_refused("memory");
        return TB_REFUSED;
    }
    return TB_PAINT;
}

/* An image's picture, by the name image_src() reads for both paths: a patch fades a static icon through to the next
 * (tree_picture_swap()), else the picture is put at once (tree_picture_put()). */
/* @cost O(len + swaps + nodes x areas x areas + bytes + slots + blocks + reasons x len) per read; len <= LUMILANG_TEXT_MAX, as image_src, tree_picture_swap, tree_picture_link and tree_picture_put */
static int tree_bound_source(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    char line[LUMILANG_TEXT_MAX];
    const char *name;
    unsigned bytes = 0;
    unsigned length = 0;
    lumiv_t source = P(context, node, LUMIK_SRC);
    lumiv_t value = image_src(context, source, line, sizeof line, &name, &bytes);
    int reads = (binding_key(source, &length) && length) || (value_is(source) && expr_reads(context, source)) ? TB_READS : 0;   /* a state name or a row's `.item` */
    bool remote = name && image_is_link(name, bytes);
    if (!LUMILANG_IMAGE_PICTURES && (remote || (!name && lumiv_is_obj(value))))   /* the part is left out: a build refuses it, a patch builds again @req UI-208 */
        return build ? tree_reason_once("part", "pictures"), TB_REFUSED : TB_REFUSED;
    if (LUMILANG_IMAGE_PICTURES && !remote) tree_slot_set((uint16_t) (record - s_tree.n), NULL, 0);
    if (!name && lumiv_ok(value)) {
        if (lumiv_is_obj(value)) return reads | tree_picture_inline(context, record, node, value, build);
        kind_refused();   /* a number or a flag names no picture: the placeholder, counted (UI-142) */
    }
    if (LUMILANG_IMAGE_PICTURES && name && !remote) tree_block_drop(record);   /* a link keeps its last frame (tree_picture_link()) */
    if (!build && tree_picture_swap(context, record, name, bytes)) return reads;
    if (remote) return reads | tree_picture_link(context, record, node, name, bytes, build);
    return reads | tree_picture_put(context, record, node, name, bytes, build);
}

/* ----------------------------------------------------------------------------------- object-position (UI-60) -- */

/* CSS `object-position` as words and percentages, one or two: `x y`, two words also as `y x`, and one alone leaves
 * the other axis centred; in tenths of a percent from the centre. A word is read by its first letter, the spelling is
 * lumilangcheck's. False, and nothing written: the text is none of these. */
/* @cost O(length) per text; bounded: the inner loops move the one cursor through <= 47 bytes */
static bool position_parse(const char *s, int16_t at[2])
{
    int32_t found[2] = { 0, 0 };
    bool swapped = false;
    unsigned n = 0;
    for (; *s; s++) {
        if (*s == ' ') continue;
        if (n == 2) return false;
        int32_t tenths = 0;
        if (*s >= 'a') {
            char word = *s;
            if (!strchr("lrtbc", word)) return false;
            if (word != 'c') tenths = word == 'l' || word == 't' ? -500 : 500;
            swapped |= (n == 0 && (word == 't' || word == 'b')) || (n == 1 && (word == 'l' || word == 'r'));
            while (s[1] >= 'a') s++;
        } else {
            bool negative = *s == '-';
            s += negative;
            if (*s < '0' || *s > '9') return false;
            for (; *s >= '0' && *s <= '9'; s++) tenths = LV_MIN(tenths * 10 + 10 * (*s - '0'), 30000);
            if (*s == '.') {
                if (s[1] >= '0' && s[1] <= '9') tenths += s[1] - '0';
                while (s[1] >= '0' && s[1] <= '9') s++;
                s++;
            }
            if (*s != '%') {
                if (tenths) return false;   /* only 0 goes without its sign */
                s--;
            }
            tenths = (negative ? -tenths : tenths) - 500;
        }
        found[n++] = tenths;
    }
    if (!n) return false;
    at[0] = (int16_t) found[swapped];
    at[1] = (int16_t) found[!swapped];
    return true;
}

/* An image's `object-position`: a literal, a binding or a value string (`"{x}% 50%"`), kept on the layout block. A text
 * that is none keeps what was there, as no room for the block does. A move repaints the box alone. @req UI-60 */
/* @cost O(texts + instr) per read; as value_name and bound */
static int tree_bound_position(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    lumiv_t stated = P(context, node, LUMIK_OBJECT_POSITION);
    if (!lumiv_ok(stated)) return 0;
    char line[48];
    unsigned length = 0;
    bool value = value_is(stated);
    const char *text = value ? value_name(context, stated, line, sizeof line) : lumiv_text(bound(context, stated), line, sizeof line);
    int reads = (binding_key(stated, &length) && length) || (value && expr_reads(context, stated)) ? TB_READS : 0;
    int16_t at[2];
    if (!text || !position_parse(text, at)) return reads;
    tree_lay_t *lay = at[0] || at[1] || record_get_layout(record) ? tree_lay_make(record) : NULL;
    if (!lay || (lay->wrap_w == at[0] && lay->object_y == at[1])) return reads;
    lay->wrap_w = at[0];
    lay->object_y = at[1];
    return reads | TB_PAINT;
}

/* ------------------------------------------------------------------------------------- delivery (PLG-95) -- */

/* @lv-obj-del IS1 lumilang_image_want.arm: lv_obj_get_width lv_obj_get_height -> tree_slot_enter */
/* Slot `entry`'s tree entered (`*was` what was) and the frame it shows in `*frame` (NULL none); false, nothing
 * entered, when the tree is gone. */
/* @cost O(blocks) per call; as tree_block_of */
static bool tree_slot_enter(const image_slot_t *entry, tree_t **was, image_block_t **frame)
{
    tree_t *tree = entry ? entry->tree : NULL;   /* a slot goes with its tree's records (tree_slots_cut()) */
    if (!tree || tree->dead || entry->record >= tree->count) return false;
    *was = tree_enter(tree);
    int at = tree_block_of(&s_tree.n[entry->record]);
    *frame = at >= 0 && s_tree.blocks[at]->frame ? s_tree.blocks[at] : NULL;
    return true;
}

/* @cost O(slots + blocks) per call; as tree_slot_enter, the host asks index by index */
bool lumilang_image_want(size_t index, lumilang_image_want_t *out)
{
    if (!LUMILANG_IMAGE_PICTURES) return false;   /* the part is left out: no link has a slot */
    image_slot_t *slot = s_slots;
    while (slot && index--) slot = slot->next;
    image_block_t *frame;
    tree_t *was;
    if (!tree_slot_enter(slot, &was, &frame)) return false;
    const tree_node_t *record = &s_tree.n[slot->record];
    *out = (lumilang_image_want_t) { .slot = slot->id, .src = slot->src, .w = (uint16_t) record->w, .h = (uint16_t) record->h,
                                 .full = record->w >= surface_width() && record->h >= surface_height() };
    tree_leave(was);
    return true;
}

/* @cost O(slots + blocks) per frame; as tree_slot_enter */
void *lumilang_image_lend(uint32_t slot, size_t *bytes)
{
    if (!LUMILANG_IMAGE_PICTURES) return NULL;   /* the part is left out: no link has a frame */
    image_block_t *frame;
    tree_t *was;
    if (!tree_slot_enter(slot_of(slot), &was, &frame)) return NULL;
    tree_leave(was);
    return image_frame_lend(frame, bytes);
}

/* A frame for a link record: shown, or written in place and redrawn, or dropped to the plain placeholder if it lies. */
/* @cost O(slots + blocks + areas x areas) per frame; as tree_slot_enter, tree_block_put and tree_invalidate */
bool lumilang_image_put(uint32_t slot, void *image, size_t bytes)
{
    if (!LUMILANG_IMAGE_PICTURES) return false;   /* the part is left out: lumilang_image_begin() gave no frame */
    image_slot_t *entry = slot_of(slot);
    image_block_t *blk = block_of(image), *frame = NULL;
    tree_t *was = NULL;
    tree_node_t *record = tree_slot_enter(entry, &was, &frame) ? &s_tree.n[entry->record] : NULL;
    bool same = false, shown = false;
    if (record && blk && blk == frame) {
        if (image_frame_back(blk, bytes, &same) && !same) {
            tree_block_drop(record);
            record_set_background(record, token_by_id(LUMIVV_SURFACE_2));
            record_set_background_opacity(record, LV_OPA_COVER);
        }
        shown = same;
    } else if (image_frame_take(record ? entry : NULL, slot, blk, image, bytes)) {
#if !LUMILANG_IMAGE_TRANSFORM   /* not a C test: the statement alone moves this function's code on esp32c3 */
        if (!tree_picture_fits(record, &blk->dsc)) LUMILOG(W, 245, "a frame of %ux%u for a %dx%d box: this build leaves out part:image-transform",
                                                            (unsigned) blk->dsc.header.w, (unsigned) blk->dsc.header.h, (int) record->w, (int) record->h);
        else
#endif
        shown = tree_block_put(record, tree_block_of(record), blk);
        if (!shown) lumilang_image_abandon(image);
    }
    if (record) {
        tree_invalidate(record, 0);
        tree_leave(was);
    }
    return shown;
}

/* An image's tint: the node's own (tint_read()) over its last class's, the foreground where neither states one. An own
 * tint whose value is absent keeps the class's, with none LVGL's default recolour, and at a patch the last colour. A
 * look over the tint goes back over the new one. @req UI-60 @lumilang-cap tint_state */
/* @cost O(texts + instr + classes + nodes x tracks) per read; as tint_read, class_paint_key and tlook_rebase_field */
static int tree_bound_tint(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    lumiv_t own = P(context, node, LUMIK_TINT), picked = patched(context, node, LUMIK_CLASS);
    bool reads = lumiv_ok(own) ? state_binding(own) || expr_reads(context, own) : tree_picks_fold(context, picked) != 0 || classes_live(context, node);
    int answer = reads ? TB_READS : 0;
    lv_color_t was = record_get_color(record), now;
    if (!lumiv_ok(own) || !tint_read(context, own, &now)) {
        if (lumiv_ok(own) && !build) return answer;
        lumiv_t classed = class_paint_key(context, node, LUMIK_TINT);
        now = lumiv_ok(classed) ? color_of(context, classed) : lumiv_ok(own) ? lv_color_black() : token_by_id(LUMIVV_FG);
    }
    record_set_color(record, now);
    if (record_get_look(record)) tlook_rebase_field(record, s_tree.look[record_get_look(record) - 1], LP_TINT, false);   /* the tint alone: tree_paint() rebased the rest */
    return lv_color_eq(was, record_get_color(record)) ? answer : answer | TB_PAINT;
}

/* The second row of an image: its tint and its place, both paint alone (the mask has no bit for a third). */
/* @cost O(texts + instr + classes + nodes x tracks) per read; as tree_bound_tint and tree_bound_position */
static int tree_bound_look(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    return tree_bound_tint(context, record, node, build) | tree_bound_position(context, record, node);
}

/* ------------------------------------------------------------------------------------------ the table, the patch -- */

/* One row per key a record reads again when the state moves: the kinds that carry it and its reader, which a build
 * runs once and a patch runs again where it answered TB_READS. A key joins with one row. */
static const tree_bound_row_t TREE_BOUND[] = {
    { TCK_ALL, tree_bound_width },   /* rows 0 and 1: the sizes, read once at a build (tree_bound_build()) */
    { TCK_ALL, tree_bound_height },
#if LUMILANG_IMAGES   /* the part is left out: no record is an image */
    { TCK(TK_IMAGE), tree_bound_source },
    { TCK(TK_IMAGE), tree_bound_look },
#endif
};
#define TREE_BOUND_ROWS (sizeof TREE_BOUND / sizeof TREE_BOUND[0])
_Static_assert(TREE_BOUND_ROWS < 5, "a row is one bit of tree_node_t.bound, below TREE_LIST and the bits above it");

/* Every bound key of a new record read once, the rows the state moves marked on it; the width and height rows only
 * where the sizes the build read (`size`, tree_sizes()) bind one. False: one refused the build. */
/* @cost O(rows x (texts + instr + len + classes)) per node; rows = the bound table's, as its readers */
static bool tree_bound_build(ctx_t *context, tree_node_t *record, lumiv_t node, const lumiv_t size[2])
{
    for (unsigned row = 0; row < TREE_BOUND_ROWS; row++) {
        if (!(TREE_BOUND[row].kinds & TCK(record->kind))) continue;
        if (row < 2 && !lumiv_is_bound(size[row])) continue;   /* a literal or none: tree_bound_size() reads nothing more */
        int answer = TREE_BOUND[row].read(context, record, node, true);
        if (answer & TB_REFUSED) return false;
        if (!(answer & TB_READS)) continue;
        record->bound |= (uint16_t) (1u << row);
        record->flags |= TF_DYN;
    }
    return true;
}

/* A record's marked rows read again after a state change. True: its paint moved; `relayout` is set where a size did. */
/* @cost O(rows x (texts + instr + len + classes)) per record; as tree_bound_build */
static bool tree_bound_patch(ctx_t *context, tree_node_t *record, lumiv_t node, bool *relayout)
{
    int answer = 0;
    for (unsigned row = 0; row < TREE_BOUND_ROWS; row++)
        if (record->bound & (1u << row)) answer |= TREE_BOUND[row].read(context, record, node, false);
    if (answer & TB_REFUSED) s_bound_refused = true;
    if (answer & TB_LAYOUT) *relayout = true;
    return answer & TB_PAINT;
}
