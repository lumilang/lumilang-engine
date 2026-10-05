/* living_room follows the panel's clock (g.time.hour) through render.wasm, as a panel's firmware feeds it: at 8, 13, 19 and 23 o'clock
 * on 480x320 and 800x480, in a light, a dark and the night theme, a change of hour moves only the planned nodes (sky through the glass,
 * the sun on the floor, the floor lamp and its glow, the thing on the table), every hour step patches in place with no rebuild, the
 * sun through each opening is as deep as its blind is open, under the furniture and gone at night, and the layer stays inside its heap budget.
 *
 *   node lumilang/examples/living_room/test_daynight.mjs [render.wasm]
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/living_room/test_daynight.mjs [render.wasm]\n"
    + "Renders living_room at four hours, two boards and three theme modes through render.wasm and checks what changes.");
  process.exit(0);
}
const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = resolve(HERE, "..", "..", "..");
const { run } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_daynight: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}
const DOC = readFileSync(join(HERE, "living_room.lumi.json"));
const START = JSON.parse(readFileSync(join(HERE, "living_room.state.json"), "utf8"));
const module = await WebAssembly.compile(readFileSync(wasm));
const BOARDS = [[480, 320, 165], [800, 480, 133]];
const HOURS = { morning: 8, noon: 13, evening: 19, night: 23 };
const MODES = ["light", "dark", "night"];
// Measured 16,130 B on wasm32 (the room without the layer: 14,310 B in four groups, 14,036 B in one); the layer stays under 2.25 KB.
const HEAP_LIVE_MAX = 14_036 + 2304;
// Where a change of hour may draw, in stage percent [x0, y0, x1, y1]: the two panes of glass, the floor in front of the window and of
// the door where the sun falls, the floor lamp with its glow, the cup or book on the table.
const BEAMS = { blind_w: [9, 54, 34, 77], blind_d: [47, 54, 71, 68] };
const PLANNED = { window: [9, 13, 34, 40], door: [47, 17, 71, 54], ...BEAMS, lamp: [15, 14, 38, 48], table: [52, 72, 61, 80] };
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };
const tags = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));

/* One render: the pixels (RGB rows), the @@LUMILANG line and the @@GLOBALS line of an --again-globals. */
async function render([w, h, dpi], hour, { mode = "dark", state = START, again } = {}) {
  const args = ["render", "--size", `${w}x${h}`, "--dpi", String(dpi), "--shape", "rect", "--scale", "1", "--tick", "1700", "--seed", "1",
    "--no-tree", "--doc", "/doc.lumi.json", "--state", JSON.stringify(state), "--globals", JSON.stringify({ "g.time.hour": hour }),
    "--theme-msg", JSON.stringify({ mode }), "--raw", "/f", ...(again === undefined ? [] : ["--again-globals", JSON.stringify({ "g.time.hour": again })])];
  const out = await run(module, { args, env: ["LUMILANG_THEME_DISPLAY=colour"], files: new Map([["doc.lumi.json", DOC]]) });
  if (out.code) throw new Error(`render.wasm refused hour ${hour}: ${out.stderr.slice(-400)}`);
  return { w, h, px: out.files.get(`f-${w}x${h}.rgb`), lumilang: tags(out.stdout, "@@LUMILANG")[0], globals: tags(out.stdout, "@@GLOBALS")[0] };
}

/* The pixels that differ between two frames of one board, as stage percent points. */
function changed(a, b) {
  const pts = [];
  for (let y = 0; y < a.h; y++) for (let x = 0; x < a.w; x++) {
    const i = (y * a.w + x) * 3;
    if (a.px[i] !== b.px[i] || a.px[i + 1] !== b.px[i + 1] || a.px[i + 2] !== b.px[i + 2]) pts.push([(x + 0.5) * 100 / a.w, (y + 0.5) * 100 / a.h]);
  }
  return pts;
}
const inside = ([x, y], [x0, y0, x1, y1]) => x >= x0 && x <= x1 && y >= y0 && y <= y1;
const stray = (pts) => pts.filter((p) => !Object.values(PLANNED).some((r) => inside(p, r)));
// What the sun may light, in stage percent: the rug, a zigzag on it, the floor, the door's mat.
const SURFACES = [[15, 58], [4.5, 73], [5, 90], [46.5, 63]];

/* Pixels in `area` the sun changes whose unlit colour is none of the floor surfaces (read with both blinds shut): it painted over
 * something standing there. Edge pixels are skipped, as anti-aliasing blends a surface into what stands on it. */
function onFurniture(unlit, dark, sunlit, area) {
  const { w, h } = dark, rgb = (f, x, y) => { const i = (y * w + x) * 3; return (f.px[i] << 16) | (f.px[i + 1] << 8) | f.px[i + 2]; };
  const floor = new Set(SURFACES.map(([x, y]) => rgb(unlit, Math.floor(x * w / 100), Math.floor(y * h / 100)))), at = (x, y) => rgb(dark, x, y);
  return changed(dark, sunlit).filter((p) => inside(p, area) && p[1] > 55.5).filter(([sx, sy]) => {
    const x = Math.floor(sx * w / 100), y = Math.floor(sy * h / 100), c = at(x, y);
    for (let dy = -1; dy <= 1; dy++) for (let dx = -1; dx <= 1; dx++) if (at(x + dx, y + dy) !== c) return false;
    return !floor.has(c);
  });
}

for (const board of BOARDS) {
  const name = `${board[0]}x${board[1]}`;
  for (const mode of MODES) {
    const f = {};
    for (const [slot, hour] of Object.entries(HOURS)) f[slot] = await render(board, hour, { mode });
    check(f.noon.lumilang.heap_live <= HEAP_LIVE_MAX, `${name} ${mode}: heap live ${f.noon.lumilang.heap_live} B, at most ${HEAP_LIVE_MAX}`);
    const slots = Object.keys(HOURS);
    for (let i = 0; i < slots.length; i++) {
      const a = f[slots[i]], b = f[slots[(i + 1) % slots.length]], d = changed(a, b), off = stray(d);
      check(d.length > 0 && off.length === 0, `${name} ${mode}: ${slots[i]} -> ${slots[(i + 1) % slots.length]} changes ${d.length} px, `
        + `none outside the planned nodes${off.length ? ` (${off.length} stray, first at ${off[0].map(Math.round)})` : ""}`);
    }
    // The planned nodes each move: the sky, the floor lamp and the table between noon and night; the rug between morning and noon.
    const night = changed(f.noon, f.night), morning = changed(f.morning, f.noon);
    for (const k of Object.keys(PLANNED)) check(night.some((p) => inside(p, PLANNED[k])), `${name} ${mode}: noon and night differ at the ${k}`);
    check(morning.every((p) => !inside(p, BEAMS.blind_w) && !inside(p, BEAMS.blind_d)), `${name} ${mode}: the sun stays put from morning to noon`);
  }
  // The sun on the floor follows each blind: deeper the more it is open, none when it is shut, none at night whatever the blind.
  const unlit = await render(board, 13, { state: { ...START, blind_w: 100, blind_d: 100 } });
  for (const [key, area] of Object.entries(BEAMS)) {
    const at = (hour, closed) => render(board, hour, { state: { ...START, [key]: closed } });
    const shut = await at(13, 100), lit = (f) => changed(shut, f).filter((p) => inside(p, area));
    const deep = (f) => { const pts = lit(f); return pts.length ? Math.max(...pts.map((p) => p[1])) : 0; };
    const half = await at(13, 50), open = await at(13, 0);
    check(lit(half).length > 0 && deep(open) > deep(half), `${name}: the sun under ${key} reaches ${deep(half).toFixed(1)}% half open, ${deep(open).toFixed(1)}% open`);
    const over = onFurniture(unlit, shut, open, area);
    check(over.length === 0, `${name}: the sun under ${key} lies under the furniture${over.length ? ` (${over.length} px over it, first at ${over[0].map(Math.round)})` : ""}`);
    check(changed(await at(23, 0), await at(23, 100)).filter((p) => inside(p, area) && p[1] > 55.5).length === 0, `${name}: no sun under ${key} at night, open or shut`);
  }
  for (let hour = 0; hour < 24; hour++) {
    const g = (await render(board, hour, { again: (hour + 1) % 24 })).globals;
    check(g && g.apply === 1 && g.rebuilt === false, `${name}: ${hour} -> ${(hour + 1) % 24} o'clock patches in place (${JSON.stringify(g)})`);
  }
}

console.log(`\ntest_daynight: ${fail.length ? `${fail.length} failed` : "all pass"}`);
process.exit(fail.length ? 1 : 0);
