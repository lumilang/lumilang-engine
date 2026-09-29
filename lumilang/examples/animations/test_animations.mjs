/* Every animations card is operated by a real tap through render.wasm's resident
 * instance - the docs page's own path, the state re-sent every frame as the page
 * sends it: each target emits its verb and its look moves mid-frame and settles
 * changed; a local `set` holds under the re-sent state; the server moving `cnt`
 * flashes the count; on grey a loop is still. The fan's angle is read from its pixels, and
 * when its state drops it goes on the way it turned and rests within a quarter turn (UI-67).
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
const ROOT = resolve(HERE, "..", "..", "..");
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
check(c !== q.box(q.frame(250), "spin"), "in colour it has turned 250 ms on");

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
const sym = /"symmetry":\s*4/.test(DOC.toString());
check(sym, "the fan's rotate declares symmetry: 4");
{
  const r = await panel("colour", DOC);
  r.serve({ fan: 0 });
  const rest = r.box(r.settle(), "spin");

  /* Dropped at eight phases of the turn: the worst of them. */
  let back = 0, stopped = 0, at = true, d0 = 0;
  for (const lead of [0, 125, 250, 375, 500, 625, 750, 875]) {
    const t = await turn(DOC, { lead });
    const dt = deltas(t.seq);
    back = Math.min(back, ...dt);
    stopped = Math.max(stopped, ...dt.map((v, i) => (Math.abs(v) > 2 ? (i + 1) * 33 : 0)));
    at &&= t.last === rest;
    const mv = dt.map((v, i) => (Math.abs(v) > 2 ? i : -1)).filter((i) => i >= 0).slice(0, -1);   /* the last moving frame is a part step */
    for (const i of mv) d0 = Math.max(d0, Math.abs(dt[i] - 360 * 33 / 1000));
  }
  check(back > -1, `symmetry: the fan never turns back once its state drops, at any phase (least step ${back.toFixed(1)} deg)`);
  check(d0 < 3, `symmetry: it keeps its speed of 360 deg/s until its last step (off by ${d0.toFixed(1)} deg of ${(360 * 33 / 1000).toFixed(1)})`);
  check(stopped <= 250 + 33, `symmetry: it is at rest within a quarter turn, 250 ms (last moved at ${stopped} ms)`);
  check(at, "symmetry: its last frame is the rest frame, byte for byte");

  const und = await turn(fan((e) => delete e.rotate.symmetry), {});
  const du = deltas(und.seq);
  check(Math.min(...du) < -5, `no symmetry: the fan still runs back (least step ${Math.min(...du).toFixed(1)} deg)`);

  const cnt = await turn(fan((e) => { e.repeat = 100; }), {});
  check(Math.min(...deltas(cnt.seq)) < -5, "a counted rotate keeps the run back, symmetry or not");

  const held = await turn(fan((e) => { delete e.repeat; delete e.alternate; e.rotate = { to: 30, symmetry: 4 }; e.duration = 600; }), {});
  check(Math.min(...deltas(held.seq)) < -1 && Math.abs(held.seq[held.seq.length - 1]) > 0, "a held rotate keeps the run back, symmetry or not");

  const again = await turn(DOC, { step: 8, frames: 60, then: { 8: { fan: 1 } } });
  const da = deltas(again.seq);
  check(da.every((v) => v > -1) && again.seq[again.seq.length - 1] > 90, `symmetry: the state back on mid-finish goes on forward (least step ${Math.min(...da).toFixed(1)} deg)`);
}

console.log(`animations: ${fail.length} failure(s)`);
process.exit(fail.length ? 1 : 0);
