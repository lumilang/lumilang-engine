"""A document's `use` inlined by lumilanglib against lumilang/lib/ (FMT-5), laid out as lumilang-format lays it.

Every Python tool that hands a document to a renderer or a check reads it
through `resolved_text()` or `resolved_path()` (`resolved_paths()` for many in
one node start): a document with no `use` comes back as written, and one naming
a library lumilang/lib/ lacks stops the caller with lumilanglib's refusal, as does a
document that is no JSON object (a `null` or an array has no `use` to read).
A `lib/` folder beside the document is read too: a fixture's own library, as
tools/lumilang-lsp's test reads lib_use's. A resolved document holding a std scale
definition then has those instances written for the template path by
tools/std_specialise.mjs (their literal params folded, a dial's `majors` and
`steps` counts written), as the sender writes them.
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


_LOWERED = ('"scale"', '"ticks"', '"needle"')   # kinds lumilanglib lowers to std instances (lower.js): resolved like a `use`


def _names_library(doc, text):
    """Whether the document `text` of `doc` has a `use`, or writes a kind lumilanglib lowers to a library instance; a JSON
    value that is no object stops the caller."""
    root = json.loads(text)
    if not isinstance(root, dict):
        raise SystemExit(f"{doc}: a document is a JSON object, not {json.dumps(root)[:40]}")
    return "use" in root or any(kind in text for kind in _LOWERED)


STD = {"scale_dial", "scale_horizontal", "scale_vertical", "ticks", "hand", "shadowed_ticks", "shadowed_needle", "bezel",
       "dome", "soft_shadow"}   # the std definitions tools/std_specialise.mjs writes out
SPECIALISE = ROOT / "tools" / "std_specialise.mjs"


def _holds_std(text):
    """Whether the resolved document `text` holds a std scale definition."""
    return not STD.isdisjoint(json.loads(text).get("components") or {})


def _specialise(args, feed=None):
    """tools/std_specialise.mjs over `args` (files rewritten in place) or `feed` (the text it prints); a refusal stops."""
    done = run(["node", str(SPECIALISE), *map(str, args)], input=feed, cwd=ROOT, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f"std_specialise refused:\n{done.stderr}")
    return done.stdout


def _own_lib(doc):
    """The `lib/` folder beside `doc` when it has one other than lumilang/lib/; else None."""
    own = Path(doc).resolve().parent / "lib"
    return own if own.is_dir() and own != LIB else None


def resolved_text(doc):
    """The document at `doc` with its `use` inlined; its own text when it has none."""
    own = Path(doc).read_text()
    if not _names_library(doc, own):
        return own
    lib = [arg for folder in (LIB if LIB.is_dir() else None, _own_lib(doc)) if folder for arg in ("--lib", str(folder))]
    text = _node("lumilang-format", ["--stdin", "json"], _node("lumilanglib", ["resolve", str(doc), *lib]))
    return _specialise([], text) if _holds_std(text) else text


def resolved_path(doc, into):
    """`doc` itself when it has no `use`, else its inlined text written into `into`, an existing directory."""
    if not _names_library(doc, Path(doc).read_text()):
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
    docs = [Path(doc) for doc in docs]
    uses = [doc for doc in docs if _names_library(doc, doc.read_text())]
    batch = [doc for doc in uses if not _own_lib(doc)]
    for doc in set(uses) - set(batch):   # one with its own library, alone
        resolved_path(doc, into)
    if batch:
        done = run(["node", "--input-type=module", "-e", _MANY, str(LIB), str(into), *map(str, batch)],
                   cwd=ROOT, capture_output=True, text=True)
        if done.returncode:
            raise SystemExit(f"lumilanglib resolve refused:\n{done.stderr}")
        held = [Path(into) / doc.name for doc in batch if _holds_std((Path(into) / doc.name).read_text())]
        if held:
            _specialise(held)
    return [Path(into) / doc.name if doc in uses else doc for doc in docs]


if __name__ == "__main__":   # libdoc.py DOC: the text a renderer is handed for DOC (lumilang/examples/render.sh)
    import sys
    sys.stdout.write(resolved_text(sys.argv[1]))
