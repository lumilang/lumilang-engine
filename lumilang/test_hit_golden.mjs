/* hitshape.js's hitContains() gives lumilang_hit_math.h's hit_test() answer at every point of lumilang/hit_golden.txt.
 * `node lumilang/test_hit_golden.mjs`; test_hit_golden.py runs it. @req UI-103 */
import fs from "node:fs";
import path from "node:path";
import { hitContains } from "../lumilang-tools/packages/lumilangcheck/hitshape.js";

const here = path.dirname(new URL(import.meta.url).pathname);
const SHOWN = 6;

/* A blob's words as hitshape.js's pieces, box units as percent. */
function pieces(words) {
  const out = [];
  let cursor = 1;
  for (let piece = 0; piece < words[0]; piece++, cursor++) {
    const kind = words[cursor] & 15, n = words[cursor] >> 4;
    const take = kind === 1 ? 2 * n : kind === 3 ? 3 : 4;
    const values = words.slice(cursor + 1, cursor + 1 + take).map((unit) => unit / 100);
    cursor += take;
    if (kind === 1) out.push({ shape: "poly", points: values.reduce((found, _, column) => (column % 2 ? found : [...found, [values[column], values[column + 1]]]), []) });
    else if (kind === 3) out.push({ shape: "circle", at: [values[0], values[1]], radius: values[2] });
    else out.push({ shape: "ellipse", at: [values[0], values[1]], radius: [values[2], values[3]] });
  }
  return out;
}

const cases = [];
for (const line of fs.readFileSync(path.join(here, "hit_golden.txt"), "utf8").split("\n")) {
  const [head, ...rest] = line.split(" ");
  if (head === "blob") cases.push({ blob: rest.map(Number), rows: [] });
  else if (head === "hit") Object.assign(cases.at(-1), { name: rest[0], w: +rest[1], h: +rest[2] });
  else if (head === "outline" || head === "pad" || head === "ring") cases.push({ skip: true, rows: [] });
  else if (head === "x" || head === "y") cases.at(-1)[head + "s"] = rest.map(Number);
  else if (line && !line.startsWith("# ") && !cases.at(-1).skip) cases.at(-1).rows.push(line);
}

let points = 0, bad = 0, total = 0;
for (const entry of cases.filter((x) => !x.skip)) {
  total++;
  const hit = pieces(entry.blob), wrong = [];
  entry.ys.forEach((y, row) => entry.xs.forEach((x, column) => {
    points++;
    if (hitContains(hit, entry.w, entry.h, x, y) !== (entry.rows[row][column] === "#")) wrong.push([x, y, entry.rows[row][column] === "#"]);
  }));
  if (wrong.length) {
    if (++bad <= SHOWN) console.log(`FAIL  hitshape.js ${entry.name} ${entry.w}x${entry.h} ${entry.blob}: ${wrong.length} points differ, first (x, y, panel) ${JSON.stringify(wrong.slice(0, 3))}`);
  }
}
console.log(`${bad ? "FAIL" : "ok  "}  hitshape.js agrees with the panel on ${points} points of ${total} cases (${bad} cases differ)`);
process.exit(bad ? 1 : 0);
