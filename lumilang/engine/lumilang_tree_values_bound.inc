/* POC, not for merge. The record path, the keys a state change reads again: one row per key (TREE_BOUND) with the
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

/* Whether the entered island's host is stretched into a parent that hugs that axis (floor_axis(): 100 % with its
 * content as its floor). LVGL keeps such a host at the widest its content ever was; an island measures it afresh. */
static bool tree_host_floored(bool horizontal)
{
#ifndef LUMILANG_LVGL_MOCK
    lv_obj_t *host = s_tree.host;
    if (!host) return false;
    int32_t stated = horizontal ? lv_obj_get_style_width(host, LV_PART_MAIN) : lv_obj_get_style_height(host, LV_PART_MAIN);
    int32_t least = horizontal ? lv_obj_get_style_min_width(host, LV_PART_MAIN) : lv_obj_get_style_min_height(host, LV_PART_MAIN);
    return stated == lv_pct(100) && least == LV_SIZE_CONTENT;
#else
    (void) horizontal;
    return false;
#endif
}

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
 * that is LumiLang's own (its hundredths and its px part carried in the layout block) but for a bare 100 %.
 * Refused: one the state moves under a floored host, whose content it would shrink (tree_host_floored()). */
/* @cost O(texts + instr + reasons x len) per read; as size_value; a refusal counted as tree_refused */
static int tree_bound_size(ctx_t *context, tree_node_t *record, lumiv_t node, bool horizontal, bool build)
{
    lumiv_t stated = P(context, node, horizontal ? LUMIK_WIDTH : LUMIK_HEIGHT);
    if (!h_binding(stated)) return 0;
    int reads = state_binding(stated) || expr_reads(context, stated) ? TB_READS : 0;
    if (build && reads && tree_host_floored(horizontal)) {
        tree_reason_once("value", horizontal ? "width=floored-host" : "height=floored-host");
        return TB_REFUSED;
    }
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
    return tree_bound_size(context, record, node, true, build);
}

/* @cost O(texts + instr + reasons x len) per read; as tree_bound_size */
static int tree_bound_height(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    return tree_bound_size(context, record, node, false, build);
}

/* ---------------------------------------------------------------------------------------------------- a picture -- */

/* A patched `src` naming a static icon fades through to it as an object's picture does (trig_swap_image()): out, the
 * picture lands, back in; a fade in flight takes the new picture as its target. False: no fade, the caller cuts. */
/* @cost O(swaps + len + nodes x depth + areas x areas) per call; swaps <= TREE_LOOK_SWAPS, as trig_swap_pic and tlook_swap_frame */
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

/* The icon `name` as a record's picture, at once. A build holds a store's icon until the tree goes. Refused: a name
 * with no icon where the cover chose records (the objects draw its `alt`), no room to hold one more, and at a patch a
 * picture the store holds, which only a build takes under the tree's hold. */
/* @cost O(len + reasons x len) per call; as image_icon; a refusal counted as tree_refused */
static int tree_picture_put(tree_node_t *record, const char *name, unsigned bytes, bool build)
{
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
    if (!picture && s_tree_strict) {
        if (build) tree_reason_once("value", "src=no-icon");
        return TB_REFUSED;
    }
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

/* A record's inline picture let go of: its block released, the list closed up. */
/* @cost O(blocks) per call; as tree_block_of */
static void tree_block_drop(const tree_node_t *record)
{
    int at = tree_block_of(record);
    if (at < 0) return;
    image_block_release(s_tree.blocks[at]);
    s_tree.blocks[at] = s_tree.blocks[--s_tree.n_blocks];
}

/* An inline `{"data"}` picture as a record's, decoded by image_inline() as the objects decode it (the same data keeps
 * its block). The tree holds the block until it goes. Refused: data the objects draw a placeholder for, and no room. */
/* @cost O(blocks + len) per read; as tree_block_of and image_inline; a refusal counted as tree_refused */
static int tree_picture_inline(tree_node_t *record, lumiv_t value, bool build)
{
    int at = tree_block_of(record);
    image_block_t *had = at < 0 ? NULL : s_tree.blocks[at];
    image_block_t *block = image_inline(lumiv_get(value, LUMIK_DATA), had);
    if (!block) {
        if (build) tree_reason_once("value", "src=bad-data");
        return TB_REFUSED;
    }
    if (block == had) return 0;
    if (had) s_tree.blocks[at] = block;
    else {
        image_block_t **slot = tree_block_add(&s_tree.blocks, &s_tree.n_blocks, &s_tree.cap_blocks, sizeof *slot);
        if (!slot) {
            free(block);
            tree_refused("memory");
            return TB_REFUSED;
        }
        *slot = block;
    }
    record->pic = &block->dsc;
    record->bound &= (uint16_t) ~TREE_BOUND_HELD;
    if (had) image_block_release(had);
    return TB_PAINT;
}

/* An image's picture, by the name image_src() reads for both paths: a patch fades a static icon through to the next
 * (tree_picture_swap()), else the picture is put at once (tree_picture_put()). */
/* @cost O(len + swaps + reasons x len) per read; len <= LUMILANG_TEXT_MAX, as image_src, tree_picture_swap and tree_picture_put */
static int tree_bound_source(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    char line[LUMILANG_TEXT_MAX];
    const char *name;
    unsigned bytes = 0;
    lumiv_t source = P(context, node, LUMIK_SRC);
    lumiv_t value = image_src(context, source, line, sizeof line, &name, &bytes);
    int reads = state_binding(source) || (value_is(source) && expr_reads(context, source)) ? TB_READS : 0;
    if (!name && lumiv_is_obj(value)) return reads | tree_picture_inline(record, value, build);
    if (name) tree_block_drop(record);
    if (!build && tree_picture_swap(context, record, name, bytes)) return reads;
    return reads | tree_picture_put(record, name, bytes, build);
}

/* An image's tint as the objects set it: the node's own (tint_read(), tint_set()'s read) over its last class's, the
 * foreground where neither states one. An own tint whose value is absent keeps the class's, with none LVGL's default
 * recolour, and at a patch the last colour. A look over the tint goes back over the new one. */
/* @cost O(texts + instr + classes + nodes x tracks) per read; as tint_read, class_paint_key and tlook_rebase_field */
static int tree_bound_tint(ctx_t *context, tree_node_t *record, lumiv_t node, bool build)
{
    lumiv_t own = P(context, node, LUMIK_TINT), picked = patched(context, node, LUMIK_CLASS);
    bool reads = lumiv_ok(own) ? state_binding(own) || expr_reads(context, own) : lumiv_ok(picked) && value_is(picked) && value_string_reads(context, picked);
    int answer = reads ? TB_READS : 0;
    lv_color_t was = record->color, now;
    if (!lumiv_ok(own) || !tint_read(context, own, &now)) {
        if (lumiv_ok(own) && !build) return answer;
        lumiv_t classed = class_paint_key(context, node, LUMIK_TINT);
        now = lumiv_ok(classed) ? token_of(classed) : lumiv_ok(own) ? lv_style_prop_get_default(LV_STYLE_IMAGE_RECOLOR).color : token_by_id(LUMIVV_FG);
    }
    record->color = now;
    if (record->look) tlook_rebase_field(record, s_tree.look[record->look - 1], LP_TINT);   /* the tint alone: tree_paint() rebased the rest */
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
_Static_assert(TREE_BOUND_ROWS < 15, "a row is one bit of tree_node_t.bound, beside TREE_BOUND_HELD");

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
