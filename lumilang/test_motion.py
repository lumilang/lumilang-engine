#!/usr/bin/env python3
"""The motion model's two derivations give one answer, and the model holds.

Same shape as test_theme.py: the generated header is checked to be current
first (a stale header fails for a reason that has nothing to do with either
derivation), then the panel's own deriver is compiled into a probe and asked
every role x display class the host deriver is asked."""
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).absolute().parent
SCHEMA = json.loads((HERE.parent / "lumilang-tools/packages/lumilangcheck/lumilang.schema.json").read_text())
PANEL = HERE / "engine"
sys.path.insert(0, str(HERE))
import motion as M  # noqa: E402


def build(tmp):
    exe = Path(tmp) / "motion_probe"
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(PANEL), "-I", str(PANEL.parent / "include"),
           str(PANEL / "theme" / "lumilang_motion.c"), str(PANEL / "theme" / "lumilang_theme.c"),   # lumilang_name_index(), lumilang_theme_display_from()
           str(PANEL / "theme" / "lumilang_motion_probe.c"), "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("the panel's motion deriver does not compile:\n" + r.stderr)
    return exe


def probe(exe, *args):
    r = subprocess.run([str(exe), *map(str, args)], capture_output=True, text=True)
    assert r.returncode == 0, f"probe refused {args}: {r.stderr}"
    return r.stdout.split()


class TestGeneratedHeaderIsCurrent(unittest.TestCase):
    def test_header_matches_json(self):
        cur = (PANEL / "theme" / "lumilang_motion_data.h").read_text()
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "h.h"
            M.header(str(out))
            self.assertEqual(cur, out.read_text(),
                             "lumilang/engine/theme/lumilang_motion_data.h is stale; "
                             "run: python3 lumilang/motion.py header")


class TestModelHolds(unittest.TestCase):
    def test_check_passes(self):
        self.assertEqual(M.check(), [])

    def test_epaper_is_still(self):
        for d in ("grey", "mono", "palette"):
            for role in M.ROLES:
                self.assertEqual(M.motion_for(role, d, 1000), (0, "step-end"), (d, role))
            self.assertEqual(M.ambient_kinds(d), [])
            self.assertEqual(M.flow_loop_ms(d, 1.0), 0)

    def test_colour_animates(self):
        self.assertEqual(M.motion_for("value", "colour"), (300, "ease-out"))
        self.assertEqual(M.motion_for("state", "colour"), (180, "ease-out"))
        self.assertEqual(M.motion_for("history", "colour"), (0, "step-end"))
        self.assertEqual(M.ambient_kinds("colour"), ["flow"])

    def test_follow_is_the_period_capped(self):
        self.assertEqual(M.follow_period(1000, 1000), 1000)
        self.assertEqual(M.follow_period(1000, 1050), 1000)
        self.assertEqual(M.follow_period(1000, 1200), 0)
        self.assertEqual(M.follow_period(3000, 3000), 1000)
        self.assertEqual(M.motion_for("follow", "colour", 1000), (1000, "linear"))
        self.assertEqual(M.motion_for("follow", "colour", 0), (300, "ease-out"))

    def test_flow_speed_runs_slow_to_fast(self):
        self.assertEqual(M.flow_loop_ms("colour", 0.0), 6000)
        self.assertEqual(M.flow_loop_ms("colour", 1.0), 1000)
        self.assertLess(M.flow_loop_ms("colour", 0.9), M.flow_loop_ms("colour", 0.1))

    def test_reveal_stagger_exact(self):
        for i, want in ((0, 0), (1, 40), (7, 280), (8, 300), (20, 300)):
            self.assertEqual(M.reveal_delay_ms(i, "colour"), want, i)
        self.assertEqual(M.reveal_delay_ms(5, "grey"), 0)
        self.assertEqual(M.motion_for("reveal", "colour"), (300, "ease-out"))

    def test_schema_transition_props_match(self):
        self.assertEqual(SCHEMA["$defs"]["transition-property"]["enum"],
                         M.TRANSITION_PROPS)

    def test_schema_ease_matches(self):
        ease = SCHEMA["$defs"]["ease"]["oneOf"][1]
        self.assertEqual(ease["properties"]["timing-function"]["enum"], M.CURVES)
        self.assertEqual(ease["properties"]["duration"]["maximum"], M.EASE_CAP_MS)

    def test_schema_cap_matches(self):
        self.assertEqual(SCHEMA["$defs"]["transition-duration"]["maximum"],
                         M.DATA["transition_cap_ms"])


class TestSameAnswer(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_every_role_and_class(self):
        for d in M.CLASSES:
            for role in M.ROLES:
                for period in (0, 1000, 3000):
                    want = M.motion_for(role, d, period)
                    got = probe(self.exe, "role", role, d, period)
                    self.assertEqual((int(got[0]), got[1]), want, (d, role, period))

    def test_ambient_and_flow(self):
        for d in M.CLASSES:
            self.assertEqual(probe(self.exe, "kinds", d), M.ambient_kinds(d))
            for m in (0, 250, 500, 1000):
                self.assertEqual(int(probe(self.exe, "flow", d, m)[0]),
                                 M.flow_loop_ms(d, m / 1000.0), (d, m))

    def test_reveal(self):
        for d in M.CLASSES:
            for i in (0, 1, 7, 8, 20):
                self.assertEqual(int(probe(self.exe, "reveal", d, i)[0]),
                                 M.reveal_delay_ms(i, d), (d, i))

    def test_eased(self):
        cases = [(d, c, ms) for d in M.CLASSES for c in M.CURVES for ms in (0, 400, 2000, 5000)]
        for d, c, ms in cases:
            got = probe(self.exe, "eased", d, c, ms)
            self.assertEqual((int(got[0]), got[1]), M.eased(d, c, ms), (d, c, ms))

    def test_follow(self):
        for a, b in ((1000, 1000), (1000, 1050), (1000, 1200), (3000, 3000), (0, 500)):
            self.assertEqual(int(probe(self.exe, "follow", a, b)[0]),
                             M.follow_period(a, b), (a, b))


class TestWhileTimes(unittest.TestCase):
    def test_while_times_match(self):
        """A look's `duration` and `min` have one number each in motion.json, held by the schema, the header and SPEC.md."""
        look = SCHEMA["$defs"]["look_duration"]["anyOf"]
        self.assertEqual({(bound.get("items") or bound)["maximum"] for bound in look}, {M.EASE_CAP_MS})
        self.assertEqual(SCHEMA["$defs"]["while_min"]["maximum"], M.CAP_MS)
        language_text = (HERE / "SPEC.md").read_text()
        said = lambda pattern: {int(number) for number in re.findall(pattern, language_text)}
        self.assertEqual(said(r"`duration` is\s+0-(\d+) ms"), {M.EASE_CAP_MS})
        self.assertEqual(said(r"`duration` \(ms, 0 to (\d+),"), {M.EASE_CAP_MS})
        self.assertEqual(said(r"`min` \(ms, 0 to (\d+)\)"), {M.CAP_MS})
        header = (HERE / "engine" / "theme" / "lumilang_motion_data.h").read_text()
        self.assertIn(f"#define LUMILANG_EASE_CAP_MS {M.EASE_CAP_MS}", header)
        self.assertIn(f"#define LUMILANG_TRANSITION_CAP_MS {M.CAP_MS}", header)


if __name__ == "__main__":
    unittest.main()
