#!/usr/bin/env python3
# @req UI-11
"""
The two derivations have to agree, so this compiles one and runs the other.

`lumilang/theme.py` derives the token model on a host; `panel/main/theme/
lumilang_theme.c` derives it on the panel. They share numbers (lumilang/theme.json,
through the generated lumilang_theme_data.h) and share no code, because the bug
worth catching is a panel that quietly themes itself differently from the
server that told it what to look like - and one implementation cannot catch it.

So: compile the C, run it for every direction x mode x display class over a
spread of awkward seeds, and compare hex strings. A mismatch of one in the last
place is a failure here, not a rounding note, because the tokens are what
uicheck grades and a contrast figure computed on a colour the panel does not
actually show is a figure about nothing.

    python3 lumilang/test_theme.py
"""

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import theme as T                                          # noqa: E402

PANEL = ROOT / "panel" / "main"
SEEDS = ["-", "#c9743a", "#e8632b", "#5b8def", "#808080", "#ffff00", "#00ffff",
         "#3cb371", "#ff0000", "#000000", "#ffffff", "#101010", "#7f7f80"]


def build(tmp):
    exe = Path(tmp) / "theme_probe"
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror",
           "-I", str(PANEL),
           str(PANEL / "theme" / "lumilang_theme.c"),
           str(PANEL / "theme" / "lumilang_theme_probe.c"),
           "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("the panel's deriver does not compile:\n" + r.stderr)
    return exe


def run(exe, direction, seed, mode, display, palette="bwr"):
    r = subprocess.run([str(exe), direction, seed, mode, display, palette],
                       capture_output=True, text=True)
    assert r.returncode == 0, f"probe refused {direction} {seed} {mode} {display}: {r.stderr}"
    out = {}
    for line in r.stdout.splitlines():
        k, v = line.split()
        out[k] = v
    return out


class TestGeneratedHeaderIsCurrent(unittest.TestCase):
    """The C reads numbers a generator wrote. If somebody edits theme.json and
    forgets to regenerate, the two derivations disagree for a reason that has
    nothing to do with either of them, so that is checked first and separately
    - a confusing failure is worse than a slow one."""

    def test_header_matches_json(self):
        cur = (PANEL / "theme" / "lumilang_theme_data.h").read_text()
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "h.h"
            T.header(str(out))
            self.assertEqual(cur, out.read_text(),
                             "panel/main/theme/lumilang_theme_data.h is stale; "
                             "run: python3 lumilang/theme.py header")


class TestSameAnswer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_every_combination(self):
        n, bad = 0, []
        for direction in T.DATA["directions"]:
            for display in T.DISPLAYS:
                for mode in T.MODES:
                    if T.effective_mode(mode, display) != mode:
                        continue        # the C refuses to pretend, and so do we
                    for seed in SEEDS:
                        for palette in (["bwr", "spectra6", "acep7"]
                                        if display == "palette" else ["bwr"]):
                            n += 1
                            c = run(self.exe, direction, seed, mode, display, palette)
                            tok, _ = T.derive(direction, "" if seed == "-" else seed,
                                              mode, display, palette)
                            for name in T.DATA["tokens"]:
                                py = T.hexs(tok[name])
                                if c[name] != py:
                                    bad.append(f"{direction}/{mode}/{display}/{palette}"
                                               f" seed={seed} {name}: C {c[name]} != py {py}")
        self.assertEqual(bad, [], f"{len(bad)} of {n * 16} tokens disagree:\n"
                                  + "\n".join(bad[:40]))
        self.assertGreater(n, 200)

    def test_theme_id_matches(self):
        for direction in T.DATA["directions"]:
            for display in T.DISPLAYS:
                for mode in T.MODES:
                    if T.effective_mode(mode, display) != mode:
                        continue
                    c = run(self.exe, direction, "-", mode, display)
                    self.assertEqual(c["id"], T.theme_id(direction, mode, display))


class TestClosedSet(unittest.TestCase):
    """A document may name sixteen tokens and six aliases and nothing else."""

    def test_alias_targets_exist(self):
        for a, real in T.DATA["aliases"].items():
            self.assertIn(real, T.DATA["tokens"], f"alias {a} points at nothing")

    def test_legacy_surface_still_resolves(self):
        # os-lumilang and every document written before the ladder existed say
        # `surface`. Retiring the name would break them at a distance, which is
        # not a trade this change is entitled to make.
        self.assertEqual(T.DATA["aliases"]["surface"], "surface1")

    def test_schema_enumerates_the_same_set(self):
        """lumilang.schema.json is what a server validates against and
        lumilang/theme.json is what the panel derives. A name in one and not the
        other is a document that passes review and renders in the fallback
        colour, which is the quietest possible failure - so they are compared
        rather than kept in step by hand."""
        schema = json.loads((ROOT / "lumilang" / "lumilang.schema.json").read_text())
        enum = None
        for branch in schema["$defs"]["colour"]["oneOf"]:
            if "enum" in branch:
                enum = branch["enum"]
        self.assertIsNotNone(enum, "the schema no longer enumerates colours")
        self.assertEqual(sorted(enum),
                         sorted(T.DATA["tokens"] + list(T.DATA["aliases"])))

    def test_manifest_example_agrees(self):
        m = json.loads((ROOT / "lumilang" / "manifest.example.json").read_text())
        self.assertEqual(sorted(m["tokens"]),
                         sorted(T.DATA["tokens"] + list(T.DATA["aliases"])))

    def test_pairs_name_real_tokens(self):
        for a, b in T.DATA["pairs"]:
            self.assertIn(a, T.DATA["tokens"])
            self.assertIn(b, T.DATA["tokens"])


class TestChecksActuallyRun(unittest.TestCase):
    """The APCA floors and the surface ladder, over every theme this build can
    produce and a spread of seeds a person might actually pick. This is the
    check that has to keep passing when somebody nudges a ramp."""

    def test_every_theme_passes_its_floors(self):
        bad = []
        for direction in T.DATA["directions"]:
            for display in T.DISPLAYS:
                for mode in T.MODES:
                    if T.effective_mode(mode, display) != mode:
                        continue
                    for seed in SEEDS:
                        g = T.graded(direction, "" if seed == "-" else seed,
                                     mode, display)
                        for f in g["fails"]:
                            bad.append(f"{g['id']} seed={seed}: {f}")
        self.assertEqual(bad, [], "\n".join(bad[:30]))

    def test_a_deliberately_bad_ramp_is_caught(self):
        # A check nobody has seen fail is a check nobody should trust. Flatten
        # the surface ladder and the ladder rule must say so.
        saved = dict(T.DATA["directions"]["hearth"]["dark"])
        try:
            T.DATA["directions"]["hearth"]["dark"]["s2"] = saved["s1"]
            g = T.graded("hearth", "", "dark", "colour")
            steps = [l["step"] for l in g["ladder"] if not l["distinct"]]
            self.assertIn("surface1->surface2", steps)
        finally:
            T.DATA["directions"]["hearth"]["dark"] = saved

    def test_a_deliberately_bad_fg_is_caught(self):
        saved = T.DATA["directions"]["hearth"]["dark"]["fg"]
        try:
            T.DATA["directions"]["hearth"]["dark"]["fg"] = 0.30
            g = T.graded("hearth", "", "dark", "colour")
            self.assertIn("fg/bg", [f.get("pair") for f in g["fails"]])
        finally:
            T.DATA["directions"]["hearth"]["dark"]["fg"] = saved


if __name__ == "__main__":
    unittest.main(verbosity=2)
