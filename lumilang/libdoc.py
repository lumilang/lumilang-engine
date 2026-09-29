"""A document's `use` inlined by lumilanglib against lumilang/lib/ (FMT-5), laid out as lumilang-format lays it.

Every Python tool that hands a document to a renderer or a check reads it
through `resolved_text()` or `resolved_path()` (`resolved_paths()` for many in
one node start): a document with no `use` comes back as written, and one naming
a library lumilang/lib/ lacks stops the caller with lumilanglib's refusal.
"""
import json
from pathlib import Path
from subprocess import run

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "lumilang" / "lib"


def _node(tool, args, feed=None):
    """What node_modules/.bin/<tool> prints for `args`; a refusal stops the caller."""
    done = run(["node", str(ROOT / "node_modules" / ".bin" / tool), *args], input=feed, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f"{tool} {' '.join(args)} refused:\n{done.stderr}")
    return done.stdout


def resolved_text(doc):
    """The document at `doc` with its `use` inlined; its own text when it has none."""
    own = Path(doc).read_text()
    if "use" not in json.loads(own):
        return own
    lib = ["--lib", str(LIB)] if LIB.is_dir() else []
    return _node("lumilang-format", ["--stdin", "json"], _node("lumilanglib", ["resolve", str(doc), *lib]))


def resolved_path(doc, into):
    """`doc` itself when it has no `use`, else its inlined text written into `into`, an existing directory."""
    if "use" not in json.loads(Path(doc).read_text()):
        return Path(doc)
    out = Path(into) / Path(doc).name
    out.write_text(resolved_text(doc))
    return out


_MANY = """import fs from "node:fs";
import { label, line } from "@lumilang/check";
import { resolve } from "@lumilang/check/lumilanglib";
import { loadLibs } from "@lumilang/check/libload";
import { formatJson } from "@lumilang/format";
const [lib, into, ...docs] = process.argv.slice(1);
const libs = loadLibs(fs.existsSync(lib) ? [lib] : []);
let bad = 0;
for (const f of docs) {
  const r = resolve(JSON.parse(fs.readFileSync(f, "utf8")), libs);
  for (const p of r.problems) console.error(`[ FAIL ] ${label(p).padEnd(11)} ${line(p)}`);
  if (r.problems.some((p) => p.severity === "error")) bad = 1;
  else fs.writeFileSync(`${into}/${f.split("/").pop()}`, formatJson(`${JSON.stringify(r.doc, null, 2)}\\n`));
}
process.exitCode = bad;
"""


def resolved_paths(docs, into):
    """`resolved_path()` of each of `docs`, the ones with a `use` resolved by one node start instead of two each."""
    docs = [Path(d) for d in docs]
    uses = [d for d in docs if "use" in json.loads(d.read_text())]
    if uses:
        done = run(["node", "--input-type=module", "-e", _MANY, str(LIB), str(into), *map(str, uses)],
                   cwd=ROOT, capture_output=True, text=True)
        if done.returncode:
            raise SystemExit(f"lumilanglib resolve refused:\n{done.stderr}")
    return [Path(into) / d.name if d in uses else d for d in docs]
