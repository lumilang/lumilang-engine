#!/usr/bin/env python3
# @req FMT-22
"""A closed vocabulary refuses a word the schema does not define, key by key.

    python3 lumilang/test_vocabulary_refusal.py [--selftest]

For every key whose slot holds a closed list of words, a document of lumilang/examples or a case of
lumilang/fixtures/keyword_words.json that uses it holds one of them; the same document with that word swapped
for one the schema does not define must be refused by lumilangcheck, and the document as written must not be.
A key neither uses is exempt only while tools/keyword-baseline.json lists `key:<key>:example`.
"""
import contextlib
import copy
import io
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / "tools"))
import keywordcheck  # noqa: E402

NOT_A_WORD = "zz_not_a_word"
DOCUMENTS_PER_KEY = 2
ASK = """
import * as fc from "@lumilang/check";
import fs from "node:fs";
const errors = (doc) => fc.check(doc, {}).filter((f) => f.severity === "error").map((f) => fc.line(f));
const asked = JSON.parse(fs.readFileSync(0, "utf8"));
console.log(JSON.stringify(asked.map(({ base, mutated }) => ({ base: errors(base), mutated: errors(mutated) }))));
"""


def occurrences(node, vocabulary, path=()):
    """Every (path, key) where a member of a closed-vocabulary key holds a word of its list."""
    if isinstance(node, dict):
        for name, value in node.items():
            if isinstance(value, str) and value in vocabulary.get(name, ()):
                yield path + (name,), name
            yield from occurrences(value, vocabulary, path + (name,))
    elif isinstance(node, list):
        for index, item in enumerate(node):
            yield from occurrences(item, vocabulary, path + (index,))


def swapped(document, path):
    mutated = copy.deepcopy(document)
    holder = mutated
    for step in path[:-1]:
        holder = holder[step]
    holder[path[-1]] = NOT_A_WORD
    return mutated


def documents():
    """(name, document) for each example document and each keyword_words.json case, smallest first (they check fast)."""
    found = []
    for path in keywordcheck.example_documents():
        if path.name.endswith(".lumi.json") and "lumilang/examples/" in path.as_posix():
            found.append((path.relative_to(ROOT).as_posix(), json.loads(path.read_text())))
    for case in json.loads((HERE / "fixtures" / "keyword_words.json").read_text())["cases"]:
        found.append(("keyword_words.json " + case["doc"]["id"], case["doc"]))
    return sorted(found, key=lambda entry: len(json.dumps(entry[1])))


def candidates(vocabulary, swap):
    """{key: [(name, base document, mutated document)]}, up to DOCUMENTS_PER_KEY documents a key."""
    found = {}
    for name, document in documents():
        if "use" in document:
            continue    # resolved against a library, which this test does not load
        for key in {word for _, word in occurrences(document, vocabulary)}:
            if len(found.setdefault(key, [])) < DOCUMENTS_PER_KEY:
                first = next(location for location, word in occurrences(document, vocabulary) if word == key)
                found[key].append((name, document, swap(document, first)))
    return found


def ask_lumilangcheck(probes):
    asked = [{"base": base, "mutated": mutated} for _, _, base, mutated in probes]
    run = subprocess.run(["node", "--no-warnings", "--input-type=module", "-e", ASK], cwd=HERE, text=True,
                         input=json.dumps(asked), capture_output=True)
    if run.returncode:
        sys.exit("test_vocabulary_refusal: lumilangcheck did not run: " + run.stderr[-400:])
    return json.loads(run.stdout)


def judge(key, found, exempt, usable):
    """None when the key's swapped word was refused (or its gap is baselined), else why not."""
    if key not in found:
        return None if key in exempt else "%s: no example uses it, and the baseline does not list that gap" % key
    if not usable:
        return "%s: every example that uses it is refused as written, so no swap can be judged" % key
    name, answer = usable[0]
    if all(line in answer["base"] for line in answer["mutated"]):
        return "%s: %s with its word swapped for %r is accepted" % (key, name, NOT_A_WORD)
    return None


def judge_all(vocabulary, found, exempt, probes, answers):
    """The failure of every closed-vocabulary key, in order."""
    failures = []
    for key in sorted(vocabulary):
        usable = [(name, answer) for (probe_key, name, _, _), answer in zip(probes, answers)
                  if probe_key == key and not answer["base"]]
        failure = judge(key, found, exempt, usable)
        if failure:
            failures.append(failure)
    return failures


def main(swap=swapped):
    vocabulary = keywordcheck.closed_vocabularies()
    exempt = {gap.split(":")[1] for gap in keywordcheck.load_baseline() or ()
              if gap.startswith("key:") and gap.endswith(":example")}
    found = candidates(vocabulary, swap)
    probes = [(key, name, base, mutated) for key, listed in sorted(found.items()) for name, base, mutated in listed]
    failures = judge_all(vocabulary, found, exempt, probes, ask_lumilangcheck(probes))
    for failure in failures:
        print("test_vocabulary_refusal: FAIL " + failure)
    skipped = [key for key in sorted(vocabulary) if key not in found and key in exempt]
    print("test_vocabulary_refusal: %s (%d closed-vocabulary keys, %d skipped as baselined with no document, %d failure(s))"
          % ("FAIL" if failures else "ok", len(vocabulary), len(skipped), len(failures)))
    return 1 if failures else 0


def selftest():
    """A swap that changes nothing must make the sweep fail, saying the document is accepted."""
    printed = io.StringIO()
    with contextlib.redirect_stdout(printed):
        failed = main(swap=lambda document, path: copy.deepcopy(document))
    ok = failed and "is accepted" in printed.getvalue()
    print("test_vocabulary_refusal: selftest %s" % ("ok" if ok else "FAIL: an unchanged document was not reported as accepted"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(selftest() if "--selftest" in sys.argv else main())
