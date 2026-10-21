#!/usr/bin/env node
/* practicecheck.py's lumilangcheck half: one line of JSON per warning or error lumilangcheck finds in each document named.
 *
 *     node lumilang/examples/practice_findings.mjs DOC...
 *
 * The options are CI's "Every document must pass" (`--lib lumilang/lib`, no manifest); info findings are not printed.
 * A document lumilangcheck cannot read is a finding with rule `unreadable`, never a skip. @req FMT-20
 */
import { readFileSync } from "node:fs";
import { checkText } from "@lumilang/check";
import { loadLibs } from "@lumilang/check/libload";

const documents = process.argv.slice(2);
if (!documents.length || documents[0] === "-h" || documents[0] === "--help") {
  console.log("usage: practice_findings.mjs DOC...   (practicecheck.py runs it; see the header)");
  process.exit(documents.length ? 0 : 2);
}
const libraries = loadLibs([new URL("../lib", import.meta.url).pathname]);
for (const document of documents) {
  let findings;
  try {
    findings = checkText(readFileSync(document, "utf8"), { libs: libraries });
  } catch (error) {
    findings = [{ severity: "error", rule: "unreadable", where: null, message: error.message }];
  }
  for (const finding of findings) {
    if (finding.severity === "info") continue;
    const { severity, rule, where, message } = finding;
    console.log(JSON.stringify({ document, severity, rule, where, message }));
  }
}
