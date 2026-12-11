/* The thermostat's + and - keys through render.wasm's resident instance: real
 * touch samples on the LVGL click path, the state re-sent every frame as the
 * docs page sends it. Each tap steps `sp` by 0.5 in the tap's own frame (the
 * label and the ring), holds at 16 and 30, and reports the value it wrote as
 * `heat.setpoint` from `sp`, as a drag's release does.
 *
 *   node lumilang/examples/thermostat/test_thermostat.mjs [render.wasm]
 *
 * @req UI-57
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/thermostat/test_thermostat.mjs [render.wasm]\n"
    + "Taps the thermostat's + and - keys through render.wasm's resident instance (320x240, 150 dpi)\n"
    + "and checks each steps the setpoint by 0.5 within 16-30 and reports it.");
  process.exit(0);
}
const HERE = dirname(fileURLToPath(import.meta.url));
// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const ROOT = firmwareRoot(HERE) ?? resolve(HERE, "..", "..", "..");
const { resident } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_thermostat: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}
const DOC = readFileSync(join(HERE, "thermostat.lumi.json"));
const enc = new TextEncoder();
const module = await WebAssembly.compile(readFileSync(wasm));
const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `)).map((l) => JSON.parse(l.slice(tag.length + 1)));
const fail = [];
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) fail.push(what); };

async function panel(sp) {
  const inst = await resident(module, { env: ["LUMILANG_THEME=hearth-dark", "LUMILANG_THEME_DISPLAY=colour"], files: new Map() });
  const state = JSON.stringify({ sp });
  const frame = (tick, touch, resume = true) => {
    const argv = ["--size", "320x240", "--dpi", "150", "--shape", "rect", "--nav", "gesture", "--scale", "1",
      "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json", "--state", state, "--raw", "/f"];
    if (resume) argv.push("--resume");
    if (touch) argv.push("--touch", touch);
    inst.files.set("doc.lumi.json", DOC);
    inst.files.set("cmd", enc.encode(argv.join("\0")));
    const out = String(inst.call().stdout ?? "");
    return { w: Object.fromEntries(lines(out, "@@W").map((x) => [x.name, x])), fev: lines(out, "@@FEV"),
      px: Buffer.from(inst.files.get("f-320x240.rgb")).toString("base64") };
  };
  const w = frame(1000, null, false).w;
  const tap = (id) => {
    const c = `${Math.round(w[id].x + w[id].w / 2)},${Math.round(w[id].y + w[id].h / 2)}`;
    frame(50, `${c},1`);
    const f = frame(120, `${c},0`);
    return { shown: f.w.sp_txt.text, fev: f.fev, px: f.px };
  };
  return { w, tap, frame };
}

const p = await panel(21.5);
check(p.w.up && p.w.down, "the + and - keys are on the screen");
const up = p.tap("up");
check(up.shown === "22.0", `+ steps 21.5 to 22.0, at the step's one decimal, in the tap's frame (${up.shown})`);
check(up.fev.length === 1 && up.fev[0].verb === "heat.setpoint" && up.fev[0].from === "sp" && up.fev[0].value === 22,
  `+ reports heat.setpoint 22 from sp (${JSON.stringify(up.fev)})`);
const down = p.tap("down");
check(down.shown === "21.5" && down.fev.length === 1 && down.fev[0].value === 21.5, `- steps back to 21.5 and reports it (${down.shown}, ${JSON.stringify(down.fev)})`);

/* The ring draws what a fresh render at that value draws, in the tap's frame. */
const fresh = await panel(22);
const again = p.tap("up");
check(again.px === fresh.frame(50).px, "the tapped screen is the screen a server-sent 22 draws");

for (const [start, id, end] of [[29.5, "up", 30], [16.5, "down", 16]]) {
  const q = await panel(start);
  const first = q.tap(id), second = q.tap(id);
  check(first.shown === end.toFixed(1) && second.shown === end.toFixed(1),
    `${id} from ${start} holds at ${end} (${first.shown}, ${second.shown})`);
  check(second.fev.length === 1 && second.fev[0].value === end, `and a tap at the end still reports ${end} (${JSON.stringify(second.fev)})`);
}

console.log(`thermostat keys: ${fail.length} failure(s)`);
process.exitCode = fail.length ? 1 : 0;
