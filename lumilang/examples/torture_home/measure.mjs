/* What the torture document costs, page by page and board by board, on a pinned render.wasm bundle.
 *
 *   node lumilang/examples/torture_home/measure.mjs --bundle DIR [--out DIR] [--json FILE]
 *
 * DIR holds the virtual panel's render.wasm and wasi.js (the HA frontend's perf/bundle). Every figure says what
 * counted it: `doc` the document as written, `budget` lumilangcheck's CAP-1 charge against manifest.example.json,
 * `panel` render.wasm's own report (widgets built, the document's heap, LVGL pool over boot), `ms` the wall
 * time of one render in node (instantiate, parse, build, draw: a host figure, not a board's). --out writes each
 * page's 800x600 PNG and a menu tap switching pages, frame by frame. */
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { gzipSync } from "node:zlib";
import { join } from "node:path";
import { check, NODE_TYPES } from "@lumilang/check";
import { expand } from "@lumilang/check/lumilangexpand";

const HERE = new URL(".", import.meta.url).pathname;
const MANIFEST = JSON.parse(readFileSync(join(HERE, "../../manifest.example.json"), "utf8"));
const argument = (name, fallback) => {
  const index = process.argv.indexOf(`--${name}`);
  return index < 0 ? fallback : process.argv[index + 1];
};
const BUNDLE = argument("bundle");
if (!BUNDLE) throw new Error("measure.mjs: --bundle DIR (render.wasm and wasi.js) is required");
const OUT = argument("out");
const { run, resident } = await import(join(BUNDLE, "wasi.js"));
const MODULE = await WebAssembly.compile(readFileSync(join(BUNDLE, "render.wasm")));

const DOCUMENTS = [
  ["torture_home", join(HERE, "torture_home.lumi.json"), join(HERE, "torture_home.state.json")],
  ["torture_home_full", join(HERE, "../torture_home_full/torture_home_full.lumi.json"),
   join(HERE, "../torture_home_full/torture_home_full.state.json")],
];
const PAGES = [1, 2, 3, 4, 5, 6];
// one geometry per board class the fleet ships: the size classes a document patches against, and e-paper
const BOARDS = [
  { name: "7in wide 800x600", size: "800x600", dpi: 133 },
  { name: "3.5in regular 480x320", size: "480x320", dpi: 150 },
  { name: "2.4in compact 320x240", size: "320x240", dpi: 150 },
  { name: "round 466x466", size: "466x466", dpi: 200, extra: ["--shape", "round"] },
  { name: "e-paper 400x300", size: "400x300", dpi: 120, extra: ["--color", "epd"] },
];

function documentFigures(text, state) {
  const doc = JSON.parse(text);
  const compact = JSON.stringify(doc);
  let nodes = 0, expressions = 0;
  const walk = (value) => {
    if (Array.isArray(value)) return value.forEach(walk);
    if (value === null || typeof value !== "object") return;
    if (typeof value.type === "string") nodes++;
    if (typeof value.expr === "string") expressions++;
    Object.values(value).forEach(walk);
  };
  walk(doc);
  const expanded = expand(doc, NODE_TYPES).doc;
  let expandedNodes = 0;
  const count = (value) => {
    if (Array.isArray(value)) return value.forEach(count);
    if (value === null || typeof value !== "object") return;
    if (typeof value.type === "string") expandedNodes++;
    Object.values(value).forEach(count);
  };
  count(expanded.root);
  const ownClasses = Object.values(doc.components ?? {}).reduce((sum, definition) => sum + Object.keys(definition.classes ?? {}).length, 0);
  return {
    bytes_formatted: Buffer.byteLength(text), bytes_compact: Buffer.byteLength(compact),
    gzip_compact: gzipSync(compact, { level: 9 }).length, nodes_written: nodes, nodes_expanded: expandedNodes,
    components: Object.keys(doc.components ?? {}).length, expressions,
    classes: Object.keys(doc.classes ?? {}).length, component_classes: ownClasses,
    state_keys: Object.keys(state).length, state_bytes: JSON.stringify(state).length,
  };
}

function budget(doc, state) {
  const findings = check(doc, { manifest: MANIFEST, state });
  const failed = findings.filter((finding) => finding.severity === "error");
  const tight = check(doc, { manifest: { ...MANIFEST, max_nodes: 1, pool_bytes: 1 }, state })
    .filter((finding) => finding.rule === "budget");
  const words = tight.map((finding) => finding.message ?? "").join(" ");
  return {
    widgets: Number(/has (\d+) widgets/.exec(words)?.[1] ?? NaN),
    bytes: Number(/need (\d+) B/.exec(words)?.[1] ?? NaN),
    pool_for_widgets: MANIFEST.pool_bytes - 2048, max_nodes: MANIFEST.max_nodes,
    accepted: failed.length === 0, refusals: failed.map((finding) => `${finding.rule}: ${finding.message}`),
  };
}

const tagged = (text, tag) => [...text.matchAll(new RegExp(`^@@${tag} (\\{.*\\})$`, "gm"))].map((match) => JSON.parse(match[1]));

async function render(docText, stateText, board, png) {
  const files = new Map([["doc.json", Buffer.from(docText)]]);
  const argv = ["render", "--size", board.size, "--dpi", String(board.dpi), "--no-tree", "--doc", "/doc.json",
    "--state", stateText, ...(board.extra ?? []), ...(png ? ["--png", "/out"] : [])];
  const started = performance.now();
  const result = await run(MODULE, { args: argv, files });
  const ms = performance.now() - started;
  const text = result.stdout + result.stderr;
  const lumilang = tagged(text, "LUMILANG")[0];
  const memory = Object.fromEntries(tagged(text, "MEM").map((entry) => [entry.tag, entry]));
  const refusal = /^E \(lumilang\) (refusing .*)$/m.exec(text)?.[1] ?? null;
  if (png) for (const [name, bytes] of result.files) if (name.startsWith("out")) writeFileSync(png, bytes);
  const boot = memory.boot?.used ?? 0;
  return {
    ms: Math.round(ms), refusal, built: lumilang?.nodes ?? null, truncated: lumilang?.truncated ?? null,
    heap_live: lumilang?.heap_live ?? null, heap_peak: lumilang?.heap_peak ?? null,
    pool_used: memory.open ? memory.open.used - boot : null,
    pool_high_water: memory.drawn ? memory.drawn.max_used - boot : null,
    pool_total: memory.boot?.total ?? null,
  };
}

/* A finger on the glass, as the HA frontend's panel.js drives it: one resident instance, the state with every
 * frame, one --touch sample a frame along `path(node)` (node: where `target` was laid out), then a settling frame;
 * which page is up after each, what it emitted, and PNGs of the first, the `shot`th and the last frame. */
async function gesture(docText, stateText, target, path, shot, prefix) {
  const panel = await resident(MODULE, {});
  panel.files.set("doc.json", Buffer.from(docText));
  const frames = [];
  const step = (tick, extra, png) => {
    const argv = ["--size", "800x600", "--dpi", "133", "--no-tree", "--doc", "/doc.json", "--seed", "1",
      "--tick", String(tick), "--state", stateText, ...extra, ...(png ? ["--png", `/${png}`] : [])];
    panel.files.set("cmd", Buffer.from(argv.join("\0")));
    const started = performance.now();
    const out = panel.call();
    const ms = Math.round(performance.now() - started);
    const tree = tagged(panel.call("lumilang_tree").stdout, "W");
    frames.push({ touch: extra.join(" "), ms, code: out.code, emits: tagged(out.stdout, "FEV"),
      page: tree.find((node) => /^pg\d$/.test(node.name))?.name ?? null });
    if (png && prefix) for (const [name, bytes] of out.files) if (name.startsWith(png)) writeFileSync(`${prefix}-${name}`, bytes);
    return tree;
  };
  const node = step(1000, [], "f0").find((laid) => laid.name === target);
  path(node).forEach(([x, y, down], index) =>
    step(30, ["--resume", "--same-doc", "--touch", `${Math.round(x)},${Math.round(y)},${down}`], index === shot ? "f1" : null));
  step(500, ["--resume", "--same-doc"], "f2");
  return { target: { name: target, x: node.cx, y: node.cy }, frames };
}

const report = { bundle: JSON.parse(readFileSync(join(BUNDLE, "bundle.json"), "utf8")).fw, documents: {} };
if (OUT) mkdirSync(OUT, { recursive: true });
for (const [name, docPath, statePath] of DOCUMENTS) {
  const docText = readFileSync(docPath, "utf8");
  const state = JSON.parse(readFileSync(statePath, "utf8"));
  const doc = JSON.parse(docText);
  const entry = { doc: documentFigures(docText, state), budget: budget(doc, state), pages: {} };
  for (const page of PAGES) {
    const stateText = JSON.stringify({ ...state, page });
    entry.pages[page] = {};
    for (const board of BOARDS) {
      const png = OUT && board.size === "800x600" ? join(OUT, `${name}-p${page}.png`) : null;
      entry.pages[page][board.name] = await render(docText, stateText, board, png);
    }
  }
  if (name === "torture_home") {
    // a tap on the menu's House key, held three frames, from the overview
    entry.tap = await gesture(docText, JSON.stringify({ ...state, page: 1 }), "k3",
      (key) => [[key.cx, key.cy, 1], [key.cx, key.cy, 1], [key.cx, key.cy, 1], [key.cx, key.cy, 0]], 1,
      OUT && join(OUT, `${name}-tap`));
    // the turntable's stage dragged 200 px right over ten frames
    entry.drag = await gesture(docText, JSON.stringify({ ...state, page: 3 }), "t.stage",
      (stage) => [...Array.from({ length: 11 }, (_, index) => [stage.cx - 100 + 20 * index, stage.cy, 1]),
        [stage.cx + 100, stage.cy, 0]], 6, OUT && join(OUT, `${name}-drag`));
  }
  report.documents[name] = entry;
  console.log(JSON.stringify({ [name]: entry }));
}
if (argument("json")) writeFileSync(argument("json"), JSON.stringify(report, null, 1) + "\n");
