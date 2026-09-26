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
      found = fc.check(JSON.parse(docText), { manifest, docText, stateText, state: stateText && JSON.parse(stateText) });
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
  const doc = (swipe) => ({ lumilang: 1, id: "s", on: { swipe }, root: { t: "label", text: "x" } });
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

/* @req UI-37 */
function testRouteRules() {
  const doc = (children) => ({ lumilang: 1, id: "r", root: { t: "row", children } });
  const run = (d) => problems(fc.checkRoute, d);
  const link = { t: "line", id: "ab", route: { from: "a.e", to: "b.w" } };
  const a = { t: "box", id: "a" }, b = { t: "box", id: "b" };
  if (run(doc([link, a, b])).length) fail(`a connector before its two targets is refused: ${JSON.stringify(run(doc([link, a, b])))}`);
  const refused = (children, why) => { if (!kinds(run(doc(children))).has("route")) fail(`not refused: ${why}`); };
  refused([link, a], "an end naming no id");
  refused([a, link, b], "a target listed before its connector");
  refused([{ t: "line", route: link.route }, a, b], "a connector without an id");
  refused([{ t: "line", id: "aa", route: { from: "a", to: "a" } }, a], "a route to itself");
  refused([link, a, { t: "col", id: "items", each: { $: "xs", max: 4 }, children: [b] }], "a target inside an each");
  refused([{ t: "col", children: [link, a] }, b], "a target outside the connector's parent");
  refused([{ t: "box", id: "nb", route: { from: "a", to: "b" } }, a, b], "a route on a box");
  const p = run(doc([{ ...link, points: [[0, 0], [100, 100]] }, a, b]));
  if (kinds(p).has("route") || !says(p, "wins", "info")) fail("points beside route must be information (points wins), not a refusal");
  const many = [...Array(9).keys()].map((i) => ({ ...link, id: `l${i}` }));
  refused([...many, a, b], "nine routes on one screen");
}

/* @req UI-35 */
function testMotionFeedback() {
  const flow = { t: "line", id: "p", w: "fill", h: 10, points: [[0, 5], [100, 5]],
    motion: { kind: "flow", value: { $: "watts", min: 0, max: 5000 } } };
  const label = { t: "label", text: { $: "watts" } };
  const run = (doc, strict = false) => problems((d, out) => fc.checkMotion(d, null, out, strict), doc);
  const base = { lumilang: 1, id: "m", root: { t: "col", children: [flow] } };
  const p = run(base);
  if (!says(p, "only thing on screen that reads $watts", "info")) fail("a flow carrying $watts alone is not summarised as information");
  if (kinds(p).has("motion")) fail("without the goal, a flow alone must not be a finding");
  if (!kinds(run({ ...base, still: true })).has("motion")) fail("with the goal, a flow that is the only reader of $watts must be a finding");
  if (kinds(run({ lumilang: 1, id: "m", still: true, root: { t: "col", children: [flow, label] } })).has("motion")) fail("a label reading the same key satisfies the goal");
  if (JSON.stringify(run(base, true)) === JSON.stringify(run(base))) fail("--still must grade like the document goal");
}

const nest = (n) => { let v = 0; for (let i = 0; i < n - 1; i++) v = [v]; return v; };
function chain(depth) {
  let node = { t: "box" };
  for (let i = 0; i < depth; i++) node = { t: "box", children: [node] };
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
  if (!p.some(([, m]) => m.includes(String(d)) && m.includes(String(limit)))) fail(`a document past LUMINODE_MAX_DEPTH must be refused naming ${d} and ${limit}; got ${JSON.stringify(p)}`);
}

function testEachRules() {
  const doc = { lumilang: 1, id: "t", root: { t: "col", each: { $: "rooms", max: 4 },
    children: [{ t: "label", text: { $: ".name" } }, { t: "label", text: "second" }] } };
  if (!says(problems(fc.checkBindings, doc, { rooms: [{ name: "a" }] }), "exactly one child")) fail("an each container with two children is not a template");
  doc.root.children.pop();
  if (!says(problems(fc.checkBindings, doc, { rooms: 3 }), "not an array")) fail("each over a state key that is not a list must be refused");
  const stray = { lumilang: 1, id: "t", root: { t: "label", text: { $: ".name" } } };
  if (!says(problems(fc.checkBindings, stray, {}), "outside an each")) fail("a `.field` binding outside an each reads nothing and must say so");
  const n = fc.countNodes(doc.root);
  if (n !== 5) fail(`budget counts template x max: expected 5, got ${n}`);
}

const repeatDoc = (count) => ({ lumilang: 1, id: "t", root: { t: "col", children: [
  { t: "repeat", count, children: [{ t: "box", id: "slat", w: 10, h: { expr: "i * 10" } }] }] } });

/* @req UI-51 */
function testRepeatRules() {
  const ok = repeatDoc(3);
  if (problems(fc.checkSchema, ok).length) fail(`a repeat.count of 3 must not be refused: ${JSON.stringify(problems(fc.checkSchema, ok))}`);
  if (problems(fc.checkRepeat, ok).length) fail("a single, unnested repeat must not be refused");
  if (!kinds(fc.check(repeatDoc(17))).has("schema")) fail("a repeat's count over the schema's cap (16) must be refused");
  if (!kinds(fc.check(repeatDoc("three"))).has("schema")) fail("a non-integer repeat count must be refused");
  const inner = { t: "repeat", count: 2, children: [{ t: "box", w: 10, h: 5 }] };
  const nested = { lumilang: 1, id: "t", root: { t: "col", children: [{ t: "repeat", count: 2, children: [{ t: "col", children: [inner] }] }] } };
  if (!says(problems(fc.checkRepeat, nested), "nested")) fail("a `repeat` inside another `repeat` must be refused by name");
  if (!says(problems(fc.checkRepeat, { lumilang: 1, id: "t", root: inner }), "no parent")) fail("a `repeat` as the root must be refused by name");
  const inEach = { lumilang: 1, id: "t", root: { t: "col", each: { $: "rows" }, children: [{ t: "row", children: [inner] }] } };
  if (!says(problems(fc.checkRepeat, inEach), "nested")) fail("a `repeat` inside an `each` row template must be refused by name");
  if (fc.countNodes(ok.root) !== 4) fail(`repeat budget counts template x count: expected 4, got ${fc.countNodes(ok.root)}`);
  const [, patchable] = fc.fastpathVerdict(ok);
  if (patchable !== 3) fail(`a repeat's bound \`h\` costs one fast-path slot per instance: expected 3, got ${patchable}`);
  const outside = { lumilang: 1, id: "t", root: { t: "col", children: [{ t: "box", id: "b", w: 10, h: { expr: "i" } }] } };
  if (!kinds(problems(fc.checkHExpr, outside)).has("schema")) fail("an h-expr referencing `i` outside any repeat must be refused");
  if (problems(fc.checkHExpr, ok).length) fail(`an h-expr referencing \`i\` under a repeat must not be refused: ${JSON.stringify(problems(fc.checkHExpr, ok))}`);
}

function testPercentAndGrow() {
  const doc = { lumilang: 1, id: "t", root: { t: "row", gap: 8, children: [{ t: "box", w: "50%" }, { t: "box", w: "50%" }] } };
  if (!kinds(problems(fc.checkPercent, doc)).has("warn")) fail("50% + 50% with a gap overflows the content box and must warn");
  doc.root.gap = 0;
  if (problems(fc.checkPercent, doc).length) fail("50% + 50% with no gap is exactly the box and is fine");
  doc.root.children = [{ t: "box", w: "fill" }, { t: "box", w: "fill" }];
  doc.root.gap = 8;
  if (problems(fc.checkPercent, doc).length) fail("fill + fill is the recommended form and must not warn");

  const g = { lumilang: 1, id: "t", root: { t: "row", w: "fill", children: [{ t: "row", children: [{ t: "col", grow: 1 }] }] } };
  if (!kinds(problems(fc.checkGrowAxis, g)).has("warn")) fail("a same-orientation row with no w, whose child states grow, must warn");
  const quiet = (why) => { if (problems(fc.checkGrowAxis, g).length) fail(why); };
  g.root.children[0].w = "fill";
  quiet("a row stating its own w is definite and must not warn");
  g.root.children[0] = { t: "row", grow: 1, children: [{ t: "col", grow: 1 }] };
  quiet("a row that grows within a same-orientation parent is definite once that parent is");
  g.root.children[0] = { t: "col", children: [{ t: "label", grow: 1 }] };
  quiet("a col with no h, cross-stretched by a row parent, must not warn");
  g.root = { t: "box", children: [{ t: "col", children: [{ t: "label", grow: 1 }] }] };
  quiet("a col with no h inside a box must not warn");
}

/* @req UI-19: the grid rules read a node through its classes, including one a `when` swaps in. */
function testClassRules() {
  const doc = { lumilang: 1, id: "t", styles: { gridded: { cols: 2 } },
    root: { t: "row", s: "gridded", children: [{ t: "box", span: 4 }, { t: "box" }] } };
  const overflows = (d) => problems(fc.checkGrid, d).some(([k, m]) => k === "grid" && m.includes("columns wide"));
  if (!overflows(doc)) fail("a `span` of 4 in a grid two columns wide, `cols` from the class, must be caught");
  doc.styles = { plain: { pad: 2 }, gridded: { cols: 2 } };
  doc.root.s = "plain";
  doc.root.when = { compact: { s: "gridded" } };
  if (!overflows(doc)) fail("a `when` patch that swaps in a class carrying `cols` makes this a grid on compact");
  doc.root.children = [{ t: "box" }, { t: "box" }];
  if (problems(fc.checkGrid, doc).length) fail("two plain children of a two-column grid is not a finding");
}

function testLayerRules() {
  const doc = { lumilang: 1, id: "t", root: { t: "col" }, layers: [{ id: "ask", anchor: "center", dismiss: "button",
    root: { t: "col", children: [{ t: "label", text: "?" }] } }] };
  if (!problems(fc.checkLayers, doc).some(([k, m]) => m.includes("dismiss") && k !== "info")) fail("dismiss: button with no tap inside the sheet is a modal with no way out");
  doc.layers[0].root.children.push({ t: "button", text: "ok", on: { tap: { emit: "ask.ok" } } });
  if (problems(fc.checkLayers, doc).some(([k]) => k !== "info" && k !== "warn")) fail("a button in the sheet is the way out; the layer is fine");
  doc.layers[0].dismiss = "tap-outside";
  if (!problems(fc.checkLayers, doc).some(([k, m]) => m.includes("dismiss") && k !== "info")) fail("tap-outside with no on.dismiss verb: the tap would reach nothing");
}

function testStyleDupRule() {
  const tiles = (n, padOnNode, stylePad = false) => {
    const st = { bg: "surface", ...(stylePad ? { pad: "1mm" } : {}) };
    const kids = [...Array(n).keys()].map((i) => ({ t: "button", s: "tile", text: String(i), ...(padOnNode ? { pad: "1mm" } : {}) }));
    return { lumilang: 1, id: "t", styles: { tile: st }, root: { t: "row", children: kids } };
  };
  const dup = (d) => problems(fc.checkStyleDup, d);
  if (!says(dup(tiles(3, true)), "costs nothing")) fail("three nodes naming one class and restating one property are a free hoist");
  if (dup(tiles(3, false, true)).length) fail("the property in the class is the answer the rule asks for and must be silent");
  if (!says(dup(tiles(3, true, true)), "decides nothing")) fail("a node property its own class already sets is dead and must be reported as dead");
  const partial = tiles(3, true);
  partial.root.children.push({ t: "button", s: "tile", text: "x" });
  if (says(dup(partial), "costs nothing")) fail("hoisting into a class some of whose nodes do not want the property must not be recommended");

  if (![...fc.PAINT_KEYS].every((k) => fc.STYLE_KEYS.has(k))) fail("a paint key a class may not carry is not a paint key");
  for (const [p, want] of [[1, null], [2, 14], [8, 2]]) {
    let got = null;
    for (let n = 2; n < 200 && got === null; n++) if (fc.poolDelta(p, n) > 0) got = n;
    if (got !== want) fail(`a ${p}-property shared class should pay from ${want ?? "never"}, poolDelta says ${got ?? "never"}`);
    if (fc.breakEven(p) !== (want ?? "no number of")) fail(`breakEven(${p}) disagrees with poolDelta()`);
  }
  if (fc.poolDelta(0, 27) !== 0) fail("a class that paints nothing is never attached and costs the pool nothing");

  const one = { lumilang: 1, id: "t", styles: {}, root: { t: "row", children: [...Array(20)].map(() => ({ t: "box", pad: "1mm" })) } };
  if (dup(one).length) fail("a one-value bundle on twenty unclassed nodes is still the smaller document");
  const big = { bg: "surface", color: "fg", radius: 8, pad: 4, font: "md", opa: 200 };
  const two = { lumilang: 1, id: "t", styles: {}, root: { t: "row", children: [0, 1].map(() => ({ t: "box", ...big })) } };
  const msgs = dup(two).map(([, m]) => m);
  if (!msgs.some((m) => m.includes("named style"))) fail("a six-value bundle on two nodes pays to hoist and must be reported");
  if (!msgs.some((m) => m.includes("*worse* in the LVGL pool") && m.includes("breaks even at 3"))) fail("a six-property class on two nodes is worse in the pool and breaks even at three uses; the finding must say so");
}

/* Kept in step with panel/test/lvglcmp/arm_lumilang.c's doc_grid(). */
function docGrid(keys) {
  let s = '{"lumilang":1,"id":"cmp_grid","styles":{"read":{"font":"xl","color":"fg"},'
    + '"key":{"bg":"surface2","radius":"0.9mm","font":"lg","color":"fg"}},'
    + '"root":{"t":"col","w":"fill","h":"fill","pad":"1mm","gap":"1mm","children":['
    + '{"t":"label","id":"cmp_read","text":{"$":"readout"},"s":"read","w":"fill","text_align":"end"},'
    + '{"t":"row","id":"cmp_keys","w":"fill","h":"fill","wrap":true,"gap":"1mm","children":[';
  s += [...Array(keys).keys()].map((i) => `{"t":"button","id":"cmp_k${i}","s":"key","w":"14mm","h":"9mm","text":"${i % 10}"}`).join(",");
  return s + "]}]}}";
}

/* BUDGET.md rule 1, held to the QEMU/host measurements it quotes. */
function testDocCost() {
  const state = '{"readout":"1234"}';
  const a = fc.docCost(docGrid(10), state), b = fc.docCost(docGrid(30), state);
  const [dv, ds, db] = [(b[1] - a[1]) / 20, (b[2] - a[2]) / 20, (b[0] - a[0]) / 20];
  if (dv !== 7 || ds !== 12) fail(`a grid key is 7 cJSON nodes and 12 string copies; docCost says ${dv} and ${ds}`);
  if (Math.abs(db - 574.8) / 574.8 > 0.01) fail(`574.8 B per key measured on QEMU; docCost says ${db}`);
  for (const [n, want] of [[24, 16684], [60, 37276]]) {
    const got = fc.docCost(docGrid(n), state)[0];
    if (got !== want) fail(`grid/${n}: the attribution report measures ${want} B retained; docCost says ${got}`);
  }
}

/* BUDGET.md rule 3: the document constructs that take it off the fast path. */
function testFastpathRule() {
  const base = { lumilang: 1, id: "t", root: { t: "col", children: [{ t: "label", id: "v", text: { $: "now" } }] } };
  const [bl0, p0, c0] = fc.fastpathVerdict(base);
  if (bl0.length || p0 !== 1 || c0.length) fail(`a bound label is the patchable case: ${bl0} ${p0} ${c0}`);
  const blocks = (d, word) => fc.fastpathVerdict(d)[0].some((b) => b.includes(word));
  const each = clone(base); each.root.each = { $: "rows", max: 8 };
  if (!blocks(each, "each")) fail("an `each` is fallback 4: every state change rebuilds");
  const layers = clone(base); layers.layers = [{ id: "s", root: { t: "col" } }];
  if (!blocks(layers, "layers")) fail("a `layers` array is fallback 5");
  const emit = clone(base); emit.root.children[0].on = { tap: { emit: { $: "verb" } } };
  if (!blocks(emit, "emit")) fail("a verb bound out of the state is fallback 6");
  emit.root.children[0].on = { tap: { emit: "fixed.verb" } };
  if (fc.fastpathVerdict(emit)[0].length) fail("a literal verb is not a fallback");
  const wide = { lumilang: 1, id: "t", root: { t: "col", children: [...Array(33).keys()].map((i) => ({ t: "label", text: { $: `k${i}` } })) } };
  if (!blocks(wide, String(fc.FAST_ENTRIES))) fail(`${fc.FAST_ENTRIES} bound properties is the table's size`);
  const cond = clone(base); cond.root.children[0].hidden = { $: "off", eq: 1 };
  const [bl, , cs] = fc.fastpathVerdict(cond);
  if (bl.length || cs.length !== 1) fail("a bound `hidden` is a condition, not a blocker");
}

/* BUDGET.md rule 4, both directions. */
function testEachCrossover() {
  const eachDoc = (mx) => ({ lumilang: 1, id: "t", root: { t: "col", children: [
    { t: "col", id: "rows", each: { $: "rows", max: mx }, children: [{ t: "label", text: { $: ".name" } }] }] } });
  if (!says(problems(fc.checkEachShape, eachDoc(4)), "below the pool crossover")) fail("an `each` capped below six rows is the case rule 4 warns about");
  if (problems(fc.checkEachShape, eachDoc(20)).length) fail("an `each` over twenty rows is what virtualisation is for");
  const p = []; fc.checkEachShape(eachDoc(20), p, { rows: Array(3).fill({ name: "a" }) });
  if (!says(p, "the state has 3")) fail("the state, when given, says how many rows there are");
  const literal = (n) => ({ lumilang: 1, id: "t", root: { t: "col", children: [...Array(n).keys()].map((i) => (
    { t: "row", id: `r${i}`, children: [{ t: "label", id: `n${i}`, text: `row ${i}` }] })) } });
  if (problems(fc.checkEachShape, literal(5)).length) fail("five rows written out is the recommended form below the crossover");
  const six = problems(fc.checkEachShape, literal(6));
  if (!says(six, "identical structure")) fail("six identical siblings is where an `each` starts paying");
  if (!says(six, " B of internal DRAM here")) fail("the literal-list finding is priced per document");
  const mixed = literal(6); mixed.root.children[3].children.push({ t: "label", text: "x" });
  if (problems(fc.checkEachShape, mixed).length) fail("rows that differ in structure are not one template");
}

/* BUDGET.md rule 7. */
function testFontRoles() {
  const doc = { lumilang: 1, id: "t", styles: { big: { font: "display" }, ic: { font: "icon" } },
    root: { t: "col", children: [{ t: "label", s: "big", text: "21.5" }] } };
  if (problems(fc.checkFontRoles, doc).length) fail("digits and a decimal point are exactly what `display` carries");
  doc.root.children[0].text = "Kitchen 21.5";
  if (!says(problems(fc.checkFontRoles, doc), "montserrat_14")) fail("letters at `display` fall back to a 14 px face");
  doc.root.children[0].text = { $: "reading" };
  if (problems(fc.checkFontRoles, doc).length) fail("a bound text is the server's; the check must not guess");
  doc.root.children.push({ t: "label", s: "ic", text: "x" });
  if (!says(problems(fc.checkFontRoles, doc), "27,565")) fail("naming `icon` is the only path to the icon faces and their flash should be said");
}

/* @req UI-30 @req UI-32 */
function testLineShapes() {
  const doc = { lumilang: 1, id: "t", root: { t: "line", id: "ln", w: 100, h: 100, points: [[0, 0], [100, 100]],
    needle: { value: 50, length: 100, from: 0, to: 360 } } };
  if (!says(problems(fc.checkLine, doc), "both", "warn")) fail("a line stating both `points` and `needle` must warn");
  const three = clone(doc); three.root.ticks = { count: 4, inner: 20, outer: 80 };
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
  const line = (extra) => ({ lumilang: 1, id: "t", root: { t: "line", w: 10, h: 10, ...extra } });
  const refused = (doc, why) => { if (!kinds(problems(fc.checkSchema, doc)).has("schema")) fail(`not refused: ${why}`); };
  refused(line({ ticks: { count: 17, inner: 20, outer: 80 } }), "ticks.count past its maximum");
  refused({ lumilang: 1, id: "t", styles: { a: { bogus: 1 } }, root: { t: "box" } }, "an unknown key in a class");
  refused({ lumilang: 1, id: "t", root: { t: "box" }, layers: [{ id: "l", root: { t: "box", bogus: 1 } }] }, "an unknown key in a layer's tree");
  refused({ lumilang: 1, id: "t", root: { t: "col", children: [5] } }, "a child that is not an object");
  if (problems(fc.checkSchema, line({ ticks: { count: 16, inner: 20, outer: 80 } })).length) fail("ticks.count 16 is inside its range");
}

function testNodeDispatchRefusesUnknownKind() {
  const doc = json(FIXTURES[0]);
  doc.root.t = "not-a-lumilang-node";
  if (!kinds(problems(fc.checkSchema, doc)).has("schema")) fail("an unknown node t must be refused by the node dispatch");
}

function testModels() {
  for (const [name, found] of [["motion.json", fc.checkMotionModel()], ["route.json", fc.checkRouteModel()]]) {
    if (found.length) fail(`${name}: ${JSON.stringify(found)}`);
  }
}

const tests = [testCorpusIsSendable, testRouteRules, testMotionFeedback, testDepthRule, testEachRules,
  testRepeatRules, testPercentAndGrow, testClassRules, testLayerRules, testStyleDupRule, testDocCost,
  testFastpathRule, testEachCrossover, testFontRoles, testLineShapes, testCaseFiles,
  testSchemaDepth, testNodeDispatchRefusesUnknownKind, testModels, testSwipeRules];
for (const t of tests) {
  try { t(); } catch (e) { fail(`${t.name} threw: ${e.stack || e.message}`); }
}
console.log(`lumilangcheck: ${tests.length} test(s), ${corpus().length} document(s)`);
for (const m of bad) console.log(`\nFAIL ${m}`);
process.exitCode = bad.length ? 1 : 0;
