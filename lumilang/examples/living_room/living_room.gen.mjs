/* living_room: a living room seen from the front as vector shapes, with three pendant lamps and two roller blinds you control.
 *
 * State (the keys a Home Assistant light and cover would bind): lamp1..lamp3 are 1 (on) or 0 (off); blind_w (window) and blind_d (door)
 * are the percent closed, 0 open to 100 shut. A tap on a lamp reports `light.toggle` for its id; a drag on a blind reports `cover.set`.
 * The picture is 100 x 100 stage units, so it scales to any panel; the lamps' 8 mm touch boxes and the blinds' drag boxes are the controls.
 * Time of day comes from the panel's own clock, the global g.time.hour: a few existing shapes change class, nothing is swapped;
 * the sun on the floor follows the blinds.
 * Pure ES2020: no clock, randomness, file or environment, the same bytes on every call. */

// Tunable layout: where the two blinds' openings are, and the three lamps (x, and the top of the cage), in stage units.
const WINDOW = { x0: 10, x1: 32.8, y0: 13.7, y1: 39 };
const DOOR = { x0: 47.6, x1: 70, y0: 17.6, y1: 53 };
const LAMPS = [{ x: 52, top: 20.5 }, { x: 66, top: 18 }, { x: 80, top: 19 }];
const LAMP_TOUCH = "8mm"; // a finger's width, so the three boxes (14 units apart) stay apart on the smallest panel
const DEFAULT_STATE = { lamp1: 0, lamp2: 0, lamp3: 0, blind_w: 55, blind_d: 45 };
// Further readings, drawn as `living_room-<case>.state.json`.
const CASES = {
  evening: { lamp1: 1, lamp2: 1, lamp3: 1, blind_w: 50, blind_d: 50 },
  open: { lamp1: 0, lamp2: 0, lamp3: 0, blind_w: 0, blind_d: 0 },
  shut: { lamp1: 1, lamp2: 1, lamp3: 1, blind_w: 100, blind_d: 100 },
};

// The panel's clock: g.time.hour, default 13 (what a panel shows before its clock has synced). `slot` is the group's binding, computed once.
const GLOBALS = { "g.time.hour": 13 };
const SLOT = "floor((g.time.hour + 19) % 24 / 6)"; // 0 morning 5-10, 1 day 11-16, 2 evening 17-22, 3 night 23-4
// A class list that adds `cls` while the slot compares so: later entries win on what they name.
const bySlot = (base, ...picks) => [base, ...picks.map(([cmp, n, cls]) => ({ $: "slot", [cmp]: n, then: cls }))];

export const id = "living_room";
export const title = "Living room";
export const params = {};

const r2 = (n) => Math.round(n * 100) / 100;

// ---- shape helpers: every shape is a polygon, line or ellipse in stage units, styled by its class ----
const poly = (cls, pts) => ({ type: "polygon", class: cls, points: pts.map((q) => (Array.isArray(q) ? [r2(q[0]), r2(q[1])] : q)) });
const rect = (cls, x0, y0, x1, y1) => poly(cls, [[x0, y0], [x1, y0], [x1, y1], [x0, y1]]);
const line = (cls, pts) => ({ type: "line", class: cls, points: pts });
// A box is an ellipse or rounded rectangle by its class; sizes are whole percents.
const blob = (cls, cx, cy, w, h, extra) => ({ type: "box", class: cls, at: [r2(cx), r2(cy)], width: `${Math.max(1, Math.round(w))}%`, height: `${Math.max(1, Math.round(h))}%`, ...(extra || {}) });
// A class that depends on a lamp: `on` while it is 1, `off` otherwise.
const lit = (key, on, off) => [{ $: key, eq: 1, then: on, else: off }];

// ---- the room: ceiling, walls, floor, what lies on the floor, and the sun on it ----
function shell(S) {
  S.push(rect("ceiling", 0, 0, 100, 8));
  S.push(rect("wall", 0, 7, 100, 56));
  S.push(poly("wall_side", [[82, 7.5], [100, 0], [100, 72], [82, 56]]));
  S.push(poly("wall_side", [[0, 6], [4.5, 7], [4.5, 56], [0, 58]]));
  S.push(poly("floor", [[0, 55], [82, 55], [100, 72], [100, 100], [0, 100]]));
  S.push(line("skirting", [[4.5, 55.3], [82, 55.3]]));
  // a zigzag rug under the sofa corner, and a mat in front of the glazed door: surfaces the sun shows on in every theme
  S.push(poly("rug", [[0, 54], [24, 54], [30, 77], [0, 77]]));
  for (let x = 2; x < 26; x += 5) S.push(poly("rug_mark", [[x, 74], [x + 2.5, 70], [x + 5, 74]]));
  S.push(poly("rug", [[DOOR.x0 - 1, 55.6], [DOOR.x1 + 1, 55.6], [DOOR.x1 + 3, 66], [DOOR.x0 - 3, 66]]));
  // Paint order: light on the floor after the rugs, before anything standing on them, or it covers the furniture.
  S.push(beam(WINDOW, "blind_w", 55.5, 20));
  S.push(beam(DOOR, "blind_d", 55.5, 10));
}

// ---- the window: frame, glass with a garden, a row of plants on the sill, a radiator below ----
function windowWithPlants(S) {
  const W = WINDOW, mid = r2((W.x0 + W.x1) / 2);
  S.push(rect("frame", W.x0 - 1, W.y0 - 1.6, W.x1 + 1, W.y1 + 1.2));
  S.push(rect(SKY, W.x0, W.y0, W.x1, W.y1));
  S.push(poly("garden", [[W.x0, 31], [16, 28], [22, 30], [27, 27.5], [W.x1, 29], [W.x1, W.y1], [W.x0, W.y1]]));
  S.push(line("mullion", [[mid, W.y0], [mid, W.y1]]));
  // [x, leaf height] per plant; the pots alternate in two colours.
  [[12, 2.6], [15.5, 2.2], [19, 2.8], [23, 3.2], [26.5, 2.2], [30.5, 2.4]].forEach((a, i) => {
    S.push(blob("leaf", a[0], 37.4 - a[1] / 2, 3.2, a[1] * 2.2));
    S.push(blob(i % 2 ? "pot_a" : "pot_b", a[0], 38.2, 1.8, 2.4));
  });
  S.push(rect("sill", W.x0 - 1.5, W.y1, W.x1 + 1.5, 40.6));
  S.push(rect("radiator", 16, 42.2, 31, 49.6));
  for (let x = 17.5; x < 31; x += 1.5) S.push(line("rad_rib", [[r2(x), 42.8], [r2(x), 49]]));
}

// The sky through the glass: blue by day, warm at dusk, dusky at night.
const SKY = bySlot("glass", ["eq", 2, "glass_dusk"], ["eq", 3, "glass_night"]);

// ---- wall furniture between the two openings: a clock and a mirror ----
function clockAndMirror(S) {
  S.push(blob("clock", 38.4, 16.4, 4, 6));
  S.push(line("hands", [[38.4, 14.6], [38.4, 16.4], [39.4, 17.2]]));
  S.push(rect("mirror_frame", 35.9, 23.5, 41.9, 46));
  S.push(rect("mirror", 36.7, 24.6, 41.1, 44.9));
}

// ---- the glazed door: frame, glass with a garden, two bars ----
function door(S) {
  const D = DOOR;
  S.push(rect("frame", 45.9, 15.2, 71.6, 55.3));
  S.push(rect(SKY, D.x0, D.y0, D.x1, D.y1));
  S.push(poly("garden", [[D.x0, 42], [55, 40], [62, 41.5], [D.x1, 39.5], [D.x1, D.y1], [D.x0, D.y1]]));
  S.push(line("frame_bar", [[54.5, D.y0], [54.5, D.y1]]));
  S.push(line("frame_bar", [[62.3, D.y0], [62.3, D.y1]]));
}

// A roller blind over opening `b`: the cloth grows from the roller at the top by `key` percent; `y` is an expression of the state.
function blind(S, key, b, roll) {
  const k = r2((b.y1 - b.y0) / 100), edge = `${b.y0} + ${key} * ${k}`;
  S.push(poly("cloth", [[b.x0, b.y0], [b.x1, b.y0], { x: b.x1, y: { expr: edge } }, { x: b.x0, y: { expr: edge } }]));
  S.push(line("rail", [{ x: b.x0, y: { expr: edge } }, { x: b.x1, y: { expr: edge } }]));
  S.push(rect("roller", b.x0 - 0.6, roll - 1.2, b.x1 + 0.6, roll + 0.4));
}

// ---- a floor lamp beside the window: not a control, it comes on by itself from the evening ----
function floorLamp(S) {
  S.push(blob("glow_far", 26.6, 31, 20, 30, { hidden: { $: "slot", lt: 2 } }));
  S.push(line("lamp_stand", [[26, 25], [26, 52]]));
  S.push(rect("lamp_foot", 24.5, 51.6, 27.5, 52.6));
  S.push(poly(bySlot("lamp_hood", ["ge", 2, "hood_lit"]), [[25.4, 18.5], [27.6, 18.5], [29.6, 25], [23.6, 25]]));
}

// The sun through an opening, on the floor in front of it: as wide as the opening, as deep as its blind is open (`key` is percent
// closed), fading into the floor; low and warm in the evening, gone at night; a shut blind leaves it no height. One box; a drag
// on the blind moves its far edge.
function beam(o, key, top, deep) {
  const open = `(100 - ${key})`;
  return { type: "box", class: bySlot("beam", ["eq", 2, "beam_low"]), hidden: { $: "slot", eq: 3 },
    at: { x: r2((o.x0 + o.x1) / 2), y: { expr: `${top} + ${open} * ${r2(deep / 200)}` } }, width: `${Math.round(o.x1 - o.x0)}%`,
    height: { expr: `${open} * ${r2(deep / 100)}%` } };
}

// ---- left of the room: sofa with a blanket, coffee table, dog bed ----
function sofaCorner(S) {
  S.push(poly("sofa", [[0, 37], [6, 37.5], [22, 40.5], [22, 46.5], [0, 46.5]]));
  S.push(poly("blanket", [[4, 38.5], [8, 34], [12, 37], [11, 43], [5, 43]]));
  S.push(poly("sofa_seat", [[0, 46], [23, 46], [23, 51.5], [0, 54]]));
  S.push(poly("sofa", [[0, 47], [6, 47], [6.5, 61], [0, 62]]));
  S.push(rect("table_wood", 5, 49.7, 22.7, 52));
  S.push(rect("leg", 5.4, 52, 6.2, 69));
  S.push(rect("leg", 21.4, 52, 22.2, 64));
  S.push(rect("shelf", 6, 61, 21.5, 62.4));
  S.push(blob("pink_box", 9, 51.6, 3.5, 4.8));
  S.push(poly("dog_bed", [[30.5, 52], [46, 52.5], [46, 61], [31, 60]]));
  S.push(poly("dog_bed_in", [[33, 52.6], [44.5, 53], [44.5, 55.6], [33.2, 55.2]]));
}

// ---- right of the room: a stack of colourful foam tiles, a side table, two chairs ----
function rightSide(S) {
  S.push(rect("leg", 78, 45, 84, 58));
  [["warn", 41.5], ["water", 44.7], ["heat", 47.9], ["water", 51.1], ["grass", 54.3], ["warn", 57.5], ["danger", 60.7]].forEach((a) => S.push(blob(`toy_${a[0]}`, 87, a[1], 8.5, 3.2)));
  S.push(rect("side_table", 84, 59, 100, 63));
  S.push(poly("chair_a", [[50.5, 54], [52, 52], [62, 52], [64, 54.5], [64, 63], [50, 63]]));
  S.push(poly("chair_b", [[70, 59.5], [72, 57.5], [83, 57.8], [85, 60], [85, 64], [70, 64]]));
}

// ---- foreground: the big table seen from above, baskets, a bottle, a high chair with a jacket over it ----
function foreground(S) {
  S.push(poly("table_top", [[39.5, 61.4], [78, 62.5], [100, 67.5], [100, 95.5], [27.8, 83.1]]));
  S.push(poly("table_edge", [[27.8, 83.1], [100, 95.5], [100, 98.2], [28.2, 85.6]]));
  S.push(rect("leg", 41.5, 85.8, 44.8, 100));
  S.push(rect("basket", 46.5, 59.5, 61.5, 69.5));
  S.push(poly("basket", [[72, 66], [87, 66], [89.5, 79], [74, 80.5]]));
  S.push(rect("bottle", 67.6, 59, 69.6, 67.6));
  // one thing on the table that changes with the time: a cup in the morning, a book from the evening, nothing by day
  S.push({ type: "box", class: bySlot("cup", ["ge", 2, "book"]), at: [56, 76], hidden: { $: "slot", eq: 1 } });
  S.push(poly("high_chair", [[24, 64], [29.5, 62], [33, 72], [35, 100], [27, 100], [26, 80]]));
  S.push(poly("jacket", [[19, 70], [21, 60], [27, 55], [35, 54.5], [39, 59], [40, 68], [35, 70], [29, 67], [24, 73]]));
}

// One pendant lamp: its glow (hidden while off), cord, wire cage and bulb; returns its tap box.
function pendant(S, i, L) {
  const key = `lamp${i + 1}`, x = L.x, t = L.top, h = 13, w = 4.2;
  S.push(blob("glow_far", x, t + 7, 22, 34, { hidden: { $: key, eq: 0 } }));
  S.push(blob("glow_near", x, t + 8, 11, 17, { hidden: { $: key, eq: 0 } }));
  S.push(line("cord", [[x, 0], [x, t]]));
  S.push(poly(lit(key, "cage_on", "cage_off"), [[x - 1, t], [x + 1, t], [x + w, t + h * 0.55], [x, t + h], [x - w, t + h * 0.55]]));
  S.push(line(lit(key, "wire_on", "wire_off"), [[x - w, t + h * 0.55], [x, t + 1], [x + w, t + h * 0.55]]));
  S.push(blob(lit(key, "bulb_on", "bulb_off"), x, t + h * 0.5, 2, 5));
  return { _comment: "tap the lamp to switch it", _role: "target", type: "box", id: key, class: "hit", at: [x, r2(t + h / 2)], width: LAMP_TOUCH, height: LAMP_TOUCH, on: { tap: "light.toggle" } };
}

// A drag box over an opening: dragging down closes the blind (percent closed grows), up opens it; it reports once on release.
function dragBox(key, x0, x1, y0, y1) {
  return {
    _comment: "drag down closes, up opens", _role: "target", type: "box", id: key, class: "hit",
    at: [r2((x0 + x1) / 2), r2((y0 + y1) / 2)], width: `${Math.ceil(x1 - x0)}%`, height: `${Math.ceil(y1 - y0)}%`,
    drag: { mode: "relative", slop: "1mm", y: { set: key, min: 0, max: 100, step: 1, direction: "to_bottom", travel: "25mm" } },
    on: { drag_end: "cover.set" },
  };
}

// The percent closed, as a small chip under a blind.
function chip(key, x, y) {
  return {
    _comment: "percent closed, read out under the blind", _role: "reading", type: "row", class: "chip", at: [x, y], width: "hug", height: "hug", padding: "0.6mm", gap: 0,
    children: [{ type: "label", id: `${key}_pct`, class: "chip_txt", text: { $: key, min: 0, max: 100, step: 1 } }, { type: "label", class: "chip_txt", text: "%" }],
  };
}

const edge = { stroke_color: "bg", stroke_width: 1 };
const fill = (c, more) => ({ fill_color: c, ...(more || {}) });
const solid = (c, more) => ({ background_color: c, border_width: 0, ...(more || {}) });

// Every class the shapes name: fills and strokes are theme colour names, so the room follows the theme.
function classes() {
  const c = {
    hit: { background_color: "fg", background_opacity: 0, border_width: 0, border_radius: "1.5mm", while: [{ state: "pressed", background_opacity: 18, duration: [0, 120] }] },
    chip: { background_color: "bg", background_opacity: 70, border_radius: "1mm", border_width: 0 }, chip_txt: { font: "caption", color: "fg" },
    ceiling: fill("surface_2"), wall: fill("surface_3"), wall_side: fill("surface_2"), floor: fill("accent_container"),
    skirting: { stroke_color: "outline", stroke_width: 1 },
    frame: fill("muted"), glass: fill("cool"), garden: fill("grass"), mullion: { stroke_color: "muted", stroke_width: 2 }, frame_bar: { stroke_color: "muted", stroke_width: 3 },
    // time of day: the sky by slot, the sun through each opening (low and warm in the evening), the lit floor lamp, the cup that is a book from the evening
    glass_dusk: fill("heat"), glass_night: fill("shade"),
    beam: { background_color: "light", gradient_to: "outline", gradient_direction: "to_bottom", background_opacity: 55, border_width: 0 },
    beam_low: { background_color: "heat" },
    hood_lit: fill("light", edge),
    cup: solid("fg", { width: "3%", height: "5%", border_radius: "0.8mm" }), book: solid("water", { width: "7%", height: "3%", border_radius: "0.3mm", border_color: "fg", border_width: 1 }),
    cloth: fill("on_accent_container"), rail: { stroke_color: "outline", stroke_width: 2 }, roller: fill("fg"),
    leaf: solid("grass", { border_radius: 256 }), pot_a: solid("danger", { border_radius: "0.5mm" }), pot_b: solid("muted", { border_radius: "0.5mm" }),
    sill: fill("muted"), radiator: fill("muted"), rad_rib: { stroke_color: "outline", stroke_width: 1 },
    clock: solid("fg", { border_radius: 256, border_color: "bg", border_width: 2 }), hands: { stroke_color: "bg", stroke_width: 1 },
    mirror_frame: fill("warn"), mirror: fill("surface_2"),
    lamp_stand: { stroke_color: "bg", stroke_width: 2 }, lamp_foot: fill("bg"), lamp_hood: fill("outline", edge),
    rug: fill("outline"), rug_mark: fill("muted"), blanket: fill("water"), sofa: fill("surface_1", { stroke_color: "outline", stroke_width: 1 }), sofa_seat: fill("bg", { stroke_color: "outline", stroke_width: 1 }),
    table_wood: fill("accent"), leg: fill("bg"), shelf: fill("bg"), pink_box: solid("danger", { border_radius: "0.5mm" }),
    dog_bed: fill("surface_2", edge), dog_bed_in: fill("outline"), side_table: fill("muted"),
    chair_a: fill("heat", edge), chair_b: fill("outline", edge),
    table_top: fill("accent", edge), table_edge: fill("heat"), basket: fill("muted", { stroke_color: "outline", stroke_width: 1 }), bottle: fill("fg"),
    high_chair: fill("surface_1"), jacket: fill("on_accent_container", edge),
    cord: { stroke_color: "bg", stroke_width: 1 },
    cage_off: fill("accent_container", { stroke_color: "accent", stroke_width: 1 }), cage_on: fill("light", { stroke_color: "warn", stroke_width: 1 }),
    wire_off: { stroke_color: "accent", stroke_width: 1 }, wire_on: { stroke_color: "warn", stroke_width: 1 },
    bulb_off: solid("outline", { border_radius: 256 }), bulb_on: solid("fg", { border_radius: 256 }),
    glow_far: solid("light", { border_radius: 256, background_opacity: 10 }), glow_near: solid("light", { border_radius: 256, background_opacity: 22 }),
  };
  ["warn", "water", "heat", "grass", "danger"].forEach((k) => { c[`toy_${k}`] = solid(k, { border_radius: "1mm" }); });
  return c;
}

// A class one node uses is that node's `style` instead (UI-52): fold every plainly named, single-use class into its node.
function inlineSingleUse(doc) {
  const plain = {}, kept = new Set();
  const walk = (v, key) => {
    if (Array.isArray(v)) { if (key === "class") JSON.stringify(v).replace(/"(?:then|else)":"([^"]+)"/g, (_, n) => kept.add(n)); v.forEach((x) => walk(x)); return; }
    if (v === null || typeof v !== "object") return;
    if (typeof v.class === "string") (plain[v.class] = plain[v.class] || []).push(v);
    Object.entries(v).forEach(([k, x]) => walk(x, k));
  };
  walk(doc.root);
  for (const [name, nodes] of Object.entries(plain)) {
    if (nodes.length !== 1 || kept.has(name) || !doc.classes[name]) continue;
    const node = nodes[0];
    const rest = Object.entries(node).map(([k, x]) => (k === "class" ? ["style", doc.classes[name]] : [k, x]));
    Object.keys(node).forEach((k) => delete node[k]);
    Object.assign(node, Object.fromEntries(rest));
    delete doc.classes[name];
  }
  return doc;
}

/** @returns {{document: object, state: object, cases: Record<string, object>}} */
export function run() {
  const S = []; // the shapes, back to front
  shell(S);
  windowWithPlants(S);
  clockAndMirror(S);
  door(S);
  blind(S, "blind_w", WINDOW, WINDOW.y0 - 0.4);
  blind(S, "blind_d", DOOR, DOOR.y0 - 0.4);
  floorLamp(S);
  sofaCorner(S);
  rightSide(S);
  foreground(S);
  const controls = [];
  LAMPS.forEach((L, i) => controls.push(pendant(S, i, L)));
  // The door's drag box covers the whole door; the lamps hang in front of it and a drag that starts on one is the door's (UI-57).
  controls.unshift(dragBox("blind_w", WINDOW.x0, WINDOW.x1, WINDOW.y0, WINDOW.y1), dragBox("blind_d", DOOR.x0, DOOR.x1, DOOR.y0, DOOR.y1 + 2));
  controls.push(chip("blind_w", 29, 35.5), chip("blind_d", 66.3, 49.5));
  // One shapes group (it takes 1024 shapes), so the slot is computed once for the whole room.
  const groups = [{ _comment: "the room's shapes, back to front", _role: "scenery", type: "shapes", width: "100%", height: "100%", at: [50, 50], binding: { slot: { expr: SLOT } }, children: S }];
  const scene = { _comment: "living room, front view; nodes after the shapes are the controls", _role: "layout", type: "box", id: "room", at: [50, 50], width: "100%", height: "100%", children: groups.concat(controls) };
  const root = { _comment: "the stage the room fills", _role: "layout", type: "box", width: "fill", height: "fill", children: [scene] };
  return { document: inlineSingleUse({ lumilang: 1, id, globals: GLOBALS, classes: classes(), root }), state: DEFAULT_STATE, cases: CASES };
}
