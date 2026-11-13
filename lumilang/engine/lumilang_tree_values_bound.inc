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

/* What a read size is held as on a record: px or a whole percent. `carried` takes the hundredths of a percent that is
 * LumiLang's own (size_px() places it), 0 for px and for a bare 100 %. */
static int16_t tree_size_held(size_val_t size, int16_t *carried)
{
    bool percent = size.pct && size.pct100, whole = percent && !size.px && size.pct100 == 10000;
    *carried = percent && !whole ? to_i16(size.pct100) : 0;
    return percent ? (int16_t) (TS_PCT - tree_clamp(0, size.pct100 / 100, 327)) : (int16_t) tree_clamp(0, size.px, INT16_MAX);
}

/* A read size put on its record's `axis` (0 its width, 1 its height), a carried percent and its px part in the layout
 * block. 1: it moved, 0: it is as it was, -1: no room for the block. */
static int tree_size_put(tree_node_t *record, int axis, int16_t held, int16_t carried, int16_t pixels)
{
    int16_t *stored = axis ? &record->h_spec : &record->w_spec;
    tree_lay_t *lay = carried || record->lay ? tree_lay_make(record) : NULL;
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

/* A patched `src` naming a static icon fades through to it as an object's picture does (trig_swap_image()): out, the
 * picture lands, back in; a fade in flight takes the new picture as its target. False: no fade, the caller cuts. */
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
    if (!swap) {
        if (!record->pic || (record->bound & TREE_BOUND_HELD) || record->pic == target) return false;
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

/* An image record with no picture shows its `alt` as the object's placeholder does (image_placeholder()): the box
 * filled with `surface-2`, the text kept on the record for the caption tree_draw_alt() draws. Refused: no room for it. */
/* @cost O(len + reasons x len) per call; len <= IMAGE_ALT_MAX; a refusal counted as tree_refused */
static int tree_placeholder_put(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    record->pic = NULL;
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
    free(record->text);
    record->text = text;
    record->bound &= (uint16_t) ~TREE_BOUND_HELD;
    record->bg = token_by_id(LUMIVV_SURFACE_2);
    record->bg_opa = LV_OPA_COVER;
    if (build) context->rep->image_placeholders++;
    return TB_PAINT;
}

/* A picture arrived where the placeholder stood: its caption and fill go, as image_attach() cleans the object. */
static void tree_placeholder_drop(tree_node_t *record)
{
    if (!record->text) return;
    free(record->text);
    record->text = NULL;
    record->bg_opa = LV_OPA_TRANSP;
}

/* The icon `name` as a record's picture, at once; a name with no icon shows the placeholder (tree_placeholder_put). A
 * build holds a store's icon until the tree goes. Refused: a link, whose frames the host delivers to its object's
 * slot; no room to hold one more icon; and at a patch a picture the store holds, which only a build takes under the
 * tree's hold. */
/* @cost O(len + reasons x len) per call; as image_icon and tree_placeholder_put; a refusal counted as tree_refused */
static int tree_picture_put(ctx_t *context, tree_node_t *record, lumiv_t node, const char *name, unsigned bytes, bool build)
{
    if (name && image_is_link(name, bytes)) {
        if (build) tree_reason_once("value", "src=link");
        return TB_REFUSED;
    }
    lumilang_icon_t held = 0;
    const lv_image_dsc_t *picture = name ? image_icon(name, bytes, &held) : NULL;
    if (!build && picture == record->pic) {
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
    tree_placeholder_drop(record);
    record->pic = picture;
    record->bound = (uint16_t) (held ? record->bound | TREE_BOUND_HELD : record->bound & ~TREE_BOUND_HELD);
    return TB_PAINT;
}

/* The block of the inline picture `record` shows: its index in the entered tree's list, -1 for none. */
/* @cost O(blocks) per call; blocks <= the document's image nodes */
static int tree_block_of(const tree_node_t *record)
{
    for (int at = 0; record->pic && at < s_tree.n_blocks; at++)
        if (&s_tree.blocks[at]->dsc == record->pic) return at;
    return -1;
}

/* A record's inline picture let go of: its entry taken out of the list, the block released when no other image
 * shows it. */
/* @cost O(blocks) per call; as tree_block_of */
static void tree_block_drop(const tree_node_t *record)
{
    int at = tree_block_of(record);
    if (at < 0) return;
    image_block_t *block = s_tree.blocks[at];
    s_tree.blocks[at] = s_tree.blocks[--s_tree.n_blocks];
    if (!tree_block_in(block, 0, s_tree.n_blocks)) image_block_release(block);
}

/* An inline `{"data"}` picture as a record's, decoded by image_inline_held() as the objects decode it, once a tree:
 * an image whose data another of the tree's images shows takes that block. The tree holds a block until it goes or
 * no image shows it. Data the objects refuse shows their placeholder (image_attach()); refused: no room. */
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
    bool shared = tree_block_in(block, 0, s_tree.n_blocks);
    if (had) s_tree.blocks[at] = block;
    else {
        image_block_t **slot = tree_block_add(&s_tree.blocks, &s_tree.n_blocks, &s_tree.cap_blocks, sizeof *slot);
        if (!slot) {
            if (!shared) free(block);
            tree_refused("memory");
            return TB_REFUSED;
        }
        *slot = block;
    }
    tree_placeholder_drop(record);
    record->pic = &block->dsc;
    record->bound &= (uint16_t) ~TREE_BOUND_HELD;
    if (had && !tree_block_in(had, 0, s_tree.n_blocks)) image_block_release(had);
    return TB_PAINT;
}

/* An image's picture, by the name image_src() reads for both paths: a patch fades a static icon through to the next
 * (tree_picture_swap()), else the picture is put at once (tree_picture_put()). */
/* @cost O(len + swaps + nodes x areas x areas + bytes + reasons x len) per read; len <= LUMILANG_TEXT_MAX, as image_src, tree_picture_swap and tree_picture_put */
static int tree_bound_source(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    char line[LUMILANG_TEXT_MAX];
    const char *name;
    unsigned bytes = 0;
    unsigned length = 0;
    lumiv_t source = P(context, node, LUMIK_SRC);
    lumiv_t value = image_src(context, source, line, sizeof line, &name, &bytes);
    int reads = (binding_key(source, &length) && length) || (value_is(source) && expr_reads(context, source)) ? TB_READS : 0;   /* a state name or a row's `.item` */
    if (!name && lumiv_is_obj(value)) return reads | tree_picture_inline(context, record, node, value, build);
    if (name) tree_block_drop(record);
    if (!build && tree_picture_swap(context, record, name, bytes)) return reads;
    return reads | tree_picture_put(context, record, node, name, bytes, build);
}

/* An image's tint as the objects set it: the node's own (tint_read(), tint_set()'s read) over its last class's, the
 * foreground where neither states one. An own tint whose value is absent keeps the class's, with none LVGL's default
 * recolour, and at a patch the last colour. A look over the tint goes back over the new one. */
/* @cost O(texts + instr + classes + nodes x tracks) per read; as tint_read, class_paint_key and tlook_rebase_field */
static int tree_bound_tint(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    lumiv_t own = P(context, node, LUMIK_TINT), picked = patched(context, node, LUMIK_CLASS);
    bool reads = lumiv_ok(own) ? state_binding(own) || expr_reads(context, own) : tree_picks_fold(context, picked, 0, 0) != 0;
    int answer = reads ? TB_READS : 0;
    lv_color_t was = record->color, now;
    if (!lumiv_ok(own) || !tint_read(context, own, &now)) {
        if (lumiv_ok(own) && !build) return answer;
        lumiv_t classed = class_paint_key(context, node, LUMIK_TINT);
        now = lumiv_ok(classed) ? token_of(classed) : lumiv_ok(own) ? lv_style_prop_get_default(LV_STYLE_IMAGE_RECOLOR).color : token_by_id(LUMIVV_FG);
    }
    record->color = now;
    if (record->look) tlook_rebase_field(record, s_tree.look[record->look - 1], LP_TINT, false);   /* the tint alone: tree_paint() rebased the rest */
    return lv_color_eq(was, record->color) ? answer : answer | TB_PAINT;
}

/* ------------------------------------------------------------------------------------------ the table, the patch -- */

/* One row per key a record reads again when the state moves: the kinds that carry it and its reader, which a build
 * runs once and a patch runs again where it answered TB_READS. A key joins with one row. */
static const tree_bound_row_t TREE_BOUND[] = {
    { TCK_ALL, tree_bound_width },
    { TCK_ALL, tree_bound_height },
    { TCK(TK_IMAGE), tree_bound_source },
    { TCK(TK_IMAGE), tree_bound_tint },
};
#define TREE_BOUND_ROWS (sizeof TREE_BOUND / sizeof TREE_BOUND[0])
_Static_assert(TREE_BOUND_ROWS < 7, "a row is one bit of tree_node_t.bound, below TREE_READS_PARAM and the bits above it");

/* Every bound key of a new record read once, the rows the state moves marked on it. False: one refused the build. */
/* @cost O(rows x (texts + instr + len + classes)) per node; rows = the bound table's, as its readers */
static bool tree_bound_build(ctx_t *context, tree_node_t *record, lumiv_t node)
{
    for (unsigned row = 0; row < TREE_BOUND_ROWS; row++) {
        if (!(TREE_BOUND[row].kinds & TCK(record->kind))) continue;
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
