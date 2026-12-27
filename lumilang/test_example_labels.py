#!/usr/bin/env python3
"""Every example's labels are readable: 4.5:1 or more and uncovered, in every size, state and theme it is drawn in. @req DES-4

    python3 lumilang/test_example_labels.py            the check; needs `render_harness/build.py --label-check` first
    python3 lumilang/test_example_labels.py record     lower the baseline to the findings that are left

examples/label-baseline.json lists the documents that had findings when the check began: how many, and the document's
digest. Such a document may keep them while it is not edited; an edited one must have none, and no other document may
have any. `record` lowers a count and drops a clean document; it never adds one, raises a count or takes a new digest.
"""
import collections
import hashlib
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import labelcheck  # noqa: E402

EXAMPLES = HERE / "examples"
BASELINE = EXAMPLES / "label-baseline.json"
FLOOR = 450   # hundredths: WCAG's ratio for text of normal size


def digest(path):
    """The parsed document's digest: a reformat or a reordered key is no edit."""
    return hashlib.sha256(json.dumps(json.loads(path.read_text()), sort_keys=True, ensure_ascii=False).encode()).hexdigest()


def drawn(documents):
    """{document: [a line for each finding]}, in every variant of each."""
    found = collections.defaultdict(list)
    for (document, size, state, theme), findings in labelcheck.sweep(labelcheck.variant_jobs(documents), floor=FLOOR):
        found[document] += [f"{size} {Path(state).name if state else ''} {theme} {labelcheck.describe(finding)}" for finding in findings]
    return {document: found[document] for document in documents}


def problems(counts, digests, baseline):
    """[(document, what is wrong)] of {document: findings} and {document: digest} against {document: {findings, digest}}."""
    wrong = [(name, "is in the baseline and not in the examples: run `record`") for name in baseline if name not in counts]
    for name, count in counts.items():
        listed = baseline.get(name)
        if listed is None:
            if count:
                wrong.append((name, f"has {count} labels that are hard to read"))
        elif count > listed["findings"]:
            wrong.append((name, f"has {count} labels that are hard to read, {listed['findings']} before"))
        elif count and digests[name] != listed["digest"]:
            wrong.append((name, f"was edited and still has {count} labels that are hard to read"))
        elif count < listed["findings"]:
            wrong.append((name, f"has {count} labels that are hard to read, {listed['findings']} before: run `record` to keep the gain"))
    return wrong


def lowered(counts, baseline):
    """The baseline with each count lowered to what is left, clean and missing documents dropped."""
    return {name: {**listed, "findings": min(listed["findings"], counts[name])} for name, listed in baseline.items() if counts.get(name)}


def planted():
    """What the check says of each planted case, and of a needle drawn over a numeral; a wrong answer exits."""
    listed = {"a": {"findings": 2, "digest": "1"}}
    for case, counts, digests, red in (("a clean document", {"a": 2, "b": 0}, {"a": "1", "b": "9"}, False),
                                       ("a finding in an unlisted document", {"a": 2, "b": 1}, {"a": "1", "b": "9"}, True),
                                       ("a listed document gains a finding", {"a": 3}, {"a": "1"}, True),
                                       ("a listed document edited, its findings left", {"a": 2}, {"a": "2"}, True),
                                       ("a listed document mended, not recorded", {"a": 0}, {"a": "2"}, True),
                                       ("a listed document that is gone", {"b": 0}, {"b": "9"}, True)):
        if bool(problems(counts, digests, listed)) != red:
            sys.exit(f"FAIL: {case}: {'passed' if red else 'refused'}")
    if lowered({"a": 3, "b": 4}, listed) != listed or lowered({"a": 1}, listed)["a"]["findings"] != 1 or lowered({"a": 0}, listed):
        sys.exit("FAIL: record raised, added or kept what it must not")
    source = EXAMPLES / "std-instrument"
    with tempfile.TemporaryDirectory() as scratch:
        document = Path(scratch, "std-instrument.lumi.json")
        for name in ("renders.conf", "std-instrument.state.json"):
            Path(scratch, name).write_text((source / name).read_text())
        text = (source / document.name).read_text()
        long_needle = json.loads(text)
        needles = [node for node in long_needle["root"]["children"] if "needle" in node]
        needles[0]["needle"]["length"] = 43
        document.write_text(json.dumps(long_needle))
        if not any("'22'" in line for line in drawn([document])[document]):
            sys.exit("FAIL: a needle drawn over the numeral 22 is not found")


def main(argv):
    if argv not in ([], ["record"]):
        sys.exit(__doc__)
    planted()
    paths = {str(path.relative_to(EXAMPLES)): path for path in sorted(EXAMPLES.glob("*/*.lumi.json"))}
    if not paths:
        sys.exit(f"FAIL: no example under {EXAMPLES}")
    found = drawn(list(paths.values()))
    counts = {name: len(found[path]) for name, path in paths.items()}
    baseline = json.loads(BASELINE.read_text())
    if argv == ["record"]:
        baseline = lowered(counts, baseline)
        BASELINE.write_text(json.dumps(baseline, indent=1, sort_keys=True) + "\n")
    wrong = problems(counts, {name: digest(path) for name, path in paths.items()}, baseline)
    for name, what in wrong:
        print(f"FAIL: lumilang/examples/{name} {what}")
        print("".join(f"    {line}\n" for line in found.get(paths.get(name), [])), end="")
    print(f"{len(paths)} example documents, {len(baseline)} of them with {sum(listed['findings'] for listed in baseline.values())} labels known to be hard to read, {len(wrong)} wrong")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
