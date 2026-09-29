/* Every animations card is operated by a real tap through render.wasm's resident
 * instance - the docs page's own path, the state re-sent every frame as the page
 * sends it: each target emits its verb and its look moves mid-frame and settles
 * changed; a local `set` holds under the re-sent state; the server moving `cnt`
 * flashes the count; on grey a loop is still.
 *
 *   node lumilang/examples/animations/test_animations.mjs [render.wasm]
 *
 * @req UI-66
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

async function panel(display = "colour") {
  const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", `LUMILANG_THEME_DISPLAY=${display}`], files: new Map() });
  let state = JSON.stringify(STATE);
  let booted = false;
  const frame = (tick, touch) => {
    const argv = ["--size", `${W}x${H}`, "--dpi", "150", "--shape", "rect", "--nav", "gesture", "--scale", "1",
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
  return { w, frame, box, centre, settle, serve };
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

console.log(`animations: ${fail.length} failure(s)`);
process.exit(fail.length ? 1 : 0);
