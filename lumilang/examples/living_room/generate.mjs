#!/usr/bin/env node
/* Generates living_room.lumi.json and its state files from ./living_room.gen.mjs; `--check` diffs and validates (the lumilang-scenes harness's modes). */
import { spawnSync } from "node:child_process";
import { existsSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { formatJson } from "@lumilang/format";
import { dropNotes } from "@lumilang/check/lumilangwalk";
import { checkNotes, stateText } from "@lumilang/scenes";
import { drift } from "@lumilang/scenes/harness";
import * as gen from "./living_room.gen.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const REPO = resolve(HERE, "..", "..", "..");
const argv = process.argv.slice(2);
const unknown = argv.find((a) => !["--check", "--print"].includes(a));
if (unknown) { console.error(`usage: node generate.mjs [--check | --print]  (got ${unknown})`); process.exit(2); }

const out = gen.run();
const notes = checkNotes(out.document);
if (notes.length) { console.error(notes.join("\n")); process.exit(1); }
const path = (name) => join(HERE, name);
const want = [{ path: path(`${gen.id}.lumi.json`), text: formatJson(JSON.stringify(dropNotes(out.document))) },
  { path: path(`${gen.id}.state.json`), text: stateText(out.state) },
  ...Object.entries(out.cases).map(([k, v]) => ({ path: path(`${gen.id}-${k}.state.json`), text: stateText(v) }))];

/** lumilangcheck as CI runs it: the example manifest and one state; the reason it refused, else null. */
function refused(doc, state) {
  const bin = join(REPO, "node_modules", ".bin", "lumilangcheck");
  const r = spawnSync(process.execPath, ["--no-warnings", bin, doc, "--manifest", join(REPO, "lumilang", "manifest.example.json"), ...(state ? ["--state", state] : [])], { encoding: "utf8" });
  return r.status === 0 ? null : `${r.stdout}${r.stderr}`.trimEnd();
}

if (argv.includes("--print")) {
  console.log(JSON.stringify(out.document, null, 2));
} else if (!argv.includes("--check")) {
  for (const { path: p, text } of want) { writeFileSync(p, text); console.log(`wrote ${relative(REPO, p)}`); }
} else {
  const d = drift(want, REPO);
  if (d) { console.log(d); process.exit(1); }
  for (const { path: p } of want.slice(1)) {
    const why = refused(want[0].path, p);
    if (why) { console.log(why); console.log(`DRIFT: lumilangcheck refuses ${relative(REPO, want[0].path)} with ${relative(HERE, p)}`); process.exit(1); }
  }
  // The annotated document must pass too: a note is dropped before any check, never left to break one.
  const tmp = mkdtempSync(join(tmpdir(), "living-room-"));
  try {
    const annotated = join(tmp, "annotated.lumi.json");
    writeFileSync(annotated, JSON.stringify(out.document));
    const why = refused(annotated, null);
    if (why) { console.log(why); console.log("DRIFT: lumilangcheck refuses the annotated document"); process.exit(1); }
  } finally { rmSync(tmp, { recursive: true, force: true }); }
  console.log(`${relative(REPO, want[0].path)}: matches, and lumilangcheck accepts it`);
}
