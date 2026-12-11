#!/usr/bin/env python3
"""The documents an AI learns LumiLang from follow LumiLang's best practice, held by a ratchet. @req FMT-20

    python3 lumilang/examples/practicecheck.py check [--all | --changed REF]   the gate (CI: validate)
    python3 lumilang/examples/practicecheck.py shrink                          lower the baseline to what is left
    python3 lumilang/examples/practicecheck.py files DOC...                    any documents, no baseline (other repos)
    python3 lumilang/examples/practicecheck.py selftest                        plant each defect, see it caught

The corpus: every document under lumilang/examples/ and the store's plugin documents (plugin/plugins/).
`check` takes the examples check_examples.py would (CI-12) and the plugin documents when one changed.
Two rules, each a finding per document:
  lumilangcheck:<rule>  any lumilangcheck warning or error (CI's options); warnings are errors here
  copied-subtree     3 or more structurally equal widget subtrees of 6 or more nodes: a component's work
A count above practice-baseline.json fails; so does one below it (lower it with `shrink`) and an entry
whose document is gone. Raising an entry is a hand edit in a PR that names its issue (requirements/FMT-20.md).
"""
import argparse
import collections
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
from check_examples import PRACTICE_FILES, ROOT, chosen, everything_moved, example_dirs, moved  # noqa: E402

HERE = Path(__file__).absolute().parent
BASELINE = HERE / "practice-baseline.json"
FINDINGS = HERE / "practice_findings.mjs"
PLUGINS = ROOT / "plugin" / "plugins"
COPY_NODES = 6    # a subtree this size, written out three times, costs more than one component definition
COPY_TIMES = 3


def corpus(args):
    """The documents a `check` run covers, as paths relative to the repository."""
    paths = moved(args.changed) if args.changed is not None and not args.all else []
    if paths is None or any(path in PRACTICE_FILES for path in paths):
        args.all = True
    documents = [path for example in chosen(args, example_dirs()) for path in sorted(example.rglob("*.lumi.json"))]
    plugins = sorted(PLUGINS.glob("*/*.lumi.json"))
    if args.all or everything_moved(paths):
        documents += plugins
    else:
        documents += [plugin for plugin in plugins if str(plugin.relative_to(ROOT)) in paths]
    return [str(path.relative_to(ROOT)) for path in documents]


def lumilangcheck_findings(documents):
    """{document: [finding]} from one node process; a failed run is an exit, never an empty answer (CI-14)."""
    result = subprocess.run(["node", "--no-warnings", str(FINDINGS), *documents],
                            capture_output=True, text=True, cwd=ROOT)
    if result.returncode != 0:
        sys.exit(f"practicecheck: practice_findings.mjs failed:\n{result.stderr}")
    found = collections.defaultdict(list)
    for line in result.stdout.splitlines():
        finding = json.loads(line)
        found[finding["document"]].append((f"lumilangcheck:{finding['rule']}", f"{finding['where'] or 'document'}: {finding['message']}"))
    return found


def shape(node):
    """A widget subtree's structure: types and property names, not values. A shapes group is one widget."""
    children = [] if node.get("type") == "shapes" else node.get("children") or []
    own = tuple(sorted(key for key in node if key not in ("children", "id")))
    return node.get("type"), own, tuple(shape(child) for child in children if isinstance(child, dict))


def size(node):
    if node.get("type") == "shapes":
        return 1
    return 1 + sum(size(child) for child in node.get("children") or [] if isinstance(child, dict))


def subtrees(value, pointer, out):
    """(shape, pointer, nodes) of every widget subtree big enough to count, outside `when`, `style` and `class`."""
    if isinstance(value, dict):
        nodes = size(value) if "type" in value else 0
        if nodes >= COPY_NODES:
            out.append((shape(value), pointer, nodes))
        if value.get("type") == "shapes":
            return
        for key, child in value.items():
            if key not in ("when", "style", "class"):
                subtrees(child, f"{pointer}/{key}", out)
    elif isinstance(value, list):
        for index, child in enumerate(value):
            subtrees(child, f"{pointer}/{index}", out)


def copied_subtrees(document):
    """One finding per largest group of copies: a group whose every member sits inside another group's is dropped."""
    out = []
    for key in ("root", "layers", "components"):
        subtrees(document.get(key), f"/{key}", out)
    groups = collections.defaultdict(list)
    for structure, pointer, nodes in out:
        groups[structure, nodes].append(pointer)
    copies = [pointers for pointers in groups.values() if len(pointers) >= COPY_TIMES]
    findings = []
    for (_, nodes), pointers in groups.items():
        if len(pointers) < COPY_TIMES:
            continue
        inside = any(other is not pointers and all(any(pointer.startswith(outer + "/") for outer in other) for pointer in pointers)
                     for other in copies)
        if not inside:
            findings.append(("copied-subtree", f"{pointers[0]}: {len(pointers)} copies of a {nodes}-node subtree; "
                             "write it once, as one component with params (guide topic ex-component) or a repeat"))
    return findings


def findings(documents):
    """{document: [(rule, text)]} for both rules; a document is relative to the repository, or absolute."""
    found = lumilangcheck_findings(documents)
    for document in documents:
        found[document] += copied_subtrees(json.loads((ROOT / document).read_text()))
    return found


def counts(found):
    return {document: dict(collections.Counter(rule for rule, _ in items)) for document, items in found.items() if items}


def compare(found, documents, baseline):
    """Lines that fail the ratchet: above the baseline, below it, or a baselined document gone."""
    now, held = counts(found), baseline["documents"]
    failures = []
    for document in documents:
        for rule in sorted(set(now.get(document, {})) | set(held.get(document, {}))):
            count = now.get(document, {}).get(rule, 0)
            entry = held.get(document, {}).get(rule)
            allowed = entry["count"] if entry else 0
            if count > allowed:
                texts = [text for found_rule, text in found[document] if found_rule == rule]
                failures.append(f"NEW  {document}: {rule} {count} > {allowed} baselined\n      " + "\n      ".join(texts))
            elif count < allowed:
                failures.append(f"FIXED {document}: {rule} {count} < {allowed} baselined - lower it: practicecheck.py shrink")
    for document in held:   # a plugin document is judged only where plugin/ sits beside the engine (display-fleet)
        if not (ROOT / document).exists() and (ROOT / Path(document).parts[0]).is_dir():
            failures.append(f"GONE {document}: baselined, not on disk - drop its entry: practicecheck.py shrink")
    return failures


def load_baseline(path):
    return json.loads(Path(path).read_text())


def command_check(args):
    documents = corpus(args)
    if not documents:
        print("practicecheck: no document chosen")
        return 1
    failures = compare(findings(documents), documents, load_baseline(args.baseline))
    print("\n".join(failures))
    held = sum(entry["count"] for rules in load_baseline(args.baseline)["documents"].values() for entry in rules.values())
    print(f"practicecheck: {len(documents)} documents, {len(failures)} failure(s), {held} baselined finding(s)")
    return 1 if failures else 0


def command_shrink(args):
    """Lower each entry to today's count and drop what is gone; never raise one."""
    args.all, args.changed = True, None
    baseline = load_baseline(args.baseline)
    now = counts(findings(corpus(args)))
    raised = [f"{document}: {rule} {count}" for document, rules in now.items() for rule, count in rules.items()
              if count > baseline["documents"].get(document, {}).get(rule, {}).get("count", 0)]
    if raised:
        sys.exit("practicecheck: shrink never raises an entry; fix these, or raise one by hand with its issue:\n"
                 + "\n".join(raised))
    kept = {}
    for document, rules in baseline["documents"].items():
        lowered = {rule: {**entry, "count": now.get(document, {}).get(rule, 0)} for rule, entry in rules.items()}
        lowered = {rule: entry for rule, entry in lowered.items() if entry["count"]}
        if lowered:
            kept[document] = lowered
    baseline["documents"] = kept
    Path(args.baseline).write_text(json.dumps(baseline, indent=1, sort_keys=True) + "\n")
    print(f"practicecheck: baseline lowered, {sum(len(rules) for rules in kept.values())} entries left")
    return 0


def command_files(args):
    found = findings([str(Path(document).absolute()) for document in args.documents])
    total = sum(len(items) for items in found.values())
    for document, items in found.items():
        for rule, text in items:
            print(f"{document}: {rule}: {text}")
    print(f"practicecheck: {len(found)} documents, {total} finding(s)")
    return 1 if total else 0


def command_selftest(_args):
    """A planted copy and a planted lumilangcheck warning are both found; a clean document is not; FIXED and GONE fire."""
    card = {"type": "col", "children": [{"type": "row", "children": [
        {"type": "label", "text": "{v}"}, {"type": "label", "text": "kW"}]},
        {"type": "label", "text": "Solar"}, {"type": "label", "text": "now"}]}
    planted = {"lumilang": 1, "id": "planted", "root": {"type": "row", "children": [card, card, card,
               {"type": "col", "scroll": "y", "children": [{"type": "label", "text": "x"}]}]}}
    clean = {"lumilang": 1, "id": "clean", "root": {"type": "col", "children": [{"type": "label", "text": "ok"}]}}
    with tempfile.TemporaryDirectory() as scratch:
        paths = []
        for name, document in (("planted", planted), ("clean", clean)):
            path = Path(scratch) / f"{name}.lumi.json"
            path.write_text(json.dumps(document))
            paths.append(str(path))
        found = findings(paths)
    rules = {rule for rule, _ in found[paths[0]]}
    errors = []
    if "copied-subtree" not in rules:
        errors.append("a planted copy of a 6-node card three times was not found")
    if not any(rule.startswith("lumilangcheck:") for rule in rules):
        errors.append(f"a planted scroll without an id gave no lumilangcheck warning: {sorted(rules)}")
    if found[paths[1]]:
        errors.append(f"a clean document has findings: {found[paths[1]]}")
    held = {"documents": {"lumilang/examples/x/x.lumi.json": {"copied-subtree": {"count": 2, "issue": 1}},
                          "lumilang/examples/gone/gone.lumi.json": {"copied-subtree": {"count": 1, "issue": 1}}}}
    lines = compare({"lumilang/examples/x/x.lumi.json": [("copied-subtree", "")]}, ["lumilang/examples/x/x.lumi.json"], held)
    if not any(line.startswith("FIXED") for line in lines) or not any(line.startswith("GONE") for line in lines):
        errors.append(f"a lowered count or a gone document did not fail: {lines}")
    print("\n".join(errors) or "practicecheck selftest: every planted defect caught")
    return 1 if errors else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0], epilog=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    check = commands.add_parser("check", help="the ratchet over the corpus")
    check.add_argument("--all", action="store_true", help="every example, not the representative ones")
    check.add_argument("--changed", metavar="REF", help="the representative ones plus those changed since REF")
    shrink = commands.add_parser("shrink", help="lower the baseline to today's counts; never raises")
    for command in (check, shrink):
        command.add_argument("--baseline", default=str(BASELINE))
    files = commands.add_parser("files", help="both rules over any documents, no baseline")
    files.add_argument("documents", nargs="+")
    commands.add_parser("selftest", help="plant each defect and see it caught")
    args = parser.parse_args()
    return {"check": command_check, "shrink": command_shrink, "files": command_files,
            "selftest": command_selftest}[args.command](args)


if __name__ == "__main__":
    sys.exit(main())
