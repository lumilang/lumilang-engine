/* heatpump_house is operated through render.wasm's resident instance, the docs page's own path, its state
 * re-sent every frame as a server would: a tap on the cylinder toggles the boost and reports it, a tap on the
 * key steps the mode and reports it, a drag up in a room raises its target by the finger's travel and reports
 * it once on the lift while a tap there reports nothing; the round face's two targets take the same taps.
 *
 *   node lumilang/examples/heatpump_house/test_taps.mjs [render.wasm]
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/heatpump_house/test_taps.mjs [render.wasm]\n"
    + "Taps and drags heatpump_house's targets through render.wasm's resident instance (480x320 and the 240 disc)\n"
    + "and checks each report and picture.");
  process.exit(0);
}
const HERE = dirname(fileURLToPath(import.meta.url));
// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const ROOT = firmwareRoot(HERE) ?? resolve(HERE, "..", "..", "..");
const { resident } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_taps: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}
const DOC = readFileSync(join(HERE, "heatpump_house.lumi.json"));
const HEATING = JSON.parse(readFileSync(join(HERE, "heatpump_house.state.json"), "utf8"));
const RECT = { W: 480, H: 320, dpi: 165, shape: "rect" };
const DISC = { W: 240, H: 240, dpi: 188, shape: "round" };
const enc = new TextEncoder();
const module = await WebAssembly.compile(readFileSync(wasm));
const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };

async function panel({ W, H, dpi, shape }, start = HEATING) {
  const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", "LUMILANG_THEME_DISPLAY=colour"], files: new Map() });
  const state = JSON.stringify(start);
  let booted = false;
  const frame = (tick, touch) => {
    const argv = ["--size", `${W}x${H}`, "--dpi", String(dpi), "--shape", shape, "--nav", "gesture", "--scale", "1",
      "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json", "--state", state, "--raw", "/f"];
    if (booted) argv.push("--resume");
    if (touch) argv.push("--touch", touch);
    booted = true;
    inst.files.set("doc.lumi.json", DOC);
    inst.files.set("cmd", enc.encode(argv.join("\0")));
    const out = String(inst.call().stdout ?? "");
    return { w: Object.fromEntries(lines(out, "@@W").map((x) => [x.name, x])), fev: lines(out, "@@FEV"),
      px: inst.files.get(`f-${W}x${H}.rgb`) };
  };
  const w = frame(1000).w;
  /* Node `id`'s box in a frame, as one string to compare. */
  const box = (f, id) => {
    const { x, y, w: bw, h: bh } = w[id];
    const rows = [];
    for (let r = Math.max(0, y); r < Math.min(H, y + bh); r++)
      rows.push(Buffer.from(f.px.subarray((r * W + Math.max(0, x)) * 3, (r * W + Math.min(W, x + bw)) * 3)).toString("base64"));
    return rows.join("");
  };
  const centre = (id) => [Math.round(w[id].x + w[id].w / 2), Math.round(w[id].y + w[id].h / 2)];
  const settle = () => { for (let i = 0; i < 40; i++) frame(33); return frame(33); };
  const tap = (id) => (frame(50, `${centre(id)},1`), frame(33, `${centre(id)},0`)).fev;
  /* A finger down at `from`, moved in `steps` to `to`, lifted there: every report. */
  const drag = (from, to, steps = 12) => {
    const at = (k) => from.map((v, j) => Math.round(v + (to[j] - v) * k / steps));
    const fev = [...frame(33, `${from},1`).fev];
    for (let k = 1; k <= steps; k++) fev.push(...frame(33, `${at(k)},1`).fev);
    fev.push(...frame(33, `${to},0`).fev);
    return fev;
  };
  return { w, frame, box, centre, settle, tap, drag };
}

const one = (fev, verb) => fev.length === 1 && fev[0].verb === verb;

const p = await panel(RECT);
for (const id of ["living", "bath", "dhw", "mode"]) check(!!p.w[id], `${id} is on the glass`);

/* The cylinder: a tap reports the boost and the picture changes with it - the word and the solid layer. */
const water = p.box(p.settle(), "dhw");
const boost = p.tap("dhw");
check(one(boost, "dhw.boost"), `a tap on the cylinder reports dhw.boost once (${JSON.stringify(boost)})`);
check(p.box(p.settle(), "dhw") !== water, "the cylinder shows the boost the tap set");

/* The key: a tap steps the mode and reports it; the word on the key changes. */
const heat = p.box(p.settle(), "mode");
const mode = p.tap("mode");
check(one(mode, "mode.set"), `a tap on the key reports mode.set once (${JSON.stringify(mode)})`);
check(p.box(p.settle(), "mode") !== heat, "the key shows the mode the tap stepped to");

/* A room: a tap reports nothing; a drag up raises the target by the travel and reports it once on the lift. */
const still = p.tap("living");
check(still.length === 0, `a tap in the living room reports nothing (${JSON.stringify(still)})`);
const [lx, ly] = p.centre("living");
const up = p.drag([lx, ly], [lx, ly - 60]);
check(one(up, "living.set_temperature") && up[0].value > HEATING.living_target,
  `a drag up in the living room reports living.set_temperature once, above ${HEATING.living_target} (${JSON.stringify(up)})`);
const [bx, by] = p.centre("bath");
const down = p.drag([bx, by], [bx, by + 60]);
check(one(down, "bath.set_temperature") && down[0].value < HEATING.bath_target,
  `a drag down in the bath reports bath.set_temperature once, below ${HEATING.bath_target} (${JSON.stringify(down)})`);

/* The disc: its room and cylinder take the same drag and tap. */
const d = await panel(DISC);
for (const id of ["r_living", "r_dhw"]) check(!!d.w[id], `${id} is on the disc`);
const rb = d.tap("r_dhw");
check(one(rb, "dhw.boost"), `a tap on the disc's cylinder reports dhw.boost once (${JSON.stringify(rb)})`);
const [rx, ry] = d.centre("r_living");
const rd = d.drag([rx, ry], [rx, ry - 40]);
check(one(rd, "living.set_temperature") && rd[0].value > HEATING.living_target,
  `a drag up in the disc's room reports living.set_temperature once, above ${HEATING.living_target} (${JSON.stringify(rd)})`);

if (fail.length) {
  console.error(`\ntest_taps: ${fail.length} failure(s)`);
  process.exitCode = 1;
} else console.log("\ntest_taps: all pass");
