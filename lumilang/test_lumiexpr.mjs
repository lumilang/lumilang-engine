/* lumilangcheck reads a value string the way lumilang_value.inc compiles it. The caps, functions and operators are parsed
 * from the C and probed at and past each edge through the checker's public check(), with the strings
 * panel/test/test_lumilang_expr.c gives the engine; each probe is also run one off its edge and must then fail, so a drift
 * on either side is caught. The checker's corpus is held to a subset of the engine's, and SPEC.md §6 to the C's tables.
 * `node lumilang/test_lumiexpr.mjs`; test_lumilangcheck_expr.py runs it in CI. @req FMT-29 @req UI-42 */
import fs from "node:fs";
import path from "node:path";
import { check } from "@lumilang/check";

// Hazard: Node resolves this file through the lumilang link, so the firmware root is found by walking up.
const firmwareRoot = (dir) => (path.dirname(dir) === dir ? null : fs.existsSync(path.join(dir, "plugin", "host")) ? dir : firmwareRoot(path.dirname(dir)));
const HERE = path.dirname(new URL(import.meta.url).pathname);
const ROOT = firmwareRoot(HERE) ?? path.dirname(HERE);
const read = (file) => fs.readFileSync(`${ROOT}/${file}`, "utf8");
const bad = [];
const fail = (message) => bad.push(message);
const engine = read("lumilang/engine/lumilang_value.inc");
const engineTest = read("panel/test/test_lumilang_expr.c");

function define(text, name) {
  const found = text.match(new RegExp(`#define ${name}\\s+(\\d+)`));
  if (!found) throw new Error(`no #define ${name}`);
  return Number(found[1]);
}
const LIMIT = {
  names: define(read("lumilang/engine/lumilang_internal.h"), "VALUE_KEYS"),
  depth: define(engine, "VALUE_DEPTH_MAX"),
  nest: define(engine, "VALUE_NEST_MAX"),
  texts: define(engine, "VALUE_TEXTS"),
  stack: define(engine, "VALUE_STACK"),
  source: define(engine, "VALUE_PROGRAM_MAX"),
  keyLength: define(engine, "VALUE_KEY_LENGTH"),
  prefixes: Number(engine.match(/uint8_t prefix\[(\d+)\]/)[1]),
};

/* The value-language findings check() gives a label showing `text`: [] when the checker compiles it as the panel would. */
function refusals(text) {
  const doc = { lumilang: 1, id: "t", root: { type: "col", width: "fill", height: "fill", children: [{ type: "label", id: "a", text }] } };
  return check(doc, {}).filter((finding) => finding.severity === "error" && finding.rule?.startsWith("value-")).map((finding) => finding.rule);
}
const braced = (expression) => `{${expression}}`;

/* A probe: `make(n)` compiles at n = edge and is refused past it, with `rule` when one is named. Run at `edge` it must
 * pass; run at edge + 1 and edge - 1 it must not, which proves it would see a cap that moved. */
function probeFails(what, make, edge, rule) {
  const problems = [];
  const atEdge = refusals(make(edge));
  if (atEdge.length) problems.push(`${what}: ${edge} must compile, the checker says ${atEdge.join(" ")}`);
  const past = refusals(make(edge + 1));
  if (!past.length || (rule && !past.includes(rule))) problems.push(`${what}: ${edge + 1} must be refused${rule ? ` as ${rule}` : ""}, the checker says ${past.join(" ") || "nothing"}`);
  return problems;
}
function probe(what, make, edge, rule) {
  for (const problem of probeFails(what, make, edge, rule)) fail(problem);
  if (!probeFails(what, make, edge + 1, rule).length || (edge > 1 && !probeFails(what, make, edge - 1, rule).length)) {
    fail(`${what}: the probe passes one off the C's edge ${edge}, so it would not see the cap move`);
  }
}

function testCaps() {
  const sum = (count) => braced([...Array(count).keys()].map((key) => `n${key}`).join("+"));
  probe("distinct keys one value reads (VALUE_KEYS)", sum, LIMIT.names, "value-names");
  for (const [, open, middle, close] of engineTest.match(/FORMS\[\]\[3\] = \{([^;]*)\};/)[1].matchAll(/\{ "([^"]*)", "([^"]*)", "([^"]*)" \}/g)) {
    probe(`levels of ${open}..${close} below the top (VALUE_DEPTH_MAX)`, (count) => braced(open.repeat(count) + middle + close.repeat(count)), LIMIT.depth - 1, "value-depth");
  }
  const quoted = (count) => { let text = "{level}"; for (let level = 0; level < count; level++) text = `{'${"abcdefgh"[level]}${text}'}`; return text; };
  probe("quoted templates nested (VALUE_NEST_MAX)", quoted, LIMIT.nest, "value-nest");
  probe("texts one value names (VALUE_TEXTS)", (count) => "{'a'}".repeat(count - 1), LIMIT.texts, "value-texts");
  probe("links of a pick chain on the stack (VALUE_STACK)", (links) => braced(`${"a?1:".repeat(links)}7`), (LIMIT.stack - 1) >> 1, "value-stack");
  probe("bytes of a value's text (VALUE_PROGRAM_MAX)", (length) => `{${" ".repeat(length - 3)}a}`, LIMIT.source, "value-length");
  probe("a key's characters (VALUE_KEY_LENGTH)", (length) => braced("k".repeat(length)), LIMIT.keyLength - 1, "value-name-length");
  probe("signs before one value (compile_unary's prefix)", (count) => braced(`${"!".repeat(count)}a`), LIMIT.prefixes, "value-prefix");
  if (!refusals(braced([...Array(120).keys()].map(() => "1").join("+"))).includes("value-program")) fail("120 terms compile past 255 program bytes and must be refused as value-program");
  if (refusals(braced(`${"0?1:".repeat(20)}7`)).length) fail("a pick's last branch is a loop, not a level: a 20-link chain compiles");
  const refused = [...engineTest.match(/REFUSED\[\] = \{([^;]*)\};/)[1].matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((m) => m[1].replace(/\\(.)/g, "$1"));
  if (refused.length < 10) fail(`test_lumilang_expr.c's malformed() lists ${refused.length} strings: the parse lost them`);
  for (const source of refused) if (!refusals(braced(source)).length) fail(`${braced(source)} is refused by the engine (malformed()) and compiled by the checker`);
}

/* The C's function table and the arity its compiler gives each, from the enum and the one line that states it. */
function engineFunctions() {
  const names = engine.match(/FUNCTION_NAMES\[\] =\s*"([^"]*)"/)[1].trim().split(/\s+/);
  const ops = engine.match(/FUNCTION_OPS\[\] = \{([^}]*)\}/)[1].match(/OP_\w+/g);
  const order = engine.match(/enum \{\s*(OP_NUMBER[^}]*)\}/)[1].replace(/\/\*.*?\*\//g, "").match(/OP_\w+(?: = \d+)?/g);
  const value = {};
  let next = 0;
  for (const entry of order) { const [name, at] = entry.split(" = "); next = at === undefined ? next : Number(at); value[name] = next++; }
  const rule = engine.match(/arguments = op == (OP_\w+) \? (\d+) : op == (OP_\w+) \? (\d+) : op >= (OP_\w+) \? (\d+) : (\d+);/);
  if (!rule || names.length !== ops.length) throw new Error("lumilang_value.inc's function table or arity line changed shape: update this parse");
  const arity = (op) => (op === rule[1] ? Number(rule[2]) : op === rule[3] ? Number(rule[4]) : value[op] >= value[rule[5]] ? Number(rule[6]) : Number(rule[7]));
  return Object.fromEntries(names.map((name, index) => [name, arity(ops[index])]));
}

function testFunctions() {
  const functions = engineFunctions();
  const call = (name, count) => braced(`${name}(${Array(count).fill("1").join(", ")})`);
  for (const [name, arity] of Object.entries(functions)) {
    if (refusals(call(name, arity)).length) fail(`${call(name, arity)} compiles on the panel and the checker refuses it`);
    if (!refusals(call(name, arity + 1)).includes("value-arity")) fail(`${call(name, arity + 1)} must be refused as value-arity`);
    if (arity > 1 && !refusals(call(name, arity - 1)).length) fail(`${call(name, arity - 1)} must be refused`);
  }
  for (const name of ["atan", "exp", "log", "ln", "mod", "trunc", "lerp", "step", "len", "int", "nope"]) {
    if (!refusals(call(name, 1)).includes("value-function")) fail(`${name}() is no engine function and must be refused as value-function`);
  }
  if (refusals("{has(level)}").length) fail("has(level) compiles");
  for (const source of ["{has('level')}", "{has(level + 1)}", "{has(1)}"]) if (!refusals(source).length) fail(`${source} must be refused: has takes a bare name`);
  /* SPEC.md §6 names exactly the engine's functions. */
  const bullet = read("lumilang/SPEC.md").match(/^- the functions [\s\S]*?(?=\n- |\n\n)/m)?.[0] ?? "";
  const quoted = [...bullet.matchAll(/`([^`]+)`/g)].map((m) => m[1]);   /* the first is the list; after it, a call names one */
  const spoken = new Set([...(quoted[0] ?? "").split(/\s+/), ...quoted.slice(1).map((text) => text.match(/^([a-z0-9]+)\(/)?.[1]).filter(Boolean)]);
  const want = new Set([...Object.keys(functions), "has"]);
  for (const name of want) if (!spoken.has(name)) fail(`SPEC.md's functions bullet omits ${name}`);
  for (const name of spoken) if (!want.has(name)) fail(`SPEC.md's functions bullet names ${name}, which the engine lacks`);
}

const OPERATOR_CANDIDATES = ["+", "-", "*", "/", "%", "==", "!=", "<", ">", "<=", ">=", "&&", "||", "&", "|", "??", "**", "^", "=", "<>"];
function testOperators() {
  const table = engine.match(/INFIX\[\] = \{([^}]*)\}/)[1];
  const rows = [...table.matchAll(/'(.)', (?:'(.)'|0), (OP_\w+)/g)].map((m) => [m[1] + (m[2] ?? ""), m[3]]);
  const ranks = engine.match(/PRECEDENCE\[\] = \{([^}]*)\}/)[1].split(",").map(Number);
  const opOrder = ["OP_OR", "OP_AND", "OP_EQUAL", "OP_UNEQUAL", "OP_LESS", "OP_GREATER", "OP_LESS_EQUAL", "OP_GREATER_EQUAL", "OP_ADD", "OP_SUBTRACT", "OP_MULTIPLY", "OP_DIVIDE", "OP_REMAINDER"];
  if (!engine.includes(`OP_OR, OP_AND, OP_EQUAL, OP_UNEQUAL,\n    OP_LESS, OP_GREATER, OP_LESS_EQUAL, OP_GREATER_EQUAL, OP_ADD, OP_SUBTRACT, OP_MULTIPLY, OP_DIVIDE, OP_REMAINDER,`)) {
    throw new Error("lumilang_value.inc's binary opcodes are no longer in PRECEDENCE's order: update this parse");
  }
  const rank = Object.fromEntries(rows.map(([token, op]) => [token, ranks[opOrder.indexOf(op)]]));
  const engineTakes = new Set(rows.map(([token]) => token));
  for (const operator of OPERATOR_CANDIDATES) {
    const checkerTakes = !refusals(`{a ${operator} b}`).length;
    if (checkerTakes !== engineTakes.has(operator)) fail(`${operator}: the engine ${engineTakes.has(operator) ? "takes" : "refuses"} it, the checker ${checkerTakes ? "takes" : "refuses"} it`);
  }
  for (const source of ["{!a}", "{-a}", "{a ? b : c}", "{!!a == 1}"]) if (refusals(source).length) fail(`${source} compiles on the panel and the checker refuses it`);
  /* SPEC.md §6's operators, loosest first: each group one rank in the C, each tighter than the one before. */
  const spec = read("lumilang/SPEC.md");
  const listed = spec.match(/^- the operators, loosest first: ([\s\S]*?)(?=\(a `%`)/m)?.[1] ?? "";
  const groups = [...listed.matchAll(/`([^`]+)`/g)].map((m) => m[1].split(" ")).filter((group) => !group.includes("?"));
  if (groups.flat().sort().join(" ") !== [...engineTakes].sort().join(" ")) fail(`SPEC.md's operator list ${groups.flat().join(" ")} is not the engine's ${[...engineTakes].join(" ")}`);
  groups.forEach((group, index) => {
    const own = new Set(group.map((operator) => rank[operator]));
    if (own.size !== 1) fail(`the engine ranks ${group.join(" ")} apart, SPEC.md groups them`);
    if (index && Math.min(...own) <= Math.max(...groups[index - 1].map((operator) => rank[operator]))) fail(`the engine binds ${group.join(" ")} no tighter than ${groups[index - 1].join(" ")}, SPEC.md says tighter`);
  });
}

/* The checker's copy of the corpus (lumilang-tools) is the engine's or a subset of it, case for case: the panel's host test
 * runs the engine's file, the checker's test its copy, and this holds the two to one verdict. */
function corpusDisagreements(engineCases, checkerCases) {
  const byKey = new Map(engineCases.map((entry) => [JSON.stringify([entry.src, entry.i ?? 0]), JSON.stringify(entry)]));
  return checkerCases.filter((entry) => byKey.get(JSON.stringify([entry.src, entry.i ?? 0])) !== JSON.stringify(entry)).map((entry) => entry.src);
}
function testCorpus() {
  const engineCases = JSON.parse(read("lumilang/value_corpus.json")).cases;
  const checkerCases = JSON.parse(read("lumilang-tools/packages/lumilangcheck/fixtures/value_corpus.json")).cases;
  const differ = corpusDisagreements(engineCases, checkerCases);
  if (differ.length) fail(`${differ.length} case(s) of the checker's corpus are not the engine's: ${differ.slice(0, 3).join(" | ")}`);
  if (checkerCases.length < 500) fail(`the checker's corpus holds ${checkerCases.length} cases: the file lost them`);
  const mutated = checkerCases.map((entry, index) => (index ? entry : { ...entry, want: `${entry.want}#` }));
  if (corpusDisagreements(engineCases, mutated).length !== 1) fail("a changed verdict in the checker's corpus is not seen");
}

for (const test of [testCaps, testFunctions, testOperators, testCorpus]) {
  try { test(); } catch (error) { fail(`${test.name} threw: ${error.stack || error.message}`); }
}
console.log(`value language: caps ${JSON.stringify(LIMIT)}`);
for (const message of bad) console.log(`\nFAIL ${message}`);
process.exitCode = bad.length ? 1 : 0;
