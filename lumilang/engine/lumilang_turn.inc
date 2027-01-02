#pragma once
/* A dragged value moved in steps by a key or a knob: it reads, writes and reports through the drag's own state and
 * functions, so the host hears what a finger's release sends. A finger down and a turn never share the state: a press
 * ends the turn first (turn_release()), and a turn under a finger moves nothing. A part of lumilang.c. @req UI-100 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static bool s_knob_on;     /* the board has a knob (lumilang_focus_knob()); without one its keys move what they always did */
static bool knob_on(void) { return LUMILANG_KNOB && s_knob_on; }
/* The record whose value a knob moved and has not sent: a state from the host leaves it. `said`: the value the host holds. */
static struct { const void *tree; int32_t said; uint16_t record; } s_turned;
static bool s_turn_held;       /* a step was written and its release not yet */
static uint32_t s_turn_server; /* the host's value of the held key as the turn began (local_t.server) */

/* The one part of a drag node, or the control's `bind`, that steps can move, as its place in PARTS; -1 for two parts, a
 * radius, or a drag whose release puts the value back. */
/* @cost O(parts) per node; parts <= 5, the rows of PARTS */
static int turn_part(lumiv_t node)
{
    if (!LUMILANG_DRAG) return -1;   /* the part is left out */
    lumiv_t cfg = lumiv_get(node, LUMIK_DRAG), release = lumiv_get(cfg, LUMIK_RELEASE);
    int ends = lumiv_is_str(release) ? lumiv_vocab(release) : LUMIVV_KEEP, found = -1;
    if (ends != LUMIVV_KEEP && ends != LUMIVV_FLING) return -1;
    for (int i = 0; i < (int) (sizeof PARTS / sizeof PARTS[0]); i++) {
        if (!lumiv_ok(lumiv_get(PARTS[i].kind == DRAG_BIND ? node : cfg, PARTS[i].key))) continue;
        if (found >= 0 || PARTS[i].kind == DRAG_RADIUS) return -1;
        found = i;
    }
    return found;
}

/* The step of a part that states none: a twentieth of its range, and on one at least two wide a whole number. */
static float turn_step(const drag_axis_t *axis)
{
    float span = axis->max - axis->min, step = span / 20.0f;
    return span >= 2.0f ? LV_MAX(1.0f, lumilang_round_float_whole(step)) : step;
}

/* The node's part made the one steps move; false when it has none or a finger is on a drag. What was open before is over by
 * then (knob_before()). */
/* @cost O(bytes) per edit; as drag_axis_read and set_key */
static bool turn_open(uint16_t node, uint16_t scope)
{
    lumiv_t at = lumiv_at_scope(s_doc_owned, node, scope);
    int index = s_drag.owner ? -1 : turn_part(at);
    if (index < 0) return false;
    lumiv_t part = lumiv_get(PARTS[index].kind == DRAG_BIND ? at : lumiv_get(at, LUMIK_DRAG), PARTS[index].key), set = lumiv_get(part, PARTS[index].set);
    unsigned length = 0;
    const char *name = lumiv_is_str(set) ? lumiv_span(set, &length) : NULL;
    if (!name || !set_key(set.s, name, length, s_drag.keys[0], sizeof s_drag.keys[0])) return false;
    drag_axis_t *axis = &s_drag.axis[0];
    drag_axis_read(lumiv_none(), part, DRAG_X, 1, 1, axis);   /* its range and step: no finger reads its geometry */
    if (!(axis->step > 0.0f)) axis->step = turn_step(axis);
    s_drag.key[0] = s_drag.keys[0];
    s_drag.node = node;
    s_drag.fs = scope;
    s_drag.n = 1;
    return true;
}

/* The host's value of the held key, as its signature. */
/* @cost O(keys) per call; as local_find */
static uint32_t turn_server(void)
{
    const local_t *local = local_find(s_drag.key[0], (unsigned) strlen(s_drag.key[0]));
    return local ? local->server : 0;
}

/* The open value `steps` steps on, held to its range (a cyclic one runs round); with `wraps` a step past the top is the
 * bottom. Every node reading the key follows at once, as under a finger. */
/* @cost O(locals + fp x names + groups x shapes x ptx x instr) per turn; as drag_part_start and drag_write */
static void turn_by(int steps, bool wraps)
{
    const drag_axis_t *axis = &s_drag.axis[0];
    if (!s_turn_held) {   /* from the value now: the server may have moved it since */
        ctx_t context = screen_ctx(0);
        drag_part_start(0, &context);
        s_turn_server = turn_server();
        s_turn_held = true;
    }
    float to = wraps && steps > 0 && s_drag.v[0] >= axis->max ? axis->min : drag_keep(axis, drag_snap(axis, s_drag.v[0] + (float) steps * axis->step));
    if (to == s_drag.v[0]) return;
    s_drag.v[0] = to;
    drag_write(true);
}

/* The steps are over: the value is released and reported as a finger's lift does, also back where it began when the host moved it meanwhile, or with `commit` off put back. */
/* @cost O(locals + depth x sheets + fp x names + groups x shapes x ptx x instr) per release; as drag_report and drag_write */
static void turn_release(bool commit)
{
    if (!LUMILANG_KNOB || !s_turn_held) return;
    s_turn_held = false;
    if (commit) {
        if (s_drag.v[0] != s_drag.v0[0] || s_turn_server != turn_server()) drag_report(drag_verb(drag_node(), LUMIK_DRAG_END), s_drag.key[0], s_drag.v[0]);
        drag_write(false);
        return;
    }
    drag_put_back(s_drag.key[0], s_drag.before[0]);
    local_repaint(false, true);
}
