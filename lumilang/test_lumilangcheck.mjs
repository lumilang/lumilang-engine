/* lumilangcheck.js's rules, each on the documents it was written for, plus the
 * corpus every caller ships. `node lumilang/test_lumilangcheck.mjs`; test_lumilang.py
 * runs it in CI. */
import fs from "node:fs";
import path from "node:path";
import * as fc from "./lumilangcheck.js";

const HERE = path.dirname(new URL(import.meta.url).pathname);
const ROOT = path.dirname(HERE);
const read = (p) => fs.readFileSync(p, "utf8");
const json = (p) => JSON.parse(read(p));
const clone = (v) => JSON.parse(JSON.stringify(v));
const bad = [];
const fail = (msg) => bad.push(msg);
const problems = (fn, doc, ...args) => { const out = []; fn(doc, ...args, out); return out; };
const kinds = (p) => new Set(p.map(([k]) => k));
const says = (p, text, kind = null) => p.some(([k, m]) => m.includes(text) && (kind === null || k === kind));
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
      found = fc.check(JSON.parse(docText), { manifest, state: stateText && JSON.parse(stateText) });
    } catch (e) {
      fail(`${path.relative(ROOT, p)}: lumilangcheck threw: ${e.stack || e.message}`);
      continue;
    }
    const fatal = found.filter(([k]) => k !== "info" && k !== "warn");
    if (fatal.length) fail(`${path.relative(ROOT, p)}: refused: ${JSON.stringify(fatal)}`);
  }
}

/* @req UI-53 */
function testSwipeRules() {
  const doc = (swipe) => ({ lumilang: 1, id: "s", on: { swipe }, root: { type: "label", text: "x" } });
  const ok = fc.check(doc({ left: { emit: "page.next" }, up: { emit: "drawer" } }), { manifest: MANIFEST });
  if (ok.some(([k]) => k !== "info" && k !== "warn")) fail(`a left/up swipe is sendable: ${JSON.stringify(ok)}`);
  if (!says(ok, "takes system home", "info")) fail("a claimed up swipe says it takes home");
  for (const [swipe, why] of [[{ down: { emit: "x" } }, "down is the panel's"],
                              [{ left: { emit: { $: "v" } } }, "a swipe verb is literal"],
                              [{ left: { nav: "other" } }, "a swipe only emits"],
                              [{}, "an empty swipe map says nothing"]]) {
    if (!kinds(fc.check(doc(swipe))).has("schema")) fail(`schema refuses: ${why}`);
  }
  if (!kinds(problems(fc.checkSwipe, doc({ right: { emit: "sys.home" } }))).has("swipe")) fail("sys. swipe verb refused");
  if (!kinds(problems(fc.checkSwipe, doc({ up: { emit: "app.home" } }))).has("swipe")) fail("home swipe verb refused");
  const noFeature = { ...MANIFEST, features: MANIFEST.features.filter((f) => f !== "swipe") };
  if (!says(fc.check(doc({ up: { emit: "d" } }), { manifest: noFeature }), "device has no swipe", "capability")) {
    fail("a device without the swipe feature refuses on.swipe");
  }
}

const WHERE = /^([A-Za-z_][\w-]*(?:\/[\w-]+)*)(?:(?:\.[A-Za-z_]\w*|\[\d+\])*)(?:\.\.\d+)?: /;

/* What a finding names - a path, a style or a state key - exists; an editor has somewhere to put it. */
function anchored(doc, state, msg) {
  const w = WHERE.exec(msg);
  if (w) {
    let v = doc;
    for (const seg of w[1].split("/")) {
      if (v && typeof v === "object" && seg in v) v = v[seg];
      else if (/^\d+$/.test(seg) && Array.isArray(v?.children)) v = v.children[Number(seg)];
      else return false;
    }
    return v !== undefined;
  }
  const named = /^(style|state) '([^']+)'/.exec(msg);
  if (!named) return false;
  const [, what, name] = named;
  return what === "style" ? !!doc.classes && name in doc.classes : !!state && name in state;
}

/* @req WEB-12 */
function testEveryFindingIsLocated() {
  for (const [p, { stateFile = null }] of corpus()) {
    const st = stateFile || p.replace(/\.lumi\.json$/, ".state.json");
    const state = fs.existsSync(st) ? json(st) : null;
    const doc = json(p);
    for (const [kind, msg] of fc.check(doc, { manifest: MANIFEST, state })) {
      if (!anchored(doc, state, msg)) fail(`${path.relative(ROOT, p)}: [${kind}] names no node, style or state key: ${msg}`);
    }
  }
  const lone = { lumilang: 1, id: "t", root: { type: "col", children: [{ type: "label", text: "x" }] } };
  if (anchored(lone, null, "a document-level remark") || anchored(lone, null, "root/5: gone") || !anchored(lone, null, "root/0: here")) {
    fail("anchored() must refuse a finding with no anchor or a path that resolves to nothing");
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
  if (kinds(p).has("route") || !says(p, "wins", "info")) fail("points beside route must be information (points wins), not a refusal");
  const many = [...Array(9).keys()].map((i) => ({ ...link, id: `l${i}` }));
  refused([...many, a, b], "nine routes on one screen");
}

/* @req UI-35 */
function testMotionFeedback() {
  const flow = { type: "line", id: "p", width: "fill", height: 10, points: [[0, 5], [100, 5]],
    motion: { kind: "flow", value: { $: "watts", min: 0, max: 5000 } } };
  const label = { type: "label", text: { $: "watts" } };
  const run = (doc, strict = false) => problems((d, out) => fc.checkMotion(d, null, out, strict), doc);
  const base = { lumilang: 1, id: "m", root: { type: "col", children: [flow] } };
  const p = run(base);
  if (!says(p, "only thing on screen that reads $watts", "info")) fail("a flow carrying $watts alone is not summarised as information");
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
  if (!p.some(([, m]) => anchored(deep, null, m))) fail(`the depth finding must name the path it nests down: ${JSON.stringify(p)}`);
  if (!p.some(([, m]) => m.includes(String(d)) && m.includes(String(limit)))) fail(`a document past LUMINODE_MAX_DEPTH must be refused naming ${d} and ${limit}; got ${JSON.stringify(p)}`);
}

function testEachRules() {
  const doc = { lumilang: 1, id: "t", root: { type: "col", each: { $: "rooms", limit: 4 },
    children: [{ type: "label", text: { $: ".name" } }, { type: "label", text: "second" }] } };
  if (!says(problems(fc.checkBindings, doc, { rooms: [{ name: "a" }] }), "exactly one child")) fail("an each container with two children is not a template");
  doc.root.children.pop();
  if (!says(problems(fc.checkBindings, doc, { rooms: 3 }), "not an array")) fail("each over a state key that is not a list must be refused");
  const stray = { lumilang: 1, id: "t", root: { type: "label", text: { $: ".name" } } };
  if (!says(problems(fc.checkBindings, stray, {}), "outside an each")) fail("a `.field` binding outside an each reads nothing and must say so");
  const n = fc.countNodes(doc.root);
  if (n !== 5) fail(`budget counts template x max: expected 5, got ${n}`);
}

const repeatDoc = (count) => ({ lumilang: 1, id: "t", root: { type: "col", children: [
  { type: "repeat", count, children: [{ type: "box", id: "slat", width: 10, height: { expr: "i * 10" } }] }] } });

/* @req UI-51 */
function testRepeatRules() {
  const ok = repeatDoc(3);
  if (problems(fc.checkSchema, ok).length) fail(`a repeat.count of 3 must not be refused: ${JSON.stringify(problems(fc.checkSchema, ok))}`);
  if (problems(fc.checkRepeat, ok).length) fail("a single, unnested repeat must not be refused");
  if (!kinds(fc.check(repeatDoc(17))).has("schema")) fail("a repeat's count over the schema's cap (16) must be refused");
  if (!kinds(fc.check(repeatDoc("three"))).has("schema")) fail("a non-integer repeat count must be refused");
  const inner = { type: "repeat", count: 2, children: [{ type: "box", width: 10, height: 5 }] };
  const nested = { lumilang: 1, id: "t", root: { type: "col", children: [{ type: "repeat", count: 2, children: [{ type: "col", children: [inner] }] }] } };
  if (!says(problems(fc.checkRepeat, nested), "nested")) fail("a `repeat` inside another `repeat` must be refused by name");
  if (!says(problems(fc.checkRepeat, { lumilang: 1, id: "t", root: inner }), "no parent")) fail("a `repeat` as the root must be refused by name");
  const inEach = { lumilang: 1, id: "t", root: { type: "col", each: { $: "rows" }, children: [{ type: "row", children: [inner] }] } };
  if (!says(problems(fc.checkRepeat, inEach), "nested")) fail("a `repeat` inside an `each` row template must be refused by name");
  if (fc.countNodes(ok.root) !== 4) fail(`repeat budget counts template x count: expected 4, got ${fc.countNodes(ok.root)}`);
  const outside = { lumilang: 1, id: "t", root: { type: "col", children: [{ type: "box", id: "b", width: 10, height: { expr: "i" } }] } };
  if (!kinds(problems(fc.checkHExpr, outside)).has("schema")) fail("an h-expr referencing `i` outside any repeat must be refused");
  if (problems(fc.checkHExpr, ok).length) fail(`an h-expr referencing \`i\` under a repeat must not be refused: ${JSON.stringify(problems(fc.checkHExpr, ok))}`);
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

/* @req UI-19: the grid rules read a node through its classes, including one a `when` swaps in. */
function testClassRules() {
  const doc = { lumilang: 1, id: "t", classes: { gridded: { columns: 2 } },
    root: { type: "row", class: "gridded", children: [{ type: "box", span: 4 }, { type: "box" }] } };
  const overflows = (d) => problems(fc.checkGrid, d).some(([k, m]) => k === "grid" && m.includes("columns wide"));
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
  if (!problems(fc.checkLayers, doc).some(([k, m]) => m.includes("dismiss") && k !== "info")) fail("dismiss: button with no tap inside the sheet is a modal with no way out");
  doc.layers[0].root.children.push({ type: "button", text: "ok", on: { tap: { emit: "ask.ok" } } });
  if (problems(fc.checkLayers, doc).some(([k]) => k !== "info" && k !== "warn")) fail("a button in the sheet is the way out; the layer is fine");
  doc.layers[0].dismiss = "tap_outside";
  if (!problems(fc.checkLayers, doc).some(([k, m]) => m.includes("dismiss") && k !== "info")) fail("tap_outside with no on.dismiss verb: the tap would reach nothing");
}

function testStyleDupRule() {
  const tiles = (padOnNode, stylePad) => ({ lumilang: 1, id: "t", classes: { tile: { background_color: "surface_1", ...(stylePad ? { padding: "1mm" } : {}) } },
    root: { type: "row", children: [0, 1, 2].map((i) => ({ type: "button", class: "tile", text: String(i), ...(padOnNode ? { padding: "1mm" } : {}) })) } });
  const dup = (d) => problems(fc.checkStyleDup, d);
  const dead = dup(tiles(true, true));
  if (dead.length !== 3 || !dead.every(([, m], i) => m.startsWith(`root/${i}: `) && m.includes("decides nothing"))) fail(`a node property its own class already sets is dead, reported on each node: ${JSON.stringify(dead)}`);
  if (dup(tiles(true, false)).length || dup(tiles(false, true)).length) fail("a property only the node or only the class sets decides something");
}

/* BUDGET.md rule 7. */
function testFontRoles() {
  const doc = { lumilang: 1, id: "t", classes: { big: { font: "display" } },
    root: { type: "col", children: [{ type: "label", class: "big", text: "21.5" }] } };
  if (problems(fc.checkFontRoles, doc).length) fail("digits and a decimal point are exactly what `display` carries");
  doc.root.children[0].text = "Kitchen 21.5";
  if (!says(problems(fc.checkFontRoles, doc), "montserrat_14")) fail("letters at `display` fall back to a 14 px face");
  doc.root.children[0].text = { $: "reading" };
  if (problems(fc.checkFontRoles, doc).length) fail("a bound text is the server's; the check must not guess");
}

/* @req UI-30 @req UI-32 */
function testLineShapes() {
  const doc = { lumilang: 1, id: "t", root: { type: "line", id: "ln", width: 100, height: 100, points: [[0, 0], [100, 100]],
    needle: { value: 50, length: 50, from: 0, to: 360 } } };
  if (!says(problems(fc.checkLine, doc), "both", "warn")) fail("a line stating both `points` and `needle` must warn");
  const three = clone(doc); three.root.ticks = { count: 4, inner: 10, outer: 40 };
  if (!problems(fc.checkLine, three).some(([k, m]) => k === "warn" && m.includes("ticks") && m.includes("needle"))) fail("points, needle and ticks together must warn about all three");
  delete doc.root.needle;
  if (problems(fc.checkLine, doc).length) fail("a line stating only `points` must not warn");
}

/* Each fixture file names its expected verdict; the first kind in `order` found wins. */
function testCaseFiles() {
  const verdict = (found, order) => order.find((k) => kinds(found).has(k)) || "ok";
  const cases = (f) => json(`${HERE}/fixtures/${f}`);
  for (const c of cases("ease_cases.json")) {
    const found = problems(fc.checkSchema, c.doc);
    if (!found.length) fc.checkEase(c.doc, found);
    if (verdict(found, ["schema", "ease", "warn"]) !== c.expect) fail(`ease case '${c.name}': expected ${c.expect}: ${JSON.stringify(found)}`);
  }
  for (const c of cases("geometry_cases.json")) {
    const found = problems(fc.checkSchema, c.doc);
    if (!found.length) for (const f of [fc.checkLine, fc.checkHExpr, fc.checkEase, fc.checkRepeat, fc.checkAt]) f(c.doc, found);
    if (verdict(found, ["schema", "budget", "ease", "warn"]) !== c.expect) fail(`shape case '${c.name}': expected ${c.expect}: ${JSON.stringify(found)}`);
  }
  for (const c of cases("binding_cases.json")) {
    const found = problems(fc.checkBindings, c.doc, c.state);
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
    { type: "label", text: "x", hidden: { expr: "n * 2 >= 4" } },
    { type: "label", text: "y", disabled: { $: "n", ge: 1 } }] } };
  const found = problems(fc.checkSchema, doc);
  if (found.length) fail(`the shorthand and expression flags are valid: ${JSON.stringify(found)}`);
  if (says(fc.check(doc, { manifest: MANIFEST }), "device has no action")) fail("a string trigger is the emit action");
  doc.root.children[1].hidden = { expr: "i > 1" };
  if (!kinds(problems(fc.checkHExpr, doc)).has("schema")) fail("an expression flag reading `i` outside a repeat is refused");
}

function testModels() {
  for (const [name, found] of [["motion.json", fc.checkMotionModel()], ["route.json", fc.checkRouteModel()]]) {
    if (found.length) fail(`${name}: ${JSON.stringify(found)}`);
  }
}

const tests = [testCorpusIsSendable, testEveryFindingIsLocated, testRouteRules, testMotionFeedback, testDepthRule, testEachRules,
  testRepeatRules, testPercentAndGrow, testClassRules, testLayerRules, testStyleDupRule, testFontRoles, testLineShapes, testCaseFiles,
  testSchemaDepth, testNodeDispatchRefusesUnknownKind, testModels, testSwipeRules, testShorthandAndExpressionFlags];
for (const t of tests) {
  try { t(); } catch (e) { fail(`${t.name} threw: ${e.stack || e.message}`); }
}
console.log(`lumilangcheck: ${tests.length} test(s), ${corpus().length} document(s)`);
for (const m of bad) console.log(`\nFAIL ${m}`);
process.exitCode = bad.length ? 1 : 0;
