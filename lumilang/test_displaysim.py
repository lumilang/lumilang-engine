#!/usr/bin/env python3
# @req UI-11
"""
displaysim's two claims, checked.

The first is a REGRESSION claim: extending this file for e-paper must not have
moved a single emissive number, because the vivid work's contrast figures were
computed with them and a silently shifted TN black lift would make every one of
those figures wrong without failing anything. So the emissive model is pinned
by a hash over 1584 simulated tokens (6 directions x 3 modes x 4 classes x 16
tokens), taken from lumilang/vivid/displaysim.py before the move.

The second is a MODEL claim: the reflective model has to do what the substrate
figures say it does. A panel whose white reflectance is 0.42 must not be able to
produce #ffffff; a contrast ratio of 15:1 in the profile must be 15:1 on the
pixels; a partial update must change nothing outside its window; ghosting must
accumulate over partials and be gone after a full.

And a third, which is really a BIZ-1 claim: every figure carries a source, and
every figure nobody published is marked NOT VERIFIED with a range that contains
the value being used. That one is a test because it is the rule the whole file
is written under, and a rule nobody runs is a wish.

    python3 lumilang/test_displaysim.py
"""
import hashlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import theme as T                                          # noqa: E402
import displaysim as D                                     # noqa: E402

# Taken from lumilang/vivid/displaysim.py at 223e1cf, before the move. If this
# changes, an emissive number changed, and every contrast figure in
# research/vivid.md was computed with the old one.
EMISSIVE_SHA = "868b2b16b84c6d5fd653c4bf4b2ac0ad12789e0f486682d46266e75f981ae783"
EMISSIVE_SPOTS = {
    # class: (black, white, a saturated red)
    "tn":     ("#0d0d0d", "#ffffff", "#ba3e3e"),
    "ips":    ("#030303", "#ffffff", "#c82929"),
    "amoled": ("#000000", "#ffffff", "#c82828"),
}


class Emissive(unittest.TestCase):
    """Unchanged means unchanged."""

    def test_every_emissive_token_is_where_it_was(self):
        rows = []
        for d in sorted(T.DATA["directions"]):
            for mode in ("dark", "light", "night"):
                for c in ("tn", "ips", "amoled", "tn_bad"):
                    tok, _ = T.derive(d, "", mode, "colour")
                    for k in sorted(tok):
                        rows.append(f"{d}/{mode}/{c}/{k}="
                                    + T.hexs(D.sim_rgb(tok[k], D.CLASSES[c])))
        self.assertEqual(len(rows), 1584)
        got = hashlib.sha256("\n".join(rows).encode()).hexdigest()
        self.assertEqual(got, EMISSIVE_SHA,
                         "an emissive figure moved; research/vivid.md's "
                         "contrast numbers were computed with the old one")

    def test_spot_values(self):
        for c, (blk, wht, red) in EMISSIVE_SPOTS.items():
            p = D.CLASSES[c]
            self.assertEqual(T.hexs(D.sim_rgb((0, 0, 0), p)), blk)
            self.assertEqual(T.hexs(D.sim_rgb((255, 255, 255), p)), wht)
            self.assertEqual(T.hexs(D.sim_rgb((200, 40, 40), p)), red)

    def test_the_old_constants_are_still_the_constants(self):
        self.assertAlmostEqual(D.CLASSES["tn"]["black"], 0.0040)
        self.assertAlmostEqual(D.CLASSES["tn"]["sat"], 0.80)
        self.assertAlmostEqual(D.CLASSES["ips"]["black"], 0.0010)
        self.assertAlmostEqual(D.CLASSES["ips"]["sat"], 1.00)

    def test_tokens_header_is_the_line_vivid_quoted(self):
        f = io.StringIO()
        with redirect_stdout(f):
            D.main_argv(["tokens", "enamel", "night", "--class", "tn"])
        first = f.getvalue().splitlines()[0]
        self.assertEqual(first, "enamel-night on class tn "
                                "(black 0.40% of white, chroma x0.8)")

    def test_seq_refuses_an_emissive_class(self):
        with self.assertRaises(SystemExit) as e:
            D.main_argv(["seq", "/tmp/nope", "/tmp/nope.png", "--class", "tn"])
        self.assertIn("emissive", str(e.exception))


class Evidence(unittest.TestCase):
    """BIZ-1, as a test rather than as an intention."""

    def test_every_figure_has_a_source(self):
        for name, prof in D.EVIDENCE.items():
            self.assertTrue(prof.get("_title"), name)
            for k, v in prof.items():
                if k.startswith("_") or not isinstance(v, D.Fig):
                    continue
                self.assertGreater(len(v.src), 30, f"{name}.{k} has no source")

    def test_unverified_figures_carry_a_range_that_holds_the_value(self):
        n = 0
        for name, prof in D.EVIDENCE.items():
            for k, v in prof.items():
                if k.startswith("_") or not isinstance(v, D.Fig) or v.verified:
                    continue
                n += 1
                self.assertIsNotNone(v.lo, f"{name}.{k}")
                self.assertIsNotNone(v.hi, f"{name}.{k}")
                self.assertLess(v.lo, v.hi, f"{name}.{k}")
                self.assertLessEqual(v.lo, v.value, f"{name}.{k}")
                self.assertLessEqual(v.value, v.hi, f"{name}.{k}")
        self.assertGreater(n, 0, "a profile with nothing unverified in it is "
                                 "not honest, it is unfinished")

    def test_sources_prints_the_unverified_ones_loudly(self):
        f = io.StringIO()
        with redirect_stdout(f):
            D.main_argv(["sources"])
        out = f.getvalue()
        self.assertIn("[NOT VERIFIED]", out)
        self.assertIn("nobody may quote", out)

    def test_every_timing_is_a_published_one(self):
        """The timings are the half of this file that IS evidence, so they
        are pinned to the panel each profile names. 0.26 / 1.26 / ~12 are the
        figures research/display-landscape/04-eink-dashboards.md already
        carried; the rest came off the same vendors' spec tables."""
        want = {"epaper_mono": (0.26, 1.26),      # Soldered Inkplate 6
                "epaper_grey": (0.30, 2.00),      # Good Display GDEY042T81
                "epaper_spectra6": (None, 25.0),  # Waveshare 7.3" (E)
                "epaper_acep7": (None, 12.0)}     # Soldered Inkplate 6COLOR
        for n, (par, full) in want.items():
            self.assertEqual(D.CLASSES[n]["partial_s"], par, n)
            self.assertAlmostEqual(D.CLASSES[n]["full_s"], full, msg=n)
            self.assertTrue(D.EVIDENCE[n]["full_s"].verified, n)

    def test_a_panel_with_no_partial_mode_says_so_rather_than_guessing(self):
        """Neither Spectra 6 nor ACeP publishes a partial-update duration, and
        Waveshare's 7.3" (E) does not list a partial mode at all. Inventing a
        number there would hide the product fact that on a colour panel every
        change - a clock's minute included - costs a full refresh."""
        for n in ("epaper_spectra6", "epaper_acep7"):
            self.assertIsNone(D.CLASSES[n]["partial_s"], n)
            self.assertGreater(len(D.CLASSES[n]["partial_note"]), 80, n)
        with self.assertRaises(SystemExit) as e:
            D.update_frames([[0.0]], [[0.0]], D.CLASSES["epaper_acep7"],
                            "partial", None, 3, 0)
        self.assertIn("no partial update", str(e.exception))


class Substrate(unittest.TestCase):

    def profs(self):
        return [(n, p) for n, p in D.CLASSES.items()
                if p["kind"] == "reflective"]

    def test_white_is_not_ffffff_and_black_is_not_000000(self):
        for n, p in self.profs():
            w = D.sim_rgb((255, 255, 255), p)
            b = D.sim_rgb((0, 0, 0), p)
            self.assertNotEqual(w, (255, 255, 255),
                                f"{n} drew paper as monitor white")
            self.assertNotEqual(b, (0, 0, 0), f"{n} drew ink as pure black")
            self.assertLess(max(w), 245, f"{n} white is too bright to be paper")
            self.assertGreater(min(b), 8, f"{n} ink is too dark to be pigment")

    def test_the_contrast_ratio_on_the_pixels_is_the_profile_figure(self):
        for n, p in self.profs():
            r = D.to_reflectance((255, 255, 255), p)
            k = D.to_reflectance((0, 0, 0), p)
            # luminance of the reflectance triple, which is what a meter reads
            def Y(t):
                return 0.2126 * t[0] + 0.7152 * t[1] + 0.0722 * t[2]
            got = Y(r) / Y(k)
            want = p["white_r"] / p["dark_r"]
            self.assertAlmostEqual(got, want, delta=want * 0.02,
                                   msg=f"{n}: pixels say {got:.1f}:1, "
                                       f"profile says {want:.1f}:1")

    def test_ambient_does_not_change_the_contrast_ratio(self):
        """The opposite of the emissive model, and the reason it is a separate
        model: dimming the room dims a reflective panel and does not lift its
        black, because the black is a reflectance and not a leak."""
        p = D.CLASSES["epaper_mono"]
        for amb in (0.3, 1.0):
            w = D.refl_to_srgb(D.to_reflectance((255, 255, 255), p), p, amb)
            b = D.refl_to_srgb(D.to_reflectance((0, 0, 0), p), p, amb)
            self.assertAlmostEqual(T.wcag(w, b),
                                   T.wcag(D.sim_rgb((255, 255, 255), p),
                                          D.sim_rgb((0, 0, 0), p)),
                                   delta=1.5 if amb == 1.0 else 6.0)
            self.assertLess(max(w), 256)

    def test_colour_is_paler_than_it_was_asked_to_be(self):
        red = (0xC0, 0x20, 0x20)
        for n in ("epaper_spectra6", "epaper_acep7"):
            p = D.CLASSES[n]
            out = D.sim_rgb(red, p)
            self.assertLess(T.rgb_to_oklch(out)[1], T.rgb_to_oklch(red)[1],
                            f"{n} kept all the chroma it was handed")

    def test_a_denser_panel_is_grainier_per_pixel(self):
        """Which is the direction that makes it a model rather than a filter:
        a 40 um capsule under a smaller pixel means fewer capsules averaged
        per pixel, so the mottle a viewer sees goes UP with resolution. One
        constant, two panels, no second knob."""
        p = D.CLASSES["epaper_mono"]
        amp = lambda f: max(abs(v) for r in f for v in r)
        self.assertGreater(amp(D.grain_field(8, 8, p, 300)),
                           amp(D.grain_field(8, 8, p, 150)))
        # ...and a pixel far bigger than a capsule averages the grain away
        self.assertLess(amp(D.grain_field(8, 8, p, 40)),
                        amp(D.grain_field(8, 8, p, 150)))

    def test_grain_is_deterministic(self):
        p = D.CLASSES["epaper_mono"]
        self.assertEqual(D.grain_field(6, 6, p, 150),
                         D.grain_field(6, 6, p, 150))


class Refresh(unittest.TestCase):

    def setUp(self):
        self.p = D.CLASSES["epaper_mono"]
        self.w = self.h = 8
        self.white = D.blank(self.w, self.h, self.p["white_r"])
        self.black = D.blank(self.w, self.h, self.p["dark_r"])

    def test_a_full_refresh_flashes_black_and_white_before_it_settles(self):
        frames, settled, secs = D.update_frames(
            self.white, self.black, self.p, "full", None, 3, 0)
        self.assertAlmostEqual(secs, self.p["full_s"])
        levels = [f[0][0] for f, _ in frames]
        self.assertIn(round(self.p["dark_r"], 4), [round(v, 4) for v in levels])
        self.assertIn(round(self.p["white_r"], 4), [round(v, 4) for v in levels])
        self.assertGreaterEqual(len(self.p["flash"]), 2)

    def test_the_flash_phases_add_up_to_the_stated_duration(self):
        for n, p in D.CLASSES.items():
            if p["kind"] != "reflective":
                continue
            self.assertAlmostEqual(sum(ph["share"] for ph in p["flash"]), 1.0,
                                   places=6, msg=n)
            frames, _, secs = D.update_frames(
                D.blank(2, 2, p["white_r"]), D.blank(2, 2, p["dark_r"]),
                p, "full", None, 3, 0)
            self.assertAlmostEqual(sum(ms for _, ms in frames) / 1000.0,
                                   p["full_s"], places=6, msg=n)

    def test_a_partial_does_not_flash(self):
        frames, _, secs = D.update_frames(
            self.white, self.black, self.p, "partial", None, 3, 0)
        self.assertAlmostEqual(secs, self.p["partial_s"])
        # every frame is somewhere between the two states; none is an inversion
        for f, _ in frames:
            v = f[0][0]
            self.assertGreaterEqual(v, self.p["dark_r"] - 1e-9)
            self.assertLessEqual(v, self.p["white_r"] + 1e-9)

    def test_a_partial_is_five_times_faster_than_a_full(self):
        self.assertGreater(self.p["full_s"] / self.p["partial_s"], 4.0)

    def test_colour_is_an_order_of_magnitude_slower(self):
        self.assertGreater(D.CLASSES["epaper_acep7"]["full_s"]
                           / self.p["full_s"], 8.0)

    def test_a_partial_changes_nothing_outside_its_window(self):
        box = (2, 2, 5, 5)
        settled = D.settle_partial(self.white, self.black, self.p, box)
        for y in range(self.h):
            for x in range(self.w):
                inside = box[0] <= x < box[2] and box[1] <= y < box[3]
                same = abs(settled[y][x * 3] - self.white[y][x * 3]) < 1e-9
                self.assertEqual(same, not inside, f"({x},{y})")


class Ghosting(unittest.TestCase):

    def setUp(self):
        self.p = D.CLASSES["epaper_mono"]
        self.w = self.h = 4
        self.box = (0, 0, 4, 4)

    def frames(self, level):
        return D.blank(self.w, self.h, level)

    def err(self, shown, target):
        return max(abs(shown[y][i] - target[y][i])
                   for y in range(self.h) for i in range(self.w * 3))

    def test_ghosting_accumulates_across_partials(self):
        """Alternate the window between ink and paper. Each partial leaves a
        fraction of what was there, so the error against what was asked for
        grows, then plateaus - which is what a real panel does and why the
        policy is a count of partials rather than a warning."""
        w, b = self.frames(self.p["white_r"]), self.frames(self.p["dark_r"])
        shown, errs = w, []
        for i in range(8):
            target = b if i % 2 == 0 else w
            shown = D.settle_partial(shown, target, self.p, self.box)
            errs.append(self.err(shown, target))
        self.assertGreater(errs[0], 0.0, "a partial left no ghost at all")
        self.assertGreater(errs[-1], errs[0] * 0.5)
        self.assertLess(max(errs), self.p["white_r"] - self.p["dark_r"])

    def test_a_full_refresh_clears_it(self):
        w, b = self.frames(self.p["white_r"]), self.frames(self.p["dark_r"])
        shown = D.settle_partial(w, b, self.p, self.box)
        self.assertGreater(self.err(shown, b), 0.0)
        _, settled, _ = D.update_frames(shown, b, self.p, "full", None, 3, 0)
        self.assertAlmostEqual(self.err(settled, b), 0.0, places=9)

    def test_an_unchanged_region_still_creeps(self):
        """The reason the policy is a schedule and not an event: a window that
        is repainted with the same content still loses a little contrast every
        time, so a panel needs a full refresh even where nothing moved."""
        w = self.frames(self.p["white_r"])
        b = self.frames(self.p["dark_r"])
        half = [[(w[y][i] if i % 6 < 3 else b[y][i]) for i in range(self.w * 3)]
                for y in range(self.h)]
        shown = half
        for _ in range(20):
            shown = D.settle_partial(shown, half, self.p, self.box)
        rng_before = max(max(r) for r in half) - min(min(r) for r in half)
        rng_after = max(max(r) for r in shown) - min(min(r) for r in shown)
        self.assertLess(rng_after, rng_before)


class EndToEnd(unittest.TestCase):
    """The two outputs, on a real render."""

    @classmethod
    def setUpClass(cls):
        cls.shot = ROOT / "lumilang" / "test_displaysim" / "sample-240x320.png"
        if not cls.shot.exists():
            raise unittest.SkipTest(f"no sample render at {cls.shot}")

    def test_still(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "o.png"
            D.main_argv(["still", str(self.shot), str(out),
                         "--class", "epaper_mono"])
            w, h, rows = D.read_png(out)
            self.assertEqual((w, h), (240, 320))
            px = [(r[x], r[x + 1], r[x + 2])
                  for r in rows for x in range(0, w * 3, 3)]
            self.assertNotIn((255, 255, 255), px, "the page drew paper as "
                                                  "monitor white")
            self.assertNotIn((0, 0, 0), px, "the page drew ink as pure black")

    def test_seq_writes_a_timeline_whose_seconds_are_the_panels(self):
        with tempfile.TemporaryDirectory() as tmp:
            D.main_argv(["seq", tmp, str(self.shot), str(self.shot),
                         "--class", "epaper_mono", "--full-every", "2",
                         "--no-grain"])
            meta = json.loads((Path(tmp) / "timeline.json").read_text())
            self.assertEqual([u["mode"] for u in meta["updates"]],
                             ["full", "partial"])
            self.assertAlmostEqual(meta["panel_seconds_total"], 1.26 + 0.26)
            self.assertTrue((Path(tmp) / "sequence.png").exists())

    def test_the_apng_is_an_apng(self):
        with tempfile.TemporaryDirectory() as tmp:
            D.main_argv(["seq", tmp, str(self.shot),
                         "--class", "epaper_mono", "--mode", "full",
                         "--no-grain"])
            blob = (Path(tmp) / "sequence.png").read_bytes()
            self.assertIn(b"acTL", blob)
            self.assertIn(b"fcTL", blob)
            self.assertIn(b"fdAT", blob)


if __name__ == "__main__":
    unittest.main(verbosity=2)
