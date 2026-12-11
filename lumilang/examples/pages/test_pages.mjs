/* The pages_* variants operated through render.wasm's resident instance, the docs page's own path, the state re-sent
 * every frame as a server would: the dots switch pages on the panel, one control on each page reports, a sideways drag
 * moves the carousel with the finger and snaps, the vertical variants scroll with and without snap, the opener variants
 * go in and come back, the sheet opens and closes, and pages_sonos, sonos_mixer as page 2, opens and switches pages.
 *
 *   node lumilang/examples/pages/test_pages.mjs [render.wasm]
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/pages/test_pages.mjs [render.wasm]\n"
    + "Switches pages and works one control a page in every pages_* variant through render.wasm (480x320),\n"
    + "and opens pages_sonos (sonos_mixer as page 2) and switches its pages.");
  process.exit(0);
}
const HERE = dirname(fileURLToPath(import.meta.url));
const EX = resolve(HERE, "..");
// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const ROOT = firmwareRoot(HERE) ?? resolve(EX, "..", "..");
const { resident } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_pages: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}
const W = 480, H = 320, DPI = 165;
const enc = new TextEncoder();
const module = await WebAssembly.compile(readFileSync(wasm));
const LUMILANGCHECK = join(ROOT, "lumilang-tools", "packages", "lumilangcheck");
const { resolve: resolveUse } = await import(pathToFileURL(join(LUMILANGCHECK, "lumilanglib.js")));
const { loadLibs } = await import(pathToFileURL(join(LUMILANGCHECK, "libload.js")));   // namecheck: ok libload.js exports loadLibs
const libraries = loadLibs([join(ROOT, "lumilang", "lib")]);
const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };

/* One resident renderer on `file` as a sender resolves it (its `needle` and `ticks` lowered to std instances), its state
 * re-sent each frame; a frame takes an optional touch "x,y,down". */
async function open(file, state) {
  const resolved = resolveUse(JSON.parse(readFileSync(file, "utf8")), libraries);
  if (resolved.problems.length) throw new Error(`${file}: ${JSON.stringify(resolved.problems)}`);
  const doc = enc.encode(JSON.stringify(resolved.doc));
  const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", "LUMILANG_THEME_DISPLAY=colour"], files: new Map() });
  let booted = false;
  const s = { state };
  s.frame = (tick, touch) => {
    const argv = ["--size", `${W}x${H}`, "--dpi", String(DPI), "--shape", "rect", "--nav", "gesture", "--scale", "1",
      "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json", "--state", JSON.stringify(s.state), "--raw", "/f"];
    if (booted) argv.push("--resume");
    if (touch) argv.push("--touch", touch);
    booted = true;
    inst.files.set("doc.lumi.json", doc);
    inst.files.set("cmd", enc.encode(argv.join("\0")));
    const r = inst.call();
    const out = String(r.stdout ?? "");
    s.out = out + String(r.stderr ?? "");
    s.w = Object.fromEntries(lines(out, "@@W").map((x) => [x.name, x]));
    return { w: s.w, fev: lines(out, "@@FEV"), px: inst.files.get(`f-${W}x${H}.rgb`) };
  };
  s.settle = () => { for (let i = 0; i < 30; i++) s.frame(33); return s.frame(33); };
  s.centre = (id) => [Math.round(s.w[id].x + s.w[id].w / 2), Math.round(s.w[id].y + s.w[id].h / 2)];
  s.tap = (id) => { const at = s.centre(id); const a = s.frame(50, `${at},1`).fev; return [...a, ...s.frame(33, `${at},0`).fev]; };
  /* down at `from`, `steps` moves to `to`, up there; `mid` sees the frame halfway */
  s.drag = (from, to, steps = 12, mid = () => {}) => {
    const at = (k) => from.map((v, j) => Math.round(v + (to[j] - v) * k / steps));
    const fev = [...s.frame(33, `${from},1`).fev];
    for (let k = 1; k <= steps; k++) {
      fev.push(...s.frame(33, `${at(k)},1`).fev);
      if (k === steps / 2) mid(s.w);
    }
    fev.push(...s.frame(33, `${to},0`).fev);
    return fev;
  };
  s.frame(1000);
  return s;
}
const variant = (name) => [join(EX, name, `${name}.lumi.json`), JSON.parse(readFileSync(join(EX, name, `${name}.state.json`), "utf8"))];
const built = (s) => ["p0", "p1", "p2", "p4", "p5"].filter((p) => s.w[p]);
const one = (fev, verb) => fev.length === 1 && fev[0].verb === verb;

/* pages: the dots set `page`; only that page is built; a control on each page reports. */
{
  const s = await open(...variant("pages"));
  check(built(s).join() === "p1", `pages opens on page 1 alone (${built(s)})`);
  const k = s.tap("kitchen");
  check(one(k, "kitchen.toggle"), `page 1: a tap on the kitchen tile reports kitchen.toggle (${JSON.stringify(k)})`);
  for (const n of [2, 4, 5, 1]) {
    s.tap(`dot${n}`);
    s.settle();
    check(built(s).join() === `p${n}`, `a tap on dot ${n} builds page ${n} and only it (${built(s)})`);
    if (n === 2) {
      const [x, y] = s.centre("ch1");
      const f = s.drag([x, y + 15], [x, y - 25]);
      check(one(f, "fader.set"), `page 2: a drag on the fader reports fader.set once (${JSON.stringify(f)})`);
    }
    if (n === 4) {
      const l = s.tap("lamp1");
      check(one(l, "light.toggle") && l[0].from === "lamp1", `page 4: a tap on lamp1 reports light.toggle (${JSON.stringify(l)})`);
    }
    if (n === 5) {
      const box = (f) => { const { x, y, w, h } = s.w["ck.dial_box"]; const rows = [];
        for (let r = y; r < y + h; r++) rows.push(Buffer.from(f.px.subarray((r * W + x) * 3, (r * W + x + w) * 3)).toString("base64"));
        return rows.join(""); };
      const before = box(s.settle());
      s.state = { ...s.state, sec_n: (s.state.sec_n + 20) % 60 };
      check(box(s.settle()) !== before, "page 5: the clock's hands move with the time the state carries");
    }
  }
}

/* pages_carousel: every page built; a sideways drag moves the row with the finger, and the lift snaps to a page.
 * 320 px in 0.8 s: a faster swipe lands two or three pages on. */
{
  const s = await open(...variant("pages_carousel"));
  check(built(s).join() === "p1,p2,p4,p5", `pages_carousel builds every page (${built(s)})`);
  const y = H - 8;
  let midX = null;
  s.drag([400, y], [80, y], 24, (w) => { midX = w.p1.x; });
  check(midX !== null && midX < -100 && midX > -220, `halfway through a 320 px drag the first page has followed the finger (x ${midX})`);
  s.settle();
  check(s.w.p2.x === 0, `on the lift it snaps to page 2 (x ${s.w.p2.x})`);
  const [fx, fy] = s.centre("ch1");
  const f = s.drag([fx, fy + 15], [fx, fy - 25]);
  check(one(f, "fader.set"), `page 2's fader still takes its own drag after the swipe (${JSON.stringify(f)})`);
}

/* pages_snap and pages_scroll: a drag up moves the column; with snap it lands on a page, without it stays where the finger left it. */
for (const [name, snaps] of [["pages_snap", true], ["pages_scroll", false]]) {
  const s = await open(...variant(name));
  const pitch = s.w.p2.y - s.w.p1.y;
  s.drag([20, 290], [20, 90], 24);
  s.settle();
  const y1 = s.w.p1.y;
  check(snaps ? y1 === -pitch : (y1 < 0 && y1 > -pitch),
    `${name}: after a 200 px drag up page 1 sits at y ${y1} (${snaps ? "a page boundary" : "where the finger left it"})`);
}

/* pages_overview and pages_drill: page 0 opens a page full screen; its back key comes back. */
for (const name of ["pages_overview", "pages_drill"]) {
  const s = await open(...variant(name));
  check(built(s).join() === "p0", `${name} opens on its picker (${built(s)})`);
  s.tap("open4");
  s.settle();
  check(built(s).join() === "p4", `${name}: a tap opens page 4 (${built(s)})`);
  s.tap("back4");
  s.settle();
  check(built(s).join() === "p0", `${name}: the back key returns to the picker (${built(s)})`);
}

/* pages_sheet: More raises the sheet over page 2; a tap outside stops at the scrim; Close lowers it. */
{
  const s = await open(...variant("pages_sheet"));
  s.tap("more_key");
  s.settle();
  check(!!s.w["more.sheet"], "pages_sheet: More raises the sheet");
  s.frame(50, "240,20,1");
  s.frame(33, "240,20,0");
  s.settle();
  check(!!s.w["more.sheet"] && !s.w.p1, "a tap above the sheet stops at the scrim: the sheet stays, the page under it is untouched");
  s.tap("close");
  s.settle();
  check(!s.w["more.sheet"], "Close lowers the sheet");
}

/* pages_sonos: charged its dearest page, not all four (#1445), so it opens on the twelve-strip mixer and switches. */
{
  const s = await open(...variant("pages_sonos"));
  check(built(s).join() === "p2" && !/refusing/.test(s.out), `pages_sonos opens on page 2 alone (${built(s)}${s.out.match(/refusing[^\n]*/)?.[0] ?? ""})`);
  for (const n of [4, 1, 2]) {
    s.tap(`dot${n}`);
    s.settle();
    check(built(s).join() === `p${n}`, `pages_sonos: a tap on dot ${n} builds page ${n} and only it (${built(s)})`);
  }
}

if (fail.length) {
  console.error(`\ntest_pages: ${fail.length} failure(s)`);
  process.exitCode = 1;
} else console.log("\ntest_pages: all pass");
