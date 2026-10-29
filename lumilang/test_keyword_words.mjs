/* The words no other test names, each in the smallest document that uses it (FMT-22): every case of
 * fixtures/keyword_words.json is sendable, and the rules that bound those words refuse what they should.
 * A closed vocabulary's refusal of a stranger is test_vocabulary_refusal.py's, over the same cases.
 * `node lumilang/test_keyword_words.mjs` */
import fs from "node:fs";
import * as fc from "@lumilang/check";

const HERE = new URL(".", import.meta.url).pathname;
const cases = JSON.parse(fs.readFileSync(`${HERE}fixtures/keyword_words.json`, "utf8")).cases;
const bad = [];
const errors = (doc) => fc.check(doc, {}).filter((finding) => finding.severity === "error");
const kinds = (doc) => new Set(errors(doc).map(fc.label));
const withDoc = (id, change) => {
  const copy = JSON.parse(JSON.stringify(cases.find((entry) => entry.doc.id === id).doc));
  change(copy);
  return copy;
};
let refusals = 0;
const refused = (doc, kind, why) => { refusals += 1; if (!kinds(doc).has(kind)) bad.push(`not refused (${kind}): ${why}`); };

for (const { case: what, doc } of cases) {
  const found = errors(doc);
  if (found.length) bad.push(`${doc.id} is refused (${what}): ${found.map(fc.line).join("; ")}`);
}
if (cases.length !== 11) bad.push(`${cases.length} cases, not the 11 the file holds`);

const dragOf = (doc) => doc.root.children[1].drag;
refused(withDoc("w_drag", (copy) => { dragOf(copy).min_radius = 40; dragOf(copy).max_radius = 40; }), "drag", "a drag whose min_radius is not below its max_radius");
refused(withDoc("w_drag", (copy) => { dragOf(copy).max_radius = 51; }), "schema", "a max_radius past 50 mm");
refused(withDoc("w_drag", (copy) => { dragOf(copy).zone = { ring: { inner: "5mm" } }; }), "drag", "zone.ring beside min_radius and max_radius");
const styleOf = (doc) => doc.root.children[0].style;
refused(withDoc("w_style", (copy) => { styleOf(copy).fill_blur = 101; }), "schema", "a fill_blur past 100 per cent");
refused(withDoc("w_style", (copy) => { styleOf(copy).fill_glow = 101; }), "schema", "a fill_glow past 100 per cent");
refused(withDoc("w_style", (copy) => { copy.root.children[0].touch_action = "auto"; }), "schema", "a touch_action that is not none");
const cameraOf = (doc) => doc.root.children[0].camera;
refused(withDoc("w_ramps", (copy) => { delete cameraOf(copy).ramps; }), "scene3d", "a shade ramp of several colours with neither camera levels nor ramps");
refused(withDoc("w_ramps", (copy) => { cameraOf(copy).ramps.wall = []; }), "schema", "a ramp with no level");

if (bad.length) { console.error(bad.join("\n")); process.exit(1); }
console.log(`test_keyword_words: ok (${cases.length} cases, ${refusals} refusals)`);
