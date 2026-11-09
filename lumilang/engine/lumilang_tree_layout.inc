/* POC, not for merge. The record path, layout: text and content sizes, tracks, wrap, grow and alignment down to
 * every record's box on the screen. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------------- layout -- */

/* @cost O(bytes + depth) per call; bytes = the text measured, depth as tree_font */
static lv_point_t tree_text_size(const tree_node_t *r)
{
    lv_text_attributes_t attributes = { 0 };
    attributes.max_width = LV_COORD_MAX;
    attributes.text_flags = LV_TEXT_FLAG_FIT;
    lv_point_t size;
    lv_text_get_size_attributes(&size, r->text ? r->text : "", tree_font(r), &attributes);
    return size;
}

/* A written percent that is not a whole one, in px of `room` by size_px(), the objects' rounding; -1 when the record
 * carries none on this axis. */
static int32_t tree_carried_px(const tree_node_t *r, bool horizontal, int32_t room)
{
    const tree_lay_t *lay = tree_lay(r);
    int16_t pct100 = lay ? lay->pct100[horizontal ? 0 : 1] : 0;
    return pct100 ? size_px((size_val_t) { 0, pct100, true }, room) : -1;
}

static int32_t tree_spec_px(int16_t spec, int32_t room)
{
    if (spec >= 0) return spec;
    if (spec <= TS_PCT) return room * (TS_PCT - spec) / 100;
    return -1;
}

/* @cost O(bytes + depth) per call; as tree_text_size */
static int32_t tree_text_extent(const tree_node_t *r, bool horizontal)
{
    if (!r->text || (r->kind != TK_LABEL && r->kind != TK_BUTTON)) return 0;
    lv_point_t size = tree_text_size(r);
    return horizontal ? size.x : size.y;
}

/* Whether `r` lays its children out along this axis, and its padding across it. */
static bool tree_flows_along(const tree_node_t *r, bool horizontal) { return (r->kind == TK_ROW) == horizontal && (r->kind == TK_ROW || r->kind == TK_COL); }
/* What a side takes off the content box: the padding and the border, as LVGL's space of a side. */
static int32_t tree_inset(const tree_node_t *r, int side) { return r->pad[side] + (r->lay ? s_tree.lay[r->lay - 1].border : 0); }
static int32_t tree_pad_sum(const tree_node_t *r, bool horizontal) { return horizontal ? tree_inset(r, 1) + tree_inset(r, 3) : tree_inset(r, 0) + tree_inset(r, 2); }
static bool tree_flexible(int16_t spec) { return spec == TS_FILL || spec <= TS_PCT; }
static bool tree_shown(const tree_node_t *r) { return !(r->flags & TF_HIDDEN); }

/* A worked-out size held between the record's min and max (lv_obj_refr_size's clamp). */
static int32_t tree_bounded(const tree_node_t *r, bool horizontal, int32_t size)
{
    return horizontal ? tree_clamp(r->min_w, size, r->max_w) : tree_clamp(r->min_h, size, r->max_h);
}

static int32_t tree_measure(uint16_t at, bool horizontal, int32_t room);

/* A child's extent on one axis as a wrap measure counts it: a grow child its minimum along the flow, a flexible
 * size nothing, else its measure. */
/* @cost O(nodes) per call; as tree_measure */
static int32_t tree_child_extent(uint16_t k, bool horizontal, bool along)
{
    const tree_node_t *q = &s_tree.n[k];
    if (along && q->grow) return horizontal ? q->min_w : q->min_h;
    return tree_flexible(horizontal ? q->w_spec : q->h_spec) ? 0 : tree_measure(k, horizontal, 0);
}

/* A wrapping container's extent across its flow: its children broken into tracks over its length along the flow (a
 * stated length, else the one its parent measured first), each track as tall as its tallest child, the gap between
 * them (lv_flex's wrap, then lv_obj_refr_size over the laid-out children); -1 when the length is not known yet. */
/* @cost O(nodes) per measure; each child measured once on each axis */
static int32_t tree_measure_tracks(uint16_t at, bool horizontal)
{
    const tree_node_t *r = &s_tree.n[at];
    bool row = r->kind == TK_ROW;
    int16_t spec = row ? r->w_spec : r->h_spec;
    int32_t along = spec >= 0 ? spec : row ? r->w : r->h;
    if (along <= 0) return -1;
    along -= tree_pad_sum(r, row);
    int32_t used = 0, track = 0, total = 0, count = 0, tracks = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        if (!tree_shown(&s_tree.n[k])) continue;
        int32_t main = tree_child_extent(k, row, true), cross = tree_child_extent(k, horizontal, false);
        int32_t need = main + (count ? r->gap : 0);
        if (count && used + need > along) {
            total += track + (tracks ? r->gap : 0);
            tracks++;
            used = main;
            track = cross;
            count = 1;
            continue;
        }
        used += need;
        track = LV_MAX(track, cross);
        count++;
    }
    if (count) { total += track + (tracks ? r->gap : 0); }
    return total;
}

/* Whether a record hugs its content on an axis, hugs_axis() up the tree: a stated length never does, content does
 * unless it takes a share of a flow that does not, a percent, a fill or a share does when its parent does. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, the record's ancestors */
static bool tree_hugs(const tree_node_t *r, bool horizontal)
{
    for (;;) {
        int16_t spec = horizontal ? r->w_spec : r->h_spec;
        if (spec >= 0) return false;
        const tree_node_t *parent = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent];
        bool shares = parent && tree_flows_along(parent, horizontal) && r->grow;
        if (spec == TS_HUG && !shares) return true;
        if (!parent) return false;
        r = parent;
    }
}

/* floor_axis(): a stretch across the flow of a parent that hugs there (`fill`, a whole 100%, a container's default)
 * is a share of a size that does not count it, so its own content is its floor, unless a minimum is stated. */
/* @cost O(depth) per call; as tree_hugs */
static bool tree_floored(const tree_node_t *r, bool horizontal)
{
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    if (r->parent == TREE_NONE || (spec != TS_FILL && spec != TS_PCT - 100) || (horizontal ? r->min_w : r->min_h)) return false;
    if (r->lay && s_tree.lay[r->lay - 1].pct100[horizontal ? 0 : 1]) return false;
    const tree_node_t *parent = &s_tree.n[r->parent];
    bool flows = parent->kind == TK_ROW || parent->kind == TK_COL;
    return flows && !tree_flows_along(parent, horizontal) && tree_hugs(parent, horizontal);
}

/* A percent in a parent that hugs the axis: a share (share_of()), which the parent's measure counts as nothing, gap
 * included, and which is worked out of the parent's size once that is fixed; in a wrapping parent its own content. */
/* @cost O(depth) per call; as tree_hugs */
static bool tree_share(const tree_node_t *parent, const tree_node_t *r, bool horizontal)
{
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    bool whole = spec == TS_PCT - 100 && !(r->lay && s_tree.lay[r->lay - 1].pct100[horizontal ? 0 : 1]);
    if (spec > TS_PCT || (whole && !tree_flows_along(parent, horizontal))) return false;
    return tree_hugs(parent, horizontal);
}

/* A record's content on one axis: its text, a wrapping container's tracks across its flow (as one track where its
 * length is not known: lv_flex's calc_min_size cannot wrap), else its children with the gap, and the padding. `at`
 * children never size their box; a share counts as nothing; a floored stretch counts its content. */
/* @cost O(nodes x depth) per measure; nodes = the record's subtree, each once, as tree_hugs */
static int32_t tree_content(uint16_t at, bool horizontal)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind == TK_LABEL) return tree_text_extent(r, horizontal);
    if ((r->flags & TF_WRAP) && !tree_flows_along(r, horizontal)) {
        int32_t tracks = tree_measure_tracks(at, horizontal);
        if (tracks >= 0) return tracks + tree_pad_sum(r, horizontal);
    }
    int32_t along = 0, across = tree_text_extent(r, horizontal), count = 0;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        const tree_node_t *q = &s_tree.n[k];
        if (!tree_shown(q) || tree_floats(q)) continue;
        int32_t size = 0;
        if (!tree_flexible(horizontal ? q->w_spec : q->h_spec)) size = tree_measure(k, horizontal, 0);
        else if (tree_floored(q, horizontal)) size = tree_content(k, horizontal);
        else if (tree_share(r, q, horizontal)) {
            if (!(r->flags & TF_WRAP)) continue;
            size = tree_content(k, horizontal);
        }
        along += size;
        across = LV_MAX(across, size);
        count++;
    }
    if (count > 1) along += (count - 1) * r->gap;
    return (tree_flows_along(r, horizontal) ? along : across) + tree_pad_sum(r, horizontal);
}

/* A record's size on one axis in `room`: stated, a share of it (a fraction of a percent by size_px()), all of it
 * (fill), else its content; then its bounds. A floored stretch is at least its content, whatever its maximum says. */
/* @cost O(nodes x depth) per measure; as tree_content */
static int32_t tree_measure(uint16_t at, bool horizontal, int32_t room)
{
    tree_node_t *r = &s_tree.n[at];
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    const tree_node_t *parent = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent];
    if (parent && (parent->flags & TF_WRAP) && tree_share(parent, r, horizontal)) return tree_bounded(r, horizontal, tree_content(at, horizontal));
    int32_t px = tree_carried_px(r, horizontal, room);
    if (px < 0) px = tree_spec_px(spec, room);
    if (px < 0 && spec == TS_FILL) px = room;
    if (px < 0) return tree_bounded(r, horizontal, tree_content(at, horizontal));
    px = tree_bounded(r, horizontal, px);
    return tree_floored(r, horizontal) ? LV_MAX(px, tree_content(at, horizontal)) : px;
}

/* A container's content box, measured once per layout. */
typedef struct {
    int32_t cx, cy, cw, ch;   /* content box */
    bool row;
} tree_flow_t;

/* One track of a flow: its first and last child (exclusive), what the fixed children take along it, the grow weights,
 * its size across. */
typedef struct {
    uint16_t first, end;
    int32_t fixed, cross, n;
    uint32_t grow;
} tree_track_t;

/* Every shown child sized in the content box. */
/* @cost O(nodes) per layout; nodes = the record's subtree, each child's subtree measured once per axis; bounded: tree_measure's walk is the subtree's */
static tree_flow_t tree_measure_kids(tree_node_t *r)
{
    tree_flow_t f = { .cx = r->x + tree_inset(r, 3), .cy = r->y + tree_inset(r, 0), .cw = r->w - tree_pad_sum(r, true),
                      .ch = r->h - tree_pad_sum(r, false) };
    f.row = r->kind == TK_ROW;
    bool flow = tree_flows_along(r, f.row);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if (!tree_shown(q)) continue;
        q->w = (int16_t) tree_measure(k, true, f.cw);
        q->h = (int16_t) tree_measure(k, false, f.ch);
        q->flags = (uint8_t) (q->flags & ~TF_GROW);
        if (flow && q->grow) q->flags |= TF_GROW;
    }
    return f;
}

/* at_place() on a record: its centre at `at`'s position of the box's content, which is LVGL's centre alignment plus
 * the offset at_offset() works out. */
static void tree_at_place(tree_node_t *q, const tree_flow_t *f)
{
    int32_t dx, dy;
    at_offset(tree_lay(q)->at, f->cw, f->ch, &dx, &dy);
    q->x = (int16_t) (f->cx + f->cw / 2 - q->w / 2 + dx);
    q->y = (int16_t) (f->cy + f->ch / 2 - q->h / 2 + dy);
}

/* A box's children at its content's start, a button's centred, one with `at` where that puts it. */
/* @cost O(children) per layout */
static void tree_place_box(const tree_node_t *r, const tree_flow_t *f)
{
    bool centre = r->kind == TK_BUTTON;
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next) {
        tree_node_t *q = &s_tree.n[k];
        if (!tree_shown(q)) continue;
        if (tree_floats(q)) {
            tree_at_place(q, f);
            continue;
        }
        q->x = (int16_t) (f->cx + (centre ? (f->cw - q->w) / 2 : 0));
        q->y = (int16_t) (f->cy + (centre ? (f->ch - q->h) / 2 : 0));
    }
}

/* The next shown child after `k`, or TREE_NONE. */
/* @cost O(children) per call; bounded: skips hidden children only */
static uint16_t tree_next_shown(uint16_t k)
{
    for (k = k == TREE_NONE ? TREE_NONE : s_tree.n[k].next; k != TREE_NONE && !tree_shown(&s_tree.n[k]); k = s_tree.n[k].next) {}
    return k;
}

/* The track starting at `first` (lv_flex's find_track_end): children taken until one would not fit a wrapping flow,
 * a grow child counting its minimum; at least one child a track. */
/* @cost O(children) per track; each child read once over all the tracks of a layout; bounded: tree_next_shown skips hidden children only */
static tree_track_t tree_track(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room)
{
    tree_track_t t = { .first = first, .end = TREE_NONE };
    bool wrap = r->flags & TF_WRAP;
    for (uint16_t k = first; k != TREE_NONE; k = tree_next_shown(k)) {
        const tree_node_t *q = &s_tree.n[k];
        int32_t min = f->row ? q->min_w : q->min_h, size = (q->flags & TF_GROW) ? min : f->row ? q->w : q->h;
        int32_t need = size + (t.n ? r->gap : 0);
        if (wrap && t.n && t.fixed + need > room) { t.end = k; break; }
        t.fixed += need;
        if (q->flags & TF_GROW) t.grow += q->grow;
        t.cross = LV_MAX(t.cross, f->row ? q->h : q->w);
        t.n++;
    }
    return t;
}

/* `fill` children share what is left of the track in whole pixels, the last taking what rounding left (patch 0010);
 * the track's length along the flow. */
/* @cost O(children) per track; bounded: tree_next_shown skips hidden children only */
static int32_t tree_grow_shares(const tree_node_t *r, const tree_flow_t *f, const tree_track_t *t, int32_t room)
{
    int32_t fixed = t->fixed;
    if (!t->grow) return fixed;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k))
        if (s_tree.n[k].flags & TF_GROW) fixed -= f->row ? s_tree.n[k].min_w : s_tree.n[k].min_h;   /* the minimum counted in fixed */
    int32_t left = LV_MAX(room - fixed, 0), share = left / (int32_t) t->grow, seen = 0;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k)) {
        tree_node_t *q = &s_tree.n[k];
        if (!(q->flags & TF_GROW)) continue;
        seen += q->grow;
        int32_t size = (uint32_t) seen == t->grow ? left : share * q->grow;
        left -= size;
        size = tree_bounded(q, f->row, size);
        if (f->row) q->w = (int16_t) size; else q->h = (int16_t) size;
    }
    (void) r;
    return room;
}

/* A child's place across its track: lv_flex.c centres on an even track. */
static int32_t tree_cross_offset(lv_flex_align_t cross, int32_t track, int32_t size)
{
    if (cross == LV_FLEX_ALIGN_CENTER) return (((track + 1) & ~1) - size) / 2;
    return cross == LV_FLEX_ALIGN_END ? track - size : 0;
}

/* One track placed: justify along the flow from `start`, each child across its track by `cross` at `track_at`. */
/* @cost O(children) per track; bounded: tree_next_shown skips hidden children only */
static void tree_place_track(const tree_node_t *r, const tree_flow_t *f, const tree_track_t *t, int32_t extent, int32_t start,
                             int32_t track_at, lv_flex_align_t cross)
{
    int32_t gap = 0;
    runs_place((lv_flex_align_t) r->justify, f->row ? f->cw : f->ch, extent, t->n, &start, &gap);
    gap += r->gap;
    for (uint16_t k = t->first; k != t->end; k = tree_next_shown(k)) {
        tree_node_t *q = &s_tree.n[k];
        int32_t place = track_at + tree_cross_offset(cross, t->cross, f->row ? q->h : q->w);
        q->x = (int16_t) (f->row ? start : place);
        q->y = (int16_t) (f->row ? place : start);
        start += (f->row ? q->w : q->h) + gap;
    }
}

/* The tracks' extent across the flow with the gaps between them, and how many there are. */
/* @cost O(children) per layout; as tree_track over the tracks; bounded: tree_track reads each child once over all tracks */
static int32_t tree_tracks_total(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room, int32_t *count)
{
    int32_t total = 0;
    for (uint16_t head = first; head != TREE_NONE;) {
        tree_track_t t = tree_track(r, f, head, room);
        total += t.cross + (*count ? r->gap : 0);
        (*count)++;
        head = t.end;
    }
    return total;
}

/* Every track placed in turn from `track_at`, the gap between them; the longest track's extent along the flow. */
/* @cost O(children) per layout; as tree_track, tree_grow_shares and tree_place_track over the tracks; bounded: each child is in one track */
static int32_t tree_place_tracks(const tree_node_t *r, const tree_flow_t *f, uint16_t first, int32_t room, int32_t start, int32_t track_at,
                                 int32_t track_gap, lv_flex_align_t cross)
{
    int32_t extent_max = 0;
    for (uint16_t head = first; head != TREE_NONE;) {
        tree_track_t t = tree_track(r, f, head, room);
        int32_t extent = t.grow ? tree_grow_shares(r, f, &t, room) : t.fixed;
        extent_max = LV_MAX(extent_max, extent);
        tree_place_track(r, f, &t, extent, start, track_at, cross);
        track_at += t.cross + track_gap;
        head = t.end;
    }
    return extent_max;
}

/* lv_flex's placement: the children broken into tracks (one unless `wrap`), the tracks placed across by `align`
 * (start when unstated, and start on a container hugging across its flow) with the gap between them, each child in its
 * track by `align` (centred when unstated, on lv_flex.c's even track), `justify` along the flow; a scroller's offset
 * applied. */
/* @cost O(children) per layout; the children walked twice, once per pass over the tracks; bounded: tree_track reads each child once a pass */
static void tree_place_flow(tree_node_t *r, const tree_flow_t *f)
{
    int32_t room = f->row ? f->cw : f->ch, cross_room = f->row ? f->ch : f->cw;
    bool unstated = r->align == 0xFF;
    lv_flex_align_t cross = unstated ? LV_FLEX_ALIGN_CENTER : (lv_flex_align_t) r->align;
    lv_flex_align_t tracks_place = unstated || (f->row ? r->h_spec : r->w_spec) == TS_HUG ? LV_FLEX_ALIGN_START : cross;
    int32_t count = 0;
    uint16_t first = r->first != TREE_NONE && tree_shown(&s_tree.n[r->first]) ? r->first : tree_next_shown(r->first);
    int32_t total = tree_tracks_total(r, f, first, room, &count);
    int32_t track_at = f->row ? f->cy : f->cx, track_gap = 0;
    runs_place(tracks_place, cross_room, total, count, &track_at, &track_gap);
    track_gap += r->gap;
    bool scrolls = r->flags & (f->row ? TF_SCROLL_X : TF_SCROLL_Y);
    int32_t start0 = (f->row ? f->cx : f->cy) - (scrolls ? r->scroll : 0);
    int32_t extent_max = tree_place_tracks(r, f, first, room, start0, track_at, track_gap, cross);
    if (scrolls) r->extent = (int16_t) extent_max;
}

/* @cost O(nodes) per layout; nodes = the record's subtree */
static void tree_layout(uint16_t at)
{
    tree_node_t *r = &s_tree.n[at];
    if (r->first == TREE_NONE) return;
    tree_flow_t f = tree_measure_kids(r);
    if (tree_flows_along(r, f.row)) tree_place_flow(r, &f);
    else tree_place_box(r, &f);
    for (uint16_t k = r->first; k != TREE_NONE; k = s_tree.n[k].next)
        if (tree_shown(&s_tree.n[k])) tree_layout(k);
}

/* @cost O(nodes x depth) per layout; as tree_layout and tree_measure */
static void tree_layout_all(void)
{
    tree_node_t *root = &s_tree.n[0];
    int32_t screen_w = lv_display_get_horizontal_resolution(NULL), screen_h = lv_display_get_vertical_resolution(NULL) - s_bar_inset;
    root->x = 0;
    root->y = 0;
    root->w = (int16_t) tree_measure(0, true, screen_w);    /* the root's own size against the screen; `fill` is the screen */
    root->h = (int16_t) tree_measure(0, false, screen_h);
    if (tree_floats(root)) tree_at_place(root, &(tree_flow_t) { .cw = screen_w, .ch = screen_h });   /* a root's box is the screen */
    tree_layout(0);
}

static void tree_area(const tree_node_t *r, lv_area_t *a)
{
    lv_area_set(a, r->x, r->y, r->x + r->w - 1, r->y + r->h - 1);
}
