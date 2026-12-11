/* The room is operated through render.wasm's resident instance, the docs page's own path, its state re-sent
 * every frame as a server would: each light's and the TV's tap reports its verb from its entity's id; on the
 * window a drag moves the blind's edge with the finger and reports the position once, a hold toggles it alone;
 * a drag under the pendant reports its brightness; and a position the server sends moves the drawn blind
 * to the picture that position draws.
 *
 *   node lumilang/examples/room_scene/test_room.mjs [render.wasm]
 *   ROOM=room_glass node lumilang/examples/room_scene/test_room.mjs   (another room on the same contract and targets)
 *
 * @req UI-57
 * @req UI-64
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/room_scene/test_room.mjs [render.wasm]\n"
    + "Taps and drags room_scene's fixtures through render.wasm's resident instance (480x320, 165 dpi) and checks\n"
    + "each report and picture; then a blind position sent by the server, and grey's single report.");
  process.exit(0);
}
const ROOM = process.env.ROOM || "room_scene";
const HERE = join(dirname(fileURLToPath(import.meta.url)), "..", ROOM);
// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const ROOT = firmwareRoot(HERE) ?? resolve(HERE, "..", "..", "..");
const PICTURE = { room_scene: "window", room_glass: "blind" }[ROOM];   // a box holding the window and no other fixture
const { resident } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_room: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}
const DOC = readFileSync(join(HERE, `${ROOM}.lumi.json`));
const DAY = JSON.parse(readFileSync(join(HERE, `${ROOM}-day.state.json`), "utf8"));
const [W, H] = [480, 320];
const enc = new TextEncoder();
const module = await WebAssembly.compile(readFileSync(wasm));
const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };

async function panel(start = DAY, display = "colour") {
  const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", `LUMILANG_THEME_DISPLAY=${display}`], files: new Map() });
  let state = JSON.stringify(start);
  let booted = false;
  const frame = (tick, touch) => {
    const argv = ["--size", `${W}x${H}`, "--dpi", "165", "--shape", "rect", "--nav", "gesture", "--scale", "1",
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
  const serve = (patch) => { state = JSON.stringify({ ...JSON.parse(state), ...patch }); };
  /* A finger down at `from`, moved in `steps` to `to`, lifted there: every report and the frame half-way. */
  const drag = (from, to, steps = 12) => {
    const at = (k) => from.map((v, j) => Math.round(v + (to[j] - v) * k / steps));
    const fev = [...frame(33, `${from},1`).fev];
    let mid;
    for (let k = 1; k <= steps; k++) {
      const f = frame(33, `${at(k)},1`);
      fev.push(...f.fev);
      if (k === steps / 2) mid = f;
    }
    fev.push(...frame(33, `${to},0`).fev);
    return { fev, mid };
  };
  return { w, frame, box, centre, settle, serve, drag };
}

const p = await panel();
for (const id of [PICTURE, "blind", "dimmer", "ceiling", "lamp", "tv"]) check(!!p.w[id], `${id} is on the glass`);

/* Taps: each light and the TV reports its contract verb from its entity's id, asking for !on. */
for (const [id, verb, key] of [["ceiling", "light.toggle", "ceiling.on"], ["lamp", "light.toggle", "lamp.on"],
  ["tv", "media.toggle", "tv.playing"]]) {
  const up = (p.frame(50, `${p.centre(id)},1`), p.frame(33, `${p.centre(id)},0`));
  const want = 1 - DAY[key];
  check(up.fev.length === 1 && up.fev[0].verb === verb && up.fev[0].from === id && up.fev[0].value === want,
    `a tap on ${id} reports ${verb} from ${id} asking ${want} (${JSON.stringify(up.fev)})`);
}
/* The server answers the lamp's tap: its shade lights. */
const lampOff = p.box(p.settle(), "lamp");
p.serve({ "lamp.on": 1 });
check(p.box(p.settle(), "lamp") !== lampOff, "the lamp's shade lights once the server says it is on");

/* The blind: a drag on the glass moves its edge as far as the finger, slop included; a tap moves nothing. */
const g0 = p.w.blind, at = (pos) => [Math.round(g0.x + g0.w / 2), Math.round(g0.y + g0.h * (100 - pos) / 100)];
const near = (e, pos) => e.verb === "cover.set" && e.from === "blind.position" && Math.abs(e.value - pos) <= 2;
const tap = (p.frame(50, `${at(25)},1`), p.frame(33, `${at(25)},0`));
check(tap.fev.length === 0, `a tap on the glass reports nothing (${JSON.stringify(tap.fev)})`);
const rest = p.box(p.settle(), PICTURE);
const { fev, mid } = p.drag(at(DAY["blind.position"]), at(50));
const want = 50;
check(fev.length === 1 && near(fev[0], want), `the rail dragged half-way down reports cover.set ~${want} once (${JSON.stringify(fev)})`);
const dragged = p.box(p.settle(), PICTURE);
check(p.box(mid, PICTURE) !== rest && p.box(mid, PICTURE) !== dragged, "the blind moves under the finger before the lift");
/* A hold toggles it, and sends nothing else. */
const held = [p.frame(33, `${p.centre("blind")},1`)];
for (let t = 0; t < 900; t += 33) held.push(p.frame(33, `${p.centre("blind")},1`));
held.push(p.frame(33, `${p.centre("blind")},0`));
const hf = held.flatMap((f) => f.fev);
check(hf.length === 1 && hf[0].verb === "cover.toggle" && hf[0].from === "blind",
  `a hold on the glass reports cover.toggle from blind, alone (${JSON.stringify(hf)})`);

/* And back the other way: a position sent by the server draws the blind a fresh panel draws at that position.
 * The server reaches the dragged position first: till then the released value is pending (#1468). */
p.serve({ "blind.position": fev[0].value });
p.settle();
p.serve({ "blind.position": 10 });
const early = p.box(p.frame(100), PICTURE);
const served = p.box(p.settle(), PICTURE);
const fresh = await panel({ ...DAY, "blind.position": 10 });
check(served === fresh.box(fresh.settle(), PICTURE), "a position from the server draws what that position draws");
check(early !== served, "the blind glides to a position the server sends");

/* The light under the pendant: a drag up brightens, reported once from ceiling.level. */
const dm = p.centre("dimmer");
const dim = p.drag(dm, [dm[0], dm[1] - 40]).fev;
check(dim.length === 1 && dim[0].verb === "light.set" && dim[0].from === "ceiling.level" && dim[0].value > DAY["ceiling.level"],
  `a drag up under the pendant reports light.set from ceiling.level, brighter (${JSON.stringify(dim)})`);

/* Grey: the drag writes once, on release, and still reports. */
const g = await panel(DAY, "grey");
const gd = g.drag(g.centre("blind"), [g.centre("blind")[0], g.centre("blind")[1] + 30]);
check(gd.fev.length === 1 && gd.fev[0].verb === "cover.set", `on grey the drag reports once (${JSON.stringify(gd.fev)})`);

if (fail.length) {
  console.error(`\ntest_room: ${fail.length} failure(s)`);
  process.exitCode = 1;
} else console.log("\ntest_room: all pass");
