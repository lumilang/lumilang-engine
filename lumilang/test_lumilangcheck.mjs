/* lumilangcheck.js's rules, each on the documents it was written for, plus the
 * corpus every caller ships. `node lumilang/test_lumilangcheck.mjs`, a validate step of its own. */
import fs from "node:fs";
import path from "node:path";
import * as fc from "@lumilang/check";
import * as fnames from "@lumilang/check/lumilangnames";
import { expand } from "@lumilang/check/lumilangexpand";
import { resolve } from "@lumilang/check/lumilanglib";
import { loadLibs } from "@lumilang/check/libload";
import { HIT_BYTES_BASE, HIT_PIECE_BYTES, hitBytes, hitContains, hitRingStatus } from "@lumilang/check/hitshape";

const HERE = path.dirname(new URL(import.meta.url).pathname);
const ROOT = path.dirname(HERE);
const read = (p) => fs.readFileSync(p, "utf8");
const json = (p) => JSON.parse(read(p));
const clone = (v) => JSON.parse(JSON.stringify(v));
// @req FMT-5 - the libraries an example's `use` names, as check_examples.py hands them to lumilangcheck.
const LIBS = fs.existsSync(`${ROOT}/lumilang/lib`) ? loadLibs([`${ROOT}/lumilang/lib`]) : [];
const bad = [];
const fail = (msg) => bad.push(msg);
/* A single check reads the document as check() hands it on: its value strings lowered to the wire form (FMT-29). What
 * check() refuses before any single check runs, a value string that does not compile or an old form, comes first. */
const low = (doc, state = null) => fc.lowerValues(doc, state).doc;
const refusals = (doc, state = null) => fc.check(doc, { state }).filter((f) => f.ref === "FMT-29" && f.severity === "error");
const problems = (fn, doc, ...args) => { const out = refusals(doc); fn(low(doc), ...args, out); return out; };
const kinds = (p) => new Set(p.map(fc.label));
const says = (p, text, kind = null) => p.some((f) => fc.line(f).includes(text) && (kind === null || fc.label(f) === kind));
const MANIFEST = json(`${HERE}/manifest.example.json`);
const FIXTURES = fs.readdirSync(`${HERE}/fixtures`).filter((f) => f.endsWith(".lumi.json")).sort()
  .map((f) => `${HERE}/fixtures/${f}`);

function corpus() {
  const out = [[`${HERE}/home.lumi.json`, { manifest: MANIFEST, stateFile: `${HERE}/state.example.json` }]];
  for (const name of fs.readdirSync(`${HERE}/examples`).sort()) {
    const p = `${HERE}/examples/${name}/${name}.lumi.json`;
    if (fs.existsSync(p)) out.push([p, {}]);
  }
  const plugins = `${ROOT}/plugin/plugins`;
  for (const dir of fs.readdirSync(plugins).sort()) {
    const full = path.join(plugins, dir);
    if (!fs.statSync(full).isDirectory()) continue;
    for (const f of fs.readdirSync(full).sort()) if (f.endsWith(".lumi.json")) out.push([path.join(full, f), {}]);
  }
  for (const f of FIXTURES) {
    const st = f.replace(/\.lumi\.json$/, ".state.json");
    out.push([f, { manifest: MANIFEST, stateFile: fs.existsSync(st) ? st : null }]);
  }
  return out;
}

function testCorpusIsSendable() {
  for (const [p, { manifest = null, stateFile = null }] of corpus()) {
    const docText = read(p);
    const stateText = stateFile ? read(stateFile) : null;
    let found;
    try {
      found = fc.check(JSON.parse(docText), { manifest, state: stateText && JSON.parse(stateText), libs: LIBS });
    } catch (e) {
      fail(`${path.relative(ROOT, p)}: lumilangcheck threw: ${e.stack || e.message}`);
      continue;
    }
    const fatal = found.filter((f) => f.severity === "error");
    if (fatal.length) fail(`${path.relative(ROOT, p)}: refused: ${JSON.stringify(fatal)}`);
  }
}

/* @req FMT-6 - a `_` member in every object of every shipped document, state and library changes no finding and no resolved text. */
function testNotesAreIgnored() {
  const noted = (v) => (Array.isArray(v) ? v.map(noted) : v && typeof v === "object" ? { _doc: "a note", ...Object.fromEntries(Object.entries(v).map(([k, x]) => [k, noted(x)])) } : v);
  const libs = LIBS.map(noted);
  let seen = 0;
  for (const [p, { manifest = null, stateFile = null }] of corpus()) {
    const doc = json(p);
    const state = stateFile ? json(stateFile) : null;
    const want = JSON.stringify(fc.check(doc, { manifest, state, libs: LIBS }));
    const got = JSON.stringify(fc.check(noted(doc), { manifest, state: state && noted(state), libs }));
    if (got !== want) fail(`${path.relative(ROOT, p)}: a note changed the findings: ${got.slice(0, 300)}`);
    if ("use" in doc && JSON.stringify(resolve(noted(doc), libs).doc) !== JSON.stringify(resolve(doc, LIBS).doc)) fail(`${path.relative(ROOT, p)}: a note changed what \`use\` resolves to`);
    seen++;
  }
  if (!seen) fail("no document to hold a note against");
  const one = { lumilang: 1, id: "t", root: { type: "box" } };
  if (fc.check({ ...one, _doc: "x", root: { _doc: "y", type: "box" } }).length !== fc.check(one).length) fail("a note on the root or a node is reported");
  if (!fc.check({ ...one, root: { type: "box", colour: 1, _doc: "y" } }).some((f) => f.severity === "error")) fail("a note hides a real error beside it");
}

/* @req UI-53 */
function testSwipeRules() {
  const doc = (swipe) => ({ lumilang: 1, id: "s", on: { swipe }, root: { type: "label", text: "x" } });
  const ok = fc.check(doc({ left: { emit: "page.next" }, up: { emit: "drawer" } }), { manifest: MANIFEST });
  if (ok.some((f) => f.severity === "error")) fail(`a left/up swipe is sendable: ${JSON.stringify(ok)}`);
  if (!says(ok, "replaces the panel's own home gesture", "info")) fail("a claimed up swipe says it takes home");
  for (const [swipe, why] of [[{ down: { emit: "x" } }, "down is the panel's"],
                              [{ left: { emit: { $: "v" } } }, "a swipe verb is literal"],
                              [{ left: { nav: "other" } }, "a swipe only emits"],
                              [{}, "an empty swipe map says nothing"]]) {
    if (!kinds(fc.check(doc(swipe))).has("schema")) fail(`schema refuses: ${why}`);
  }
  if (!kinds(problems(fc.checkSwipe, doc({ right: { emit: "sys.home" } }))).has("swipe")) fail("sys. swipe verb refused");
  if (!kinds(problems(fc.checkSwipe, doc({ up: { emit: "app.home" } }))).has("swipe")) fail("home swipe verb refused");
  const noFeature = { ...MANIFEST, features: MANIFEST.features.filter((f) => f !== "swipe") };
  if (!says(fc.check(doc({ up: { emit: "d" } }), { manifest: noFeature }), "`on.swipe` needs swipes, and this panel has none", "capability")) {
    fail("a device without the swipe feature refuses on.swipe");
  }
}

/* What a finding names - a node path and property, a token inside its `expr`, a style or a state key - exists; an editor has somewhere to put it. */
function anchored(doc, state, f) {
  if (f.path) {
    let v = doc;
    for (const seg of f.path.split("/")) {
      if (v && typeof v === "object" && seg in v) v = v[seg];
      else if (/^\d+$/.test(seg) && Array.isArray(v?.children)) v = v.children[Number(seg)];
      else return false;
    }
    for (const seg of f.property || []) {
      if (!(v && typeof v === "object" && seg in v)) return false;
      v = v[seg];
    }
    const text = typeof v === "string" ? v : v?.expr;   /* a token sits in a value string, or in an `expr` the panel writes back */
    return v !== undefined && (!f.token || (typeof text === "string" && f.token.at < f.token.end && f.token.end <= text.length));
  }
  if (f.style) return !!doc.classes && f.style in doc.classes;
  return !!f.state && !!state && f.state in state;
}

/* @req WEB-12 */
function testEveryFindingIsLocated() {
  for (const [p, { stateFile = null }] of corpus()) {
    const st = stateFile || p.replace(/\.lumi\.json$/, ".state.json");
    const state = fs.existsSync(st) ? json(st) : null;
    const doc = json(p);
    for (const f of fc.check(doc, { manifest: MANIFEST, state })) {
      if (!anchored(doc, state, f)) fail(`${path.relative(ROOT, p)}: [${fc.label(f)}] names no node, style or state key: ${fc.line(f)}`);
    }
  }
  const lone = { lumilang: 1, id: "t", root: { type: "col", children: [{ type: "label", text: "x", height: "{ab}" }] } };
  if (anchored(lone, null, { message: "a document-level remark" }) || anchored(lone, null, { path: "root/5" })
    || anchored(lone, null, { path: "root/0", property: ["nope"] }) || anchored(lone, null, { path: "root/0", property: ["height"], token: { at: 3, end: 5 } })
    || !anchored(lone, null, { path: "root/0", property: ["height"], token: { at: 1, end: 3 } })) {
    fail("anchored() must refuse a finding with no anchor, or a path, property or token that resolves to nothing");
  }
}

/* A finding carries severity, rule, node path, property and the token inside its expression; the CLI line is built from them. @req WEB-12 */
function testStructuredFindings() {
  const doc = { lumilang: 1, id: "t", root: { type: "box", children: [{ type: "label", text: "a", at: { x: "{i * 3 +}", y: 0 } }] } };
  const at = fc.check(doc).find((f) => f.data?.code === "value-end" && f.message.startsWith("the expression ends too early"));
  const want = { severity: "error", rule: "value-end", where: "root/0.at.x", path: "root/0", property: ["at", "x"], token: { at: 8, end: 9 } };
  if (!at || Object.entries(want).some(([k, v]) => JSON.stringify(at[k]) !== JSON.stringify(v))) {
    fail(`an at expression's syntax error: ${JSON.stringify(at)}, want ${JSON.stringify(want)}`);
  }
  /* check() says nothing past a value it refuses, so the frozen read is a document of its own */
  const frozen = fc.check({ lumilang: 1, id: "t", root: { type: "box", children: [{ type: "label", text: "a" }, { type: "box", height: "{4 + g.uptime}" }] } });
  const uptime = frozen.find((f) => /the `height` expression reads 'g.uptime'/.test(f.message));
  if (!uptime || fc.line(uptime) !== `root/1: ${uptime.message}. ${uptime.fix}.` || JSON.stringify(uptime.property) !== '["height"]' || JSON.stringify(uptime.token) !== '{"at":5,"end":13}') {
    fail(`a bound height reading g.uptime is marked on g.uptime: ${JSON.stringify(uptime)}`);
  }
  const typo = fc.check({ lumilang: 1, id: "t", root: { type: "label", txet: "a" } })[0];
  if (typo?.path !== "root/txet" || typo.data?.code !== "unknown-property" || typo.data.name !== "txet") fail(`a schema finding carries its fault: ${JSON.stringify(typo)}`);
  const dup = fc.check({ lumilang: 1, id: "t", root: { type: "col", children: [{ type: "box", id: "a" }, { type: "box", id: "a" }] } })
    .find((f) => f.data?.code === "duplicate-id");
  if (dup?.path !== "root/1" || dup.related?.path !== "root/0") fail(`a duplicate id points at its first use: ${JSON.stringify(dup)}`);
  const inline = fc.check({ lumilang: 1, id: "t", root: { type: "box", style: { from: 10 } } }).find((f) => f.rule === "arc");
  if (fc.line(inline || {}) !== `root.style: ${inline?.message}. ${inline?.fix}.` || inline.path !== "root" || inline.property?.[0] !== "style") {
    fail(`a class finding on an inline style is named by its node: ${JSON.stringify(inline)}`);
  }
}

/* One context table decides which rule names an expression may read where. @req WEB-12 */
function testExpressionContexts() {
  const line = (points) => ({ lumilang: 1, id: "t", root: { type: "line", width: 100, height: 100, points } });
  const errors = (document) => fc.check(document).filter((finding) => finding.severity === "error").map(fc.line);
  const rep = { repeat: { count: 4, period: 1000, x: "{i * 10 + progress * 5}", y: "{50% + 2mm}" } };
  if (errors(line([rep, [0, 0]])).length) fail(`\`progress\` in a points repeat block with a period is valid: ${errors(line([rep, [0, 0]]))}`);
  if (!errors(line([["{progress * 100}", 0], [0, 0]])).some((message) => message.includes("reads 'progress' outside a repeat block with a `period`"))) {
    fail("`progress` in a plain points coordinate is refused");
  }
  const bound = (expression) => errors({ lumilang: 1, id: "t", root: { type: "box", height: `{${expression}}` } });
  for (const name of ["progress", "vw", "g.uptime", "tick", "i"]) if (!bound(`${name} * 2`).length) fail(`a bound height reading '${name}' is refused`);
  if (bound("level * 2").length || bound("constructor * 2").length) fail("a bound height reading a state key, even one named like an Object member, is not refused");
  const at = (expr) => errors({ lumilang: 1, id: "t", root: { type: "box", children: [{ type: "label", text: "a", at: { x: `{${expr}}`, y: 0 } }] } });  // namecheck: ok fixture helper: the expression under test
  if (!at("g.uptime").length || at("level").length) fail("`at` reads a state key and refuses `g.uptime` (UI-55)");
}

/* lumilangnames.js groups names.json's words; a word it names is one the format defines. @req FMT-4 */
function testNames() {
  const names = json(new URL(import.meta.resolve("@lumilang/check/names.json")));
  const all = new Set([...names.keys, ...names.values]);
  for (const [group, words] of Object.entries(fnames)) {
    for (const w of words) if (!all.has(w)) fail(`lumilangnames.js ${group}: '${w}' is not in names.json`);
  }
}

/* @req UI-37 */
function testRouteRules() {
  const doc = (children) => ({ lumilang: 1, id: "r", root: { type: "row", children } });
  const run = (d) => problems(fc.checkRoute, d);
  const link = { type: "line", id: "ab", route: { from: "a.e", to: "b.w" } };
  const a = { type: "box", id: "a" }, b = { type: "box", id: "b" };
  if (run(doc([link, a, b])).length) fail(`a connector before its two targets is refused: ${JSON.stringify(run(doc([link, a, b])))}`);
  const refused = (children, why) => { if (!kinds(run(doc(children))).has("route")) fail(`not refused: ${why}`); };
  refused([link, a], "an end naming no id");
  refused([a, link, b], "a target listed before its connector");
  refused([{ type: "line", route: link.route }, a, b], "a connector without an id");
  refused([{ type: "line", id: "aa", route: { from: "a", to: "a" } }, a], "a route to itself");
  refused([link, a, { type: "col", id: "items", each: { $: "xs", limit: 4 }, children: [b] }], "a target inside an each");
  refused([{ type: "col", children: [link, a] }, b], "a target outside the connector's parent");
  refused([{ type: "box", id: "nb", route: { from: "a", to: "b" } }, a, b], "a route on a box");
  const p = run(doc([{ ...link, points: [[0, 0], [100, 100]] }, a, b]));
  if (kinds(p).has("route") || !says(p, "the points are drawn and the route is ignored", "info")) fail("points beside route must be information (points wins), not a refusal");
  const many = [...Array(9).keys()].map((i) => ({ ...link, id: `l${i}` }));
  refused([...many, a, b], "nine routes on one screen");
}

/* @req UI-35 */
function testMotionFeedback() {
  const flow = { type: "line", id: "p", width: "fill", height: 10, points: [[0, 5], [100, 5]],
    motion: { kind: "flow", value: { $: "watts", min: 0, max: 5000 } } };
  const label = { type: "label", text: "{watts}" };
  const run = (doc, strict = false) => problems((d, out) => fc.checkMotion(d, null, out, strict), doc);
  const base = { lumilang: 1, id: "m", root: { type: "col", children: [flow] } };
  const p = run(base);
  if (!says(p, "only motion 'flow' shows watts", "info")) fail("a flow carrying $watts alone is not summarised as information");
  if (kinds(p).has("motion")) fail("without the goal, a flow alone must not be a finding");
  if (!kinds(run({ ...base, still: true })).has("motion")) fail("with the goal, a flow that is the only reader of $watts must be a finding");
  if (kinds(run({ lumilang: 1, id: "m", still: true, root: { type: "col", children: [flow, label] } })).has("motion")) fail("a label reading the same key satisfies the goal");
  if (JSON.stringify(run(base, true)) === JSON.stringify(run(base))) fail("--still must grade like the document goal");
}

const nest = (n) => { let v = 0; for (let i = 0; i < n - 1; i++) v = [v]; return v; };
function chain(depth) {
  let node = { type: "box" };
  for (let i = 0; i < depth; i++) node = { type: "box", children: [node] };
  return { lumilang: 1, id: "t", root: node };
}

/* CAP-4: test_lumilang.py holds LUMINODE_MAX_DEPTH to luminode.h and nest() to the real parser. */
function testDepthRule() {
  const limit = fc.LUMINODE_MAX_DEPTH;
  for (const n of [limit, limit + 1]) {
    if (fc.jsonDepth(nest(n)) !== n) fail(`jsonDepth() measures a ${n}-deep nested array at ${fc.jsonDepth(nest(n))}`);
  }
  if (problems(fc.checkDepth, chain(1)).length) fail("a one-level lumilang document must not be refused for depth");
  const deep = chain(limit), d = fc.jsonDepth(deep);
  const p = problems(fc.checkDepth, deep);
  if (!p.some((f) => anchored(deep, null, f))) fail(`the depth finding must name the path it nests down: ${JSON.stringify(p)}`);
  if (!p.some((f) => f.message.includes(String(d)) && f.message.includes(String(limit)))) fail(`a document past LUMINODE_MAX_DEPTH must be refused naming ${d} and ${limit}; got ${JSON.stringify(p)}`);
}

/* CAP-1: a shapes group past the device's limit is refused naming the limit and the count; test_lumilang.py holds SHAPES_MAX to the renderer's. */
function testShapesMax() {
  const box = { type: "polygon", points: [[0, 0], [10, 0], [10, 10]] };
  const group = (kids) => ({ lumilang: 1, id: "t", root: { type: "box", children: [{ type: "shapes", width: 50, height: 50, children: kids }] } });
  const reps = (n) => Array.from({ length: Math.ceil(n / 16) }, (_, i) => ({ type: "repeat", count: Math.min(16, n - i * 16), children: [box] }));
  if (problems(fc.checkShapes, group(reps(fc.SHAPES_MAX))).length) fail("a group of exactly SHAPES_MAX shapes must be accepted");
  const p = problems(fc.checkShapes, group(reps(fc.SHAPES_MAX + 1)));
  if (!p.some((f) => f.severity === "error" && f.rule === "shapes" && f.message.startsWith(`this group draws ${fc.SHAPES_MAX + 1} shapes, past the panel's ${fc.SHAPES_MAX}`))) {
    fail(`a group past SHAPES_MAX must be refused naming the count and the limit; got ${JSON.stringify(p)}`);
  }
}

function testEachRules() {
  const doc = { lumilang: 1, id: "t", root: { type: "col", each: { $: "rooms", limit: 4 },
    children: [{ type: "label", text: "{.name}" }, { type: "label", text: "second" }] } };
  if (!says(problems(fc.checkBindings, doc, { rooms: [{ name: "a" }] }), "it takes exactly one, the template for every item")) fail("an each container with two children is not a template");
  doc.root.children.pop();
  if (!says(problems(fc.checkBindings, doc, { rooms: 3 }), "which is not a list in the state")) fail("each over a state key that is not a list must be refused");
  const stray = { lumilang: 1, id: "t", root: { type: "label", text: "{.name}" } };
  if (!says(problems(fc.checkBindings, stray, {}), "reads the list item field '.name' outside an `each`")) fail("a `.field` binding outside an each reads nothing and must say so");
  const n = fc.countNodes(doc.root);
  if (n !== 5) fail(`budget counts template x max: expected 5, got ${n}`);
}

const repeatDoc = (count) => ({ lumilang: 1, id: "t", root: { type: "col", children: [
  { type: "repeat", count, children: [{ type: "box", id: "slat", width: 10, height: "{i * 10}" }] }] } });

/* @req UI-51 */
function testRepeatRules() {
  const ok = repeatDoc(3);
  if (problems(fc.checkSchema, ok).length) fail(`a repeat.count of 3 must not be refused: ${JSON.stringify(problems(fc.checkSchema, ok))}`);
  if (problems(fc.checkRepeat, ok).length) fail("a single, unnested repeat must not be refused");
  if (!kinds(fc.check(repeatDoc(256))).has("schema")) fail("a repeat's count over the schema's cap (255) must be refused");
  if (problems(fc.checkSchema, repeatDoc(255)).length) fail(`a repeat.count of 255 must not be refused: ${JSON.stringify(problems(fc.checkSchema, repeatDoc(255)))}`);
  if (!kinds(fc.check(repeatDoc("three"))).has("schema")) fail("a non-integer repeat count must be refused");
  // The counts no shipped document may carry (kept out of lumilang/fixtures, which the corpus checks whole): each refused in the schema's words.
  const cell = (id) => ({ type: "cell", id, label: "n" });
  const badCounts = fc.check({ lumilang: 1, id: "t", components: { cell: { params: { label: "" }, root: { type: "label", text: { param: "label" } } } },
    root: { type: "col", width: "fill", children: [
      { type: "repeat", children: [cell("neg")], count: -1 },
      { type: "repeat", children: [cell("none")] },
      { type: "repeat", children: [cell("text")], count: "3" }] } });
  for (const text of ["-1 is below the least value, 0", "undefined is not a whole number", '"3" is not a whole number']) {
    if (!says(badCounts, text, "schema")) fail(`a repeat count the schema refuses must say why: ${text}`);
  }
  const inner = { type: "repeat", count: 2, children: [{ type: "box", width: 10, height: 5 }] };
  const nested = { lumilang: 1, id: "t", root: { type: "col", children: [{ type: "repeat", count: 2, children: [{ type: "col", children: [inner] }] }] } };
  if (!says(problems(fc.checkRepeat, nested), "this repeat is inside another repeat")) fail("a `repeat` inside another `repeat` must be refused by name");
  if (!says(problems(fc.checkRepeat, { lumilang: 1, id: "t", root: inner }), "a repeat needs a parent")) fail("a `repeat` as the root must be refused by name");
  const inEach = { lumilang: 1, id: "t", root: { type: "col", each: { $: "rows" }, children: [{ type: "row", children: [inner] }] } };
  if (!says(problems(fc.checkRepeat, inEach), "this repeat is inside an `each` list's template")) fail("a `repeat` inside an `each` row template must be refused by name");
  if (fc.countNodes(ok.root) !== 4) fail(`repeat budget counts template x count: expected 4, got ${fc.countNodes(ok.root)}`);
  const outside = { lumilang: 1, id: "t", root: { type: "col", children: [{ type: "box", id: "b", width: 10, height: "{i}" }] } };
  if (!kinds(problems(fc.checkExprs, outside)).has("schema")) fail("an h-expr referencing `i` outside any repeat must be refused");
  if (problems(fc.checkExprs, ok).length) fail(`an h-expr referencing \`i\` under a repeat must not be refused: ${JSON.stringify(problems(fc.checkExprs, ok))}`);
}

function testPercentAndGrow() {
  const doc = { lumilang: 1, id: "t", root: { type: "row", gap: 8, children: [{ type: "box", width: "50%" }, { type: "box", width: "50%" }] } };
  if (!kinds(problems(fc.checkPercent, doc)).has("warn")) fail("50% + 50% with a gap overflows the content box and must warn");
  doc.root.gap = 0;
  if (problems(fc.checkPercent, doc).length) fail("50% + 50% with no gap is exactly the box and is fine");
  doc.root.children = [{ type: "box", width: "fill" }, { type: "box", width: "fill" }];
  doc.root.gap = 8;
  if (problems(fc.checkPercent, doc).length) fail("fill + fill is the recommended form and must not warn");

  const g = { lumilang: 1, id: "t", root: { type: "row", width: "fill", children: [{ type: "row", children: [{ type: "col", grow: 1 }] }] } };
  if (!kinds(problems(fc.checkGrowAxis, g)).has("warn")) fail("a same-orientation row with no w, whose child states grow, must warn");
  const quiet = (why) => { if (problems(fc.checkGrowAxis, g).length) fail(why); };
  g.root.children[0].width = "fill";
  quiet("a row stating its own w is definite and must not warn");
  g.root.children[0] = { type: "row", grow: 1, children: [{ type: "col", grow: 1 }] };
  quiet("a row that grows within a same-orientation parent is definite once that parent is");
  g.root.children[0] = { type: "col", children: [{ type: "label", grow: 1 }] };
  quiet("a col with no h, cross-stretched by a row parent, must not warn");
  g.root = { type: "box", children: [{ type: "col", children: [{ type: "label", grow: 1 }] }] };
  quiet("a col with no h inside a box must not warn");
}

/* @req UI-7: a bound number beside a sibling states its width and its decimals. */
function testStableText() {
  const num = { type: "label", text: "{sp}" };
  const doc = { lumilang: 1, id: "t", root: { type: "box", drag: { x: { set: "sp", min: 16, max: 30, step: 0.5 } },
    children: [{ type: "row", children: [num, { type: "label", text: "°C" }] }] } };
  const p = () => problems(fc.checkStableText, doc);
  if (!says(p(), "which a drag writes, with no `step`")) fail("a text bound to a dragged key with no `step` must warn");
  if (!says(p(), "this number's width changes with its value")) fail("a bound number beside a sibling with no reserve must warn");
  num.text = { $: "sp", min: 16, max: 30, step: 0.5 };
  if (p().length) fail("a binding stating min, max and step is stable and must not warn");
  num.text = "{fixed(sp, 1)}";
  num.reserve = "30.0";
  if (p().length) fail("a label with a `reserve` must not warn");
  delete num.reserve;
  num.width = "12mm";
  if (p().length) fail("a label with a definite width must not warn");
  doc.root = { type: "row", on: { tap: { set: { n: "{n + 1}" } } },
    children: [{ type: "label", text: "{n}" }, { type: "label", text: "x" }] };
  if (!says(p(), "this number's width changes with its value")) fail("a key a `set` writes a number into is a bound number");
  // display-fleet#3217: a bound string, or a pick between two written strings, is just as free to
  // change width as a number - and nothing auto-reserves either the way a number's min/max does.
  doc.root.children[0].text = "{name}";
  if (!says(p(), "whose width is not held")) fail("a text nothing says is a number, before a sibling with no width or reserve, must warn");
  doc.root.children[0].reserve = "Ada Lindstrom";
  if (p().length) fail("the same string with a `reserve` must not warn");
  delete doc.root.children[0].reserve;
  doc.root.children.pop();
  if (p().length) fail("a bound string with no sibling after it must not warn");
  doc.root.children.push({ type: "label", text: "x" });

  doc.root.children[0].text = "{on == 1 ? 'Unlocked' : 'Slide to unlock'}";
  if (!says(p(), "this text picks between 'Unlocked' and 'Slide to unlock'")) fail("a picked string before a sibling, with no width or reserve, must warn and name the longer branch");
  doc.root.children[0].width = "40mm";
  if (p().length) fail("the same pick with a definite width must not warn");

  // #3217 follow-up: `laidOut` flattens a `repeat` into count copies of its one child, past the raw
  // array it came from - a string or a pick inside one is not reachable by path, so it is left
  // unchecked, same as a repeat-expanded number already was (instrument_ais, instrument_radar).
  doc.root.children = [{ type: "label", text: "fixed" },
    { type: "repeat", count: 2, binding: { line: { $: "near_txt" } }, children: [{ type: "label", text: "{line}" }] },
    { type: "label", text: "after" }];
  if (p().length) fail("a string binding inside a repeat's one child must not warn: not reachable by path");
}

/* @req UI-19: the grid rules read a node through its classes, including one a `when` swaps in. */
function testClassRules() {
  const doc = { lumilang: 1, id: "t", classes: { gridded: { columns: 2 } },
    root: { type: "row", class: "gridded", children: [{ type: "box", span: 4 }, { type: "box" }] } };
  const overflows = (d) => problems(fc.checkGrid, d).some((f) => fc.label(f) === "grid" && f.message.includes("columns wide"));
  if (!overflows(doc)) fail("a `span` of 4 in a grid two columns wide, `cols` from the class, must be caught");
  doc.classes = { plain: { padding: 2 }, gridded: { columns: 2 } };
  doc.root.class = "plain";
  doc.root.when = { compact: { class: "gridded" } };
  if (!overflows(doc)) fail("a `when` patch that swaps in a class carrying `cols` makes this a grid on compact");
  doc.root.children = [{ type: "box" }, { type: "box" }];
  if (problems(fc.checkGrid, doc).length) fail("two plain children of a two-column grid is not a finding");
}

function testLayerRules() {
  const doc = { lumilang: 1, id: "t", root: { type: "col" }, layers: [{ id: "ask", anchor: "center", dismiss: "button",
    root: { type: "col", children: [{ type: "label", text: "?" }] } }] };
  if (!problems(fc.checkLayers, doc).some((f) => f.message.includes("closes by a button, and nothing in it has on.tap") && f.severity !== "info")) fail("dismiss: button with no tap inside the sheet is a modal with no way out");
  doc.layers[0].root.children.push({ type: "button", text: "ok", on: { tap: { emit: "ask.ok" } } });
  if (problems(fc.checkLayers, doc).some((f) => f.severity === "error")) fail("a button in the sheet is the way out; the layer is fine");
  doc.layers[0].dismiss = "tap-outside";
  if (!problems(fc.checkLayers, doc).some((finding) => finding.message.includes("closes by a tap outside it, and has no on.dismiss") && finding.severity !== "info")) fail("tap-outside with no on.dismiss verb: the tap would reach nothing");
}

function testStyleDupRule() {
  const tiles = (padOnNode, stylePad) => ({ lumilang: 1, id: "t", classes: { tile: { "background-color": "surface-1", ...(stylePad ? { padding: "1mm" } : {}) } },
    root: { type: "row", children: [0, 1, 2].map((i) => ({ type: "button", class: "tile", text: String(i), ...(padOnNode ? { padding: "1mm" } : {}) })) } });
  const dup = (d) => problems(fc.checkStyleDup, d);
  const dead = dup(tiles(true, true));
  if (dead.length !== 3 || !dead.every((f, i) => fc.line(f).startsWith(`root/${i}: `) && f.message.includes("decides nothing"))) fail(`a node property its own class already sets is dead, reported on each node: ${JSON.stringify(dead)}`);
  if (dup(tiles(true, false)).length || dup(tiles(false, true)).length) fail("a property only the node or only the class sets decides something");
}

/* BUDGET.md rule 7. */
function testFontRoles() {
  const doc = { lumilang: 1, id: "t", classes: { big: { font: "display" } },
    root: { type: "col", children: [{ type: "label", class: "big", text: "21.5" }] } };
  if (problems(fc.checkFontRoles, doc).length) fail("digits and a decimal point are exactly what `display` carries");
  doc.root.children[0].text = "Kitchen 21.5";
  if (!says(problems(fc.checkFontRoles, doc), "those letters fall back to a small 14 px font")) fail("letters at `display` fall back to a 14 px face");
  doc.root.children[0].text = "{reading}";
  if (problems(fc.checkFontRoles, doc).length) fail("a bound text is the server's; the check must not guess");
}

/* @req UI-30 @req UI-32 */
function testLineShapes() {
  const doc = { lumilang: 1, id: "t", root: { type: "line", id: "ln", width: 100, height: 100, points: [[0, 0], [100, 100]],
    needle: { value: 50, length: 50, from: 0, to: 360 } } };
  if (!says(problems(fc.checkLine, doc), "both", "warn")) fail("a line stating both `points` and `needle` must warn");
  const three = clone(doc); three.root.ticks = { count: 4, inner: 10, outer: 40 };
  if (!problems(fc.checkLine, three).some((f) => f.severity === "warning" && f.message.includes("ticks") && f.message.includes("needle"))) fail("points, needle and ticks together must warn about all three");
  delete doc.root.needle;
  if (problems(fc.checkLine, doc).length) fail("a line stating only `points` must not warn");
}

/* display-fleet#3225: `min`/`max` on `poc-trend.value` is schema-legal (the binding schema allows
 * them) and silently ignored - the trend reads its own `min`/`max`, beside `value`, so the trace
 * stays flat at the 0..100 default. The exact shape an author wrote in the AI challenge report. */
function testTrendValueRange() {
  const doc = { lumilang: 1, id: "t", root: { type: "line", id: "trace", width: "fill", grow: 1,
    "poc-trend": { value: { $: "rate", min: 0, max: 100 } } } };
  const found = problems(fc.checkLine, doc);
  if (!says(found, "min", "warn") || !says(found, "poc-trend", "warn")) {
    fail(`min/max on poc-trend's value binding must warn and name poc-trend: ${JSON.stringify(found)}`);
  }
  // Needle and arc read a bound range off the value binding itself - that is not this mistake.
  const needle = { lumilang: 1, id: "t", root: { type: "line", id: "n", width: 100, height: 100,
    needle: { value: { $: "heading", min: 0, max: 359 }, length: 50, from: 0, to: 360 } } };
  if (problems(fc.checkLine, needle).length) fail("a needle's own value min/max is read; it must not warn");
  // poc-trend's own min/max, beside value, is exactly where they belong - must not warn.
  const placed = clone(doc);
  delete placed.root["poc-trend"].value.min;
  delete placed.root["poc-trend"].value.max;
  placed.root["poc-trend"].min = 0;
  placed.root["poc-trend"].max = 100;
  if (problems(fc.checkLine, placed).length) fail("min/max on poc-trend itself is correct; it must not warn");
}

/* Each fixture file names its expected verdict; the first kind in `order` found wins. */
function testCaseFiles() {
  const verdict = (found, order) => order.find((k) => kinds(found).has(k)) || "ok";
  const cases = (f) => json(`${HERE}/fixtures/${f}`);
  for (const c of cases("ease_cases.json")) {
    const found = problems(fc.checkSchema, c.doc);
    if (!found.length) fc.checkEase(low(c.doc), found);
    if (verdict(found, ["schema", "ease", "warn"]) !== c.expect) fail(`ease case '${c.name}': expected ${c.expect}: ${JSON.stringify(found)}`);
  }
  // @req UI-66 @req FMT-16
  for (const c of cases("while_cases.json")) {
    const doc = low(c.doc, c.state ?? null), found = refusals(c.doc, c.state ?? null);
    fc.checkSchema(doc, found);
    fc.checkRetiredMotion(doc, found);
    fc.checkReaction(doc, found);
    if (!found.length) {
      fc.checkExprs(doc, found);
      fc.checkBindings(doc, c.state ?? null, found);
      if (c.manifest) fc.checkCapability(doc, MANIFEST, found);
      fc.checkWhile(doc, found, c.manifest ? MANIFEST : null);
    }
    const order = ["schema", "reaction", "expr", "binding", "capability", "while", "warn"];
    if (verdict(found, order) !== c.expect) fail(`while case '${c.name}': expected ${c.expect}: ${JSON.stringify(found)}`);
  }
  for (const c of cases("geometry_cases.json")) {
    const found = problems(fc.checkSchema, c.doc);
    if (!found.length) for (const f of [fc.checkLine, fc.checkExprs, fc.checkEase, fc.checkRepeat, fc.checkAt]) f(low(c.doc), found);
    if (verdict(found, ["schema", "budget", "ease", "warn"]) !== c.expect) fail(`shape case '${c.name}': expected ${c.expect}: ${JSON.stringify(found)}`);
  }
  for (const c of cases("binding_cases.json")) {
    const found = refusals(c.doc, c.state);
    fc.checkBindings(low(c.doc, c.state), c.state, found);
    if (verdict(found, ["binding"]) !== c.expect) fail(`binding case '${c.name}': expected ${c.expect}: ${JSON.stringify(found)}`);
  }
}

/* The schema holds below a node's own keys: ranges, nested objects, layer trees. */
function testSchemaDepth() {
  const line = (extra) => ({ lumilang: 1, id: "t", root: { type: "line", width: 10, height: 10, ...extra } });
  const refused = (doc, why) => { if (!kinds(problems(fc.checkSchema, doc)).has("schema")) fail(`not refused: ${why}`); };
  refused(line({ ticks: { count: 17, inner: 10, outer: 40 } }), "ticks.count past its maximum");
  refused({ lumilang: 1, id: "t", classes: { a: { bogus: 1 } }, root: { type: "box" } }, "an unknown key in a class");
  refused({ lumilang: 1, id: "t", root: { type: "box" }, layers: [{ id: "l", root: { type: "box", bogus: 1 } }] }, "an unknown key in a layer's tree");
  refused({ lumilang: 1, id: "t", root: { type: "col", children: [5] } }, "a child that is not an object");
  if (problems(fc.checkSchema, line({ ticks: { count: 16, inner: 10, outer: 40 } })).length) fail("ticks.count 16 is inside its range");
}

function testNodeDispatchRefusesUnknownKind() {
  const doc = json(FIXTURES[0]);
  doc.root.type = "not-a-lumilang-node";
  if (!kinds(problems(fc.checkSchema, doc)).has("schema")) fail("an unknown node t must be refused by the node dispatch");
}

/* #905: the emit shorthand, expression flags and `ge`/`le` are the schema's; an expression flag is checked like a bound height. */
function testShorthandAndExpressionFlags() {
  const doc = { lumilang: 1, id: "s", root: { type: "col", children: [
    { type: "button", id: "go", text: "Go", on: { tap: "go.pressed" } },
    { type: "label", text: "x", hidden: "{n * 2 >= 4}" },
    { type: "label", text: "y", disabled: "{n >= 1}" }] } };
  const found = problems(fc.checkSchema, doc);
  if (found.length) fail(`the shorthand and expression flags are valid: ${JSON.stringify(found)}`);
  if (says(fc.check(doc, { manifest: MANIFEST }), "is an action this panel does not do")) fail("a string trigger is the emit action");
  doc.root.children[1].hidden = "{i > 1}";
  if (!kinds(problems(fc.checkExprs, doc)).has("schema")) fail("an expression flag reading `i` outside a repeat is refused");
}

/* @req UI-54 @req UI-66 - an interaction state's look is a `while` entry, and the two cost/feedback rules warn rather than refuse. */
function testStates() {
  const doc = (key, node = {}) => ({ lumilang: 1, id: "s", classes: { key },
    root: { type: "row", id: "k", class: "key", on: { tap: "k.go" }, children: [{ type: "label", text: "K" }], ...node } });
  const good = doc({ "background-color": "surface-2", while: [{ state: "pressed", "background-color": "surface-3", "background-opacity": 80 },
    { state: "checked", color: "on-accent" }, { state: "disabled", "background-opacity": 40 }, { state: "focused", "border-color": "accent" }] });
  const found = fc.check(good, { manifest: MANIFEST });
  if (found.some((f) => f.severity !== "info")) fail(`a composed button with a pressed look is clean: ${JSON.stringify(found)}`);
  for (const [key, why] of [[{ while: [{ state: "pressed", width: "9mm" }] }, "a layout key in a look"],
                            [{ while: [{ state: "pressed", padding: 2 }] }, "padding in a look"],
                            [{ while: [{ state: "pressed", "border-width": 2 }] }, "border-width in a look"],
                            [{ while: [{ state: "hovered", color: "fg" }] }, "a state that is not one of the five"],
                            [{ while: [{ state: "pressed", when: { wide: { color: "fg" } } }] }, "`when` inside a look"],
                            [{ when: { wide: { while: [{ state: "pressed", color: "fg" }] } } }, "`while` inside `when`"]]) {
    if (!kinds(fc.check(doc(key))).has("schema")) fail(`schema refuses ${why}`);
  }
  const retired = fc.check(doc({ states: { pressed: { color: "fg" } } }));
  if (!says(retired, "uses `states`, which is now `while`", "while")) fail("`states` is refused, and pointed at `while`");
  const bare = fc.check(doc({ "background-color": "surface-2" }));
  if (!says(bare, "this tap target has no `pressed` look", "warn")) fail("a tap target without a pressed look warns");
  if (bare.some((f) => f.severity === "error")) fail("a tap target without a pressed look is still sendable");
  const inline = fc.check(doc({}, { class: undefined, style: { while: [{ state: "pressed", "background-color": "surface-3" }] } }));
  if (says(inline, "this tap target has no `pressed` look")) fail("an inline style's pressed look counts");
  const own = fc.check(doc({}, { class: undefined, while: [{ state: "pressed", "background-color": "surface-3" }] }));
  if (says(own, "this tap target has no `pressed` look")) fail("a node's own pressed look counts");
  const child = fc.check(doc({}, { class: undefined, children: [{ type: "label", text: "K", while: [{ state: "pressed", color: "accent" }] }] }));
  if (says(child, "this tap target has no `pressed` look")) fail("a child's pressed look counts");
  const opacity_document = fc.check(doc({ while: [{ state: "pressed", opacity: 50 }] }, { "transition-property": "opacity" }));
  if (opacity_document.some((finding) => /off-screen copy/.test(fc.line(finding)))) {
    fail(`opacity draws no layer in LVGL 9.6, in a look or in transition-property: ${JSON.stringify(opacity_document)}`);
  }
  if (opacity_document.some((finding) => finding.severity === "error")) fail("whole-object opacity is warned, not refused");
  const old = { ...MANIFEST, states: ["pressed"] };
  if (!says(fc.check(good, { manifest: old }), "looks for the state 'checked', which this panel lacks", "capability")) fail("a state the device lacks is refused");
  // @req UI-56
  const chk = doc({ while: [{ state: "pressed", color: "fg" }, { state: "checked", color: "accent" }] }, { checked: "{on == 1}" });
  if (fc.check(chk, { manifest: MANIFEST }).some((f) => f.severity === "error")) fail("a bound `checked` is sendable");
  const noChecked = { ...MANIFEST, features: MANIFEST.features.filter((f) => f !== "checked") };
  if (!says(fc.check(chk, { manifest: noChecked }), "this node uses checked, which this panel lacks", "capability")) fail("a device without `checked` refuses it");
  if (!kinds(fc.check({ lumilang: 1, id: "t", root: { type: "toggle", id: "t", checked: true } })).has("schema")) fail("`checked` on a toggle is refused (its value is its checked)");
  if (!says(fc.check({ lumilang: 1, id: "s", root: { type: "slider", id: "s", checked: true, on: { change: "s.set" } } }), "has `checked` and an on.change action", "warn")) {
    fail("`checked` beside `on.change` warns");
  }
  const frozen = fc.check({ lumilang: 1, id: "e", root: { type: "row", id: "r", checked: "{g.uptime % 2}" } });
  if (!says(frozen, "the `checked` expression reads 'g.uptime', which never changes here")) fail("a `checked` expression is checked like a `disabled` one");
  const older = { ...MANIFEST, style_keys: MANIFEST.style_keys.filter((k) => k !== "while") };
  if (!says(fc.check(good, { manifest: older }), "has `while` looks, which this panel does not play", "capability")) fail("a device without `while` is refused");
}

/* @req UI-66 - what motion can run at once, against motion.json's budget; nothing is a fixed count. */
function testMotionBudget() {
  const spin = { type: "label", text: "x", style: { font: "icon" }, while: [{ state: "{on}", rotate: 360, repeat: -1 }] };
  const col = (n) => ({ lumilang: 1, id: "b", root: { type: "col", children: Array.from({ length: n }, () => ({ ...spin })) } });
  const over = fc.check(col(12), { state: { on: 1 } });
  if (!says(over, "moving looks can run at once", "warn")) fail("twelve turning 24 px glyph layers pass the CPU budget");
  if (says(fc.check(col(7), { state: { on: 1 } }), "moving looks can run at once")) fail("seven are inside it");
  const held = { type: "box", width: "5mm", height: "5mm", style: { "background-color": "surface-2" }, while: [{ state: "{on}", "background-color": "danger" }] };
  const many = { lumilang: 1, id: "m", root: { type: "col", children: Array.from({ length: 64 }, () => ({ ...held })) } };
  const found = fc.check(many, { state: { on: 1 } });
  if (found.some((f) => f.severity !== "info")) fail(`64 held looks cost nothing once on: ${JSON.stringify(found.slice(0, 3))}`);
  const load = fc.motionLoad(low(col(3)));
  if (load.loops !== 3 || Math.abs(load.cpu_pct - 3 * 5.08) > 0.01 || load.layer_bytes !== 3 * fc.layerBytes(24, 24)) {
    fail(`three 24 px glyph layers: 3 loops, 15.24% and 3 x ${fc.layerBytes(24, 24)} B: ${JSON.stringify(load)}`);
  }
}

/* @req UI-66 - a transform layer is allocated whole when its node is drawn, held or moving: one past the display
 * class's per-layer limit is warned, since the panel then draws the node untransformed. */
function testLayerFits() {
  const MOTION = JSON.parse(read(path.join(ROOT, "lumilang-tools/packages/lumilangcheck/motion.json"))).while;
  const { layer, budget } = MOTION;
  // one formula: the measured benchmark and tools/lumilangdump's `layer_bytes` ((w + 10) x (h + 10) x 4, less the scratch)
  for (const [side, measured] of [[24, MOTION.cost.layer_bytes_24px], [48, 17048]]) {
    const got = fc.layerBytes(side, side);
    if (Math.abs(got - measured) / measured > 0.05) fail(`a ${side} px layer: ${got} B, within 5% of the ${measured} B measured`);
    if (got - layer.scratch_bytes_per_hres_px * layer.hres_px !== (side + 10) * (side + 10) * 4) fail(`a ${side} px layer is lumilangdump's figure plus the scratch`);
  }
  const limit = budget.colour.layer_max_bytes;
  if (limit >= budget.colour.pool_bytes || limit > budget.colour.layer_bytes) fail("one layer's limit is a share of the pool and of all motion's");
  const warned = (doc, st = {}) => fc.check(doc, { state: st }).filter((f) => /^this look draws the node through .*off-screen copy.*, past \d+ KB: if memory is short/.test(f.message));
  const docOf = (n, classes = {}) => ({ lumilang: 1, id: "l", classes, root: { type: "col", id: "r", children: [n] } });
  const box = (side, extra = {}) => ({ type: "box", id: "b", width: side, height: side, while: [{ state: "{on}", scale: 90 }], ...extra });
  let under = 1;
  while (fc.layerBytes(under + 1, under + 1) <= limit) under++;
  if (warned(docOf(box(under)), { on: 1 }).length) fail(`a ${under} px box's layer, at the limit, is not warned`);
  if (!warned(docOf(box(under + 1)), { on: 1 }).length) fail(`a ${under + 1} px box's layer, past the limit, is warned`);
  const tile = { type: "row", id: "t", width: "fill", on: { tap: "t.go" }, while: [{ state: "pressed", scale: 96 }],
                 children: [{ type: "label", id: "n", text: "Kitchen" }] };
  if (!says(fc.check(docOf(tile)), "off-screen copy whose size layout decides", "warn")) fail("a held scale on a layout-sized tile is warned");
  const ico = { ico: { width: "6.5mm", height: "6.5mm", while: [{ state: "pressed", scale: { to: 90, duration: 0 } }] } };
  const circle = { type: "box", id: "c", class: "ico", on: { tap: "c.go" } };
  if (warned(docOf(circle, ico)).length) fail("a class-sized 6.5 mm icon circle's layer fits");
  const hugs = { type: "row", id: "h", on: { tap: "h.go" }, while: [{ state: "pressed", scale: 96 }],
                 children: [{ type: "box", id: "a", width: 20, height: 20 }, { type: "box", id: "z", width: 20, height: 20 }] };
  if (warned(docOf(hugs)).length) fail("a row hugging two 20 px boxes is 40 x 20 px, and fits");
  const bigClass = { big: { width: 300, height: 200, while: [{ state: "{on}", scale: 90 }] } };
  if (!warned(docOf({ type: "box", id: "g", class: "big" }, bigClass), { on: 1 }).length) fail("a class-sized 300 x 200 px box's layer is warned");
  if (!warned(docOf({ type: "box", id: "f", width: "fill", height: "50%", while: [{ state: "{on}", scale: 90 }] }), { on: 1 }).length) {
    fail("a box `fill` and `%` size is layout-sized, and warned");
  }
  const tapped = { type: "box", id: "b", width: 100, height: 100, on: { tap: { emit: "b.go", scale: { to: 90 } } } };
  if (!warned(docOf(tapped)).length) fail("a tap's one-shot scale on a 100 px box draws a layer too big, and is warned");
  if (warned(docOf(box(300, { while: [{ state: "{on}", opacity: 50 }] })), { on: 1 }).length) fail("opacity alone draws no layer in LVGL 9.6");
}

/* @req UI-66 - the rules lumilang-tools#18's review asked for, each held to its verdict. */
function testWhileRules() {
  const node = (extra) => ({ type: "box", id: "b", width: "10mm", height: "10mm", ...extra });
  const docOf = (n, classes) => ({ lumilang: 1, id: "w", ...(classes ? { classes } : {}), root: { type: "col", children: [n] } });
  const pressed = { while: [{ state: "pressed", "background-color": "surface-3" }] };
  const errors = (document, options = {}) => fc.check(document, options).filter((finding) => finding.severity === "error");
  // 1: a motion is no action, and its tokens are the device's
  const tapMotion = docOf(node({ ...pressed, on: { tap: { emit: "b.go", color: "fg", duration: 120 } } }));
  if (errors(tapMotion, { manifest: MANIFEST }).length) fail(`a tap's motion beside its emit is no device action: ${JSON.stringify(errors(tapMotion, { manifest: MANIFEST }))}`);
  const watched = docOf(node({ on: { change: { $: "v", direction: "up", rotate: 20 } } }));
  if (errors(watched, { manifest: MANIFEST, state: { v: 1 } }).length) fail("a watched change's `$`/`direction`/`rotate` are no device actions");
  const noWarn = { ...MANIFEST, tokens: MANIFEST.tokens.filter((t) => t !== "warn") };
  if (!says(fc.check(docOf(node({ ...pressed, on: { tap: { emit: "b.go", color: "warn" } } })), { manifest: noWarn }), "uses the colour 'warn', which this panel's theme lacks", "capability")) {
    fail("a tap motion's colour token is checked against the device");
  }
  // 3: the action rule, motions only where they are read, a look-less entry, an action-less `on`
  if (!kinds(fc.check(docOf(node({ ...pressed, on: { tap: { emit: "b.go", nav: "x" } } })))).has("schema")) fail("`emit` beside `nav` is refused");
  const drag = { type: "slider", id: "s", on: { "drag-end": { emit: "s.set", color: "fg" } } };
  if (!kinds(fc.check(docOf(drag))).has("schema")) fail("a motion on `drag-end` is refused: only tap, hold and change carry one");
  if (!says(fc.check(docOf(node({ ...pressed, on: { tap: { rotate: 20 } } }))), "on.tap has a motion and no action", "schema")) fail("a tap with a motion and no action is refused");
  if (!says(fc.check(docOf(node({ while: [{ state: "pressed", duration: 100 }] }))), "this while entry changes nothing", "schema")) fail("a look-less entry is refused");
  // old form on purpose: a second condition can only be written as an old `$` beside `state`, and that is refused (FMT-29)
  if (!says(fc.check(docOf(node({ while: [{ state: "pressed", $: "on", color: "fg" }] }))), "this value is an object or a list", "old-value-form")) {
    fail("an entry with a `$` beside its `state` is refused as an old form");
  }
  if (!says(fc.check(docOf(node({ while: [{ color: "fg" }] }))), "this while entry has no condition", "schema")) fail("an entry with none is refused in the document's words");
  // 3b: a screen built again on every change says so for its data looks, not for a pressed one (#1167 review 8)
  const list = (look) => ({ lumilang: 1, id: "l", root: { type: "col", scroll: "y", height: 100, each: { $: "rooms" },
    children: [node({ on: { tap: "b.go" }, while: [look] })] } });
  const rebuilt = "so every state change builds it again";
  if (!says(fc.check(list({ state: "{.on}", color: "fg" }), { state: { rooms: [] } }), rebuilt, "info")) fail("an `each` screen's data look is reported as rebuilt per change");
  if (says(fc.check(list({ state: "pressed", color: "fg" }), { state: { rooms: [] } }), rebuilt)) fail("a pressed look on an `each` screen is patched by LVGL, not reported");
  const both = { ...list({ state: "{.on}", color: "fg" }), layers: [{ id: "m", root: { type: "label", text: "x" } }] };
  if (!says(fc.check(both, { state: { rooms: [] } }), "this screen has an `each` list and `layers`, so every state change builds it again")) fail("a screen with `each` and `layers` names both");
  const unused = { ...list({ state: "pressed", color: "fg" }), classes: { k: { while: [{ state: "{on}", color: "fg" }] } } };
  if (says(fc.check(unused, { state: { rooms: [], on: 1 } }), rebuilt)) fail("a class no node uses is never built, so its data look is not reported");
  unused.root.children[0].class = "k";
  if (!says(fc.check(unused, { state: { rooms: [], on: 1 } }), rebuilt)) fail("a used class's data look is reported");
  // 4: a class's conditions are bindings
  const cls = docOf(node({ class: "k" }), { k: { while: [{ state: "{nope}", color: "fg" }, { state: "{on > 1}", color: "ok" }] } });
  const bound = fc.check(cls, { state: { on: 1 } });
  if (!says(bound, "style 'k' reads 'nope' in while.0, which the state does not declare", "binding")) fail("a class's `while` `$` is checked against the declared state");
  if (says(bound, "state 'on' is declared and nothing reads it")) fail("a class's `while` `expr` binds its names");
  // 5: a node's own entries get the device checks a class's do
  const oldDevice = { ...MANIFEST, states: ["pressed"] };
  if (!says(fc.check(docOf(node({ while: [{ state: "checked", color: "fg" }] })), { manifest: oldDevice }), "a look waits for the state 'checked', which this panel lacks", "capability")) {
    fail("a node's own entry on a state the device lacks is refused");
  }
  // 7: cost by the box, one layer per node, image and shape their own ways, watched changes counted
  const big = docOf(node({ width: 200, height: 200, while: [{ state: "{on}", opacity: 40, rotate: 20, repeat: -1 }] }));
  const load = fc.motionLoad(low(big));
  if (load.loops !== 1 || load.layer_bytes !== fc.layerBytes(200, 200)) fail(`a 200 px box: one layer for two properties, sized by its box: ${JSON.stringify(load)}`);
  const img = fc.motionLoad(low(docOf({ type: "image", src: "play", alt: "p", width: 24, height: 24, while: [{ state: "{on}", scale: 90, repeat: -1 }] })));
  if (img.layer_bytes !== 0) fail(`an image scales by its own transform, no layer: ${JSON.stringify(img)}`);
  const ch = fc.motionLoad(low(docOf(node({ width: 24, height: 24, on: { change: { $: "v", opacity: 40 } } }))));
  if (ch.loops !== 1) fail(`a watched change's motion counts: ${JSON.stringify(ch)}`);
  if (says(fc.check(docOf(node({ width: 24, height: 24, while: [{ state: "{on}", opacity: 40, repeat: -1 }] })), { state: { on: 1 }, manifest: { ...MANIFEST, display: "grey" } }), "moving looks can run at once")) {
    fail("a class that does not animate has no motion budget");
  }
  // 8: `from` in a one-shot is read
  if (says(fc.check(docOf(node({ ...pressed, on: { tap: { emit: "b.go", color: { from: "ok", to: "fg" } } } }))), "only a repeating look starts from `from`")) {
    fail("a one-shot's `from` is read: no warning");
  }
  // 9: warned only where lumilang-format folds, an expression by its tokens
  const twice = (a, b) => fc.check(docOf(node({ while: [a, b] })), { state: { on: 1 } });
  if (!says(twice({ state: "{on+1}", color: "fg" }, { state: "{on + 1}", "border-color": "warn" }), "they act as one, the later keys winning")) fail("spacing is no part of an expr condition");
  if (says(twice({ state: "{on}", color: "fg", repeat: 2 }, { state: "{on}", "border-color": "warn" }), "they act as one, the later keys winning")) fail("a held and a repeating entry are not folded, so not warned");
}

function testModels() {
  for (const [name, found] of [["motion.json", fc.checkMotionModel()], ["route.json", fc.checkRouteModel()]]) {
    if (found.length) fail(`${name}: ${JSON.stringify(found)}`);
  }
}

/* @req UI-57 */
function testDragRules() {
  const slider = (drag, on = { "drag-end": "vol.set" }, extra = {}) => ({ type: "box", id: "vol", width: "fill", height: "7mm", drag, on, ...extra });
  const x = { x: { set: "vol", min: 0, max: 100, step: 1 } };
  const doc = (root, more = {}) => ({ lumilang: 1, id: "d", root, ...more });
  const errors = (document) => fc.check(document, { manifest: MANIFEST }).filter((finding) => finding.severity === "error");
  if (errors(doc(slider(x))).length) fail(`a slider is sendable: ${JSON.stringify(errors(doc(slider(x))))}`);
  const knob = { angle: { set: "sp", min: 16, max: 30, step: 0.5, "min-angle": 135, "max-angle": 45, cyclic: false } };
  if (errors(doc(slider(knob))).length) fail("a 270-degree knob is sendable");
  const refused = (d, rule, why) => { if (!kinds(fc.check(d, { manifest: MANIFEST })).has(rule)) fail(`refused (${rule}): ${why}`); };
  refused(doc(slider({ x: { set: "vol", min: 5, max: 5 } })), "drag", "min not below max");
  refused(doc(slider({ x: { set: "vol", min: 0, max: 10, step: 20 } })), "drag", "a step larger than the range");
  refused(doc(slider({ x: { set: "a_key_far_too_long", min: 0, max: 1 } })), "drag", "a key past the device's 15 bytes");
  refused(doc(slider({ x: { set: "v", min: 0, max: 1 }, y: { set: "v", min: 0, max: 1 } })), "drag", "two parts, one key");
  refused(doc(slider(x, { tap: "vol.tap" })), "drag", "on.tap beside a drag");
  refused(doc(slider(x, { "drag-end": { nav: "other" } })), "drag", "a drag event that does not emit");
  refused(doc({ type: "box", on: { "drag-end": "x" } }), "drag", "on.drag-end with no drag");
  refused(doc({ type: "box", children: [{ type: "repeat", count: 2, children: [slider(x)] }] }), "drag", "a drag inside a repeat");
  refused(doc({ ...slider(x), children: [slider({ y: { set: "w", min: 0, max: 1 } }, {}, { id: "in" })] }), "drag", "a drag inside a drag");
  refused(doc(slider({ x: { set: "v", min: 0, max: 1 }, angle: { set: "a", min: 0, max: 1 } })), "drag", "linear and polar parts in one drag");
  refused(doc(slider({ x: { set: "v", min: 0, max: 1, wrap: true } })), "schema", "`wrap` on a drag part: the word is `cyclic`");
  const ring = (r, more = {}) => slider({ ...knob, zone: { ring: r }, ...more });
  if (errors(doc(ring({ inner: "3.5mm" }, { mode: "relative", slop: "2mm" }))).length) fail("a relative knob with a dead zone is sendable");
  if (errors(doc(slider({ ...x, slop: 0, zone: { pad: "2mm" } }))).length) fail("slop 0 and a pad are sendable");
  refused(doc(ring({ inner: "3mm" }, { "min-radius": 10 })), "drag", "zone.ring beside min-radius");
  refused(doc(slider({ ...x, zone: { ring: { inner: "3mm" } } })), "drag", "a ring on a linear drag");
  refused(doc(ring({ inner: "5mm", outer: "4mm" })), "drag", "a ring inner not below its outer");
  refused(doc(slider({ x: { ...x.x, travel: "40mm" } })), "drag", "travel on an absolute drag");
  if (errors(doc(slider({ mode: "relative", x: { ...x.x, travel: "40mm" } }))).length) fail("a relative slider's travel is sendable");
  refused(doc(slider({ ...x, slop: "2 mm" })), "schema", "a slop that is not a length");
  refused(doc(slider({ ...x, zone: { pad: -1 } })), "schema", "a pad that is not a length");
  refused(doc(ring({ inner: "3cm" })), "schema", "an inner that is not a length");
  const cap = /#define LUMILANG_FAST_ENTRIES (\d+)/.exec(read(`${ROOT}/lumilang/engine/lumilang_prop.inc`))?.[1];
  if (Number(cap) !== fc.FAST_PATCH_ENTRIES) fail(`lumilangcheck's table (${fc.FAST_PATCH_ENTRIES}) is the device's (${cap})`);
  const labels = (n) => ({ type: "col", children: [slider(x), ...Array.from({ length: n }, () => ({ type: "label", text: "{t}" }))] });
  const table = (n) => fc.check(doc(labels(n))).find((f) => /state-bound properties/.test(f.message));
  if (table(48)) fail("a screen of 48 bound properties gets no note");
  const note = table(49);
  if (!note || note.severity !== "info" || note.where !== "root" || !/^this screen has up to 49 state-bound properties .*tracking them takes about 588 B of memory/.test(note.message)) {
    fail(`past 48 bound properties a note gives the table's heap: ${JSON.stringify(note)}`);
  }
  const landscape = { type: "col", children: [labels(fc.FAST_PATCH_ENTRIES + 1)], when: { portrait: { hidden: true } } };
  const over = fc.check(doc(landscape)).find((f) => /state-bound properties/.test(f.message));
  if (!over || over.severity !== "warning" || over.where !== "root" || !/up to 257 state-bound properties on a compact landscape panel, past the panel's 256: .*a drag shows only on release/.test(over.message)) {
    fail(`past the device's cap a warning names the screen and the panel that builds it: ${JSON.stringify(over)}`);
  }
  const key = (extra) => ({ type: "box", id: "k", width: "4mm", height: "4mm", ...extra });
  if (errors(doc(key({ on: { tap: "k.tap" }, zone: { pad: "2mm" } }))).length) fail("a tap target's zone is sendable"); // @req UI-64
  refused(doc(key({ zone: { pad: "2mm" } })), "zone", "zone on a node that takes no press");
  refused(doc(slider(x, undefined, { zone: { pad: "2mm" } })), "zone", "zone beside a drag, not in drag.zone");
  refused(doc(key({ on: { tap: "k.tap" }, zone: { pad: "2 mm" } })), "schema", "a tap pad that is not a length");
  const grey = fc.check(doc(slider(x)), { manifest: { ...MANIFEST, display: "grey" } });
  if (!says(grey, "this drag is on a grey panel: the value shows on release", "info")) fail("a grey class says the drag writes on release");
  if (!kinds(fc.check(doc(slider(x)), { manifest: { ...MANIFEST, features: MANIFEST.features.filter((f) => f !== "drag") } })).has("capability")) {
    fail("a device without drag refuses one");
  }
}

/* A drag that follows the press from touch-down, flags it and puts its value back. @req UI-91 */
function testPressTrackRules() {
  const doc = (root) => ({ lumilang: 1, id: "p", root });
  const scrub = (drag, on = {}) => ({ type: "box", id: "g", width: "fill", height: "20mm", on,
    drag: { x: { set: "hr", min: 0, max: 23, step: 1 }, start: "press", pressed: "down", release: "restore", ...drag } });
  const all = (document) => fc.check(document, { manifest: MANIFEST });
  const errors = (document) => all(document).filter((finding) => finding.severity === "error");
  if (errors(doc(scrub({}))).length) fail(`a scrub is sendable: ${JSON.stringify(errors(doc(scrub({}))))}`);
  if (errors(doc(scrub({ release: "clear" }))).length) fail("release: clear is sendable");
  if (errors(doc(scrub({ release: "keep" }, { "drag-end": "hr.set" }))).length) fail("a kept press-tracked value reports on release");
  const peek = { type: "box", id: "eye", width: "10mm", height: "10mm", drag: { pressed: "peek" } };
  if (errors(doc(peek)).length) fail(`a drag of \`pressed\` alone is sendable: ${JSON.stringify(errors(doc(peek)))}`);
  const refused = (document, rule, why) => { if (!kinds(all(document)).has(rule)) fail(`refused (${rule}): ${why}`); };
  refused(doc(scrub({ start: "touch" })), "schema", "a start that is not slop or press");
  refused(doc(scrub({ release: "drop" })), "schema", "a release that is not keep, restore or clear");
  refused(doc(scrub({ pressed: "a_flag_far_too_long" })), "schema", "a pressed key past 15 bytes");
  refused(doc(scrub({ pressed: "hr" })), "drag", "the flag and a part on one key");
  refused(doc(scrub({}, { "drag-end": "hr.set" })), "drag", "on.drag-end beside release: restore");
  refused(doc(scrub({ release: "clear" }, { drag: "hr.live" })), "drag", "on.drag beside release: clear");
  refused(doc(scrub({ release: "keep" }, { hold: "g.hold" })), "drag", "on.hold beside start: press");
  refused(doc({ type: "box", id: "x", drag: { start: "press" } }), "schema", "a drag with neither a part nor pressed");
  const hid = (hidden, size = {}) => all(doc({ type: "col", ...size, children: [scrub({}), { type: "label", text: "Humidity", hidden }] }))
    .some((f) => f.severity === "warning" && f.rule === "drag" && /^`hidden` reads '\w+', which a drag writes, and nothing around it has a size of its own: the change waits until the finger lifts$/.test(f.message));
  if (!hid("{down == 1}") || !hid("{hr < 0}")) fail("a hidden that reads a key a finger writes is warned");
  if (hid("{other == 1}")) fail("a hidden that reads another key is not warned");
  if (hid("{down == 1}", { width: "40mm", height: "30mm" })) fail("a drag's sibling in a box of fixed width and height is rebuilt in place: no warning");
  const picked = (node) => all(doc({ type: "col", children: [scrub({}), node] }))
    .some((f) => f.severity === "warning" && f.rule === "drag" && /^`class` reads 'hr', which a drag writes, and nothing around it has a size of its own/.test(f.message));
  const cls = "c {round(hr) == 3 ? 'on' : ''}";
  if (!picked({ type: "box", class: cls })) fail("a class picked by a key a finger writes is warned outside shapes");
  if (picked({ type: "shapes", children: [{ type: "box", class: cls, at: [50, 50], width: 4, height: 4 }] })) fail("inside shapes a picked class patches: no warning");
  const box = (drag, on = {}) => doc({ type: "box", id: "s", width: "40mm", height: "8mm", on, drag });
  const part = (extra = {}) => ({ set: "s", min: 0, max: 100, step: 1, ...extra });
  const ok = (d, why) => { const e = errors(d); if (e.length) fail(`${why} is sendable: ${JSON.stringify(e)}`); };
  ok(box({ x: part({ rest: 0 }), release: "spring" }), "a spring with a rest");
  ok(box({ x: { ...part(), set: "jx", rest: 0 }, y: { ...part(), set: "jy", rest: 0 }, start: "press", release: "spring" }), "a joystick");
  ok(box({ x: part({ threshold: 90, rest: 0 }), past: "armed", release: "spring" }, { threshold: "door.open" }), "a slide-to-confirm");
  ok(box({ x: part({ threshold: 50 }), release: "restore" }, { threshold: { set: { n: "{n + 1}" }, emit: "count" } }), "a threshold's set and emit");
  ok(box({ mode: "relative", x: part({ cyclic: true }), release: "fling" }, { "drag-end": "s.set" }), "a fling that reports where it lands");
  refused(box({ x: part({ rest: 0 }) }), "drag", "rest without release: spring");
  refused(box({ x: part({ rest: 200 }), release: "spring" }), "drag", "a rest outside the range");
  refused(box({ x: part({ threshold: 100 }) }, { threshold: "t" }), "drag", "a threshold no finger passes");
  refused(box({ x: part({ threshold: 50 }) }), "drag", "a threshold with no on.threshold");
  refused(box({ x: part() }, { threshold: "t" }), "drag", "on.threshold with no part threshold");
  refused(doc({ type: "box", id: "b", on: { threshold: "t" } }), "drag", "on.threshold with no drag");
  refused(box({ x: part({ threshold: 50 }), y: { ...part({ threshold: 50 }), set: "t" } }, { threshold: "t" }), "drag", "two thresholds");
  refused(box({ x: part(), past: "armed" }), "drag", "past with no threshold");
  refused(box({ x: part({ threshold: 50 }), past: "s" }, { threshold: "t" }), "drag", "past on a part's key");
  refused(box({ x: part({ threshold: 50 }) }, { threshold: { nav: "home" } }), "drag", "a threshold that navigates");
  refused(box({ x: part({ rest: 0 }), release: "spring" }, { "drag-end": "s.set" }), "drag", "on.drag-end beside a spring");
  refused(box({ x: part(), release: "bounce" }), "schema", "a release outside its words");
}

/* An expression `set`, and an `emit` beside it. @req UI-57 */
function testSetRules() {
  const btn = (tap) => ({ lumilang: 1, id: "s", root: { type: "box", id: "up", style: { while: [{ state: "pressed", "background-color": "surface-3" }] }, on: { tap } } });
  const found = (tap) => fc.check(btn(tap), { manifest: MANIFEST, state: { sp: 20 } }).filter((f) => f.severity === "error");
  const step = { set: { sp: "{clamp(sp + 0.5, 16, 30)}" }, emit: "heat.setpoint" };
  if (found(step).length) fail(`a set expression with an emit beside it is sendable: ${JSON.stringify(found(step))}`);
  if (!found({ set: { sp: 1 }, nav: "other" }).length) fail("set beside nav is refused");
  if (!found({ set: { sp: "{sp +}" } }).length) fail("a set expression that does not compile is refused");
  if (!found({ set: { sp: "{sp + i}" } }).some((f) => /this `set` reads 'i', which has no value at the tap/.test(f.message))) fail("a set expression reading `i` is refused");
}

/* @req UI-58 */
function testComponentRules() {
  const strip = { params: { label: null, top: 100 }, root: { type: "col", children: [
    { type: "label", id: "name", text: { param: "label" } },
    { type: "box", id: "bar", width: "fill", height: "{gain / top * 100%}" }] } };
  const doc = (root, comps = { strip }) => ({ lumilang: 1, id: "c", components: comps, root });
  const use = (extra = {}) => ({ type: "strip", id: "ch1", label: "CH 1", ...extra });
  const errors = (document) => fc.check(document, { manifest: MANIFEST }).filter((finding) => finding.severity === "error");
  const two = doc({ type: "row", children: [use(), use({ id: "ch2", top: 50 })] });
  if (errors(two).length) fail(`two instances are sendable: ${JSON.stringify(errors(two))}`);
  const refused = (document, text, why) => { if (!errors(document).some((finding) => fc.line(finding).includes(text))) fail(`refused: ${why}: ${JSON.stringify(errors(document))}`); };
  refused(doc(use({ colour: "red" })), "`colour` is not a parameter of 'strip'", "an unknown param");
  refused(doc({ type: "strip", id: "ch1" }), "this 'strip' has no `label`: the component requires it", "a required param missing");
  refused(doc({ type: "strip", label: "x" }), "this component instance has no `id`", "an instance without an id");
  refused(doc(use(), { strip, label: strip }), "the component 'label' has a core node type's name", "a component named like a core type");
  refused(doc(use(), { strip: { root: { type: "col", children: [{ type: "strip", id: "again" }] } } }), "uses itself", "recursion");
  refused(doc(use(), { strip: { ...strip, root: { ...strip.root, id: "x" } } }), "a component's root has an `id`", "a definition's root with an id");
  refused(doc({ type: "row", children: [{ type: "repeat", count: 2, binding: { v: { $: "vs" } }, children: [use()] }] }),
    "this repeat of a component has a `binding`", "binding on a repeat of an instance");
  refused(doc({ type: "col", each: { $: "rows" }, children: [use()] }), "this component instance is an `each` template", "an instance as an each template");
  refused(doc({ type: "row", children: [{ type: "repeat", count: 2, children: [{ type: "col", children: [{ type: "repeat", count: 2, children: [use()] }] }] }] }),
    "this repeat is inside another repeat", "a repeat of an instance inside a repeat");
  refused(doc({ type: "label", text: "{/master}" }), "'/master' starts with /, outside any component", "/key outside a component");
  if (!errors({ lumilang: 1, id: "p", root: { type: "label", text: "{/master}" } }).length) fail("refused: /key in a document without components");
  refused(doc({ type: "label", text: { param: "label" } }), "`param` is used outside a component", "param outside a component");
  refused(doc(use(), { strip: { ...strip, root: { ...strip.root, children: [{ type: "label", text: { param: "nope" } }] } } }),
    "has no parameter `nope`", "a param the component does not declare");
  // A finding inside a body lands on the definition and names the instance.
  const bad = doc(use(), { strip: { ...strip, root: { ...strip.root, children: [{ type: "label", text: "x", on: { tap: { nav: 3 } } }] } } });
  const f = errors(bad)[0];
  if (!f || !f.path.startsWith("components/strip/root") || !f.where.includes("(in ch1)")) fail(`a body's finding is placed on its definition: ${JSON.stringify(f)}`);
  refused(doc(use({ top: "tall" })), "`top` of 'strip' ch1 is \"tall\", which an expression in the component reads as a number", "a param an expression reads, passed a string");
  refused(doc(use({ label: 5 })), "`label` of 'strip' ch1 is 5, which `text` in the component does not take", "a param a text reads, passed a number");
  const spare = { params: { n: 0 }, root: { type: "box", width: 10, height: 10 } };
  const unread = fc.check(doc({ type: "spare", id: "sp", n: "x" }, { spare }), { manifest: MANIFEST });
  if (unread.some((x) => x.severity === "error") || !unread.some((x) => fc.line(x).includes("is a string here and a number by default"))) fail("a param of the wrong kind that no place reads only warns");
}

/* @req UI-69 - a component owns its `classes`: qualified on expansion, only its body sees them, use elsewhere is refused. */
function testScopedClasses() {
  const cell = (id, cls) => ({ type: "box", id, width: 10, height: 10, class: cls });
  const comp = (classes, ...cls) => ({ ...(classes ? { classes } : {}), root: { type: "row", children: cls.map((c, i) => cell(`b${i}`, c)) } });
  const doc = (root, comps, classes = { cell: { "background-color": "surface-2" } }) => ({ lumilang: 1, id: "s", classes, components: comps, root });
  const instance = (type, id) => ({ type, id });
  const all = (document) => fc.check(document, { manifest: MANIFEST });
  const errors = (document) => all(document).filter((finding) => finding.severity === "error");
  const core = new Set(fc.NODE_TYPES);
  const meter = { cell: { "background-color": "accent" }, dim: { "background-color": "surface-3" } };
  const pad = { cell: { "background-color": "surface-3" } };

  // Two components each define `cell`: expansion qualifies both, and the body reads its own.
  const two = doc({ type: "col", children: [instance("meter", "m"), instance("pad", "p"), cell("own", "cell")] }, { meter: comp(meter, "cell"), pad: comp(pad, "cell") });
  const expanded = expand(two, core).doc;
  if (JSON.stringify(Object.keys(expanded.classes)) !== JSON.stringify(["cell", "meter.cell", "meter.dim", "pad.cell"])) fail(`expansion qualifies each component's classes after the document's: ${Object.keys(expanded.classes)}`);
  const references = expanded.root.children.map((node) => node.children?.[0]?.class ?? node.class);
  if (JSON.stringify(references) !== JSON.stringify(["meter.cell", "pad.cell", "cell"])) fail(`each body resolves its own \`cell\`, the document's the document's: ${JSON.stringify(references)}`);
  if (errors(two).length) fail(`two components with a \`cell\` each are sendable: ${JSON.stringify(errors(two))}`);

  // Resolution order: the component's style, then the document's.
  const order = doc(instance("meter", "m"), { meter: comp(meter, "cell", "hot") }, { cell: {}, hot: { "background-color": "accent" } });
  const seen = expand(order, core).doc.root.children.map((node) => node.class);
  if (JSON.stringify(seen) !== JSON.stringify(["meter.cell", "hot"])) fail(`a body's class is the component's, else the document's: ${JSON.stringify(seen)}`);

  // Use outside: a document node, and another component's body, each an error naming the owner.
  const outside = doc({ type: "col", children: [instance("meter", "m"), cell("x", "dim")] }, { meter: comp(meter, "dim") });
  const error = errors(outside).find((finding) => finding.message.includes("the style 'dim' belongs to the component meter"));
  if (!error || error.data?.code !== "style-scope" || error.data.owner !== "meter" || error.path !== "root/1") fail(`a component style used in the document is an error naming the owner: ${JSON.stringify(errors(outside))}`);
  if (error && !/^Define it in the document's `classes`/.test(error.fix)) fail(`the error offers the fix: ${error.fix}`);
  const other = doc({ type: "col", children: [instance("meter", "m"), instance("pad", "p")] }, { meter: comp(meter, "dim"), pad: comp(pad, "dim") });
  if (!errors(other).some((finding) => finding.message.includes("the style 'dim' belongs to the component meter") && finding.path.startsWith("components/pad/root"))) fail(`a component style used in another component is an error: ${JSON.stringify(errors(other))}`);
  const shadow = doc({ type: "col", children: [instance("meter", "m"), cell("x", "dim")] }, { meter: comp(meter, "dim") }, { dim: {} });
  if (errors(shadow).length) fail(`a document style of that name makes the outside use the document's: ${JSON.stringify(errors(shadow))}`);

  const prototypeClash = doc({ type: "col", children: [instance("meter", "m"), cell("x", "constructor")] }, { meter: comp({ constructor: {} }, "constructor") });
  if (!errors(prototypeClash).some((finding) => finding.message.includes("the style 'constructor' belongs to the component meter"))) fail(`an Object.prototype name is no document style: ${JSON.stringify(errors(prototypeClash))}`);

  // A document style used in only one component: a warning naming it, no failure.
  const only = doc(instance("meter", "m"), { meter: comp(null, "moved") }, { moved: { "background-color": "accent" } });
  const w = all(only).find((finding) => finding.message.includes("style 'moved' is used only by the component meter") && finding.fix === "Move it into meter's own `classes`");
  if (!w || w.severity !== "warning" || w.data?.code !== "style-only-in" || w.data.owner !== "meter" || w.style !== "moved") fail(`a document style used in one component warns: ${JSON.stringify(all(only))}`);
  if (errors(only).length) fail(`that warning is no failure: ${JSON.stringify(errors(only))}`);
  const twice = doc({ type: "col", children: [instance("meter", "m"), instance("pad", "p")] }, { meter: comp(null, "moved"), pad: comp(null, "moved") }, { moved: {} });
  if (all(twice).some((finding) => finding.data?.code === "style-only-in")) fail("a document style two components use stays where it is");
  const shared = doc({ type: "col", children: [instance("meter", "m"), cell("x", "moved")] }, { meter: comp(null, "moved") }, { moved: {} });
  if (all(shared).some((finding) => finding.data?.code === "style-only-in")) fail("a document style the document also uses stays where it is");
  const passed = doc({ type: "col", children: [{ ...instance("pass", "m"), look: "moved" }] }, { pass: { params: { look: "" }, root: cell("a", { param: "look" }) } }, { moved: {} });
  if (all(passed).some((finding) => finding.data?.code === "style-only-in")) fail("a document style passed in as a parameter stays where it is");

  // The definition itself: names, length, shape; a bad style body is placed on the component.
  const named = (classes) => errors(doc(instance("meter", "m"), { meter: comp(classes, "cell") }));
  if (!named({ "Not-Snake": {} }).some((finding) => finding.message.startsWith("'Not-Snake' is not a valid style name"))) fail("a component style name is snake_case");
  if (!named({ [`x${"y".repeat(24)}`]: {} }).some((finding) => finding.message.startsWith(`'x${"y".repeat(24)}' is not a valid style name`))) fail("a component style name is at most 24 characters");
  const longName = { lumilang: 1, id: "s", components: { a_long_component_name_xx: comp({ a_long_style: {} }, "a_long_style") }, root: instance("a_long_component_name_xx", "m") };
  if (!errors(longName).some((finding) => finding.message.includes("32"))) fail(`component plus style name over 32 bytes is refused: ${JSON.stringify(errors(longName))}`);
  if (!errors(doc(instance("meter", "m"), { meter: { classes: [], root: cell("a", "cell") } })).some((finding) => finding.message.includes("this component's `classes` is not an object"))) fail("classes is an object");
  const dotted = doc(instance("meter", "m"), { meter: comp({ cell: {} }, "cell") }, { "meter.cell": {} });
  if (!errors(dotted).some((finding) => finding.message.includes("clashes with the document's style 'meter.cell'"))) fail(`a document style spelled like a qualified one clashes: ${JSON.stringify(errors(dotted))}`);
  const badBody = errors(doc(instance("meter", "m"), { meter: comp({ cell: { "border-radius": "big" } }, "cell") }));
  if (!badBody.length || !badBody.every((finding) => finding.path?.startsWith("components/meter/classes/cell") && !finding.style)) fail(`a bad style body is placed on the component's own classes: ${JSON.stringify(badBody)}`);

  // The written-out fixture and audio_mixer stay clean.
  const fixture = json(`${HERE}/fixtures/components_scoped.lumi.json`);
  if (errors(fixture).length) fail(`the scoped fixture is sendable: ${JSON.stringify(errors(fixture))}`);
}

/* @req UI-60 - an image's source is one the device has, in a format it takes, and it says what it shows. */
function testImageRules() {
  const doc = (img) => ({ lumilang: 1, id: "img", root: { type: "row", children: [{ type: "image", alt: "Art", ...img }] } });
  const RGB565 = { data: "GRIAAAIAAgAEAAAAAAAAAAAAAAA=" }, ARGB8888 = { data: "GRAAAAIAAgAIAAAAAAAAAAAAAAAAAAAAAAAAAA==" };
  const accepted = [{ src: "play", tint: "accent" }, { src: RGB565, fit: "cover", radius: "1mm" }, { src: { $: "art" } },
    { src: `sha256:${"0".repeat(64)}`, width: 120, height: 120 }, { src: "play", tint: "{t}" },
    { src: "play", tint: "{on == 1 ? 'light' : 'muted'}" }, { src: "play", tint: "{on > 0 ? 'light' : ''}" }];
  for (const img of accepted) {
    const found = fc.check(doc(img), { manifest: MANIFEST }).filter((f) => f.severity === "error");
    if (found.length) fail(`image ${JSON.stringify(img)} is refused: ${found.map(fc.line).join("; ")}`);
  }
  const refused = (img, text, kind, what, manifest = MANIFEST) => {
    if (!says(fc.check(doc(img), { manifest }), text, kind)) fail(`refused: ${what}`);
  };
  refused({ src: "rain" }, "this panel has no built-in image 'rain'", "capability", "an unlisted built-in");
  refused({ src: ARGB8888 }, "this is a ARGB8888 image, which this panel cannot draw", "capability", "inline data in a format the manifest lacks");
  refused({ src: "play" }, "this is a A8 image, which this panel cannot draw", "capability", "a built-in in a format the manifest lacks",
    { ...MANIFEST, image_formats: MANIFEST.image_formats.filter((f) => f !== "A8") });
  refused({ src: RGB565, tint: "accent" }, "`tint` is set on a RGB565 image: only an A8 (alpha-only) image takes a tint", "image", "`tint` on RGB565");
  refused({ src: { data: "bm90IGFuIGltYWdlIGF0IGFsbA==" } }, "`data` is not a panel image file in base64", "image", "data that is no LVGL image");
  refused({ src: "sha256:ABC" }, "this `sha256:` source is not 64 lower-case hex digits", "image", "a malformed hash");
  if (!kinds(fc.check(doc({ src: "play", tint: "{on ? 'lite' : ''}" }), { manifest: MANIFEST })).has("schema")) {
    fail("refused: a condition's unknown token");
  }
  const classed = (style) => ({ ...doc({ src: "play", class: "ic" }), classes: { ic: style } });
  for (const [style, what] of [[{ tint: "lite" }, "a class's"], [{ while: [{ state: "checked", tint: "lite" }] }, "a look's"]]) {
    if (!kinds(fc.check(classed(style), { manifest: MANIFEST })).has("schema")) {
      fail(`refused: ${what} unknown tint token`);
    }
  }
  if (fc.check(classed({ tint: "muted", while: [{ state: "checked", tint: "light" }] }), { manifest: MANIFEST })
    .some((f) => f.severity === "error")) fail("a class and its `checked` body may tint an image");
  const noAlt = doc({ src: "play" });
  delete noAlt.root.children[0].alt;
  if (!kinds(fc.check(noAlt, { manifest: MANIFEST })).has("schema")) fail("refused: an image with no `alt`");
}

/* @req UI-85 - a document's `icons` block against the device's `icon_store`, one fixture per verdict. */
function testIconRules() {
  const pixels = (cf, w, h, fill) => {
    const stride = cf === 0x0e ? w : 2 * w, bin = new Uint8Array(12 + stride * h).fill(fill, 12);
    bin.set([0x19, cf, 0, 0, w & 255, w >> 8, h & 255, h >> 8, stride & 255, stride >> 8]);
    return Buffer.from(bin).toString("base64");
  };
  const expandData = (v) => {
    if (typeof v === "string") {
      const m = /^@(a8|rgb565):(\d+)x(\d+)(?::(\d+))?$/.exec(v);
      return m ? pixels(m[1] === "a8" ? 0x0e : 0x12, +m[2], +m[3], +(m[4] ?? 0)) : v;
    }
    return v && typeof v === "object" ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, expandData(x)])) : v;
  };
  const cases = json(`${HERE}/fixtures/icons_rules.json`);
  const image = (src) => ({ type: "image", src, alt: "i" });
  const tree = (srcs, each) => {
    const imgs = srcs.map(image);
    return each ? { type: "col", id: "rows", each: { $: "xs", limit: 4 }, children: imgs } : { type: "col", children: imgs };
  };
  const doc = (c) => ({ lumilang: 1, id: "ic", ...(c.icons ? { icons: expandData(c.icons) } : {}), root: tree(c.srcs, c.each),
    layers: (c.layers ?? []).map((srcs, i) => ({ id: `l${i}`, anchor: "center", dismiss: "button", root: { type: "col", style: { "background-color": "surface-1" },
      children: [{ type: "button", id: `ok${i}`, text: "ok", on: { tap: { emit: `l${i}.ok` } } }, ...srcs.map(image)] } })) });
  const manifest = (store) => (store === false ? null : { ...MANIFEST, ...(store === null ? {} : { icon_store: cases.stores[store] ?? store }) });
  for (const c of cases.cases) {
    const found = fc.check(doc(c), { manifest: manifest(c.store), icons: c.index }).filter((f) => f.severity !== "info" || c.expect.some((e) => e[0] === "info"));
    const want = c.expect;
    const matches = (f, [sev, rule, text]) => f.severity === sev && f.rule === rule && fc.line(f).includes(text);
    for (const e of want) if (!found.some((f) => matches(f, e))) fail(`icon case '${c.name}': expected ${e.join(" / ")}: ${found.map(fc.line).join("; ")}`);
    for (const f of found) {
      if (f.severity !== "info" && !want.some((e) => matches(f, e))) fail(`icon case '${c.name}': unexpected ${fc.line(f)}`);
    }
  }
  // The five TOUCH.md 13 boards: a typical page fits every one, a heavy one (40 icons, 23520 B) only the roomy ones.
  const names = (n) => Array.from({ length: n }, (_, i) => `mdi:n${i}`);
  for (const [board, store] of Object.entries(cases.boards).filter(([k]) => k !== "_")) {
    const at = (n) => fc.check(doc({ icons: { provider: "https://icons.example/mdi/" }, srcs: names(n) }), { manifest: { ...MANIFEST, icon_store: store } });
    if (at(12).some((f) => f.severity !== "info")) fail(`${board}: a page of 12 icons is refused`);
    if (at(40).some((f) => f.severity === "error") !== (store.bytes < 23520)) fail(`${board}: 40 icons against ${store.bytes} B is not judged by the figures`);
  }
  if (!fc.check(doc({ srcs: ["mdi:lightbulb"] }), { manifest: MANIFEST }).every((f) => f.severity === "info")) fail("a document with no `icons` block gets a finding on a board with no icon_store");
}

/* @req UI-59 - a shapes group: what it draws, what it refuses, and one widget in the count. */
function testShapeRules() {
  const order = ["schema", "shapes", "binding", "capability", "budget", "warn"];
  for (const c of json(`${HERE}/fixtures/shapes_cases.json`)) {
    const found = fc.check(c.doc, { manifest: MANIFEST, state: c.state });
    const got = order.find((k) => kinds(found).has(k)) || "ok";
    if (got !== c.expect) fail(`shapes case '${c.name}': expected ${c.expect}, got ${got}: ${JSON.stringify(found)}`);
  }
  const meter = json(`${HERE}/fixtures/shapes_cases.json`)[0].doc;
  if (fc.countNodes(meter.root) !== 2) fail(`a box holding a group of 14 cells counts ${fc.countNodes(meter.root)} widgets, want 2`);
}

/* #1008: a box whose class gives it its size does not hug, whatever the node itself states. */
function testAtBoxClassSize() {
  const doc = { lumilang: 1, id: "t", classes: { tile: { width: "20mm", height: "20mm" } }, root: { type: "col", children: [
    { type: "box", class: "tile", children: [{ type: "label", text: "a", at: [0, 0] }] }] } };
  if (says(problems(fc.checkAt, doc), "this box sizes to its children, and they all use `at`")) fail("a box sized by its class is warned that it hugs");
}

/* #1142: an `expr` where only `$` or a pick is taken says so, not that `$` is missing. */
function testBareExpr() {
  const doc = { lumilang: 1, id: "t", root: { type: "label", text: { expr: "on ? 'On' : 'Off'" } } };   // old form on purpose: what the schema says of it
  const found = problems(fc.checkSchema, doc);
  if (!says(found, "a bare `expr` is not computed here", "schema") || found.some((f) => f.data?.code === "required" && f.data.name === "$")) fail(`a bare expr: ${JSON.stringify(found)}`);
}

/* @req UI-88 - a polygon takes a press where it is drawn: on, zone and drag are its own, concave and crossing rings included. */
function testPolygonTouch() {
  const errors = (n) => fc.check({ lumilang: 1, id: "p", root: { type: "col", children: [{ type: "polygon", id: "g", width: 80, height: 80, ...n }] } }, { manifest: MANIFEST }).filter((f) => f.severity === "error");
  const ring = [[0, 0], [25, 0], [25, 50], [75, 50], [75, 0], [100, 0], [100, 100], [0, 100]];
  const bow = [[0, 0], [100, 0], [0, 100], [100, 100]];
  if (errors({ points: ring, on: { tap: "g.tap" } }).length) fail("a concave polygon with on.tap is sendable");
  if (errors({ points: bow, on: { tap: "g.tap" } }).length) fail("a self-crossing polygon with on.tap is sendable: even-odd defines it as it is drawn");
  if (errors({ points: ring, on: { tap: "g.tap" }, zone: { pad: "2mm" } }).length) fail("a polygon's zone.pad is sendable");
  if (errors({ points: ring, on: { hold: "g.hold" }, zone: { pad: 0 } }).length) fail("a polygon's pad: 0 is sendable");
  const drag = { y: { set: "blind", min: 0, max: 100, step: 5 }, zone: { pad: "2mm" } };
  if (errors({ points: ring, drag, on: { "drag-end": "blind.set" } }).length) fail(`a polygon with a drag and drag.zone is sendable: ${JSON.stringify(errors({ points: ring, drag, on: { "drag-end": "blind.set" } }))}`);
  if (!errors({ points: ring, zone: { pad: "2mm" } }).some((finding) => finding.rule === "zone")) fail("a polygon's zone without a press is refused");
  if (!errors({ points: ring, on: { tap: "g.tap" }, zone: { pad: "2mm" }, hit: { shape: "circle", at: [50, 50], radius: 40 } }).some((finding) => finding.rule === "hit")) fail("hit beside zone on a polygon is refused");
}

/* @req UI-88 - a hit shape: convex pieces in a union, every cap refused by name, and the integer rules the panel has. */
function testHitShapes() {
  const errors = (document) => fc.check(document, { manifest: MANIFEST }).filter((finding) => finding.severity === "error");
  const node = (hit, extra = {}) => ({ lumilang: 1, id: "h", root: { type: "box", id: "k", width: "20mm", height: "20mm", on: { tap: "k.tap" }, hit, ...extra } });
  const refused = (hit, text, why, extra) => {
    if (!errors(node(hit, extra)).some((f) => f.rule === "hit" && fc.line(f).includes(text))) fail(`hit refused (${text}): ${why}: ${JSON.stringify(errors(node(hit, extra)))}`);
  };
  const schemaRefused = (hit, why) => {
    if (!errors(node(hit)).some((finding) => finding.rule === "schema" && finding.path.startsWith("root/hit"))) fail(`hit refused by the schema: ${why}: ${JSON.stringify(errors(node(hit)))}`);
  };
  const ok = (hit, why) => { if (errors(node(hit)).length) fail(`hit sendable: ${why}: ${JSON.stringify(errors(node(hit)))}`); };
  const rect = (x0, y0, x1, y1) => ({ shape: "poly", points: [[x0, y0], [x1, y0], [x1, y1], [x0, y1]] });
  ok(rect(0, 0, 100, 100), "one rectangle");
  ok([rect(0, 0, 30, 50), rect(0, 50, 100, 100), rect(70, 0, 100, 50)], "a U of three pieces");
  ok({ shape: "poly", points: [[0, 0], [0, 100], [100, 100], [100, 0]] }, "a clockwise piece, wound either way");
  ok([{ shape: "circle", at: [50, 50], radius: 40 }, { shape: "ellipse", at: [50, 50], radius: [50, 20] }], "a circle and an ellipse");
  ok({ shape: "poly", points: [[-20, -20], [150, 0], [100, 120]] }, "a piece reaching past the box, which clips it");
  ok({ shape: "poly", points: [[0, 0], [50, 0], [100, 0], [50, 50]] }, "a vertex in the middle of an edge");
  const u = [[0, 0], [30, 0], [30, 50], [70, 50], [70, 0], [100, 0], [100, 100], [0, 100]];
  refused({ shape: "poly", points: u }, "Split the outline into convex pieces", "a concave U");
  refused({ shape: "poly", points: u }, "piece 0 is concave", "a concave U names the piece");
  const penta = Array.from({ length: 5 }, (_, i) => [50 + 40 * Math.cos((i * 4 * Math.PI) / 5), 50 + 40 * Math.sin((i * 4 * Math.PI) / 5)]);
  refused({ shape: "poly", points: penta }, "crosses itself", "a pentagram in one stroke");
  refused({ shape: "poly", points: [[0, 0], [100, 0], [0, 100], [100, 100]] }, "crosses itself", "a bow tie whose lobes cancel in area");
  refused({ shape: "poly", points: [[0, 0], [50, 0], [100, 0]] }, "no area", "three collinear points");
  refused({ shape: "poly", points: [[0, 0], [0, 0], [100, 100]] }, "no area", "a repeated point");
  refused({ shape: "poly", points: [[0, 0], [100, 0]] }, "hit piece 0 has 2 points, outside 3 to 8", "two points");
  refused({ shape: "poly", points: Array.from({ length: 9 }, (_, i) => [50 + 40 * Math.cos((i * 2 * Math.PI) / 9), 50 + 40 * Math.sin((i * 2 * Math.PI) / 9)]) },
    "hit piece 0 has 9 points, outside 3 to 8", "nine vertices");
  refused(Array.from({ length: 9 }, () => rect(0, 0, 10, 10)), "`hit` has 9 pieces, outside 1 to 8", "nine pieces");
  refused([], "`hit` has 0 pieces, outside 1 to 8", "no pieces");
  schemaRefused({ shape: "poly", points: [[0, 0], [100, 0], ["{x}", 100]] }, "an expression coordinate");
  refused({ shape: "poly", points: [[0, 0], [100, 0], [250, 100]] }, "-100 to 200", "a coordinate out of range");
  schemaRefused({ shape: "poly", points: [[0, 0], ["10mm", 0], [50, 100]] }, "a unit");
  schemaRefused({ shape: "poly", points: [{ radius: 40, angle: 0 }, { radius: 40, angle: 120 }, { radius: 40, angle: 240 }] }, "a polar point");
  refused({ shape: "circle", at: [50, 50], radius: 0 }, "hit piece 0, a circle, has no valid `radius`", "a circle of radius 0");
  refused({ shape: "ellipse", at: [50, 50], radius: 30 }, "hit piece 0, an ellipse, has no valid `radius`", "an ellipse with one radius");
  refused({ shape: "ellipse", radius: [30, 30] }, "hit piece 0 has no valid `at`", "an ellipse with no centre");
  schemaRefused({ shape: "star" }, "an unknown shape");
  refused(rect(0, 0, 100, 100), "takes no press", "a hit on a node with no on or drag", { on: { change: "k.change" } });
  refused(rect(0, 0, 100, 100), "has both a `hit` shape and a touch zone: the shape is its whole touch area", "a hit beside zone.pad", { zone: { pad: "2mm" } });
  const drag = { type: "box", id: "d", width: "20mm", height: "20mm", drag: { x: { set: "v", min: 0, max: 100 } }, on: { "drag-end": "v.set" }, hit: rect(0, 0, 100, 100) };
  if (errors({ lumilang: 1, id: "h", root: drag }).length) fail(`a shaped drag is sendable: ${JSON.stringify(errors({ lumilang: 1, id: "h", root: drag }))}`);
  const zoned = { ...drag, drag: { ...drag.drag, zone: { pad: "2mm" } } };
  if (!errors({ lumilang: 1, id: "h", root: zoned }).some((finding) => finding.rule === "hit")) fail("a shaped drag with drag.zone is refused");
  /* a patch cannot carry it: the shape is built once */
  if (!kinds(fc.check({ lumilang: 1, id: "h", root: { type: "box", id: "k", on: { tap: "k.tap" }, when: { compact: { hit: rect(0, 0, 100, 100) } } } })).has("schema")) fail("hit in a `when` patch is refused");

  /* the panel's rules, against an independent reference: convex by exterior angles */
  let seed = 99;
  const rnd = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; };
  let tried = 0, accepted = 0, differ = 0;
  for (let t = 0; t < 20000; t++) {
    const n = 3 + rnd(5), ring = Array.from({ length: n }, () => [rnd(7) * 1000, rnd(7) * 1000]);
    let pos = 0, neg = 0, turn = 0, fold = false;
    for (let i = 0; i < n; i++) {
      const a = ring[i], b = ring[(i + 1) % n], c = ring[(i + 2) % n];
      const ux = b[0] - a[0], uy = b[1] - a[1], vx = c[0] - b[0], vy = c[1] - b[1], cr = ux * vy - uy * vx, dt = ux * vx + uy * vy;
      fold ||= cr === 0 && dt < 0;
      pos += cr > 0; neg += cr < 0;
      turn += Math.atan2(cr, dt);
    }
    if (fold || ring.some((q, i) => q[0] === ring[(i + 1) % n][0] && q[1] === ring[(i + 1) % n][1])) continue;
    const want = !(pos && neg) && Math.abs(Math.abs(turn) - 2 * Math.PI) < 1e-6;
    const got = hitRingStatus(ring) === "ok";
    tried++; accepted += got; differ += got !== want;
  }
  if (differ || accepted < 200) fail(`hitRingStatus against the exterior-angle reference: ${tried} rings, ${accepted} convex, ${differ} differ`);

  /* the panel's test, a thousand random pixels against a concave reference that never sees the pieces */
  const ring = [[0, 0], [30, 0], [30, 50], [70, 50], [70, 0], [100, 0], [100, 100], [0, 100]].map(([x, y]) => [x * 100, y * 100]);
  const inRing = ([x, y]) => {
    let inside = false;
    for (let i = 0, j = ring.length - 1; i < ring.length; j = i++) {
      const [ax, ay] = ring[i], [bx, by] = ring[j];
      if ((bx - ax) * (y - ay) - (by - ay) * (x - ax) === 0 && x >= Math.min(ax, bx) && x <= Math.max(ax, bx) && y >= Math.min(ay, by) && y <= Math.max(ay, by)) return true;
      if ((ay > y) !== (by > y) && x < ax + ((y - ay) * (bx - ax)) / (by - ay)) inside = !inside;
    }
    return inside;
  };
  const pieces = [rect(0, 0, 30, 50), rect(0, 50, 100, 100), rect(70, 0, 100, 50)];
  let wrong = 0;
  for (let i = 0; i < 1000; i++) {
    const w = 20 + rnd(300), h = 20 + rnd(200), x = rnd(w), y = rnd(h);
    wrong += hitContains(pieces, w, h, x, y) !== inRing([Math.floor(((2 * x + 1) * 5000) / w), Math.floor(((2 * y + 1) * 5000) / h)]);
  }
  if (wrong) fail(`hitContains disagrees with the reference on ${wrong} of 1000 random pixels`);
  if (hitContains({ shape: "circle", at: [50, 50], radius: 50 }, 160, 60, 20, 30) || !hitContains({ shape: "circle", at: [50, 50], radius: 50 }, 160, 60, 80, 30)) fail("a circle is round in a wide box");

  /* the pool: lumilangcheck charges the panel's own base, and a shaped node costs more than a plain one */
  const inc = read(`${HERE}/../lumilang/engine/lumilang_budget.inc`);
  if (Number((/#define LUMILANG_HIT_BYTES_BASE\s+(\d+)/.exec(inc) || [])[1]) !== HIT_BYTES_BASE) fail("HIT_BYTES_BASE is not LUMILANG_HIT_BYTES_BASE");
  if (Number((/#define LUMILANG_HIT_PIECE_BYTES\s+(\d+)/.exec(inc) || [])[1]) !== HIT_PIECE_BYTES) fail("HIT_PIECE_BYTES is not LUMILANG_HIT_PIECE_BYTES");
  const cost = (hit) => problems(fc.checkBudget, node(hit), { pool_bytes: 1 }).find((f) => f.rule === "budget" && f.severity === "error").data.bytes;
  if (cost(pieces) - cost(undefined) !== hitBytes(pieces) || hitBytes(pieces) !== 48 + 3 * 36) fail(`a U's pool charge is ${cost(pieces) - cost(undefined)} / ${hitBytes(pieces)}, want 156`);
}

/* @req CAP-1 - the pool bytes lumilangcheck charges are the panel's own: node_bytes() and lumilang.h's constants, both
 * columns of LUMILANG_BYTES(32-bit, 64-bit); a manifest's `pointer_bytes: 8` picks the 64-bit one. */
function testPoolBudget() {
  const h = read(`${HERE}/include/lumilang.h`), inc = read(`${HERE}/engine/lumilang_budget.inc`);
  const pair = (src, name) => (new RegExp(`#define ${name}\\s+LUMILANG_BYTES\\((\\d+), (\\d+)\\)`).exec(src) || []).slice(1).map(Number);
  const def = (src, name) => Number((new RegExp(`#define ${name}\\s+(\\d+)`).exec(src) || [])[1]);
  for (const [col, fcBudget] of [[0, fc.BUDGET_BYTES], [1, fc.BUDGET_BYTES_64]]) {
    const want = { node_max: pair(h, "LUMILANG_NODE_BYTES_MAX")[col], screen: pair(h, "LUMILANG_SCREEN_BYTES")[col],
      reserve: def(h, "LUMILANG_POOL_RESERVE"), grid_cell: def(inc, "LUMILANG_GRID_CELL_BYTES"),
      text_key: def(inc, "LUMILANG_TEXT_KEY_BYTES"),
      expr_text: def(inc, "LUMILANG_TEXT_EXPRESSION_BYTES"), text_template_max: def(inc, "LUMILANG_TEXT_TEMPLATE_MAX_BYTES"),
      at: pair(inc, "LUMILANG_AT_BYTES")[col], at_box: pair(inc, "LUMILANG_AT_BOX_BYTES")[col], fill: pair(inc, "LUMILANG_FILL_BYTES")[col],
      shadow: pair(inc, "LUMILANG_SHADOW_BYTES")[col], action: pair(inc, "LUMILANG_ACTION_BYTES")[col],
      hit_items: pair(inc, "LUMILANG_HIT_ITEMS_BYTES")[col] };
    if (JSON.stringify(fcBudget) !== JSON.stringify(want)) fail(`BUDGET_BYTES[${col}] ${JSON.stringify(fcBudget)} != the panel's ${JSON.stringify(want)}`);
  }
  const tables = [{}, {}], body = /static size_t node_bytes\(int t\)\s*\{([\s\S]*?)\n\}/.exec(inc)[1];
  let pending = [];
  for (const line of body.split("\n")) {
    for (const m of line.matchAll(/case LUMIVV_(\w+):/g)) pending.push(m[1].toLowerCase());
    const r = /return (?:LUMILANG_BYTES\((\d+), (\d+)\)|(\w+));/.exec(line);
    if (r && pending.length) {
      const both = r[1] ? [Number(r[1]), Number(r[2])] : pair(h, r[3]);
      for (const k of pending) [tables[0][k], tables[1][k]] = both;
      pending = [];
    }
  }
  for (const [col, fcNodes] of [[0, fc.NODE_BYTES], [1, fc.NODE_BYTES_64]]) {
    if (JSON.stringify(Object.entries(fcNodes).sort()) !== JSON.stringify(Object.entries(tables[col]).sort())) {
      fail(`NODE_BYTES[${col}] ${JSON.stringify(fcNodes)} != node_bytes() ${JSON.stringify(tables[col])}`);
    }
  }
  // #1007: 40 labels fit the node limit and not the pool; the pool is what refuses.
  const labels = { lumilang: 1, id: "t", root: { type: "col", children: Array.from({ length: 40 }, (_, i) => ({ type: "label", text: `row ${i}` })) } };
  const over = problems(fc.checkBudget, labels, { max_nodes: 180, pool_bytes: 16000 });   // they cost 16,206 + 2,048 on a board
  if (!over.some((f) => f.severity === "error" && f.rule === "budget" && f.message.startsWith("the widgets need") && f.data?.pool === 16000 && f.data.bytes > 16000)) fail(`a document over pool_bytes is not refused: ${JSON.stringify(over)}`);
  if (problems(fc.checkBudget, labels, { max_nodes: 180, pool_bytes: 40000 }).length) fail("a document within pool_bytes is refused");
  const bytes = (root, classes, manifest = {}) => problems(fc.checkBudget, { lumilang: 1, id: "t", root, classes },
    { pool_bytes: 1, ...manifest }).find((f) => f.rule === "budget" && f.severity === "error").data.bytes;
  const grid = (child, extra = {}) => bytes({ type: "row", columns: 2, children: [child], ...extra });
  const box = { type: "box" };
  if (grid({ type: "repeat", count: 4, children: [box] }) - grid(box) !== 3 * (fc.NODE_BYTES.box + 64)) fail("a repeat in a grid is charged one cell, not one a copy");
  if (bytes({ type: "label", text: "a\nb°" }) !== fc.BUDGET_BYTES.screen + fc.NODE_BYTES.label + 11) fail("a label's text is not charged as sent, escapes included");
  // #1445: three pages on one key, 1/3/2 spacers, are charged the dearest - test_lumilang_algo.c's
  // pages_are_charged_the_dearest() holds the 64-bit host to the same 2,496 B (512 + 416 + 416 + 3 x 384).
  const pg = (n, k) => ({ type: "col", hidden: `{page != ${n}}`, children: Array.from({ length: k }, () => ({ type: "spacer" })) });
  const pages = { type: "col", children: [pg(0, 1), pg(1, 3), pg(2, 2)] };
  if (bytes(pages, undefined, { pointer_bytes: 8 }) !== 2496) fail("pages on one key are not charged their dearest, as the panel charges them");
  if (bytes(pages) !== fc.BUDGET_BYTES.screen + 2 * fc.NODE_BYTES.col + 3 * fc.NODE_BYTES.spacer) fail("a board's manifest is not charged the 32-bit table");
  const list = (extra, classes) => bytes({ type: "col", each: { $: "xs", limit: 64 }, children: [box], ...extra }, classes);
  if (list({ class: "flow" }, { flow: { wrap: true } }) !== list({ wrap: true })) fail("a class's `wrap` does not keep an each's whole limit");
  // #3360: `at`, its own or a size class's, costs each widget its align, x and y and each box one hook, as box_charged_bytes() charges it.
  const B = fc.BUDGET_BYTES, kids = (...list) => bytes({ type: "box", children: list });
  const label = { type: "label", text: "x" }, held = { type: "box" };
  if (kids({ ...label, at: [0, 0] }) - kids(label) !== B.at + B.at_box) fail("a placed label is not charged as a box is");
  if (kids({ ...held, when: { wide: { at: [50, 50] } } }) - kids(held) !== B.at + B.at_box) fail("a size class's `at` is not charged");
  if (kids({ ...held, at: [0, 0] }, { ...held, at: [9, 9] }) - kids(held, held) !== 2 * B.at + B.at_box) fail("a box's record is charged more than once");
  if (kids({ ...held, width: "50.5%" }) - kids({ ...held, width: "50%" }) !== B.at_box) fail("a fractional size is not charged its box's hook alone");
  if (kids({ ...held, width: "{50.5%}" }) - kids({ ...held, width: "50%" }) !== B.at_box) fail("a bound percent is not charged its box's hook");
  if (kids({ ...held, width: "50.5%", at: [0, 0] }) !== kids({ ...held, width: "50%", at: [0, 0] })) fail("a placed fractional size pays its box's hook twice");
}

const tests = [testNotesAreIgnored, testScopedClasses, testImageRules, testIconRules, testShapeRules, testComponentRules, testSetRules, testDragRules, testPressTrackRules, testCorpusIsSendable, testEveryFindingIsLocated, testRouteRules, testMotionFeedback, testDepthRule, testShapesMax, testEachRules,
  testRepeatRules, testPercentAndGrow, testStableText, testClassRules, testLayerRules, testStyleDupRule, testFontRoles, testLineShapes, testTrendValueRange, testCaseFiles,
  testSchemaDepth, testNodeDispatchRefusesUnknownKind, testModels, testSwipeRules, testShorthandAndExpressionFlags,
  testStructuredFindings, testExpressionContexts, testNames, testStates, testMotionBudget, testLayerFits, testWhileRules, testPoolBudget, testBareExpr, testAtBoxClassSize, testHitShapes, testPolygonTouch];
for (const t of tests) {
  try { t(); } catch (e) { fail(`${t.name} threw: ${e.stack || e.message}`); }
}
console.log(`lumilangcheck: ${tests.length} test(s), ${corpus().length} document(s)`);
for (const m of bad) console.log(`\nFAIL ${m}`);
process.exitCode = bad.length ? 1 : 0;
