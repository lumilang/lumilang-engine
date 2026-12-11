/* living_room is operated through render.wasm's resident instance, the docs page's own path, its state re-sent every frame as a
 * server would: a tap on a lamp reports light.toggle from that lamp, a drag down or up on a blind reports cover.set from the blind
 * once, on the lift, with a value above or below where it stood, and a tap on a blind reports nothing. A drag that starts on a lamp
 * in front of the door is the door's and no lamp is toggled, as is one that starts on the door and crosses a lamp; where two lamps' areas overlap the nearer centre is tapped. The picture follows the state.
 *
 *   node lumilang/examples/living_room/test_taps.mjs [render.wasm]
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/living_room/test_taps.mjs [render.wasm]\n"
    + "Taps the three lamps and drags the two blinds of living_room through render.wasm's resident instance (480x320)\n"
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
const DOC = readFileSync(join(HERE, "living_room.lumi.json"));
const START = JSON.parse(readFileSync(join(HERE, "living_room.state.json"), "utf8"));
const W = 480, H = 320, DPI = 165;
const enc = new TextEncoder();
const module = await WebAssembly.compile(readFileSync(wasm));
const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };

const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", "LUMILANG_THEME_DISPLAY=colour"], files: new Map() });
let booted = false;
/* One frame at `tick` with `state` as the server holds it and an optional touch sample "x,y,down". */
function frame(tick, state, touch) {
  const argv = ["--size", `${W}x${H}`, "--dpi", String(DPI), "--shape", "rect", "--nav", "gesture", "--scale", "1",
    "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json", "--state", JSON.stringify(state), "--raw", "/f"];
  if (booted) argv.push("--resume");
  if (touch) argv.push("--touch", touch);
  booted = true;
  inst.files.set("doc.lumi.json", DOC);
  inst.files.set("cmd", enc.encode(argv.join("\0")));
  const out = String(inst.call().stdout ?? "");
  return { w: Object.fromEntries(lines(out, "@@W").map((x) => [x.name, x])), fev: lines(out, "@@FEV"), px: inst.files.get(`f-${W}x${H}.rgb`) };
}
const w = frame(1000, START).w;
const centre = (id) => [Math.round(w[id].x + w[id].w / 2), Math.round(w[id].y + w[id].h / 2)];
/* Node `id`'s box in a frame, as one string to compare. */
const box = (f, id) => {
  const { x, y, w: bw, h: bh } = w[id];
  const rows = [];
  for (let r = y; r < y + bh; r++) rows.push(Buffer.from(f.px.subarray((r * W + x) * 3, (r * W + x + bw) * 3)).toString("base64"));
  return rows.join("");
};
const settle = (state) => { for (let i = 0; i < 40; i++) frame(33, state); return frame(33, state); };
const tap = (id, state) => (frame(50, state, `${centre(id)},1`), frame(33, state, `${centre(id)},0`)).fev;
/* A finger down at `from`, moved in `steps` to `to`, lifted there: every report. */
function drag(from, to, state, steps = 12) {
  const at = (k) => from.map((v, j) => Math.round(v + (to[j] - v) * k / steps));
  const fev = [...frame(33, state, `${from},1`).fev];
  for (let k = 1; k <= steps; k++) fev.push(...frame(33, state, `${at(k)},1`).fev);
  fev.push(...frame(33, state, `${to},0`).fev);
  return fev;
}
const one = (fev, verb, from) => fev.length === 1 && fev[0].verb === verb && fev[0].from === from;

for (const id of ["lamp1", "lamp2", "lamp3", "blind_w", "blind_d"]) check(!!w[id] && w[id].clickable, `${id} is on the glass and takes a press`);

/* Each lamp: a tap reports the toggle from that lamp and nothing else; the picture is the server's, so the lamp lights when the state says. */
for (const id of ["lamp1", "lamp2", "lamp3"]) {
  const off = box(settle(START), id);
  const got = tap(id, START);
  check(one(got, "light.toggle", id), `a tap on ${id} reports light.toggle from ${id} once (${JSON.stringify(got)})`);
  check(box(settle({ ...START, [id]: 1 }), id) !== off, `${id} is drawn lit when the state holds it on`);
  settle(START);
}

/* Each blind: a tap reports nothing; a drag down reports cover.set once on the lift above where it stood, a drag up below; the picture follows the value. */
for (const id of ["blind_w", "blind_d"]) {
  const open = { ...START, [id]: 0 }, shut = { ...START, [id]: 100 };
  const [x, y] = centre(id);
  const still = tap(id, START);
  check(still.length === 0, `a tap on ${id} reports nothing (${JSON.stringify(still)})`);
  const down = drag([x, y - 20], [x, y + 20], START);
  check(one(down, "cover.set", id) && down[0].value > START[id] && down[0].value <= 100,
    `a drag down on ${id} reports cover.set once, above ${START[id]} (${JSON.stringify(down)})`);
  /* The drag moved the value on the glass; the server reaches it (till then it is pending, #1468), then sends the
   * reading it holds, and a drag up starts from that. */
  settle({ ...START, [id]: down[0].value });
  const high = { ...START, [id]: 80 };
  settle(high);
  const up = drag([x, y + 20], [x, y - 20], high);
  check(one(up, "cover.set", id) && up[0].value < 80 && up[0].value >= 0,
    `a drag up on ${id} reports cover.set once, below 80 (${JSON.stringify(up)})`);
  settle({ ...START, [id]: up[0].value });
  check(box(settle(shut), id) !== box(settle(open), id), `${id} is drawn differently open and shut`);
}

/* A drag that starts on a lamp hanging in front of the door's drag box is the door's: one cover.set from blind_d on the lift, no
 * light.toggle (the lamp's tap is cancelled); a press that moves less than the slop is still the lamp's tap; a lamp with no drag node
 * under it keeps a press that moves, as a tap. */
{
  const start = { ...START, blind_d: 40 };
  for (const lamp of ["lamp1", "lamp2"]) {
    const [x, y] = centre(lamp);
    settle(start);
    const down = drag([x, y], [x, y + 40], start);
    check(one(down, "cover.set", "blind_d") && down[0].value > 40 && down[0].value <= 100,
      `a drag down from ${lamp} reports cover.set from blind_d once, above 40, and no light.toggle (${JSON.stringify(down)})`);
    const high = { ...START, blind_d: 80 };
    settle(high);
    const up = drag([x, y + 20], [x, y - 10], high);
    check(up.every((e) => e.verb !== "light.toggle"), `a drag up starting on ${lamp} reports no light.toggle (${JSON.stringify(up)})`);
    settle(START);
    const wobble = drag([x, y], [x + 1, y + 2], START, 2);
    check(one(wobble, "light.toggle", lamp), `a press on ${lamp} that moves 2 px is still its tap (${JSON.stringify(wobble)})`);
  }
  /* A drag that starts on the door clear of a lamp and crosses that lamp stays the door's: no light.toggle. */
  for (const lamp of ["lamp1", "lamp2"]) {
    const [x] = centre(lamp), door = w.blind_d, below = w[lamp].y + w[lamp].h + 30, past = w[lamp].y - 20;
    check(x > door.x && x < door.x + door.w && below < door.y + door.h, `${lamp}: the crossing drag starts on blind_d, 30 px below ${lamp}`);
    const high = { ...START, blind_d: 80 };
    settle(high);
    const across = drag([x, below], [x, past], high, 16);
    check(one(across, "cover.set", "blind_d") && across[0].value < 80,
      `a drag up that starts on blind_d below ${lamp} and crosses it reports cover.set from blind_d once, no light.toggle (${JSON.stringify(across)})`);
    settle(START);
  }
  const [x3, y3] = centre("lamp3");
  const away = drag([x3, y3], [x3, y3 + 40], START);
  check(one(away, "light.toggle", "lamp3"), `a press on lamp3, which has no drag node under it, that moves is still its tap (${JSON.stringify(away)})`);
}

/* Two tap areas that overlap: the press goes to the node whose centre is nearest, symmetric about the midpoint, on the boards
 * where the lamps' 7 mm areas overlap as on the ones where they do not. */
for (const [width, height, dpi, shape] of [[480, 320, 165, "rect"], [320, 240, 167, "rect"], [240, 240, 188, "round"]]) {
  const rig = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", "LUMILANG_THEME_DISPLAY=colour"], files: new Map() });
  let up = false;
  const go = (tick, touch) => {
    const argv = ["--size", `${width}x${height}`, "--dpi", String(dpi), "--shape", shape, "--nav", "gesture", "--scale", "1", "--tick", String(tick), "--seed", "1",
      "--doc", "/doc.lumi.json", "--state", JSON.stringify(START), "--raw", "/f"];
    if (up) argv.push("--resume");
    if (touch) argv.push("--touch", touch);
    up = true;
    rig.files.set("doc.lumi.json", DOC);
    rig.files.set("cmd", enc.encode(argv.join("\0")));
    const out = String(rig.call().stdout ?? "");
    return { w: Object.fromEntries(lines(out, "@@W").map((x) => [x.name, x])), fev: lines(out, "@@FEV") };
  };
  const g = go(1000).w;
  const hit = (x, y) => { go(50, `${x},${y},1`); return go(33, `${x},${y},0`).fev.map((e) => e.from).join(); };
  for (const [a, b] of [["lamp1", "lamp2"], ["lamp2", "lamp3"]]) {
    const mid = (g[a].cx + g[b].cx) / 2, y = Math.round((g[a].cy + g[b].cy) / 2);
    const inside = (id, x) => x >= g[id].x && x < g[id].x + g[id].w;
    const wants = [];
    for (const d of [-9, -4, -1.5, 1.5, 4, 9]) {
      const x = Math.round(mid + d);
      if (!inside(a, x) && !inside(b, x)) continue;
      wants.push([x, d < 0 ? a : b]);
    }
    const bad = wants.filter(([x, want]) => hit(x, y) !== want);
    check(wants.length > 0 && !bad.length, `${width}x${height} ${shape}: taps around the midpoint of ${a} and ${b} go to the nearer lamp (${wants.length} points${bad.length ? `, wrong at ${JSON.stringify(bad)}` : ""})`);
  }
}

if (fail.length) {
  console.error(`\ntest_taps: ${fail.length} failure(s)`);
  process.exitCode = 1;
} else console.log("\ntest_taps: all pass");
