/* lumiexpr.js and lumilangcheck.js count an expression the way lumilang_expr.inc
 * compiles it. `node lumilang/test_lumiexpr.mjs`; test_lumilangcheck_expr.py runs it
 * in CI. */
import fs from "node:fs";
import path from "node:path";
import * as fc from "@lumilang/check";
import {
  EXPR_CONTEXTS, EXPR_FUNC_DOCS, EXPR_FUNCS, EXPR_MAX_DEPTH, EXPR_MAX_NAMES, EXPR_MAX_NODES, EXPR_RULE_NAMES, ExprError, exprNodeCount, pointsExprDesugar, pointsExprNodeCount, scanExpr,
} from "@lumilang/check/lumiexpr";

const ROOT = path.dirname(path.dirname(new URL(import.meta.url).pathname));
const bad = [];
const fail = (msg) => bad.push(msg);
const problems = (fn, ...args) => { const out = []; fn(...args, out); return out; };
const kinds = (p) => new Set(p.map(fc.label));

/* The strings panel/test/test_lumilang_expr.c's fixture_parity() compiles. @req UI-42 */
const PARITY = [["1", 1], ["1+2", 3], ["1+2*3", 5], ["i % 5 == 0 ? 100 : 1", 8],
  ["clamp(cos(i*360/total)*0.5+0.5,0,1)", 13], ["rand(i)", 2], ["-5mm", 2], ["a+b+c+d", 7],
  ["i % 5 == 0 ? clamp(cos(i * 360 / total) * 0.5 + 0.5, 0, 1) : 0", 20],
  ["clamp(map(level, 0, 100, 0, 1), 0, 1)", 9], ["wrap(atan2(ty, tx) - beam, 360)", 7],
  ["level || 50", 3], ["a || b && c == d", 7], ["a ? b || c : d && e", 8]];
/* points_expr_desugar()'s (lumilang_line_expr.inc) text and count. @req UI-43 */
const POINTS_PARITY = [["8vw", "(8*vw)", 3], ["20vh", "(20*vh)", 3], ["10mm", "(10*mm)", 3],
  ["30%", "(30*pct)", 3], ["level + vw", "level + vw", 3], ["vh*(100 - level)", "vh*(100 - level)", 5],
  ["1.5vw", "(1.5*vw)", 3], ["clamp(cos(i*360/total)*0.5+0.5,0,1)", "clamp(cos(i*360/total)*0.5+0.5,0,1)", 13],
  ["-5mm", "-(5*mm)", 4], ["50 % 3", "50 % 3", 3]];

function testExpr() {
  const h = fs.readFileSync(`${ROOT}/lumilang/engine/lumilang_expr.h`, "utf8");
  for (const [c, js] of [["LUMIEXPR_MAX_INSTR", EXPR_MAX_NODES], ["LUMIEXPR_MAX_NAMES", EXPR_MAX_NAMES], ["LUMIEXPR_MAX_DEPTH", EXPR_MAX_DEPTH]]) {
    const v = Number(h.match(new RegExp(`#define ${c}\\s+(\\d+)`))[1]);
    if (v !== js) fail(`${c}=${v} (lumilang_expr.h) and lumiexpr.js says ${js}`);
  }
  for (const [src, want] of PARITY) if (exprNodeCount(src) !== want) fail(`exprNodeCount(${src}) = ${exprNodeCount(src)}, want ${want}`);
  for (const [src, text, n] of POINTS_PARITY) {
    if (pointsExprDesugar(src) !== text) fail(`pointsExprDesugar(${src}) = ${pointsExprDesugar(src)}, want ${text}`);
    if (pointsExprNodeCount(src) !== n) fail(`pointsExprNodeCount(${src}) = ${pointsExprNodeCount(src)}, want ${n}`);
  }
  if (exprNodeCount("50%") !== 1 || exprNodeCount("50 % 3") !== 3) fail("'50%' is one literal and '50 % 3' three nodes");
  const atCap = Array((EXPR_MAX_NODES + 1) >> 1).fill("1").join("+");
  if (problems(fc.checkExpr, atCap, "t").length) fail("an expression at exactly the cap must not be refused");
  const overCap = Array(EXPR_MAX_NODES + 4).fill("1").join("+");
  if (!kinds(problems(fc.checkExpr, overCap, "t")).has("budget")) fail("an expression over the cap must be a 'budget' problem");
  for (const src of ["", "1 +", "(1 + 2", "1 + 2)", "1 ? 2", "min(1)", "min(1,2,3)", "nope(1)", "5cm", "5px", "@"]) {
    let threw = false;
    try { exprNodeCount(src); } catch (e) { threw = e instanceof ExprError; }
    if (!threw) fail(`${JSON.stringify(src)} should throw ExprError`);
    if (!kinds(problems(fc.checkExpr, src, "t")).has("schema")) fail(`checkExpr(${JSON.stringify(src)}) should be refused`);
  }
  // DEV-21: test_lumilang_expr.c's depth_cap() strings, refused and accepted alike.
  const nest = (n, open, mid, close) => open.repeat(n) + mid + close.repeat(n);
  for (const [open, mid, close] of [["(", "1", ")"], ["abs(", "1", ")"], ["1?", "1", ":1"], ["(1+", "1", ")"]]) {
    const most = Math.floor((200 - mid.length) / (open.length + close.length));
    for (const n of [most, EXPR_MAX_DEPTH]) {
      if (!kinds(problems(fc.checkExpr, nest(n, open, mid, close), "t")).has("budget")) fail(`${n} levels of ${open}..${close} must be a 'budget' problem`);
    }
    if (problems(fc.checkExpr, nest(EXPR_MAX_DEPTH - 1, open, mid, close), "t").length) fail(`${EXPR_MAX_DEPTH - 1} levels of ${open}..${close} must compile`);
  }
  if (exprNodeCount(`${"0?1:".repeat(20)}7`) !== 61) fail("a ternary's last branch is a loop, not a nesting level");
  if (!kinds(problems(fc.checkExpr, `${"-".repeat(199)}x`, "t")).has("budget")) fail("199 signs must be over the node budget");
  const hKinds = (expr, inRepeat = false) => kinds(problems((out) => fc.checkHExprOne("root/box.h", { expr }, out, inRepeat)));
  if (!hKinds("1 +").has("schema")) fail("a malformed h-expr must be refused");
  if (!hKinds(overCap).has("budget")) fail("an h-expr over the node cap must be a 'budget' problem");
  if (!hKinds([...Array(EXPR_MAX_NAMES + 2).keys()].map((i) => `n${i}`).join("+")).has("schema")) fail("an h-expr over the name budget must be refused");
  for (const name of Object.keys(EXPR_RULE_NAMES)) if (!hKinds(name).has("schema")) fail(`an h-expr reading '${name}' must be refused by name`);
  if (hKinds("rail - tilt").size) fail("an h-expr over ordinary state keys must not be refused");
  for (const name of ["i", "total"]) if (hKinds(name, true).size) fail(`'${name}' inside a repeat template must not be refused`);
  for (const name of Object.keys(EXPR_RULE_NAMES).filter((n) => !EXPR_CONTEXTS.bound.repeat.includes(n))) {
    if (!hKinds(name, true).has("schema")) fail(`'${name}' stays refused inside a repeat`);
  }
  // lumilang_expr.inc's LUMIEXPR_FUNCS rows, name and arity, are this table. @req UI-42
  const inc = fs.readFileSync(`${ROOT}/lumilang/engine/lumilang_expr.inc`, "utf8");
  const cFuncs = Object.fromEntries([...inc.matchAll(/\{\s*"(\w+)",\s*LUMIEXPR_OP_\w+,\s*(\d+)\s*\}/g)].map((m) => [m[1], Number(m[2])]));
  if (JSON.stringify(cFuncs) !== JSON.stringify(EXPR_FUNCS)) fail(`LUMIEXPR_FUNCS ${JSON.stringify(cFuncs)} (lumilang_expr.inc) and EXPR_FUNCS ${JSON.stringify(EXPR_FUNCS)} differ`);
  for (const [name, arity] of Object.entries(EXPR_FUNCS)) {
    if (EXPR_FUNC_DOCS[name]?.params.length !== arity) fail(`EXPR_FUNC_DOCS.${name} names ${EXPR_FUNC_DOCS[name]?.params.length} parameter(s), the function takes ${arity}`);
  }
  const mapped = scanExpr("8vw + }", true).error;
  if (mapped?.at !== 6 || mapped.end !== 7 || mapped.code !== "char") fail(`a points error is at the typed offset: ${JSON.stringify(mapped)}`);
}

/* @req UI-42: the checker's operators equal LUMIEXPR_INFIX, and SPEC.md and the register state them, order included. */
const OPERATOR_CANDIDATES = ["+", "-", "*", "/", "%", "==", "!=", "<", ">", "<=", ">=", "&&", "||", "&", "|", "??", "**", "^"];
const PRECEDENCE_GROUPS = [["||"], ["&&"], ["==", "!="], ["<", ">", "<=", ">="], ["+", "-"], ["*", "/", "%"]];
const joined = (items) => [...items].sort().join(" ");
/* `%` is also the percent unit, which `lumiexpr_is_const()` rightly lacks, so a denial of it is not read as one of the operator. */
const DENIAL = /\b(?:no|never|lacks?|cannot|can't|does not|doesn't|omits?)\b([^.:;]*)/gi;
function testOperators() {
  const takes = (source) => !scanExpr(source).error;
  const accepted = new Set(OPERATOR_CANDIDATES.filter((operator) => takes(`a ${operator} b`)));
  const refused = new Set([...OPERATOR_CANDIDATES.filter((operator) => !accepted.has(operator)), ...(takes("!a") ? [] : ["!"])]);
  const source = fs.readFileSync(`${ROOT}/lumilang/engine/lumilang_expr.inc`, "utf8");
  const rows = [...source.matchAll(/\{\s*"([^"\w]+)",\s*\d+,\s*LUMIEXPR_OP_\w+,\s*(\d+)\s*\}/g)].map((m) => [m[1], Number(m[2])]);
  if (!takes("a ? b : c")) fail("the checker refuses a ternary");
  if (joined(accepted) !== joined(rows.map(([operator]) => operator))) fail(`the checker takes ${joined(accepted)} but lumilang_expr.inc's LUMIEXPR_INFIX has ${joined(rows.map(([operator]) => operator))}`);
  const rank = (group) => new Set(group.map((operator) => rows.find(([tok]) => tok === operator)?.[1]));
  PRECEDENCE_GROUPS.forEach((group, index) => {
    if (rank(group).size !== 1) fail(`LUMIEXPR_INFIX gives ${group.join(" ")} different precedences, SPEC.md says one`);
    if (index && Math.min(...rank(group)) <= Math.max(...rank(PRECEDENCE_GROUPS[index - 1]))) fail(`LUMIEXPR_INFIX binds ${group.join(" ")} no tighter than ${PRECEDENCE_GROUPS[index - 1].join(" ")}, SPEC.md says tighter`);
  });
  const named = (text) => [...text.matchAll(/`([^`\s]+(?: [^`\s]+)*)`/g)].flatMap((m) => m[1].split(" ")).filter((t) => accepted.has(t) || refused.has(t));
  const prose = Object.fromEntries(["lumilang/SPEC.md", "requirements/UI-42.md", "lumilang/GAPS.md", "lumilang/THEME.md"].map((file) => [file, fs.readFileSync(`${ROOT}/${file}`, "utf8")]));
  const specification = prose["lumilang/SPEC.md"];
  const grammar = specification.match(/A small arithmetic grammar \(([^)]*)\)/)?.[1] ?? "";
  for (const operator of accepted) if (!named(grammar).includes(operator) && !(/^[=!<>]=?$/.test(operator) && /comparisons/.test(grammar))) fail(`SPEC.md's grammar sentence omits ${operator}, which the checker takes`);
  for (const operator of named(grammar)) if (!accepted.has(operator)) fail(`SPEC.md's grammar sentence lists ${operator}, which the checker refuses`);
  const lacking = specification.match(/There is no (`!`[^:]*):/)?.[1] ?? "";
  if (joined(named(lacking)) !== joined(["!", "&", "|"])) fail(`SPEC.md's "There is no ..." sentence names ${named(lacking)}, want ! & |`);
  for (const [file, text] of Object.entries(prose)) {
    for (const paragraph of text.split(/\n\s*\n|\n(?=\s*- )/).map((block) => block.replace(/\s*\n\s*/g, " ")).filter((block) => /`expr`|expression/i.test(block))) {
      for (const claim of paragraph.matchAll(DENIAL)) for (const operator of named(claim[1])) if (accepted.has(operator) && operator !== "%") fail(`${file} says ${operator} is missing, the checker takes it: ${paragraph.slice(0, 100)}`);
    }
  }
  const bullet = prose["requirements/UI-42.md"].match(/^- Grammar:[\s\S]*?(?=\n- |\n\n)/m)?.[0].replace(/\s*\n\s*/g, " ") ?? "";
  for (const operator of accepted) if (!named(bullet).includes(operator) && !(/^[=!<>]=?$/.test(operator) && named(bullet).includes("==") && named(bullet).includes("<"))) fail(`requirements/UI-42.md's Grammar bullet omits ${operator}`);
}

try { testExpr(); } catch (error) { fail(`testExpr threw: ${error.stack || error.message}`); }
try { testOperators(); } catch (error) { fail(`testOperators threw: ${error.stack || error.message}`); }
console.log(`lumiexpr: ${PARITY.length} parity and ${POINTS_PARITY.length} points-expr fixture(s), EXPR_MAX_NODES=${EXPR_MAX_NODES}`);
for (const m of bad) console.log(`\nFAIL ${m}`);
process.exitCode = bad.length ? 1 : 0;
