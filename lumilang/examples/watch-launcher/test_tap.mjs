/* A tap on each of watch-launcher's eight buttons emits that instance's verb
 * from `repeat.binding`: real touch samples through render.wasm's resident
 * instance, the same LVGL click path the docs page and the panel use, on a
 * 240x240 round panel at 188 dpi, the state re-sent every frame as the docs
 * page sends it.
 *
 *   node lumilang/examples/watch-launcher/test_tap.mjs [render.wasm]
 *
 * @req UI-51
 */
import { readFileSync, existsSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

if (process.argv.includes("--help") || process.argv.includes("-h")) {
  console.log("usage: node lumilang/examples/watch-launcher/test_tap.mjs [render.wasm]\n"
    + "Taps each of the eight buttons through render.wasm's resident instance (240x240 round,\n"
    + "188 dpi) and checks each emits its own verb from repeat.binding.");
  process.exit(0);
}
const HERE = dirname(fileURLToPath(import.meta.url));
// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const ROOT = firmwareRoot(HERE) ?? resolve(HERE, "..", "..", "..");
const { resident } = await import(join(ROOT, "tools", "websim", "wasi.js"));
const wasm = resolve(process.argv[2] || join(ROOT, "tools", "wasmsim", "build", "render.wasm"));
if (!existsSync(wasm)) {
  console.error(`test_tap: no renderer at ${wasm}\n  build one: python3 tools/wasmsim/wasmsim.py build`);
  process.exit(2);
}

const DOC = readFileSync(join(HERE, "watch-launcher.lumi.json"));
const STATE = readFileSync(join(HERE, "watch-launcher.state.json"), "utf8");
const VERBS = JSON.parse(STATE).verbs;
const enc = new TextEncoder();
const inst = await resident(await WebAssembly.compile(readFileSync(wasm)),
  { env: ["LUMILANG_THEME=hearth-dark"], files: new Map() });

function frame(tick, extra = []) {
  const argv = ["--size", "240x240", "--dpi", "188", "--shape", "round", "--nav", "gesture",
    "--scale", "1", "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json",
    "--state", STATE, "--raw", "/f", ...extra];
  inst.files.set("doc.lumi.json", DOC);
  inst.files.set("cmd", enc.encode(argv.join("\0")));
  return String(inst.call().stdout ?? "");
}

const lines = (out, tag) => out.split("\n").filter((l) => l.startsWith(`${tag} `))
  .map((l) => JSON.parse(l.slice(tag.length + 1)));

const widgets = Object.fromEntries(lines(frame(1000), "@@W").map((w) => [w.name, w]));
const fail = [];
VERBS.forEach((want, i) => {
  const w = widgets[`app_${i}`];
  if (!w) { fail.push(`app_${i} is not on the glass`); return; }
  const at = `${Math.round(w.x + w.w / 2)},${Math.round(w.y + w.h / 2)}`;
  frame(50, ["--resume", "--touch", `${at},1`]);
  const got = lines(frame(200, ["--resume", "--touch", `${at},0`]), "@@FEV");
  const ok = got.length === 1 && got[0].verb === want && got[0].from === `app_${i}`;
  console.log(`${ok ? "ok  " : "FAIL"} tap at ${at} on app_${i} emits ${JSON.stringify(got)} (want ${want})`);
  if (!ok) fail.push(`app_${i}`);
});
console.log(fail.length ? `\n${fail.length} FAILED: ${fail.join(", ")}` : "\nevery button emits its own verb");
process.exitCode = fail.length ? 1 : 0;
