/* Every animations card is operated by a real tap through render.wasm's resident
 * instance - the docs page's own path, the state re-sent every frame as the page
 * sends it: each target emits its verb and its look moves mid-frame and settles
 * changed; a local `set` holds under the re-sent state; the server moving `cnt`
 * flashes the count; on grey a loop is still. The fan's angle is read from its pixels, and
 * when its state drops it goes on the way it turned and rests within one cycle (UI-67).
 *
 *   node lumilang/examples/animations/test_animations.mjs [render.wasm]
 *
 * @req UI-66
 * @req UI-67
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/animations/test_animations.mjs [render.wasm]\n"
    + "Taps every card of lumilang/examples/animations through render.wasm's resident instance (480x320,\n"
    + "150 dpi) and checks each emits its verb and moves; then the server's count, and grey's stillness.");
  process.exit(0);
}
const HERE = dirname(fileURLToPath(import.meta.url));
// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const ROOT = firmwareRoot(HERE) ?? resolve(HERE, "..", "..", "..");
const { resident } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_animations: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}
const DOC = readFileSync(join(HERE, "animations.lumi.json"));
const STATE = JSON.parse(readFileSync(join(HERE, "animations.state.json"), "utf8"));
const [W, H] = [480, 320];
const enc = new TextEncoder();
const module = await WebAssembly.compile(readFileSync(wasm));
const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };

async function panel(display = "colour", doc = DOC) {
  const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", `LUMILANG_THEME_DISPLAY=${display}`], files: new Map() });
  let state = JSON.stringify(STATE);
  let booted = false;
  const frame = (tick, touch) => {
    const argv = ["--size", `${W}x${H}`, "--dpi", "150", "--shape", "rect", "--nav", "gesture", "--scale", "1",
      "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json", "--state", state, "--raw", "/f"];
    if (booted) argv.push("--resume");
    if (touch) argv.push("--touch", touch);
    booted = true;
    inst.files.set("doc.lumi.json", doc);
    inst.files.set("cmd", enc.encode(argv.join("\0")));
    const out = String(inst.call().stdout ?? "");
    return { w: Object.fromEntries(lines(out, "@@W").map((x) => [x.name, x])), fev: lines(out, "@@FEV"),
      px: inst.files.get(`f-${W}x${H}.rgb`) };
  };
  const w = frame(1000).w;
  /* The bytes of node `id`'s box in a frame, as one string to compare. */
  const box = (f, id) => {
    const { x, y, w: bw, h: bh } = w[id];
    const rows = [];
    for (let r = Math.max(0, y); r < Math.min(H, y + bh); r++)
      rows.push(Buffer.from(f.px.subarray((r * W + Math.max(0, x)) * 3, (r * W + Math.min(W, x + bw)) * 3)).toString("base64"));
    return rows.join("");
  };
  const centre = (id) => `${Math.round(w[id].x + w[id].w / 2)},${Math.round(w[id].y + w[id].h / 2)}`;
  const settle = () => { for (let i = 0; i < 40; i++) frame(33); return frame(33); };
  const serve = (patch) => { state = JSON.stringify({ ...JSON.parse(state), ...patch }); };
  /* Node `id`'s angle in degrees modulo `90`: the 4th angular harmonic of the pixels within 20 px of its centre. */
  const angle = (f, id) => {
    const R = 20, x = Math.round(w[id].x + w[id].w / 2) - R, y = Math.round(w[id].y + w[id].h / 2) - R;
    const px = (r, c, k) => f.px[(r * W + c) * 3 + k];
    const bg = [0, 1, 2].map((k) => px(y + 1, x + 1, k));
    const pts = [];
    let sw = 0, sx = 0, sy = 0;
    for (let r = y; r < y + 2 * R; r++) for (let c = x; c < x + 2 * R; c++) {
      const wt = Math.max(...[0, 1, 2].map((k) => Math.abs(px(r, c, k) - bg[k])));
      if (wt > 8) { pts.push([c, r, wt]); sw += wt; sx += c * wt; sy += r * wt; }
    }
    let re = 0, im = 0;
    for (const [c, r, wt] of pts) { const a = Math.atan2(r - sy / sw, c - sx / sw); re += wt * Math.cos(4 * a); im += wt * Math.sin(4 * a); }
    return Math.atan2(im, re) * 180 / Math.PI / 4;
  };
  return { w, frame, box, centre, settle, serve, angle };
}

/* Every tap target, its verb, and the key its `set` writes (the emit's `from`); none: Press only presses,
 * and Change's keys only flash - their count is the server's. */
const TARGETS = [["press", "anim.press"], ["switch", "anim.sw", "sw"], ["layers", "anim.n", "n"],
  ["pulse", "anim.alarm", "alarm"], ["spin", "anim.fan", "fan"], ["held", "anim.held", "held"],
  ["cnt_down", "anim.down"], ["cnt_up", "anim.up"], ["timing", "anim.big", "big"], ["pick", "anim.lock", "lock"]];

const p = await panel();
for (const [id, verb, key] of TARGETS) {
  if (!p.w[id]) { check(false, `${id} is on the glass`); continue; }
  const before = p.box(p.settle(), id);
  const down = p.frame(50, `${p.centre(id)},1`);
  const held = p.box(down, id);
  const up = p.frame(33, `${p.centre(id)},0`);
  const early = p.box(p.frame(66), id);
  const after = p.box(p.settle(), id);
  check(up.fev.length === 1 && up.fev[0].verb === verb && up.fev[0].from === (key || id),
    `a tap on ${id} emits ${verb} (${JSON.stringify(up.fev)})`);
  check(held !== before, `${id} draws a pressed look while the finger is down`);
  check(early !== after, `${id} is still moving 100 ms after release`);
  if (key) check(after !== before, `${id} settles changed, its ${key} held against the re-sent state`);
}

/* The server moves `cnt`: the count flashes each way and comes back to rest. */
for (const [to, way] of [[STATE.cnt + 1, "up"], [STATE.cnt, "down"]]) {
  const rest = p.box(p.settle(), "cnt_rise");
  p.serve({ cnt: to });
  const flash = p.box(p.frame(100), "cnt_rise");
  const settled = p.box(p.settle(), "cnt_rise");
  check(flash !== settled && settled !== rest, `the count flashes as the server moves it ${way}, then rests at ${to}`);
}

/* Grey: a loop is drawn at the look beneath, so the fan stands still. */
const g = await panel("grey");
const a = g.box(g.settle(), "spin"), b = g.box(g.frame(250), "spin");
const q = await panel();
const c = q.box(q.settle(), "spin");
check(a === b, "on grey the spinning fan draws the same frame 250 ms on");
check(c !== q.box(q.frame(60), "spin"), "in colour it has turned 60 ms on");

/* The fan's turn as the state drops (fan 0 at t = 0) or comes back: angles in degrees unwound from the pixels
 * `step` ms apart, the first sample the frame before. `then` maps a frame's index to a state patch. */
async function turn(doc, { run = 40, lead = 0, step = 33, frames = 45, then = {} }) {
  const q = await panel("colour", doc);
  for (let i = 0; i < run; i++) q.frame(33);
  if (lead) q.frame(lead);
  let prev = q.angle(q.frame(step), "spin"), un = 0;
  const seq = [];
  q.serve({ fan: 0 });
  for (let i = 0; i < frames; i++) {
    if (i in then) q.serve(then[i]);
    const a = q.angle(q.frame(step), "spin");
    let d = a - prev;
    while (d > 45) d -= 90;
    while (d <= -45) d += 90;
    un += d;
    prev = a;
    seq.push(un);
  }
  return { seq, last: q.box(q.frame(step), "spin"), q };
}
const deltas = (seq, first = 0) => seq.map((v, i) => v - (i ? seq[i - 1] : first));
const fan = (edit) => {
  const d = JSON.parse(DOC);
  const walk = (n) => {
    if (!n || typeof n !== "object") return;
    for (const e of Array.isArray(n.while) ? n.while : []) if (e.rotate) edit(e);
    for (const v of Object.values(n)) walk(v);
  };
  walk(d);
  return Buffer.from(JSON.stringify(d));
};
check(!/symmetry/.test(DOC.toString()), "the fan's rotate declares nothing but its turn");
{
  const r = await panel("colour", DOC);
  r.serve({ fan: 0 });
  const rest = r.box(r.settle(), "spin");

  /* Worst of eight drop phases; `stopped` is ms from the drop to the last frame that moved over 2 deg (33 ms steps). */
  const finish = async (doc, cycle) => {
    let back = 0, stopped = 0, at = true, slows = true;
    for (let k = 0; k < 8; k++) {
      const t = await turn(doc, { lead: Math.round(cycle * k / 8), frames: Math.round(cycle / 33) + 12 });
      const dt = deltas(t.seq);
      back = Math.min(back, ...dt);
      stopped = Math.max(stopped, ...dt.map((v, i) => (Math.abs(v) > 2 ? (i + 1) * 33 : 0)));
      at &&= t.last === rest;
      const mv = dt.filter((v) => Math.abs(v) > 2).slice(0, -1);   /* the last moving frame is a part step */
      if (mv.length >= 8) slows &&= mv.slice(-3).reduce((x, y) => x + y) < mv.slice(0, 3).reduce((x, y) => x + y);
    }
    return { back, stopped, at, slows };
  };
  const turnOf = (to, duration, edit = () => {}) => fan((e) => { e.rotate = { from: 0, to }; e.duration = duration; edit(e); });

  const q = await finish(DOC, 250);
  check(q.back > -1, `the fan (0 to 90 in 250 ms) never turns back once its state drops, at any phase (least step ${q.back.toFixed(1)} deg)`);
  check(q.stopped <= 250 + 33, `it is at rest within a quarter turn, 250 ms (last moved at ${q.stopped} ms)`);
  check(q.at, "its last frame is the rest frame, byte for byte");

  /* The seam: a pass ends on 90 and the next starts on 0; the four-bladed fan draws both as one picture. */
  const still = await panel("colour", fan((e) => { delete e.repeat; delete e.alternate; e.rotate = 90; e.duration = 0; }));
  /* 90 deg goes down the turn path, whose edge pixels round differently from an unturned blit: equal in angle, not in bytes. */
  const gap = Math.abs((((still.angle(still.settle(), "spin") - r.angle(r.settle(), "spin") + 135) % 90) + 90) % 90 - 45);
  check(gap < 1, `the seam: the fan turned 90 deg is the picture of the fan at rest, to the pixel's rounding (${gap.toFixed(2)} deg apart)`);
  const cyc = await panel("colour", DOC);
  const s0 = cyc.box(cyc.settle(), "spin");
  check(s0 === cyc.box(cyc.frame(250), "spin") && s0 !== cyc.box(cyc.frame(60), "spin"), "the seam: a pass later is the same frame, byte for byte, and a part of a pass is not");

  const run = await panel("colour", DOC);
  run.serve({ fan: 1 });
  let last = run.angle(run.frame(33), "spin");
  const steps = [];
  for (let i = 0; i < 24; i++) {
    const a = run.angle(run.frame(33), "spin");
    steps.push((((a - last) % 90) + 90) % 90);
    last = a;
  }
  check(steps.every((v) => v > 8 && v < 16), `the seam: every 33 ms step is 12 deg, no pause and no flash at the seam (${Math.min(...steps).toFixed(1)} to ${Math.max(...steps).toFixed(1)} deg)`);

  /* Turned on again after a rest, it turns on forward, with no jump. */
  const on = await panel("colour", DOC);
  on.settle();
  on.serve({ fan: 0 });
  for (let i = 0; i < 20; i++) on.frame(33);
  check(on.box(on.frame(33), "spin") === rest, "after its finish the fan is drawn at its rest look");
  on.serve({ fan: 1 });
  let prev = on.angle(on.frame(33), "spin"), least = 0, most = 0;
  for (let i = 0; i < 30; i++) {
    let d = on.angle(on.frame(33), "spin") - prev;
    while (d > 45) d -= 90;
    while (d <= -45) d += 90;
    prev += d;
    least = Math.min(least, d);
    most = Math.max(most, d);
  }
  check(least > -1 && most < 25, `turned on again after a rest it turns forward without a jump (steps ${least.toFixed(1)} to ${most.toFixed(1)} deg)`);

  const one = await finish(turnOf(360, 1000), 1000);
  check(one.back > -1 && one.at, `a 0 to 360 loop of 1000 ms never turns back and ends on the rest frame (least step ${one.back.toFixed(1)} deg)`);
  check(one.stopped <= 1000 + 33, `it finishes its whole turn, within its cycle, 1000 ms (last moved at ${one.stopped} ms)`);
  check(one.slows, "it slows as it comes to rest: its last steps are shorter than its first");
  const slow = await finish(turnOf(360, 2500), 2500);
  check(slow.back > -1 && slow.at && slow.stopped <= 2500 + 33, `a slower loop, 2500 ms, rests within its own cycle (last moved at ${slow.stopped} ms)`);

  const cnt = await turn(turnOf(360, 1000, (e) => { e.repeat = 100; }), {});
  check(Math.min(...deltas(cnt.seq)) < -5, "a counted rotate keeps the run back");
  const alt = await turn(turnOf(360, 1000, (e) => { e.alternate = true; }), {});
  check(Math.min(...deltas(alt.seq)) < -5, "a rotate that runs there and back keeps the run back");
  const hold = await turn(fan((e) => { delete e.repeat; delete e.alternate; e.rotate = { to: 30 }; e.duration = 600; }), {});
  check(Math.min(...deltas(hold.seq)) < -1 && Math.abs(hold.seq[hold.seq.length - 1]) > 0, "a held rotate keeps the run back");

  const again = await turn(turnOf(360, 1000), { step: 8, frames: 60, then: { 8: { fan: 1 } } });
  const da = deltas(again.seq);
  check(da.every((v) => v > -1) && again.seq[again.seq.length - 1] > 90, `the state back on mid-finish goes on forward (least step ${Math.min(...da).toFixed(1)} deg)`);
}

console.log(`animations: ${fail.length} failure(s)`);
process.exitCode = fail.length ? 1 : 0;
