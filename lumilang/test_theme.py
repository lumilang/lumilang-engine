#!/usr/bin/env python3
# @req UI-11
# @req UI-61
# @req UI-46
# @req UI-214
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
import hashlib
import itertools
import json
import math
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).absolute().parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import theme as T                                          # noqa: E402

PANEL = ROOT / "lumilang" / "engine"
SEEDS = ["-", "#c9743a", "#e8632b", "#5b8def", "#808080", "#ffff00", "#00ffff",
         "#3cb371", "#ff0000", "#000000", "#ffffff", "#101010", "#7f7f80",
         "#4cbd3b", "#638b6a"]   # the last two: the double-precision panel derived them apart from theme.py (#3302)


def build(tmp, *flags):
    """The probe around the panel's deriver; `flags` such as -DLUMILANG_THEME_DERIVE=0 build the baked theme instead."""
    exe = Path(tmp) / ("theme_probe" + "".join(flags).replace("=", "").replace("-D", "-"))
    cc = shutil.which("cc") or shutil.which("gcc") or "cc"
    cmd = [cc, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", *(flags or ["-DLUMILANG_THEME_PROBE"]),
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
HA_DARK = {"bg": "#111111", "surface-1": "#1c1c1c", "surface-2": "#282828", "fg": "#e1e1e1",  # namecheck: ok HA is Home Assistant
           "muted": "#9b9b9b", "ok": "#4caf50", "warn": "#ff9800", "danger": "#db4437",
           "light": "#ff9800", "heat": "#ff8100", "cool": "#2b9af9", "water": "#00bcd4",
           "shade": "#926bc7", "accent": "#03a9f4"}
HA_LIGHT = {"bg": "#fafafa", "surface-1": "#ffffff", "surface-2": "#e5e5e5", "fg": "#212121",  # namecheck: ok HA is Home Assistant
            "muted": "#727272", "accent": "#03a9f4", "light": "#ff9800", "cool": "#2b9af9"}
GIVEN = [("dark", HA_DARK), ("light", HA_LIGHT), ("dark", {"muted": "#444444"}),
         ("light", {"on-accent": "#ffff00", "accent": "#ffeb3b"}), ("night", HA_DARK), ("dark", {})]


def sweep(n):
    """theme.py's answer to `probe --sweep n`, line for line: n LCG seeds in every direction, mode and display
    class, each colour theme again with three given colours."""
    dirs, tokens = ["hearth", "instrument", "lumen", "enamel", "signal", "lantern"], T.DATA["tokens"]
    given_pool = [0x000000, 0xffffff, 0x808080, 0x111111, 0xfafafa, 0x03a9f4, 0xff0000, 0x1c1c1c, 0xf0f0f0]
    rgb = lambda v: ((v >> 16) & 255, (v >> 8) & 255, v & 255)  # noqa: E731
    dump = lambda tok: "".join(" %02x%02x%02x" % tok[k] for k in tokens)  # noqa: E731
    out, x = [], 12345
    for k in range(n):
        x = (x * 1103515245 + 12345) & 0xffffffff
        seed = "#%06x" % ((x >> 4) & 0xffffff)
        for direction, mode, display in itertools.product(dirs, range(3), range(4)):
            head = "T %s %s %d %d" % (direction, seed[1:], mode, display)
            palette = ("bwr" if k & 1 else "bwry") if display == 3 else "bwr"
            try:
                out.append(head + " 1" + dump(T.derive(direction, seed, T.MODES[mode], T.DISPLAYS[display], palette)[0]))
            except T.Unsatisfiable as e:
                out.append(f"{head} 0 {e}")
                continue
            if display:
                continue
            given = {}
            for i, colour in ((0, given_pool[k % 9]), (1, given_pool[(k // 9) % 9]), (k % len(tokens), (x >> 3) & 0xffffff)):
                given[tokens[i]] = rgb(colour)
            try:
                tok, meta = T.derive(direction, seed, T.MODES[mode], "colour", given=given)
            except T.Unsatisfiable as e:
                out.append(f"G -1 {e}")
                continue
            w = meta["walked"]
            out.append("G %d%s%s" % (len(w), dump(tok), "".join(
                " w%d:%s>%s" % (i, w[t][0][1:], w[t][1][1:]) for i, t in enumerate(tokens) if t in w)))
    return out


# The derivation's exact output, pinned (#3301): theme.py's sweep(SWEEP) hashes to this and the panel's is the same
# lines. Anything that moves a token, a walk or a refusal moves it - if that was meant, say so in the PR and re-pin.
SWEEP, SWEEP_SHA256 = 12, "377fbae0a3122bdc3091a9b167dd07ad2211579cf2c608e9ad7106bfac968f81"

# Each direction's own seed in each mode, as the panel shows it: what a panel nobody themed looks like.
DEFAULTS = {
    "hearth-dark": "181008 292421 393029 524942 63554a ceb2a5 f7efef ffa66b 100800 633c21 ffd7bd 6bcb84 ffba42 f76d63 ff965a 52baef 08a6ad 84a200 efb221 ad8ae7",
    "hearth-light": "efdfd6 f7ebe7 ffffff cec3bd bda69c 634d42 211c18 9c4d00 fffbf7 f7c7ad 4a2000 087131 845d10 b53031 a54908 086994 085d63 394900 845d00 7351ad",
    "hearth-night": "080400 181410 292018 423831 524942 8c7d6b e7cfb5 ce966b 100c00 422810 efcbad 739e7b c69e6b bd716b ce8e6b 6b9ab5 398284 6b7d39 bd9a5a 8c79ad",
    "instrument-dark": "080400 211c18 312c29 4a4542 525152 bdb2b5 f7f7f7 ff9a73 080c08 632c10 ffdfce 6bcb84 ffba42 f76d63 ff965a 52baef 08a6ad 84a200 efb221 ad8ae7",
    "instrument-light": "fffbff f7efef e7e3de d6d3d6 adaaad 635d5a 100c08 bd4508 fffbff ffdfd6 4a1400 187d39 9c6900 bd3839 bd5510 1079ad 085d63 394900 946d10 8461bd",
    "instrument-night": "080400 181410 292018 423831 524942 8c7d6b e7cfb5 d6966b 100c00 422810 f7c7ad 739e7b c69e6b bd716b ce8e6b 6b9ab5 398284 6b7d39 bd9a5a 8c79ad",
    "lumen-dark": "101818 212829 313439 4a4d52 5a616b b5bace eff3f7 a5c7ff 080c10 29416b d6e7ff 6bcb84 ffba42 f76d63 ff965a 52baef 08a6ad 84a200 efb221 ad8ae7",
    "lumen-light": "dee3ef efeff7 ffffff c6cbce a5aab5 4a5563 212421 3161bd fffbff bdd3ff 103063 107539 845d10 bd3031 a54908 086d94 085d63 394900 845d00 7b51ad",
    "lumen-night": "080400 181410 292018 423831 524942 8c7d6b e7cfb5 d69273 100c00 422818 f7c7ad 739e7b c69e6b bd716b ce8e6b 6b9ab5 398284 6b7d39 bd9a5a 8c79ad",
    "enamel-dark": "001c21 002c31 003c42 185552 107173 52d3de defbff 52e3ef 001010 29696b b5fbff 6bcb84 ffba42 f76d63 ff965a 52baef 10aaad 84a608 efb221 ad8ae7",
    "enamel-light": "b5ebef c6f7ff efffff 9ccfd6 52aeb5 08555a 001c21 106d73 efffff a5dfe7 003031 087131 845d10 b53031 a54908 086994 085d63 394900 845d00 7351ad",
    "enamel-night": "080400 181410 292018 423831 524942 8c7d6b e7cfb5 bda263 100c00 392c08 e7cfa5 739e7b c69e6b bd716b ce8e6b 6b9ab5 398284 6b7d39 bd9a5a 8c79ad",
    "signal-dark": "080808 212021 312c31 4a494a 63595a c6b2b5 fff7f7 ff96c6 100c08 ef9abd 100000 6bcb84 ffba42 f76d63 ff965a 52baef 08a6ad 84a200 efb221 ad8ae7",
    "signal-light": "fffbff f7ebef e7dfe7 d6d3d6 b5aaad 63555a 100c08 b5106b fffbff a55573 fffbff 187d39 9c6900 bd3839 bd5510 1079ad 085d63 394900 946d10 8461bd",
    "signal-night": "080400 181410 292018 423831 524942 8c7d6b e7cfb5 d69273 100c00 422818 f7c7ad 739e7b c69e6b bd716b ce8e6b 6b9ab5 398284 6b7d39 bd9a5a 8c79ad",
    "lantern-dark": "100c00 292010 392c21 524531 6b5539 d6b694 fff3e7 ffc784 100800 735121 ffefde 6bcb84 ffba42 f76d63 ff965a 52baef 08a6ad 84a200 efb221 ad8ae7",
    "lantern-light": "efdfce ffebde ffffff d6c7b5 bda28c 634929 181408 8c5910 fffbf7 f7cb9c 392000 087131 845d10 b53031 a54908 086994 085d63 394900 845d00 7351ad",
    "lantern-night": "080400 181410 292018 423831 524942 8c7d6b e7cfb5 ce9a63 100c00 422810 efcba5 739e7b c69e6b bd716b ce8e6b 6b9ab5 398284 6b7d39 bd9a5a 8c79ad",
}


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


class TestBakedTheme(unittest.TestCase):
    """UI-208: a build without LUMILANG_THEME_DERIVE draws the default theme from a table, the very tokens the
    panel and theme.py derive for it, and refuses every other theme as `part:theme` instead of drawing the default."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name, "-DLUMILANG_THEME_DERIVE=0")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_the_default_is_the_derived_one(self):
        default = T.DATA["default"]
        baked = run(self.exe, default["direction"], "-", default["mode"], default["display"])
        derived, _ = T.derive(default["direction"], "", default["mode"], default["display"])
        self.assertEqual(baked["id"], f"{default['direction']}-{default['mode']}")
        self.assertEqual({name: baked[name] for name in T.DATA["tokens"]}, {name: T.hexs(derived[name]) for name in T.DATA["tokens"]})
        self.assertEqual(run(self.exe, default["direction"], default["seed"], default["mode"], default["display"])["id"], baked["id"])

    def test_any_other_theme_is_refused_by_name(self):
        default = T.DATA["default"]
        for asked in (("lumen", "-", "dark", "colour"), (default["direction"], "-", "light", "colour"),
                      (default["direction"], "#03a9f4", "dark", "colour"), (default["direction"], "-", "dark", "mono")):
            refused = probe(self.exe, *asked)
            self.assertEqual((refused.returncode, refused.stderr.strip()), (1, "refused: part:theme"), asked)
        given = probe(self.exe, default["direction"], "-", default["mode"], default["display"], given={"fg": "#ffffff"})
        self.assertEqual((given.returncode, given.stderr.strip()), (1, "refused: part:theme"))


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
                {"bg": "#808080", "fg": "#808080"}, {"bg": "#7f7f7f", "surface-1": "#000000"})):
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
        self.assertEqual(T.hexs(tok["surface-1"]), "#181818")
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

    def test_vocabulary_lists_the_tokens_in_the_themes_order(self):
        """The engine finds a token by its vocabulary id less LUMIVV_BG (token_by_id()), with no name compared, so the
        generated vocabulary's colour run and the theme's token list have to be one list."""
        ids = (PANEL / "generated" / "lumilang_ids.h").read_text()
        run = [(int(number), word) for number, word in re.findall(r'LUMIVV_\w+\s*=\s*(\d+),\s*/\* "([^"]+)" \*/', ids[ids.index("LUMIVV_FREE"):])]
        names = dict((word, number) for number, word in run)
        first = names[T.DATA["tokens"][0]]
        self.assertEqual(T.DATA["tokens"], [word for number, word in run if first <= number < first + len(T.DATA["tokens"])])
        self.assertEqual(first, int(re.search(r"LUMIVV_BG\s*=\s*(\d+)", ids).group(1)))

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

    def test_a_button_stands_out_in_every_built_in_theme(self):
        """UI-214: test_every_theme_passes_its_floors holds ladder.contrast for a person's own seed; a theme as it ships,
        Graphite (Instrument at its slate tint) with it, holds 1.44:1 in dark."""
        for direction, seed in [(direction, "") for direction in T.DATA["directions"]] + [("instrument", "#6e7b8c")]:
            for mode in T.MODES:
                with self.subTest(theme=f"{direction}-{mode}", seed=seed):
                    self.assertEqual([step for step in T.graded(direction, seed, mode)["steps"] if not step["ok"]], [])
            tokens, _ = T.derive(direction, seed, "dark")
            self.assertGreaterEqual(T.wcag(tokens["surface-2"], tokens["bg"]), 1.44, f"{direction} {seed}")

    def test_a_selected_fill_is_no_surface(self):
        """`accent-container` on or beside a button and a track: 0.03 of OKLab apart, in lightness or in colour. UI-214"""
        for direction, seed in [(direction, "") for direction in T.DATA["directions"]] + [("instrument", "#6e7b8c")]:
            for mode in T.MODES:
                tokens, _ = T.derive(direction, seed, mode)
                for surface in ("surface-1", "surface-2", "surface-3"):
                    with self.subTest(theme=f"{direction}-{mode}", seed=seed, surface=surface):
                        self.assertGreaterEqual(math.dist(T.oklab(tokens["accent-container"]), T.oklab(tokens[surface])), T.q(0.03))

    def test_the_pressed_shade_is_the_engines(self):
        look = (PANEL / "lumilang_look.inc").read_text()
        self.assertRegex(look, r"LP_BG, LK_TOKEN, LUMIVV_SURFACE_3 \}, \{ LP_SHADE, LK_COLOUR, 0x000000 \}, \{ LP_SHADE_OPA, LK_NUMBER, 35 \}")

    def test_a_faint_surface_is_caught(self):
        """The dark steps Instrument had until UI-214: they pass colour_dL and are 1.05:1 and 1.15:1 on the page."""
        saved = dict(T.DATA["directions"]["instrument"]["dark"])
        try:
            T.DATA["directions"]["instrument"]["dark"].update(s1=0.17, s2=0.22, s3=0.28, outline=0.36)
            fails = [failure["step"] for failure in T.graded("instrument")["fails"]]
            self.assertEqual(fails, ["surface-1 contrast", "surface-2 contrast", "pressed contrast"])
        finally:
            T.DATA["directions"]["instrument"]["dark"] = saved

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
        tok["surface-2"] = tok["surface-1"]
        _, ladder, _ = T.check(tok, "dark", "colour")
        self.assertIn("surface-1->surface-2",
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
            step = [rung for rung in g["ladder"] if rung["step"] == "surface-1->surface-2"][0]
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
            self.assertIn("surface-2", msg)          # the token
            self.assertIn("0.5", msg)               # the floor
            self.assertIn("colour", msg)            # the display class
            self.assertEqual(e.exception.token, "surface-2")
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
                self.assertIn("surface-2", r.stderr)
                self.assertIn("0.5", r.stderr)
                self.assertIn("colour", r.stderr)
        finally:
            T.DATA["ladder"]["colour_dL"] = saved


class TestFixedPoint(unittest.TestCase):
    """The integer derivation (#3301): its primitives and its output pinned, the panel's output equal to it line
    for line over a sweep, and the tokens the double-precision panel derived apart from theme.py (#3302)."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = build(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_primitives_are_pinned(self):
        q, qh = T.q, T.qh
        self.assertEqual((T.cos_sin(qh(40)), T.cos_sin(qh(335.5))),
                         ((205633489, 172546985), (244265869, -111318369)))
        self.assertEqual([T.cbrt(x) for x in (0, 1, 81470, 1 << 25, T.ONE)], [0, 416128, 18039555, 134217727, T.ONE])
        self.assertEqual((T.hue_of(q(0.1), q(-0.05)), T.hue_of(q(-0.1), 0)), (349631885, 188743681))
        self.assertEqual((T.oklab((201, 116, 58)), T.oklch((201, 116, 58))),
                         ((172448290, 21080154, 27471667), (172448290, 34627523, 55049687)))
        self.assertEqual(T.oklch_rgb(q(0.7), q(0.3), T.cos_sin(qh(150))), (37, 188, 93))   # out of gamut: shrunk
        self.assertEqual((T.ENC_Q[0], T.ENC_Q[-1], T.LIN_Q[-1], T.SIN[90], len(T.ATAN), T.DEG2RAD, T.STEP_Q36),
                         (40739, 267239644, T.ONE, T.ONE, 27, 4685083, 68719477))

    def test_primitives_hold_their_precision(self):
        """Within a few units of Q28 (Q20 for a hue) of the real function, over a spread no list of cases chose."""
        rnd = random.Random(3301)
        for _ in range(2000):
            h = rnd.uniform(0, 360)
            c, s = T.cos_sin(T.qh(h))
            self.assertLess(max(abs(c / T.ONE - math.cos(math.radians(T.qh(h) / T.DEG))),
                                abs(s / T.ONE - math.sin(math.radians(T.qh(h) / T.DEG)))), 2e-8, h)
            x = rnd.randrange(1, 2 * T.ONE)
            self.assertLessEqual(abs(T.cbrt(x) - round((x / T.ONE) ** (1 / 3) * T.ONE)), 2, x)   # Newton from above stops within 2 units
            a, b = rnd.randrange(-T.ONE // 2, T.ONE // 2), rnd.randrange(-T.ONE // 2, T.ONE // 2)
            if math.hypot(a, b) > T.ONE / 1000:
                exact = math.degrees(math.atan2(b, a)) % 360
                self.assertLess(abs((T.hue_of(a, b) / T.DEG - exact + 180) % 360 - 180), 1e-5, (a, b))

    def test_apca_is_pinned(self):
        """Lc in Q30 for the poles, a clipped pair, near black, and a default theme's accent and text pairs."""
        pairs = [((255, 255, 255), (0, 0, 0)), ((0, 0, 0), (255, 255, 255)), ((5, 5, 5), (28, 28, 28)),
                 ((201, 116, 58), (24, 16, 8)), ((128, 128, 128), (128, 128, 128)), ((24, 16, 8), (247, 239, 239))]
        self.assertEqual([T.apca_fixed(text, ground) for text, ground in pairs],
                         [-115840350300, 113860305900, 0, -42068328600, 0, 103936945200])
        powers = ((1, T.APCA_CLAMP), (T.CONTRAST_ONE, T.APCA_NORMAL[0]), (T.CONTRAST_ONE // 3, T.APCA_REVERSE[1]),
                  (4831838, T.APCA_NORMAL[1]))
        self.assertEqual([T.power_fixed(value, exponent) for value, exponent in powers], [0, 1073741824, 543356282, 49343618])
        self.assertEqual((T.APCA_CHANNEL[1], T.APCA_CHANNEL[128], T.APCA_CHANNEL[255], T.LOG_RECIPROCAL[31],
                          T.LOG_STEP[31], T.POWER_STEP[31]),
                         (1800, 205355985, T.CONTRAST_ONE, 545392673, 1049346326, 2101467502))

    def test_apca_holds_its_precision(self):
        """Within 1e-6 Lc of the double formula over any pair, and every power within 4 units of Q30."""
        def double_formula(text_rgb, ground_rgb):
            def luminance(rgb):
                y = sum(weight * (channel / 255) ** 2.4
                        for weight, channel in zip((0.2126729, 0.7151522, 0.0721750), rgb))
                return y + (0.022 - y) ** 1.414 if y < 0.022 else y
            text, ground = luminance(text_rgb), luminance(ground_rgb)
            contrast = (ground ** 0.56 - text ** 0.57) * 1.14 if ground > text else (ground ** 0.65 - text ** 0.62) * 1.14
            return 0 if abs(contrast) < 0.1 else (contrast - 0.027 if contrast > 0 else contrast + 0.027) * 100
        generator = random.Random(3411)
        for _ in range(3000):
            text, ground = (tuple(generator.randrange(256) for _ in range(3)) for _ in range(2))
            self.assertLess(abs(T.apca(text, ground) - double_formula(text, ground)), 1e-6, (text, ground))
            value = generator.randrange(1, T.CONTRAST_ONE + 1)
            exponent = generator.choice(T.APCA_NORMAL + T.APCA_REVERSE + (T.APCA_CLAMP,))
            exact = (value / T.CONTRAST_ONE) ** (exponent / T.CONTRAST_ONE) * T.CONTRAST_ONE
            self.assertLessEqual(abs(T.power_fixed(value, exponent) - exact), 4, (value, exponent))

    def test_the_panel_reads_the_same_lc(self):
        """lumilang_theme.c's apca() against apca_fixed(), to the last bit: the poles, near black, any pair."""
        generator = random.Random(3411)
        edges = [(0, 0, 0), (255, 255, 255), (1, 1, 1), (5, 5, 5), (28, 28, 28), (128, 128, 128), (255, 0, 0)]
        pairs = [(text, ground) for text in edges for ground in edges] + [
            tuple(tuple(generator.randrange(256) for _ in range(3)) for _ in range(2)) for _ in range(3000)]
        lines = "".join("%02x%02x%02x %02x%02x%02x\n" % (text + ground) for text, ground in pairs)
        panel = subprocess.run([str(self.exe), "--apca"], input=lines, capture_output=True, text=True,
                               check=True).stdout.split()
        bad = [(text, ground, int(lc), T.apca_fixed(text, ground)) for (text, ground), lc in zip(pairs, panel)
               if int(lc) != T.apca_fixed(text, ground)]
        self.assertEqual((len(panel), bad[:3]), (len(pairs), []))

    def test_the_default_themes_are_pinned(self):
        for direction, mode in itertools.product(T.DATA["directions"], T.MODES):
            want = DEFAULTS[f"{direction}-{mode}"].split()
            c = run(self.exe, direction, "-", mode, "colour")
            py = T.derive(direction, "", mode)[0]
            self.assertEqual([T.hexs(py[k])[1:] for k in T.DATA["tokens"]], want, f"theme.py {direction}-{mode}")
            self.assertEqual([c[k][1:] for k in T.DATA["tokens"]], want, f"panel {direction}-{mode}")

    def test_the_tokens_double_precision_derived_apart(self):
        """#3302: the double-precision panel read its ramp as float and gave #94c78c and #cee7ce; theme.py, and
        now the panel, give these."""
        for direction, seed, token, want in (("signal", "#4cbd3b", "accent-container", "#94cb8c"),
                                             ("hearth", "#638b6a", "on-accent-container", "#ceebce")):
            self.assertEqual(T.hexs(T.derive(direction, seed, "dark")[0][token]), want)
            self.assertEqual(run(self.exe, direction, seed, "dark", "colour")[token], want)

    def test_the_longest_refusal_reaches_the_panel_whole(self):
        """The panel's refusal text was 160 bytes and cut the last `)` off the longest pair's (the 3000-seed sweep)."""
        result = probe(self.exe, "signal", "#2dfa7e", "light", "colour")
        with self.assertRaises(T.Unsatisfiable) as refusal:
            T.derive("signal", "#2dfa7e", "light", "colour")
        self.assertEqual(result.stderr.strip().removeprefix("refused: "), str(refusal.exception))
        self.assertTrue(str(refusal.exception).endswith(")"))

    def test_the_sweep_is_pinned_and_the_panel_agrees(self):
        """LUMILANG_THEME_SWEEP=3000 widens the sweep; only SWEEP itself is held to the pin."""
        n = int(os.environ.get("LUMILANG_THEME_SWEEP", SWEEP))
        reference = sweep(n)
        panel = subprocess.run([str(self.exe), "--sweep", str(n)], capture_output=True, text=True,
                               check=True).stdout.splitlines()
        bad = [f"line {i}:\n  C  {c}\n  py {p}" for i, (c, p) in enumerate(zip(panel, reference)) if c != p]
        self.assertEqual((len(panel), bad[:5]), (len(reference), []))
        if n == SWEEP:
            pinned = "\n".join(reference)
            for token in (name for name in T.DATA["tokens"] if "-" in name):   # the pin predates kebab-case token names
                pinned = pinned.replace(token, token.replace("-", "_"))
            self.assertEqual(hashlib.sha256(pinned.encode()).hexdigest(), SWEEP_SHA256,
                             "theme.py's derivation moved; if that was meant, re-pin SWEEP_SHA256")


class TestEncodeIsExact(unittest.TestCase):
    """LUMILANG_SRGB_ENC replaces a pow on both sides, so it is held to the correctly rounded encode it stands for."""

    def test_each_threshold_is_the_step(self):
        thresholds = T.encode_thresholds()
        for byte, threshold in enumerate(thresholds, 1):
            below = math.nextafter(threshold, 0.0)
            self.assertEqual((T.channel_byte(threshold, T.exact_power), T.channel_byte(below, T.exact_power)),
                             (byte, byte - 1), f"threshold {byte}")

    def test_the_integer_thresholds_are_the_doubles(self):
        """ENC_Q[n] is the least Q28 value that is at or past LUMILANG_SRGB_ENC's double threshold n."""
        for fixed, threshold in zip(T.ENC_Q, T.encode_thresholds()):
            self.assertTrue((fixed - 1) / T.ONE < threshold <= fixed / T.ONE, threshold)

    def test_random_doubles_encode_alike(self):
        generator = random.Random(3301)
        for _ in range(3000):
            linear = generator.uniform(-0.01, 1.01)
            self.assertEqual(bisect.bisect_right(T.encode_thresholds(), linear), T.channel_byte(linear, T.exact_power),
                             repr(linear))


if __name__ == "__main__":
    unittest.main(verbosity=2)
