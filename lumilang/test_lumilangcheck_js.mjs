/* Smoke test for the lumilangcheck.js POC (see its own header): every
 * check runs, with no exceptions, against the real corpus CI already checks
 * with the Python tool (build.yml's "Every document must pass before it can
 * ship" step) - home.lumi.json, every plugin document, and every worked
 * example under lumilang/examples/. Not itself run by CI (the POC isn't
 * wired in); run by hand: `node lumilang/test_lumilangcheck_js.mjs`. */
import fs from "fs";
import path from "path";
import { check } from "./lumilangcheck.js";

const HERE = new URL(".", import.meta.url).pathname;
let crashed = 0;

function run(name, docPath, opts = {}) {
  console.log(`\n=== ${name} ===`);
  const docText = fs.readFileSync(docPath, "utf8");
  const doc = JSON.parse(docText);
  try {
    const problems = check(doc, { ...opts, docText });
    for (const [kind, msg] of problems) {
      const mark = kind === "info" ? "  ok  " : kind === "warn" ? " WARN " : " FAIL ";
      console.log(`[${mark}] ${kind.padEnd(11)} ${msg}`);
    }
  } catch (e) {
    crashed++;
    console.log("THREW:", e.stack || e.message);
  }
}

const man = JSON.parse(fs.readFileSync(`${HERE}manifest.example.json`, "utf8"));
const stateText = fs.readFileSync(`${HERE}state.example.json`, "utf8");
run("home.lumi.json", `${HERE}home.lumi.json`, { manifest: man, state: JSON.parse(stateText), stateText });

const examplesDir = `${HERE}examples`;
for (const name of fs.readdirSync(examplesDir).sort()) {
  const p = `${examplesDir}/${name}/${name}.lumi.json`;
  if (fs.existsSync(p)) run(name, p);
}

const pluginsDir = new URL("../plugin/plugins/", import.meta.url).pathname;
for (const dir of fs.readdirSync(pluginsDir).sort()) {
  const full = path.join(pluginsDir, dir);
  if (!fs.statSync(full).isDirectory()) continue;
  for (const f of fs.readdirSync(full).sort()) {
    if (f.endsWith(".lumi.json")) run(f, path.join(full, f));
  }
}

console.log(crashed ? `\n${crashed} document(s) threw` : "\nno document threw");
process.exitCode = crashed ? 1 : 0;
