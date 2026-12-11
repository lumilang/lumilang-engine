#!/usr/bin/env node
/* The ported helpers against the Python modules they replace, call by call, while those modules exist (lumilang/examples/_house.py,
 * _meter.py, _room.py, lumilang/components.py). Also checks the package's recorded copy of the Python answers is current.
 *
 *   node lumilang/examples/test_scenes_parity.mjs             compare live
 *   node lumilang/examples/test_scenes_parity.mjs --record    rewrite the package's test/fixtures/python-parity.json
 *
 * Delete this file with the last Python module; the package's own parity test then stands on the recording. */
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { dropNotes } from "@lumilang/check/lumilangwalk";
import { fmtG, pyRound } from "@lumilang/scenes";
import { CASES, numberCases } from "@lumilang/scenes/parity-cases";

// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (dirname(dir) === dir ? null : existsSync(join(dir, "plugin", "host")) ? dir : firmwareRoot(dirname(dir)));
const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = firmwareRoot(HERE) ?? join(HERE, "..", "..");
const FIXTURE = join(ROOT, "lumilang-tools", "packages", "lumilang-scenes", "test", "fixtures", "python-parity.json");
const PY = `
import json, sys
sys.path.insert(0, "lumilang/examples"); sys.path.insert(0, "lumilang")
import _house as h, _meter as meter, _room as room, components as comp
from _house import tidy
job = json.load(sys.stdin)
env = {"h": h, "meter": meter, "room": room, "comp": comp, "tidy": tidy}
out = {"cases": {n: eval(e, env) for n, e in job["cases"].items()}}
v, hv = job["values"], job["halves"]
out["numbers"] = {"values": v, "halves": hv, "g3": [format(x, ".3g") for x in v], "g4": [format(x, ".4g") for x in v],
                  "g6": [format(x, "g") for x in v], "round": [round(x) for x in hv]}
print(json.dumps(out, ensure_ascii=False))
`;

const { values, halves } = numberCases();
const r = spawnSync("python3", ["-c", PY], { cwd: ROOT, input: JSON.stringify({ cases: Object.fromEntries(CASES.map((c) => [c.name, c.py])), values, halves }), encoding: "utf8", maxBuffer: 1 << 28 });
if (r.status !== 0) { console.error(r.stderr); process.exit(1); }
const python = JSON.parse(r.stdout);
// key order is part of the bytes: compare text, with numbers normalised the way JSON has them
const text = (v) => JSON.stringify(JSON.parse(JSON.stringify(v)));

if (process.argv.includes("--record")) {
  writeFileSync(FIXTURE, `${JSON.stringify(python)}\n`);
  console.log(`wrote ${FIXTURE.slice(ROOT.length + 1)}`);
  process.exit(0);
}

for (const c of CASES) assert.equal(text(dropNotes(c.js())), text(python.cases[c.name]), `case ${c.name}`);
const n = python.numbers;
values.forEach((v, i) => {
  assert.equal(fmtG(v, 3), n.g3[i], `${v} .3g`);
  assert.equal(fmtG(v, 4), n.g4[i], `${v} .4g`);
  assert.equal(fmtG(v, 6), n.g6[i], `${v} g`);
});
halves.forEach((v, i) => assert.equal(pyRound(v), n.round[i], `round(${v})`));
assert.equal(readFileSync(FIXTURE, "utf8"), `${JSON.stringify(python)}\n`, "test/fixtures/python-parity.json is stale: run with --record");
console.log(`${CASES.length} helper calls and ${values.length} formatted numbers match Python's`);
