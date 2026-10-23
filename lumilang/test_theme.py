#!/usr/bin/env python3
# @req UI-11
# @req UI-61
# @req UI-46
"""
The two derivations have to agree, so this compiles one and runs the other.

`lumilang/theme.py` derives the token model on a host; `lumilang/engine/theme/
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

import bisect
import itertools
import json
import math
import random
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import theme as T                                          # noqa: E402

PANEL = ROOT / "lumilang" / "engine"
SEEDS = ["-", "#c9743a", "#e8632b", "#5b8def", "#808080", "#ffff00", "#00ffff",
         "#3cb371", "#ff0000", "#000000", "#ffffff", "#101010", "#7f7f80"]


def build(tmp):
    exe = Path(tmp) / "theme_probe"
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror",
           "-I", str(PANEL), "-I", str(PANEL.parent / "include"),
           str(PANEL / "theme" / "lumilang_theme.c"),
           str(PANEL / "theme" / "lumilang_theme_probe.c"),
           "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise AssertionError("the panel's deriver does not compile:\n" + r.stderr)
    return exe


def probe(executable, direction, seed, mode, display, palette="bwr", given=None):
    arguments = [f"{name}={colour}" for name, colour in (given or {}).items()]
    return subprocess.run([str(executable), direction, seed, mode, display, palette, *arguments],
                          capture_output=True, text=True)


def run(exe, direction, seed, mode, display, palette="bwr", given=None):
    result = probe(exe, direction, seed, mode, display, palette, given)
    assert result.returncode == 0, f"probe refused {direction} {seed} {mode} {display}: {result.stderr}"
    out = {"walked": {}}
    for line in result.stdout.splitlines():
        k, *v = line.split()
        if k == "walked":
            out["walked"][v[0]] = (v[1], v[2])
        else:
            out[k] = v[0]
    return out


# Home Assistant's default theme as a server gives it (display-fleet-ha's
# docs/design/ha-look.md), and the two ways a given theme goes wrong.
HA_DARK = {"bg": "#111111", "surface_1": "#1c1c1c", "surface_2": "#282828", "fg": "#e1e1e1",
           "muted": "#9b9b9b", "ok": "#4caf50", "warn": "#ff9800", "danger": "#db4437",
           "light": "#ff9800", "heat": "#ff8100", "cool": "#2b9af9", "water": "#00bcd4",
           "shade": "#926bc7", "accent": "#03a9f4"}
HA_LIGHT = {"bg": "#fafafa", "surface_1": "#ffffff", "surface_2": "#e5e5e5", "fg": "#212121",
            "muted": "#727272", "accent": "#03a9f4", "light": "#ff9800", "cool": "#2b9af9"}
GIVEN = [("dark", HA_DARK), ("light", HA_LIGHT), ("dark", {"muted": "#444444"}),
         ("light", {"on_accent": "#ffff00", "accent": "#ffeb3b"}), ("night", HA_DARK), ("dark", {})]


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
                             "lumilang/engine/theme/lumilang_theme_data.h is stale; "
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
                        for palette in (["bwr", "bwy", "bwry", "spectra6", "acep7"]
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

    def given_disagree(self, direction, seed, mode, given):
        """The C's answer to a server's colours, and each token or walk where theme.py's differs."""
        c = run(self.exe, direction, seed, mode, "colour", given=given)
        tok, meta = T.derive(direction, "" if seed == "-" else seed, mode, "colour",
                             given={k: T.unhex(v) for k, v in given.items()})
        at = f"{direction}/{mode}/{seed}"
        bad = [f"{at} {k}: C {c[k]} != py {T.hexs(tok[k])}" for k in T.DATA["tokens"] if c[k] != T.hexs(tok[k])]
        if c["walked"] != meta.get("walked", {}):
            bad.append(f"{at} walked: C {c['walked']} != py {meta.get('walked')}")
        return c, bad

    def test_given_colours(self):
        """UI-61: the same tokens, and the same walks, from a server's colours."""
        bad = []
        for direction in ("hearth", "lumen", "enamel"):
            for mode, given in GIVEN:
                for seed in ("-", "#03a9f4"):
                    bad += self.given_disagree(direction, seed, mode, given)[1]
        self.assertEqual(bad, [], "\n".join(bad[:40]))

    def test_given_colours_refused_alike(self):
        """A server's colours no lattice point can satisfy walk to the end of 0..1: both refuse, naming the same miss."""
        bad = []
        for direction, mode, given in itertools.product(T.DATA["directions"], ("dark", "light"), (
                {"bg": "#808080", "fg": "#808080"}, {"bg": "#7f7f7f", "surface_1": "#000000"})):
            result = probe(self.exe, direction, "-", mode, "colour", given=given)
            panel = result.stderr.strip().removeprefix("refused: ") if result.returncode else None
            try:
                T.derive(direction, "", mode, "colour", given={name: T.unhex(colour) for name, colour in given.items()})
                reference = None
            except T.Unsatisfiable as refusal:
                reference = str(refusal)
            if panel is None or panel != reference:
                bad.append(f"{direction}/{mode} {given}: C {panel} != py {reference}")
        self.assertEqual(bad, [], "\n".join(bad))

    def test_a_theme_in_another_direction_is_taken_unwalked(self):
        """UI-46: lumilang-theme sends a theme in another direction than the panel's as all its
        colours; a panel in any direction shows them as given, walking none."""
        dirs, bad = list(T.DATA["directions"]), []
        for theme, mode, seed, panel in itertools.product(dirs, ("dark", "light"), ("#c9743a", "#808080", "#ffff00"), dirs):
            sent = {k: T.hexs(v) for k, v in T.derive(theme, seed, mode)[0].items()}
            c, diff = self.given_disagree(panel, seed, mode, sent)
            moved = {k: c[k] for k in sent if c[k] != sent[k]}
            bad += diff + ([f"{theme}/{mode}/{seed} on {panel}: {moved} {c['walked']}"] if moved or c["walked"] else [])
        self.assertFalse(bad, "\n".join(bad[:40]))

    def test_given_colours_hold_the_floors(self):
        """A walked colour clears its floors, a grey stays grey, night ignores them."""
        tok, meta = T.derive("hearth", "", "dark", "colour",
                             given={k: T.unhex(v) for k, v in HA_DARK.items()})
        self.assertEqual([r["pair"] for r in T.check(tok, "dark", "colour")[0] if not r["ok"]], [])
        self.assertIn("muted", meta["walked"])
        self.assertEqual(T.hexs(tok["surface_1"]), "#181818")
        night, meta = T.derive("hearth", "", "night", "colour",
                               given={k: T.unhex(v) for k, v in HA_DARK.items()})
        self.assertEqual(night, T.derive("hearth", "", "night", "colour")[0])

    def test_theme_id_matches(self):
        for direction in T.DATA["directions"]:
            for display in T.DISPLAYS:
                for mode in T.MODES:
                    if T.effective_mode(mode, display) != mode:
                        continue
                    for palette in ("bwr", "bwy") if display == "palette" else ("bwr",):
                        c = run(self.exe, direction, "-", mode, display, palette)
                        self.assertEqual(c["id"], T.theme_id(direction, mode, display, palette))

    def test_palette_tokens_are_inks(self):
        """@req UI-102 Every token of a palette theme is one of its inks, and `light` is the colour ink on bwy."""
        for palette in ("bwr", "bwy"):
            inks = {T.hexs(T.unhex(h)) for h in T.DATA["palettes"][palette]}
            tok, _ = T.derive("hearth", "", "light", "palette", palette)
            self.assertEqual({T.hexs(v) for v in tok.values()} - inks, set(), palette)
        tok, _ = T.derive("hearth", "", "light", "palette", "bwy")
        self.assertEqual(T.hexs(tok["light"]), "#d8b020")
        self.assertEqual(T.hexs(tok["danger"]), "#000000")   # bwy: danger keeps the ink, the yellow stays the accent's
        red, _ = T.derive("hearth", "", "light", "palette", "bwr")
        self.assertEqual((T.hexs(red["light"]), T.hexs(red["danger"])), ("#c02020", "#c02020"))   # one colour ink: shared
        self.assertEqual(T.hexs(T.derive("hearth", "", "light", "mono")[0]["light"]), "#000000")


class TestClosedSet(unittest.TestCase):
    """A document may name theme.json's tokens and nothing else."""

    def test_schema_enumerates_the_same_set(self):
        """lumilang.schema.json is what a server validates against and
        lumilang/theme.json is what the panel derives. A name in one and not the
        other is a document that passes review and renders in the fallback
        colour, which is the quietest possible failure - so they are compared
        rather than kept in step by hand."""
        schema = json.loads((ROOT / "lumilang-tools/packages/lumilangcheck" / "lumilang.schema.json").read_text())
        enum = None
        for branch in schema["$defs"]["colour"]["oneOf"]:
            if "enum" in branch:
                enum = branch["enum"]
        self.assertIsNotNone(enum, "the schema no longer enumerates colours")
        self.assertEqual(sorted(enum),
                         sorted(T.DATA["tokens"]))

    def test_manifest_example_agrees(self):
        m = json.loads((ROOT / "lumilang" / "manifest.example.json").read_text())
        self.assertEqual(sorted(m["tokens"]),
                         sorted(T.DATA["tokens"]))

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
        # A check nobody has seen fail is a check nobody should trust.
        #
        # This used to flatten a source constant and expect the check to
        # report it. It cannot any more, and that is the change working: the
        # derivation places surfaces ON the lattice against the surface below,
        # so a flattened ramp is walked back apart before anything is graded.
        # What is still worth proving is that `check` itself can say no, so it
        # is handed a token set directly rather than through the deriver.
        tok, _ = T.derive("hearth", "", "dark", "colour")
        tok = dict(tok)
        tok["surface_2"] = tok["surface_1"]
        _, ladder, _ = T.check(tok, "dark", "colour")
        self.assertIn("surface_1->surface_2",
                      [l["step"] for l in ladder if not l["distinct"]])

    def test_a_deliberately_bad_fg_is_caught(self):
        tok, _ = T.derive("hearth", "", "dark", "colour")
        tok = dict(tok)
        tok["fg"] = T.oklch_to_rgb(0.30, 0.01, 40.0)
        rows, _, _ = T.check(tok, "dark", "colour")
        self.assertIn("fg/bg", [r["pair"] for r in rows if not r["ok"]])

    def test_a_flattened_ramp_is_repaired_rather_than_reported(self):
        """The other half of the same statement: what the old test injected is
        now fixed by construction, and the ladder comes out clear of the floor
        rather than under it. If this ever fails, the derivation has stopped
        deriving onto the lattice."""
        saved = dict(T.DATA["directions"]["hearth"]["dark"])
        try:
            T.DATA["directions"]["hearth"]["dark"]["s2"] = saved["s1"]
            g = T.graded("hearth", "", "dark", "colour")
            self.assertEqual(g["fails"], [])
            step = [l for l in g["ladder"] if l["step"] == "surface_1->surface_2"][0]
            self.assertGreaterEqual(step["dL"], T.DATA["ladder"]["colour_dL"])
        finally:
            T.DATA["directions"]["hearth"]["dark"] = saved


class TestRefusalIsVisible(unittest.TestCase):
    """A floor no representable colour can reach must be SAID, naming the
    token, the floor and the display class - never answered with the closest
    miss. That is not a defensive branch: it is the failure mode that produced
    the hand-made grey tables in the first place, so both implementations are
    made to do it here, in front of a person.

    The lever is theme.json's own ladder floor, raised past what 0..1 of
    lightness can hold: four surfaces 0.5 apart need a range of 1.5.
    """

    FLOOR = 0.5

    def test_python_refuses_and_says_why(self):
        saved = T.DATA["ladder"]["colour_dL"]
        try:
            T.DATA["ladder"]["colour_dL"] = self.FLOOR
            with self.assertRaises(T.Unsatisfiable) as e:
                T.derive("hearth", "", "dark", "colour")
            msg = str(e.exception)
            self.assertIn("surface_2", msg)          # the token
            self.assertIn("0.5", msg)               # the floor
            self.assertIn("colour", msg)            # the display class
            self.assertEqual(e.exception.token, "surface_2")
        finally:
            T.DATA["ladder"]["colour_dL"] = saved

    def test_c_refuses_and_says_why(self):
        """Same floor, same refusal, from the panel's own deriver - compiled
        against a header generated from the same mutated numbers, so the two
        implementations are held to each other on the failure path too."""
        saved = T.DATA["ladder"]["colour_dL"]
        try:
            T.DATA["ladder"]["colour_dL"] = self.FLOOR
            with tempfile.TemporaryDirectory() as tmp:
                inc = Path(tmp) / "theme"
                inc.mkdir()
                T.header(str(inc / "lumilang_theme_data.h"))
                exe = Path(tmp) / "probe"
                cc = shutil.which("cc") or shutil.which("gcc") or "cc"
                r = subprocess.run(
                    [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror",
                     "-I", tmp, "-I", str(PANEL), "-I", str(PANEL.parent / "include"),
                     str(PANEL / "theme" / "lumilang_theme.c"),
                     str(PANEL / "theme" / "lumilang_theme_probe.c"),
                     "-lm", "-o", str(exe)], capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stderr)
                r = subprocess.run([str(exe), "hearth", "-", "dark", "colour", "bwr"],
                                   capture_output=True, text=True)
                self.assertNotEqual(r.returncode, 0,
                                    "the panel returned a near miss instead of refusing")
                self.assertIn("surface_2", r.stderr)
                self.assertIn("0.5", r.stderr)
                self.assertIn("colour", r.stderr)
        finally:
            T.DATA["ladder"]["colour_dL"] = saved


class TestEncodeIsExact(unittest.TestCase):
    """LUMILANG_SRGB_ENC replaces a pow on both sides, so it is held to the correctly rounded encode it stands for."""

    def test_each_threshold_is_the_step(self):
        thresholds = T.encode_thresholds()
        for byte, threshold in enumerate(thresholds, 1):
            below = math.nextafter(threshold, 0.0)
            self.assertEqual((T.channel_byte(threshold, T.exact_power), T.channel_byte(below, T.exact_power)),
                             (byte, byte - 1), f"threshold {byte}")

    def test_random_doubles_encode_alike(self):
        generator = random.Random(3301)
        for _ in range(3000):
            linear = generator.uniform(-0.01, 1.01)
            self.assertEqual(bisect.bisect_right(T.encode_thresholds(), linear), T.channel_byte(linear, T.exact_power),
                             repr(linear))


if __name__ == "__main__":
    unittest.main(verbosity=2)
