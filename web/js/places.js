/* Where a screen takes a finger or a mouse, and whose stroke it is: the screen's or the page's that it stands in. The engine's own rule
 * (lumilang_tree_input_zone.inc, drag_slop() in lumilang_drag_math.h), told from the nodes the renderer lists, because the browser wants to know at the
 * finger's first move. The page is the screen's outermost scroller. No browser object is touched here. @req WEB-141
 *
 * A place: {name, x, y, w, h (panel pixels), tap, drag: null or {id: the drag node's, lock: "x" | "y" | null, slop, atPress: it sets its value as
 * the finger lands}, scrolls: is that drag a list the screen scrolls itself, pad, hit, outline, clip: the box its ancestors leave of it, where they
 * cut it, off: switched off, inside: the number of the place that holds it, names: of a place that is pressed on things of a 3D scene only
 * (`hit-items`), the boxes of the labels on it, moves: the way {lock, slop} a slider or an arc without a `bind` is moved: a finger still taps it, a
 * mouse drags it}. */

/** How far a finger may wander on a panel and still tap, in panel pixels: the engine's 2 mm. */
export const tapsWithin = (dpi) => Math.round((2 * dpi) / 25.4);

/** Within so many CSS pixels of the window's sides a finger moves the page, so nobody gets stuck on a panel as wide as a phone; only what hangs there itself keeps it. */
export const PAGE_EDGE = 32;

const inside = (points, x, y) => {
    let odd = false;
    for (let index = 0, last = points.length - 2; index < points.length; last = index, index += 2) {
        const [x1, y1, x2, y2] = [points[index], points[index + 1], points[last], points[last + 1]];
        if (y1 > y !== y2 > y && x < ((x2 - x1) * (y - y1)) / (y2 - y1) + x1) odd = !odd;
    }
    return odd;
};

/** The shapes of a place in panel pixels: [{points: [x, y, ...]} | {at: [x, y], radius: [x, y]}], or null for its box. */
export function shapesOf({ x, y, w, h, hit, outline }) {
    if (outline) return [{ points: outline.map((value, index) => value + (index % 2 ? y : x)) }];
    return hit?.map((piece) => {
        const [[kind, words]] = Object.entries(piece), across = (value) => x + (value * w) / 10000, down = (value) => y + (value * h) / 10000;
        if (kind === "poly") return { points: words.map((value, index) => (index % 2 ? down(value) : across(value))) };
        // A circle's radius is in hundredths of the shorter side, an ellipse's of each.
        const short = Math.min(w, h) / 10000;
        return { at: [across(words[0]), down(words[1])], radius: kind === "circle" ? [words[2] * short, words[2] * short] : [(words[2] * w) / 10000, (words[3] * h) / 10000] };
    }) ?? null;
}

function lands(place, x, y, pad) {
    // The engine grows what its ancestors leave of a place, not the place (tree_press_box).
    const { x: left, y: top, w: wide, h: high } = place.clip ?? place;
    if (x < left - pad || y < top - pad || x >= left + wide + pad || y >= top + high + pad) return false;
    const shapes = shapesOf(place);
    return !shapes || shapes.some(({ points, at, radius }) => (points ? inside(points, x + 0.5, y + 0.5) : ((x - at[0]) / radius[0]) ** 2 + ((y - at[1]) / radius[1]) ** 2 <= 1));
}

/** A drag on a list that scrolls: what the drag leaves is the list's, so together they may take both ways. */
const together = (drag, list) => (!list ? drag : !drag ? list : { ...drag, lock: drag.lock === list.lock ? drag.lock : null });

/** What a press at a panel pixel reaches: {tap: a place, drag: {lock, slop}, held: the place that drag is of, unless it is a list's}, each may be null. What is drawn there first, its pad only where nothing is. */
export function reached(places, x, y) {
    let here = places.filter((place) => lands(place, x, y, 0));
    const list = here.findLast((place) => place.scrolls);
    here = here.filter((place) => !place.scrolls);
    // One that holds another of them leaves the press to that one (tree_holds_candidate).
    const nearest = (list) => list.filter((place) => !list.some((other) => { let at = other.inside; while (at !== undefined && places[at] !== place) at = places[at].inside; return at !== undefined; })).reduce((best, place) => { const far = Math.hypot(place.x + place.w / 2 - x, place.y + place.h / 2 - y); return best && best.far < far ? best : { place, far }; }, null)?.place ?? null;
    if (!here.length) here = [nearest(places.filter((place) => place.pad && lands(place, x, y, place.pad)))].filter(Boolean);   // of pads one alone has it, whatever its kind
    const top = here.at(-1), held = nearest(here.filter((place) => place.drag)), drag = together(held?.drag, list?.drag) ?? null;
    return { tap: top?.tap ? nearest(here.filter((place) => place.tap)) : null, drag, held };
}

/** The mouse pointer (a CSS cursor) that says how a drag goes: along its one axis, or turned round or moved freely by hand. */
export const cursorOf = ({ lock, knob }) => (lock === "x" ? "ew-resize" : lock === "y" || knob ? "ns-resize" : "grab");

const WHOLE = 0.5;   // what covers more of the picture is the ground its things stand on

/** The mouse pointer over a panel pixel of a picture {places, width, height}: what a press there would do. A tap before a drag, but on the ground, where what
 * moves the whole picture says more. A list that scrolls keeps the arrow, and so does what is switched off. */
export function pointerAt({ places, width, height }, x, y) {
    const { tap, held } = reached(places, x, y), drags = held && !held.drag.off;
    // Where the things of a scene are seen only the engine knows: a name on one of them says that it is pressed, the rest of the scene promises nothing.
    if (places.some(({ names }) => names?.some((box) => x >= box.x && y >= box.y && x < box.x + box.w && y < box.y + box.h))) return "pointer";
    if (tap?.moves && !tap.off) return tap.moves.lock ? "pointer" : cursorOf(tap.moves);   // a slider without a `bind` is set by a tap too
    // A track that a tap sets and keeps (a slider; an absolute drag along x or y, released to keep: drag_lift_claims()) says so wherever the engine takes the press; dragging it shows its axis. A pad moved on both axes keeps the hand.
    if (drags && held.drag.taps && !tap) return "pointer";
    return tap && !tap.off && !tap.names && !(drags && tap.w * tap.h > width * height * WHOLE) ? "pointer" : drags ? cursorOf(held.drag) : "default";
}

/** What a stroke that went so far is: "wait" (still a tap), "take" (the drag's until the finger lifts) or "yield" (the page's). */
export function claim(drag, dx, dy, slop) {
    if (dx * dx + dy * dy < slop * slop) return "wait";
    if (!drag || (drag.lock === "x" && Math.abs(dy) > Math.abs(dx)) || (drag.lock === "y" && Math.abs(dx) > Math.abs(dy))) return "yield";
    return "take";
}

/** Of `places`, those that hang at a side of the window and keep their finger there: beside a small thing there is room to scroll. `box`: {left, width} of
 * the picture in the window, `wide`: the window's width, both in CSS pixels; `width`: the screen's in panel pixels. */
export const atSide = (places, box, wide, width) => places.filter(({ x, w }) => {
    const scale = box.width / width, left = box.left + x * scale, right = left + w * scale;
    return Math.max(PAGE_EDGE - left, right - (wide - PAGE_EDGE)) > (right - left) / 3;
});

/** Whether a finger that lands at `x` in the window, `at` on the screen, moves the page whatever the screen drags there. */
export function atPageEdge(places, box, wide, width, x, at) {
    if (x >= PAGE_EDGE && x <= wide - PAGE_EDGE) return false;
    return !atSide(places.filter(({ drag }) => drag), box, wide, width).some((place) => at[0] >= place.x && at[0] < place.x + place.w && at[1] >= place.y && at[1] < place.y + place.h);
}

/** What the browser may still do with a finger that lands on a dragged place. */
export const touchAction = (place, places) => actionOf(together(place.drag, places.findLast((list) => list.scrolls && list !== place && list.x <= place.x && list.y <= place.y && list.x + list.w >= place.x + place.w && list.y + list.h >= place.y + place.h)?.drag));
const actionOf = ({ lock }) => ({ x: "pan-y pinch-zoom", y: "pan-x pinch-zoom" }[lock] ?? "pinch-zoom");

const MM = { mm: 1, cm: 10, in: 25.4 };
const length = (value, dpi) => { const found = /^([\d.]+)(mm|cm|in|px)?$/.exec(String(value)); return found ? (found[2] in MM ? Math.round((found[1] * MM[found[2]] * dpi) / 25.4) : Number(found[1])) : null; };

/** What each part of a drag sets: the state's key, its ends, whether it grows leftwards or upwards, whether it springs back when let go, and whether it comes round, and at
 * which angles a turn ends. `held`: the value is where the finger is, and not as far as it went. A knob is a height the value follows upwards. */
const goesOf = (drag, parts, within, knob) => ({ held: !knob && drag.mode !== "relative", ...Object.fromEntries(parts.map((part) => {
    const { set, min, max, rest, direction, "min-angle": from, "max-angle": to } = drag[part];
    return [knob ? "y" : part, { key: within + set, min, max, back: knob || direction === "to-top" || direction === "to-left", rests: rest !== undefined, comes: drag[part].cyclic === true, from, to }];
})) });

/** Every node of a document in the order it is drawn, a component's once for each place it is used: `hear(node, the start of its name)`. */
function eachNode(document, hear) {
    const visit = (node, within = "", depth = 0) => {
        if (!node || typeof node !== "object") return;
        const component = document.components?.[node.type];
        if (component && depth < 8) visit(component.root, node.id ? `${within}${node.id}.` : within, depth + 1);   // one that holds itself ends here; the renderer refuses it
        hear(node, within);
        for (const child of Object.values(node)) visit(child, within, depth);
    };
    visit(document.root);
}

/** The drags of a document in the order they are drawn: the renderer lists the nodes, but not a drag's axis, its slop or its pad. A component's are
 * there once for each place it is used, named as the renderer names them: <instance>.<node>. */
export function dragsOf(document, dpi) {
    const drags = [];
    eachNode(document, (node, within) => {
        if (node.drag && typeof node.drag === "object" && !Array.isArray(node)) {
            const parts = ["x", "y", "angle", "radius"].filter((part) => node.drag[part]);
            const knob = parts.length === 1 && parts[0] === "angle" && node.drag.angle.gesture !== "circle";   // an angle part that does not circle is dragged up and down; with a slop of 0 its first move may go to any side
            drags.push({ id: within + (node.id ?? ""), lock: knob ? (length(node.drag.slop, dpi) === 0 ? null : "y") : parts.length === 1 && "xy".includes(parts[0]) ? parts[0] : null, round: !knob && parts.includes("angle"), knob, goes: goesOf(node.drag, parts, within, knob), taps: parts.length === 1 && "xy".includes(parts[0]) && node.drag.mode !== "relative" && (node.drag.release ?? "keep") === "keep", atPress: node.drag.start === "press", slop: Math.max(knob ? 1 : 0, length(node.drag.slop, dpi) ?? tapsWithin(dpi)), pad: length(node.zone?.pad ?? node.drag.zone?.pad, dpi) });
        }
        else if (node.bind && (node.type === "slider" || node.type === "arc")) {   // a slider goes along its longer side, an arc round it unless it says vertical
            const knob = node.type === "arc" && node.bind.gesture === "vertical";
            drags.push({ id: within + (node.id ?? ""), lock: knob ? "y" : null, bound: true, taps: node.type === "slider", long: node.type === "slider", slop: tapsWithin(dpi), pad: length(node.zone?.pad, dpi) });
        }
    });
    return drags;
}

/** How far round itself each thing that is tapped answers, where its document says so: the renderer lists it for shaped ones only. {the renderer's name: panel pixels}. */
export function padsOf(document, dpi) {
    const pads = {};
    eachNode(document, (node, within) => { if (node.id && !node.drag && node.zone?.pad !== undefined) pads[within + node.id] = length(node.zone.pad, dpi); });
    return pads;
}

/** The names of the boxes that are pressed on things of a 3D scene only: the renderer lists such a box whole. */
export function onThings(document) {
    const names = new Set();
    eachNode(document, (node, within) => { if (node.id && node["hit-items"]) names.add(within + node.id); });
    return names;
}

/** What two boxes have in common. */
const shared = (one, other) => { const x = Math.max(one.x, other.x), y = Math.max(one.y, other.y); return { x, y, w: Math.min(one.x + one.w, other.x + other.w) - x, h: Math.min(one.y + one.h, other.y + other.h) - y }; };

/** How far a slider's knob stands out of its bar, in panel pixels: tree_knob_reach(), the same on every board. */
const KNOB_OUT = 5;

/** The places of the renderer's list (its lines "@@W {...}"), in the order they are drawn. `drags`: dragsOf the document; `density`: 2 where the list counts in
 * finer pixels, two for one of the panel's; `pads`: padsOf the document; `things`: onThings of it. */
export function placesIn(text, drags, dpi, density = 1, pads = {}, things = new Set()) {
    const places = [], above = [], around = [], left = [...drags], least = Math.round((6 * dpi) / 25.4);
    let away = Infinity, scrimmed = null;
    for (const [, line] of text.matchAll(/^@@W (.*)$/gm)) {
        let node;
        try { node = JSON.parse(line); } catch { continue; }
        if (node.depth > away) { if (node.drag) take(node.name); continue; }   // in a view that is put away: the renderer says so of the view only
        away = node.hidden ? node.depth : Infinity;
        // A sheet over the picture: nothing under its scrim takes a finger, the scrim itself only where a tap beside the sheet closes it, and the sheet, the row after, only by what is on it.
        const scrim = node.note?.startsWith("layer scrim: modal"), sheet = !scrim && scrimmed === node.depth, inert = sheet || (scrim && !node.note.includes("tap outside"));
        if (scrim) places.length = around.length = 0;
        scrimmed = scrim ? node.depth : null;
        const { name, hit } = node, slides = node.type === "slider", [x, y, w, h] = [node.x, slides ? node.y - KNOB_OUT * density : node.y, node.w, slides ? node.h + 2 * KNOB_OUT * density : node.h].map((value) => value / density), off = node.enabled === false || inert, outline = node.outline?.map((value) => value / density), tap = !!(node.emit || node.emit_hold || (node.clickable && !node.drag && !node.scroll));   // a tap may only set a value of the panel's own
        while (around.length && around.at(-1).depth >= node.depth) around.pop();
        const box = around.at(-1)?.box, seen = box ? shared(box, { x, y, w, h }) : { x, y, w, h }, cut = seen.w !== w || seen.h !== h;
        around.push({ depth: node.depth, box: seen, place: around.at(-1)?.place });
        const ways = [..."xy"].filter((way) => node[`scroll_${way}_max`] > 0);   // only a list longer than its box
        if (ways.length && !node.hidden && w >= 1 && h >= 1) places.push({ name, x, y, w, h, tap: false, scrolls: true, drag: { lock: ways.length === 1 ? ways[0] : null, slop: tapsWithin(dpi) }, pad: 0, ...(cut && { clip: seen }) });
        // A finger on a thing drags what it hangs from too.
        while (above.length && above.at(-1).depth >= node.depth) above.pop();
        const own = node.drag ? { ...take(name), off } : null, drag = own ?? above.at(-1)?.drag ?? null;
        if (own && node.clickable && !node.hidden) above.push({ depth: node.depth, drag: own });
        if (node.type === "label" && !node.hidden) places[around.at(-1).place]?.names?.push({ x, y, w, h });
        if (!node.clickable || node.hidden || !(tap || own)) continue;
        if (seen.w < 1 || seen.h < 1) continue;
        const pad = hit || outline ? (node.pad ?? 0) / density : own?.pad ?? pads[name] ?? (node.type === "toggle" ? 0 : Math.max(0, Math.ceil((least - Math.min(w, h)) / 2)));
        const moves = !node.drag && (slides || (node.type === "arc" && node.emit_change)) && { lock: !slides ? null : node.w >= node.h ? "x" : "y", slop: tapsWithin(dpi) };
        const inside = sheet ? 0 : around.at(-1).place;
        around.at(-1).place = places.length;
        places.push({ name, x, y, w, h, tap, hold: !!node.emit_hold, drag: drag && { id: drag.id, lock: drag.long ? (node.w >= node.h ? "x" : "y") : drag.lock, slop: drag.slop, atPress: !!drag.atPress, knob: !!drag.knob, taps: !!drag.taps, goes: drag.goes, ...(drag.off && { off: true }) }, round: !!drag?.round, pad, ...(moves && { moves }), ...(cut && { clip: seen }), ...(off && { off }), ...(inside !== undefined && { inside }), ...(hit && { hit }), ...(outline && { outline }), ...(things.has(name) && { names: [] }) });
    }
    return places;
    function take(name) {
        const named = left.findIndex((drag) => drag.id === name), index = named >= 0 ? named : left.findIndex((drag) => !drag.id || drag.id.endsWith("."));   // one without an id has a name of the renderer's
        return (index >= 0 && left.splice(index, 1)[0]) || { lock: null, slop: tapsWithin(dpi), pad: null };
    }
}
