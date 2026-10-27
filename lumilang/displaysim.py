#!/usr/bin/env python3
"""What the panel does to a render, so "it degrades honestly" is a number.

A design decision made on a 24-bit desktop monitor is a decision about a panel
nobody in this fleet owns. This models what the fleet's glass actually does,
for two families that fail in completely different ways.

**Emissive glass** (`ips`, `tn`, `amoled`) makes light. Three things the cheap
end does to a picture, in the order they matter:

  black lift   a TN panel's black is 0.3-0.5 % of its white, so every near-black
               the token model relies on arrives grey and the bottom of the
               surface ladder closes up. This is the one that decides whether a
               dark direction survives.
  desaturation TN clips and shifts saturated colour off-axis; modelled here as a
               pull toward the pixel's own luminance.
  backlight    scales what is emitted but not the leak, so a low backlight makes
               the black-lift problem worse rather than better.

**Reflective glass** (`epaper_*`) makes no light at all. It returns a fraction
of the light in the room, and every honest thing about it follows from that:

  substrate    white is a reflectance around 0.4, not 1.0, and black is around
               0.03, not 0.0 - a contrast ratio near 15:1 where an IPS panel
               claims 1000:1. Rendered as reflectance rather than as an
               emissive rectangle, so the page cannot draw e-paper glowing.
  grain        a microcapsule layer has particle structure; a pixel is an
               average over some number of capsules, so the mottle a viewer
               sees is the capsule variation divided by sqrt(that number).
  pigment      colour e-paper is subtractive pigment behind a reflector. Every
               colour is pale, and that is the single biggest expectation gap
               between a datasheet's marketing render and a parcel.
  refresh      a partial ("soft") update redraws a window in ~0.26 s with no
               flash and leaves ghosting that accumulates. A full ("hard")
               update runs an inversion sequence - flashing black and white
               before it settles - in ~1.3 s on mono and ~12 s on seven-colour,
               and it is what clears the ghosting. Twelve seconds is not a
               detail, it is a product decision.

THE RULE THIS FILE IS WRITTEN UNDER (BIZ-1: board data is evidence, never a
preference). Every number below is a `Fig`, and a `Fig` carries its source.
`displaysim.py sources` prints that table. A figure nobody published is
declared with `est(lo, hi, why)` and prints as NOT VERIFIED with the range,
because a profile full of plausible invented constants would be worse than no
profile at all - it would be quoted.

    displaysim.py sources [--class C]           the evidence, and what is not
    displaysim.py classes                       what profiles exist
    displaysim.py tokens <direction> <mode> [--class tn|epaper_mono|...]
    displaysim.py still <in.png> <out.png> [--class C]   what it settles to
    displaysim.py png <in.png> <out.png>        (still, under its old name)
    displaysim.py seq <out-dir> <in.png>...     what the update looks like

@req UI-11
"""
import argparse
import json
import math
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import theme as T                                            # noqa: E402


# ------------------------------------------------------------- evidence -----

class Fig:
    """One number, and where it came from.

    `verified` is the whole point. A Fig built by `fig()` is something someone
    published and this file quotes; a Fig built by `est()` is something nobody
    published, and it carries a range and the reasoning instead of pretending
    to a single confident value. Both print. Only one of them may be quoted.
    """
    __slots__ = ("value", "src", "verified", "lo", "hi", "note")

    def __init__(self, value, src, verified=True, lo=None, hi=None, note=""):
        self.value, self.src, self.verified = value, src, verified
        self.lo, self.hi, self.note = lo, hi, note

    def __repr__(self):
        return f"Fig({self.value!r}, verified={self.verified})"

    def range_str(self):
        if self.verified:
            return f"{self.value:g}"
        return f"{self.value:g}  (believed {self.lo:g}..{self.hi:g})"


def fig(value, src, note=""):
    """A published figure. `src` must identify the document, not a vibe."""
    return Fig(value, src, True, note=note)


def est(lo, hi, why, value=None):
    """A figure nobody published. Prints as NOT VERIFIED with its range.

    The value used for computation is the midpoint unless a reason is given to
    pick otherwise; the range is the honest answer and the midpoint is only
    what the arithmetic has to do with it.
    """
    return Fig((lo + hi) / 2 if value is None else value, why, False, lo, hi)


# ------------------------------------------------------------- profiles -----
# A profile is A PANEL SOMEBODY SELLS, not an average of a display class. That
# is deliberate: "e-paper" has no datasheet, an Inkplate 6 does, and a figure
# that belongs to a named part can be checked by anyone who buys one. Where the
# named part's vendor publishes nothing - which is most of the optics - the
# figure says NOT VERIFIED and carries the range instead.
#
# What could not be sourced, after a full pass over E Ink's own brand pages,
# Good Display's product pages, Waveshare's wikis, Soldered's product pages,
# the Nature paper the whole technology comes from, GxEPD2, epdiy and ESPHome:
#
#   * ANY reflectance percentage, for any generation, mono or colour. E Ink's
#     public pages carry no percentage at all; a regex over the Carta,
#     Spectra 6, Gallery and Kaleido brand pages returns nothing.
#   * A contrast ratio for any MONO generation. The "15:1 for Carta" that this
#     project and issue #53 both quote could not be traced to a primary source.
#     The only contrast ratio E Ink publishes anywhere is 30:1, and it is for a
#     COLOUR panel - see epaper_spectra6's note, because that is backwards from
#     what everyone expects and it is not this file's job to hide it.
#   * Any numeric ghost residual. Not one vendor, library or paper puts a
#     number on it; they all describe it and then tell you to full-refresh.
#   * Any mottle / non-uniformity figure.
#   * The phase count of a full-refresh waveform for any named controller.
#
# So the substrate optics here are almost entirely unverified, and the timings
# are almost entirely verified. That asymmetry is the honest state of the
# evidence and the report says so rather than smoothing it over.

_PAPER = ("A white sheet's diffuse reflectance is conventionally 0.80-0.90; "
          "the user's statement in issue #53 is that e-paper white is "
          "'roughly a third to a half of a white sheet', which is 0.28-0.43. "
          "That is a stated expectation, not a measurement: NO VENDOR "
          "PUBLISHES A REFLECTANCE FIGURE. Checked E Ink's Carta, Spectra 6, "
          "Gallery and Kaleido brand pages (eink.com/brand) - they carry no "
          "percentage of any kind - and 16 Good Display mono product pages, "
          "which carry 'Pure reflection' and 'high contrast ratio' and no "
          "numbers. The value used is the midpoint of the user's range.")

_MONO_CR = ("NOT PUBLISHED BY ANYONE. E Ink's public pages give no contrast "
            "ratio for any mono generation; the ~15:1 for Carta that issue "
            "#53 and research/decisions.md both quote could not be traced to "
            "a primary source in a full pass over eink.com, Good Display and "
            "Waveshare. Earlier Pearl-generation panels are commonly "
            "discussed at 10:1, hence the bottom of the range. The VALUE is "
            "15 rather than the midpoint for one reason only: it is the "
            "figure this project already carries, and a simulator that "
            "silently disagreed with the design record would be the worse of "
            "the two errors. It is not evidence, and it is marked.")

_LAMBERT = ("Comiskey, Albert, Yoshizawa & Jacobson, 'An electrophoretic ink "
            "for all-printed reflective electronic displays', Nature 394, "
            "253-255 (1998), nature.com/articles/28349 - the paper the "
            "technology comes from: 'capsule diameter of 40 +/- 10 um' in a "
            "'200-um-thick film', with a 'near-lambertian viewing "
            "characteristic'. The lambertian part is why this file models the "
            "panel as a diffuse reflector and not as a light source.")

_GHOST = ("NO SOURCE PUTS A NUMBER ON THIS. Waveshare's e-Paper wiki FAQ "
          "describes it and stops: 'Partial refresh: the e-paper screen has "
          "no flickering effect during refreshing. Users who use partial "
          "flashing should pay attention to performing a full flashing "
          "operation to remove the ghosting after refreshing several times, "
          "otherwise the ghosting problem will become more and more serious, "
          "or even damage the screen.' GxEPD2 says 'all differential refresh "
          "waveforms are a compromise (ghosting, big font use)'. The range is "
          "INFERRED from a sourced constant instead: ESPHome's inkplate6 "
          "component defaults full_update_every to 10 "
          "(esphome.io/components/display/inkplate6.html), so ten partials "
          "must still leave a legible screen. Under D = T + r(D_prev - T), "
          "alternating content settles at a ghost of r/(1+r) of the band - "
          "2% at r=0.02, 11% at r=0.12. Below the range it would be "
          "invisible and nobody would have written full_update_every; above "
          "it, ten partials would be unreadable and the default would be "
          "lower. This is the single number a measurement would most improve.")


def _profiles():
    P = {}

    P["ips"] = dict(
        _title="a good backlit panel, as the reference",
        kind="emissive",
        black=fig(0.0010, "Carried unchanged from lumilang/vivid/displaysim.py "
                          "at 223e1cf, where it is the stated reference "
                          "against which the TN black lift is quoted. "
                          "research/decisions.md section 7 and issue #41 are "
                          "where the measured ones come from."),
        sat=fig(1.00, "As above: the reference keeps all of its chroma by "
                      "definition, because it is what the others lose "
                      "chroma against."))

    P["tn"] = dict(
        _title="a cheap TN panel, the bottom of the backlit fleet",
        kind="emissive",
        black=fig(0.0040, "Carried unchanged from lumilang/vivid/displaysim.py "
                          "at 223e1cf: 'a TN panel's black is 0.3-0.5 % of "
                          "its white'. research/vivid.md section 5 computes "
                          "every direction's TN robustness with this exact "
                          "value, so it is pinned by test_displaysim.py."),
        sat=fig(0.80, "As above, and for the same reason: moving it "
                      "invalidates research/vivid.md's published figures."))

    P["tn_bad"] = dict(
        _title="the bad end of the same TN part",
        kind="emissive",
        black=fig(0.0050, "The top of the 0.3-0.5 % range in "
                          "lumilang/vivid/displaysim.py at 223e1cf, carried "
                          "unchanged."),
        sat=fig(0.72, "Carried unchanged from 223e1cf."))

    P["amoled"] = dict(
        _title="AMOLED: a pixel that is off is off",
        kind="emissive",
        black=fig(0.0000, "Carried unchanged from 223e1cf. An unlit OLED "
                          "emits nothing, which is the one panel property in "
                          "this table that needs no datasheet."),
        sat=fig(1.00, "Carried unchanged from 223e1cf."))

    # ---------------------------------------------------------- reflective --

    P["epaper_mono"] = dict(
        _title="Soldered Inkplate 6 - 6\", 800x600, 1-bit mono",
        _panel="Soldered Inkplate 6 (soldered.com/products/inkplate-6)",
        kind="reflective", theme_display="mono",
        white_r=est(0.28, 0.43, _PAPER),
        contrast=est(10.0, 16.0, _MONO_CR, value=15.0),
        chroma_keep=fig(0.0, "A 1-bit panel has two states and neither is "
                             "coloured. Nothing to keep, and no figure needed."),
        warm=est(0.04, 0.16,
                 "The user's statement in issue #53: the ground 'reads as a "
                 "light warm grey'. No vendor publishes a white-point "
                 "chromaticity for an EPD film, and the Nature paper gives "
                 "none either. Modelled as a fraction taken off the blue "
                 "channel (and a third of that off green); the range is set "
                 "so the cast is visible on a large flat area and invisible "
                 "under text, which is what 'reads as warm' means. Pure "
                 "guess inside a stated range."),
        capsule_um=fig(40.0, _LAMBERT, note="+/- 10 um in the source"),
        capsule_sigma=est(0.03, 0.15,
                          "Per-capsule reflectance spread. NOT PUBLISHED - no "
                          "vendor datasheet or paper found carries a mottle "
                          "or non-uniformity figure. What IS sourced is the "
                          "geometry that turns it into what a viewer sees: a "
                          "40 um capsule under a 153 um pixel means each "
                          "pixel averages about 15 capsules, so the visible "
                          "amplitude is this divided by sqrt(15). At the "
                          "midpoint that is 2.3 % reflectance, about 7 % of "
                          "the band. Use --no-grain for any check that must "
                          "not depend on an unverified constant."),
        dpi=fig(166.0, "800x600 over a 6\" diagonal = 1000 px / 6 in "
                       "(soldered.com/products/inkplate-6). Only used to "
                       "decide how many capsules a pixel averages."),
        partial_s=fig(0.26, "soldered.com/products/inkplate-6: 'a refresh "
                            "rate of 1.26s, partial update 0.26s'. Also the "
                            "figure in research/display-landscape/"
                            "04-eink-dashboards.md.",
                      note="Panel-specific, not a class constant: Good "
                           "Display publishes 0.3 s partial for GDEY042T81 "
                           "and 0.42 s for GDEY0426T82. Same order, "
                           "different parts."),
        full_s=fig(1.26, "soldered.com/products/inkplate-6, as above, and "
                         "research/display-landscape/04-eink-dashboards.md.",
                   note="The FAST end of what is sold. Good Display "
                        "publishes 2 s full refresh for GDEY042T81 and 3.5 s "
                        "for GDEY0426T82. A dashboard built to 1.26 s is "
                        "built to the best mono panel in the survey."),
        flash_phases=est(2, 6,
                         "NOT VERIFIED for any named controller. Waveshare's "
                         "wiki FAQ: 'Full refresh: the e-paper screen will "
                         "flicker several times during refreshing (the "
                         "flickering times depend on the refresh time), and "
                         "the flicker is to remove the ghosting'. "
                         "essentialscrap.com/eink/waveforms.html confirms the "
                         "pixel encoding a full update drives through "
                         "(01 = draw black, 10 = draw white) but states no "
                         "phase count. Three is the middle of what a person "
                         "reports seeing. The DURATION is verified; only the "
                         "shape inside it is not.", value=3),
        ghost_retain=est(0.02, 0.12, _GHOST, value=0.07),
        ghost_creep=est(0.0, 0.02,
                        "Contrast lost per partial even where nothing "
                        "changed - the reason a full refresh is a schedule "
                        "and not an event. Sourced only as an instruction: "
                        "Waveshare's wiki FAQ says 'it is recommended that "
                        "customers update the display screen at least every "
                        "24 hours' and that the refresh interval should be "
                        "'at least 180 seconds', neither of which is "
                        "conditional on the content changing. No magnitude "
                        "is published anywhere. At the midpoint, ten "
                        "partials cost about 5 % of the window's contrast, "
                        "which is why a policy of ten is survivable; at the "
                        "top of the range it is 18 % and it would not be.",
                        value=0.01))

    P["epaper_grey"] = dict(
        _title="Good Display GDEY042T81 - 4.2\", 400x300, 4-level grey",
        _panel="Good Display GDEY042T81 (good-display.com/product/386.html)",
        kind="reflective", theme_display="grey",
        white_r=est(0.28, 0.43, _PAPER),
        contrast=est(10.0, 16.0, _MONO_CR, value=15.0),
        chroma_keep=fig(0.0, "A grey panel has no coloured pigment. The "
                             "renderer has already derived the tokens with "
                             "no hue (lumilang/theme.json 'grey'); this only "
                             "has to not put any back."),
        warm=est(0.04, 0.16, "The user's 'light warm grey' in issue #53, "
                             "unchanged: no vendor publishes a white-point "
                             "chromaticity for an EPD film, and this is the "
                             "same microcapsule substrate as epaper_mono, so "
                             "it is the same guess in the same range."),
        capsule_um=fig(40.0, _LAMBERT, note="+/- 10 um in the source"),
        capsule_sigma=est(0.03, 0.15, "Per-capsule reflectance spread; no vendor "
                                      "datasheet or paper found publishes a "
                                      "mottle figure. Louder here, because a "
                                      "212 um pixel "
                                      "averages about 28 capsules and a "
                                      "4-level ladder has a third of the "
                                      "room a 1-bit panel needs."),
        dpi=fig(119.05, "good-display.com/product/386.html states 119.05 PPI "
                        "and a 0.212 x 0.212 mm pixel pitch."),
        partial_s=fig(0.30, "good-display.com/product/386.html: 'Partial "
                            "refresh for 0.3s'."),
        full_s=fig(2.00, "good-display.com/product/386.html: 'Full refresh "
                         "for 2s'; the same page gives '4 grayscale refresh "
                         "for 2s', so grey costs no extra time on this part, "
                         "and 'Fast refresh for 1.5s' for the reduced-"
                         "flashing waveform this model does not carry."),
        flash_phases=est(2, 6, "As epaper_mono: unverified shape, verified "
                               "duration.", value=3),
        ghost_retain=est(0.02, 0.12, _GHOST, value=0.07),
        ghost_creep=est(0.0, 0.02,
                        "Contrast lost per partial even where nothing "
                        "changed, exactly as epaper_mono: sourced only as "
                        "Waveshare's instruction to full-refresh 'at least "
                        "every 24 hours' regardless of content, with no "
                        "magnitude published anywhere.", value=0.01))

    P["epaper_spectra6"] = dict(
        _title="Waveshare 7.3\" e-Paper HAT (E) - Spectra 6, 800x480, 6 inks",
        _panel="Waveshare 7.3inch e-Paper HAT (E) "
               "(waveshare.com/wiki/7.3inch_e-Paper_HAT_(E)_Manual)",
        kind="reflective", theme_display="palette", theme_palette="spectra6",
        white_r=est(0.20, 0.35,
                    "Lower than mono's range and for a stated reason: E Ink's "
                    "Gallery page says the colour is made 'using only four "
                    "colored particles' with no colour filter array, so the "
                    "white state is a pigment stack rather than a "
                    "two-particle one and cannot return more light than the "
                    "mono film it is built from. No figure is published for "
                    "any colour generation. The top of this range is the "
                    "bottom of mono's; the bottom is a guess."),
        contrast=fig(30.0, "eink.com/brand/detail/Spectra6: 'Typical "
                           "contrast ratio: 30:1 (Depending on panel size)', "
                           "repeated in eink.com's Display Week 2024 press "
                           "release.",
                     note="READ THIS BEFORE QUOTING IT. This is the ONLY "
                          "contrast ratio E Ink publishes anywhere, and it "
                          "is for a colour panel, while they publish nothing "
                          "at all for mono. Taken at face value it makes "
                          "this profile's black DARKER than the mono "
                          "profile's, which nobody believes and which this "
                          "file does not attempt to fix by moving the "
                          "published number. What makes colour e-paper look "
                          "the way it looks here is chroma_keep and the "
                          "white_r ceiling, not this; and the honest summary "
                          "is that the mono figure is the one that is "
                          "missing, not that this one is wrong."),
        chroma_keep=est(0.35, 0.65,
                        "How much of the asked-for chroma a subtractive "
                        "pigment stack behind a reflector actually returns. "
                        "NOT PUBLISHED IN ANY FORM. E Ink advertises a "
                        "'60,000 color gamut' "
                        "(eink.com/brand/detail/Spectra6) - a count of "
                        "addressable combinations, not a gamut area: no "
                        "%sRGB, no %NTSC, no L*a*b* primaries. Note that "
                        "most of the paleness in this profile's output comes "
                        "from the reflectance ceiling above, which is "
                        "geometry, not from this constant; turning it to 1.0 "
                        "changes the result much less than it looks like it "
                        "should, which is the point."),
        warm=est(0.04, 0.16, "The user's 'light warm grey' in issue #53; no "
                             "published white point for any EPD film, colour "
                             "or mono. Weaker here than on a mono panel, "
                             "because a coloured ink layer has its own cast "
                             "and nothing is published about that either."),
        capsule_um=fig(40.0, _LAMBERT, note="+/- 10 um in the source; the "
                                            "figure is for the 1998 mono "
                                            "film, and a four-particle "
                                            "capsule is not obviously the "
                                            "same size. Unverified for "
                                            "colour."),
        capsule_sigma=est(0.03, 0.15, "Per-capsule reflectance spread; nothing "
                                      "published for mono and less than "
                                      "nothing for colour, where even the "
                                      "capsule size is only assumed."),
        dpi=fig(128.0, "800x480 over a 7.3\" diagonal = 933 px / 7.3 in "
                       "(waveshare.com/wiki/7.3inch_e-Paper_HAT_(E)_Manual). "
                       "E Ink quotes 'Up to 200 pixels per inch' for the "
                       "Spectra 6 film, so denser parts exist."),
        partial_s=None,
        _partial_note=(
            "THIS PANEL HAS NO PARTIAL UPDATE, and that is a product fact, "
            "not a missing measurement. Waveshare's spec table for the 7.3\" "
            "(E) lists 'Grey scale 2' and one refresh time and no partial "
            "mode. Soldered advertise a 'Sparkle' partial on the Inkplate 13 "
            "Spectra and publish no duration for it, so this file refuses to "
            "invent one. Consequence: on this panel every change - a clock's "
            "minute included - costs a full refresh."),
        full_s=fig(25.0, "waveshare.com/wiki/7.3inch_e-Paper_HAT_(E)_Manual "
                         "spec table: 'Refresh time 25 s', with the page's "
                         "own caveat that 'the refresh time is the "
                         "experimental results, the actual refresh time will "
                         "have errors'.",
                   note="Independently, Soldered publish 'A full-screen "
                        "refresh takes around 19 seconds' for the Inkplate 13 "
                        "Spectra (13.3\", also Spectra 6). So Spectra 6 is "
                        "19-25 s - TWICE the ~12 s that "
                        "research/display-landscape/04-eink-dashboards.md "
                        "carries for seven-colour, which is the older ACeP "
                        "part. The record's 12 s is not the worst case."),
        flash_phases=est(2, 6,
                         "As mono, and weaker: a six-ink waveform is not a "
                         "black/white inversion at all, it cycles pigments. "
                         "Modelled as inversions because that is what a "
                         "viewer sees and because no phase structure is "
                         "published for any colour controller. The 25 s is "
                         "the part to trust.", value=4),
        ghost_retain=est(0.02, 0.12, _GHOST + " Unused while this panel has "
                                              "no partial mode; kept so the "
                                              "profile shape is uniform.",
                         value=0.07),
        ghost_creep=est(0.0, 0.02,
                        "Contrast lost per partial where nothing changed; "
                        "no magnitude published anywhere, and unused on "
                        "this panel because it has no partial mode. Kept so "
                        "every reflective profile has the same shape.",
                        value=0.01))

    P["epaper_acep7"] = dict(
        _title="Soldered Inkplate 6COLOR - ACeP, 600x448, 7 inks",
        _panel="Soldered Inkplate 6COLOR "
               "(soldered.com/products/inkplate-6color)",
        kind="reflective", theme_display="palette", theme_palette="acep7",
        white_r=est(0.18, 0.32,
                    "Lower again than Spectra 6's range: ACeP is the earlier "
                    "generation of the same four-particle subtractive idea "
                    "(eink.com/brand/detail/Gallery: 'the ink can produce "
                    "full color at every pixel, without the use of a color "
                    "filter array... using only four colored particles'), "
                    "and it is the part the 2021-era reviews describe as "
                    "washed out. No figure published, for reflectance or for "
                    "anything else optical."),
        contrast=est(8.0, 20.0,
                     "NOT PUBLISHED. E Ink's Gallery page carries no "
                     "contrast ratio, no reflectance and no gamut figure of "
                     "any kind. The range is bounded below by 'it is still a "
                     "usable display' and above by Spectra 6's published "
                     "30:1, which is the generation after this one and is "
                     "marketed as the improvement."),
        chroma_keep=est(0.25, 0.55,
                        "Paler than Spectra 6 for the same reason its "
                        "successor exists. Unpublished, in every form: "
                        "unlike Spectra 6 there is not even a colour count "
                        "on E Ink's page."),
        warm=est(0.04, 0.16, "The user's 'light warm grey' in issue #53; no "
                             "published white point for any EPD film. As on "
                             "Spectra 6, a four-particle stack has its own "
                             "cast and nothing is published about it."),
        capsule_um=fig(40.0, _LAMBERT, note="mono film figure; unverified "
                                            "for a four-particle capsule."),
        capsule_sigma=est(0.03, 0.15, "Per-capsule reflectance spread; nothing "
                                      "published for mono and less than "
                                      "nothing for colour, where even the "
                                      "capsule size is only assumed."),
        dpi=fig(128.0, "600x448 over a 5.85\" diagonal = 748 px / 5.85 in "
                       "(soldered.com/products/inkplate-6color)."),
        partial_s=None,
        _partial_note=(
            "NO PARTIAL UPDATE. Soldered's page for the 6COLOR lists one "
            "figure, 'Screen Refresh: Approximately 12 seconds', and no "
            "partial mode; ACeP drives four pigments through a long waveform "
            "and there is nothing to do a window with. Every change on this "
            "panel is twelve seconds of flashing."),
        full_s=fig(12.0, "soldered.com/products/inkplate-6color: 'Screen "
                         "Refresh: Approximately 12 seconds'. Also the "
                         "figure in research/display-landscape/"
                         "04-eink-dashboards.md, which adds that TRMNL "
                         "discounts colour battery estimates by ~30 %."),
        flash_phases=est(2, 6, "As epaper_spectra6: the duration is "
                               "published, the shape is not.", value=4),
        ghost_retain=est(0.02, 0.12, _GHOST + " Unused: no partial mode.",
                         value=0.07),
        ghost_creep=est(0.0, 0.02,
                        "Contrast lost per partial where nothing changed; "
                        "no magnitude published anywhere, and unused on "
                        "this panel because it has no partial mode. Kept so "
                        "every reflective profile has the same shape.",
                        value=0.01))

    return P


EVIDENCE = _profiles()


def _runtime(name, ev):
    """The evidence table, flattened to the numbers the model runs on.

    Two derived things live here rather than in the table, because they are
    arithmetic on figures and not figures themselves: the dark-state
    reflectance (white over contrast, so the profile states the ratio someone
    published rather than two numbers nobody did) and the flash phase list
    (alternating inversions, then the image).
    """
    p = {k: (v.value if isinstance(v, Fig) else v)
         for k, v in ev.items() if not k.startswith("_")}
    p["_title"] = ev["_title"]
    if p["kind"] != "reflective":
        return p
    p["dark_r"] = p["white_r"] / p["contrast"]
    w = p.pop("warm")
    p["white_tint"] = (1.0, 1.0 - 0.35 * w, 1.0 - w)
    n = int(p.pop("flash_phases"))
    share = 1.0 / (n + 1)
    p["flash"] = ([{"to": "black" if i % 2 == 0 else "white", "share": share}
                   for i in range(n)] + [{"to": "target", "share": share}])
    p["partial_note"] = ev.get("_partial_note", "")
    p["panel"] = ev.get("_panel", "")
    return p


CLASSES = {k: _runtime(k, v) for k, v in EVIDENCE.items()}


# ---------------------------------------------------------------- PNG I/O ---
# Hand-rolled because the lab has no Pillow and this is 60 lines. Read is
# 8-bit RGB only, which is what `harness.py render` writes.

def _png_inflate(data):
    """(width, height, the filtered scanlines) of an 8-bit RGB PNG held in `data`."""
    offset, image_data = 8, b""
    while offset < len(data):
        length = struct.unpack(">I", data[offset:offset + 4])[0]
        kind = data[offset + 4:offset + 8]
        body = data[offset + 8:offset + 8 + length]
        if kind == b"IHDR":
            width, height, depth, colour_type = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and colour_type == 2, "8-bit RGB only"
        elif kind == b"IDAT":
            image_data += body
        elif kind == b"IEND":
            break
        offset += 12 + length
    raw = zlib.decompress(image_data)
    return width, height, raw


def _nearest(left, up, up_left):
    """PNG's Paeth predictor: whichever neighbour lies nearest left + up - up_left."""
    estimate = left + up - up_left
    distance_left, distance_up, distance_corner = abs(estimate - left), abs(estimate - up), abs(estimate - up_left)
    return left if (distance_left <= distance_up and distance_left <= distance_corner) else (up if distance_up <= distance_corner else up_left)


def _unfilter_row(filter_type, line, above, stride):
    """`line` with PNG filter `filter_type` undone, in place, against the row `above`."""
    if filter_type == 1:
        for x in range(3, stride):
            line[x] = (line[x] + line[x - 3]) & 255
    elif filter_type == 2:
        for x in range(stride):
            line[x] = (line[x] + above[x]) & 255
    elif filter_type == 3:
        for x in range(stride):
            left = line[x - 3] if x >= 3 else 0
            line[x] = (line[x] + ((left + above[x]) >> 1)) & 255
    elif filter_type == 4:
        for x in range(stride):
            left = line[x - 3] if x >= 3 else 0
            up_left = above[x - 3] if x >= 3 else 0
            line[x] = (line[x] + _nearest(left, above[x], up_left)) & 255


def read_png(path):
    width, height, raw = _png_inflate(Path(path).read_bytes())
    stride, rows, above, offset = width * 3, [], bytearray(width * 3), 0
    for _ in range(height):
        filter_type = raw[offset]; offset += 1
        line = bytearray(raw[offset:offset + stride]); offset += stride
        _unfilter_row(filter_type, line, above, stride)
        rows.append(bytearray(line)); above = line
    return width, height, rows


def _chunk(t, b):
    c = t + b
    return struct.pack(">I", len(b)) + c + struct.pack(">I", zlib.crc32(c))


def write_png(path, w, h, rows):
    raw = b"".join(b"\0" + bytes(r) for r in rows)
    Path(path).write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + _chunk(b"IDAT", zlib.compress(raw, 6))
        + _chunk(b"IEND", b""))


def write_apng(path, w, h, frames, plays=0):
    """One file that plays the update at its real duration.

    `frames` is a list of (rows, milliseconds). APNG rather than a directory of
    stills plus a JSON of delays because the whole claim being made is about
    time: "twelve seconds" is only true if the thing you watch takes twelve
    seconds. The JSON timeline is written alongside anyway, for the browser
    page, which will want the frames rather than the container.

    Delays are exact: APNG carries a rational num/den, so den=1000 makes a
    delay of 260 ms exactly 260 ms and not 26/100 rounded.
    """
    out = [b"\x89PNG\r\n\x1a\n",
           _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)),
           _chunk(b"acTL", struct.pack(">II", len(frames), plays))]
    seq = 0
    for n, (rows, ms) in enumerate(frames):
        raw = zlib.compress(b"".join(b"\0" + bytes(r) for r in rows), 6)
        out.append(_chunk(b"fcTL", struct.pack(
            ">IIIIIHHBB", seq, w, h, 0, 0, int(round(ms)), 1000, 0, 0)))
        seq += 1
        if n == 0:
            out.append(_chunk(b"IDAT", raw))
        else:
            out.append(_chunk(b"fdAT", struct.pack(">I", seq) + raw))
            seq += 1
    out.append(_chunk(b"IEND", b""))
    Path(path).write_bytes(b"".join(out))


# ------------------------------------------------------- the emissive model --
# Unchanged. `tokens --class tn` and `png --class tn` produce byte-identical
# output to the version of this file that lived in lumilang/vivid/, and
# test_displaysim.py pins that.

def sim_rgb(rgb, prof, ambient=1.0):
    if prof["kind"] == "reflective":
        return refl_to_srgb(to_reflectance(rgb, prof), prof, ambient)
    lin = [T.srgb_to_lin(v / 255) for v in rgb]
    y = 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]
    lin = [y + (v - y) * prof["sat"] for v in lin]
    b = prof["black"]
    lin = [b + (1 - b) * v for v in lin]
    return tuple(round(min(1, max(0, T.lin_to_srgb(v))) * 255) for v in lin)


# ----------------------------------------------------- the reflective model --
# Reflectance, not brightness. A reflective panel returns a fraction of the
# light that falls on it, so 1.0 here means "a perfect diffuse white sheet in
# this room" and the panel's white is whatever fraction of that the substrate
# manages. Everything else - the contrast ratio, the absence of glow, why a
# front light exists, why colour is pale - is that one sentence.

def to_reflectance(rgb, prof):
    """Rendered colour -> what the substrate returns, per channel.

    Three steps, each of which is a stated physical claim:

    1. CHROMA. Colour e-paper is subtractive pigment behind a reflective
       layer, so it cannot reach the chroma the renderer asked for. Modelled
       as a scale on OKLCh chroma - `chroma_keep` - which is the same shape as
       the emissive model's `sat` and the same admission: it is a one-number
       stand-in for a gamut, and the gamut is what a measurement would replace
       it with.

    2. LUMINANCE -> REFLECTANCE. The pixel's relative luminance is mapped onto
       the substrate's band, R = dark + (white - dark) * Y. Linear in
       reflectance rather than in code value, because an electrophoretic grey
       is made by how much white pigment sits at the viewing surface and area
       mixing of two reflectances is linear. (A driver's grey-level waveform is
       calibrated to something else; see `grey_linear` in the evidence table.)

    3. WHITE POINT. The white state is not neutral - a microcapsule layer
       reads warm - so the band is tinted by `white_xy`, normalised so the
       brightest channel is the reflectance and the tint only takes away.
    """
    L, C, h = T.rgb_to_oklch(rgb)
    r, g, b = T.oklch_to_rgb(L, C * prof["chroma_keep"], h)
    lin = [T.srgb_to_lin(v / 255) for v in (r, g, b)]
    y = 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]
    R = prof["dark_r"] + (prof["white_r"] - prof["dark_r"]) * y
    if y <= 1e-6:
        chan = [R, R, R]
    else:
        k = R / y
        chan = [v * k for v in lin]
    tint = prof["white_tint"]
    return tuple(c * t for c, t in zip(chan, tint))


def refl_to_srgb(refl, prof, ambient=1.0):
    """Reflectance -> a colour on a backlit monitor.

    The monitor is asked to stand in for the room, so 1.0 reflectance is
    monitor white and the panel's white lands wherever its reflectance puts
    it. That is the whole no-glow claim: nothing here can produce #ffffff for
    a panel whose white reflectance is 0.4, and a page that draws e-paper at
    full brightness is drawing something that does not exist.

    `ambient` is how much light is in the room, relative to the light the
    substrate figures were measured under. It scales what comes back and NOT
    the contrast ratio, because a reflective panel's contrast is a property of
    the film - which is exactly the opposite of the emissive model, where
    turning the backlight down makes the black-lift problem worse.
    """
    return tuple(round(min(1, max(0, T.lin_to_srgb(min(1.0, v * ambient)))) * 255)
                 for v in refl)


def grain_field(w, h, prof, dpi):
    """Per-pixel mottle, as an aggregate of capsules rather than as a texture.

    A capsule is ~40 um across and a pixel at 150 dpi is ~169 um, so a pixel
    averages some tens of capsules and the variation a viewer sees is the
    single-capsule variation divided by sqrt(that count). Doing the division
    rather than picking an amplitude is the difference between a model and a
    filter: at 300 dpi the same substrate is visibly grainier, and this says so
    without a second constant.

    Deterministic (a hash of x,y), so a still is reproducible and a diff of two
    runs is a diff of the model rather than of a PRNG.
    """
    pitch_um = 25400.0 / dpi
    per_px = max(1.0, (pitch_um / prof["capsule_um"]) ** 2)
    amp = prof["capsule_sigma"] / math.sqrt(per_px)
    fld = []
    for y in range(h):
        row = [0.0] * w
        for x in range(w):
            v = (x * 73856093) ^ (y * 19349663)
            v = (v * 2654435761) & 0xFFFFFFFF
            v ^= v >> 15
            row[x] = ((v & 0xFFFF) / 65535.0 - 0.5) * 2.0 * amp
        fld.append(row)
    return fld


# ------------------------------------------------------ frames and updates --

def to_frame(rows, w, h, prof, snap=None):
    """An 8-bit RGB image -> a reflectance frame, via a colour cache."""
    cache = {}
    out = []
    for r in rows:
        line = [0.0] * (w * 3)
        for x in range(0, w * 3, 3):
            k = (r[x], r[x + 1], r[x + 2])
            v = cache.get(k)
            if v is None:
                v = cache[k] = to_reflectance(snap(k) if snap else k, prof)
            line[x], line[x + 1], line[x + 2] = v
        out.append(line)
    return out


def to_rows(frame, prof, ambient=1.0, grain=None):
    """A reflectance frame -> 8-bit RGB, with the grain applied last.

    Last because grain is a property of the substrate and not of the content:
    it is there in the white margin, it is there under the ink, and it does not
    ghost.
    """
    out = []
    for y, line in enumerate(frame):
        g = grain[y] if grain else None
        row = bytearray(len(line))
        for x in range(0, len(line), 3):
            n = g[x // 3] if g else 0.0
            for c in range(3):
                v = (line[x + c] + n) * ambient
                v = 0.0 if v < 0.0 else (1.0 if v > 1.0 else v)
                row[x + c] = round(T.lin_to_srgb(v) * 255)
        out.append(row)
    return out


def blank(w, h, level):
    return [[level] * (w * 3) for _ in range(h)]


def changed_box(a, b, w, h, eps=0.004):
    """The window a renderer would invalidate: where the two frames differ.

    A partial update is only cheap because it is small, and the ghosting it
    leaves is only inside it - so the box is not a cosmetic detail, it is what
    makes the sequence output show ghosting under the minutes of a clock and
    nowhere else.
    """
    x0, y0, x1, y1 = w, h, -1, -1
    for y in range(h):
        ra, rb = a[y], b[y]
        for x in range(w):
            i = x * 3
            if (abs(ra[i] - rb[i]) > eps or abs(ra[i + 1] - rb[i + 1]) > eps
                    or abs(ra[i + 2] - rb[i + 2]) > eps):
                if x < x0: x0 = x
                if x > x1: x1 = x
                if y < y0: y0 = y
                if y > y1: y1 = y
    if x1 < 0:
        return None
    return (x0, y0, x1 + 1, y1 + 1)


def mix(a, b, t, box=None):
    """b blended into a by t, inside box only."""
    out = [list(r) for r in a]
    h = len(a)
    x0, y0, x1, y1 = box if box else (0, 0, len(a[0]) // 3, h)
    for y in range(y0, y1):
        ra, rb, ro = a[y], b[y], out[y]
        for i in range(x0 * 3, x1 * 3):
            ro[i] = ra[i] + (rb[i] - ra[i]) * t
    return out


def settle_partial(shown, target, prof, box):
    """What a partial update actually leaves on the glass.

    D = T + retain * (D_prev - T), inside the window. One parameter, and it
    accumulates by construction: each partial keeps a fraction of the whole
    previous surface, which already held fractions of the ones before it, so a
    clock's minute digit ends up under a stack of decaying earlier digits
    exactly the way a real one does.

    `creep` is the second, separate thing a partial does: it compresses the
    window's contrast slightly toward the window's own mean even where nothing
    changed, which is why a panel needs a full refresh on a schedule and not
    only when the content moves. Both parameters are NOT VERIFIED - see
    `sources` - and creep defaults low enough to be visible only over many
    partials, which is the claim being made about it.
    """
    keep, creep = prof["ghost_retain"], prof["ghost_creep"]
    out = [list(r) for r in shown]
    h = len(shown)
    x0, y0, x1, y1 = box if box else (0, 0, len(shown[0]) // 3, h)
    tot, n = 0.0, 0
    for y in range(y0, y1):
        rt = target[y]
        for i in range(x0 * 3, x1 * 3):
            tot += rt[i]; n += 1
    mean = tot / n if n else 0.0
    for y in range(y0, y1):
        rs, rt, ro = shown[y], target[y], out[y]
        for i in range(x0 * 3, x1 * 3):
            v = rt[i] + keep * (rs[i] - rt[i])
            ro[i] = mean + (v - mean) * (1.0 - creep)
    return out


def update_frames(shown, target, prof, mode, box, steps, hold_ms):
    """(frames, settled, seconds) for one update.

    A frame is (reflectance frame, milliseconds). Phases carry their real
    duration, so an APNG of this plays at the panel's speed - which is the
    entire point of the sequence output. What is NOT real is the dwell between
    updates: `hold_ms` compresses a minute of a clock standing still into
    something watchable, and the JSON timeline records the true cadence beside
    it so nobody reads the compression as a claim.
    """
    if mode == "full":
        secs = prof["full_s"]
        frames = []
        w = len(shown[0]) // 3
        h = len(shown)
        for ph in prof["flash"]:
            ms = secs * ph["share"] * 1000.0
            if ph["to"] == "black":
                f = blank(w, h, prof["dark_r"])
            elif ph["to"] == "white":
                f = blank(w, h, prof["white_r"])
            elif ph["to"] == "half":
                f = mix(blank(w, h, prof["dark_r"]),
                        blank(w, h, prof["white_r"]), 0.5)
            else:
                f = target
            frames.append((f, ms))
        settled = target
        frames.append((settled, hold_ms))
        return frames, settled, secs

    secs = prof["partial_s"]
    if secs is None:
        raise SystemExit(
            "this panel has no partial update, so there is nothing to "
            "animate:\n  " + prof["partial_note"])
    settled = settle_partial(shown, target, prof, box)
    frames = []
    for k in range(1, steps + 1):
        frames.append((mix(shown, settled, k / steps, box),
                       secs * 1000.0 / steps))
    frames.append((settled, hold_ms))
    return frames, settled, secs


# ------------------------------------------------------------------- CLI ----

def profile(name):
    if name not in CLASSES:
        raise SystemExit(f"no such display class: {name}\n"
                         f"have: {', '.join(sorted(CLASSES))}")
    return CLASSES[name]


def dpi_for(prof, override):
    return float(override) if override else float(prof.get("dpi", 150.0))


def snapper_for(prof, override=None):
    """What the panel can physically show.

    Default on for reflective classes, because feeding a 24-bit render to a
    1-bit panel profile and drawing the result is the exact flattery this file
    exists to stop. Off for emissive, where the render already came out of the
    renderer at the panel's depth.
    """
    display = override or prof.get("theme_display")
    if not display or display == "none":
        return None
    return T.snapper(display, prof.get("theme_palette", "bwr"))


def cmd_sources(a):
    """The evidence table. This is the deliverable, not a debug aid."""
    names = [a.cls] if a.cls else sorted(EVIDENCE)
    unver = 0
    for n in names:
        p = EVIDENCE[n]
        print(f"\n{n}  -  {p['_title']}")
        print(f"  {'figure':<16} {'value':<26} source")
        for k, v in p.items():
            if k.startswith("_") or not isinstance(v, Fig):
                continue
            mark = "" if v.verified else "  [NOT VERIFIED]"
            unver += 0 if v.verified else 1
            print(f"  {k:<16} {v.range_str():<26}{mark}")
            for ln in wrap(v.src, 74):
                print(f"      {ln}")
            if v.note:
                for ln in wrap("note: " + v.note, 74):
                    print(f"      {ln}")
    print(f"\n{unver} figure(s) marked NOT VERIFIED. Those are the ones a "
          f"measurement replaces;\nthey are also the ones nobody may quote.")
    return 0


def wrap(s, n):
    out, line = [], ""
    for word in s.split():
        if line and len(line) + 1 + len(word) > n:
            out.append(line); line = word
        else:
            line = f"{line} {word}".strip()
    if line:
        out.append(line)
    return out or [""]


def cmd_classes(a):
    print(f"{'class':<16} {'kind':<11} {'depth':<8} what it is")
    for n in sorted(CLASSES):
        p = CLASSES[n]
        print(f"{n:<16} {p['kind']:<11} {str(p.get('theme_display') or '-'):<8} "
              f"{EVIDENCE[n]['_title']}")
        if p["kind"] == "reflective":
            par = ("no partial mode" if p["partial_s"] is None
                   else f"partial {p['partial_s']:.2f} s")
            print(f"{'':<16} white {p['white_r']:.3f} / dark {p['dark_r']:.3f} "
                  f"= {p['white_r'] / p['dark_r']:.0f}:1   "
                  f"{par} / full {p['full_s']:.2f} s   "
                  f"{p['panel']}")
    return 0


def cmd_tokens(a):
    """The derived token set, graded on the pixels the panel would emit.

    For an emissive class this is what it always was and the output is
    byte-identical. For a reflective one there are two columns, and which one
    the floor is checked against matters:

      room     against a perfect white sheet in the same light. Nothing
               reflective can clear a floor of 75 Lc here - the substrate has
               only 15:1 to give - so failing this is a statement about
               e-paper, not about the theme.
      adapted  against the panel's own white. This is the frame the floors in
               lumilang/theme.json were written in, so it is the one the FAIL
               column uses; the derivation already snapped these tokens to
               what the panel can show, and grading its own work in somebody
               else's white would fail every direction identically and say
               nothing about any of them.
    """
    prof = profile(a.cls)
    display = a.display or prof.get("theme_display") or "colour"
    tok, _ = T.derive(a.direction, a.seed, a.mode, display,
                      prof.get("theme_palette", "bwr"))
    refl = prof["kind"] == "reflective"
    adapt = 1.0 / prof["white_r"] if refl else 1.0
    sim = {k: sim_rgb(v, prof, adapt) for k, v in tok.items()}
    room = {k: sim_rgb(v, prof) for k, v in tok.items()} if refl else None
    if refl:
        print(f"{a.direction}-{a.mode} on class {a.cls} "
              f"(white {prof['white_r']:.3f} / dark {prof['dark_r']:.3f} "
              f"= {prof['white_r'] / prof['dark_r']:.0f}:1, "
              f"chroma x{prof['chroma_keep']})")
        print("pair                                  ideal     room  adapted"
              "    loss")
    else:
        print(f"{a.direction}-{a.mode} on class {a.cls} "
              f"(black {prof['black'] * 100:.2f}% of white, chroma x{prof['sat']})")
        print("pair                                  ideal    simulated   loss")
    fails = 0
    for x, y in T.DATA["pairs"]:
        i, s_ = abs(T.apca(tok[x], tok[y])), abs(T.apca(sim[x], sim[y]))
        fl = T.floors_for(a.mode, display).get(f"{x}/{y}",
             T.floors_for(a.mode, display).get("*", (30, 3.0)))[0]
        mark = "  FAIL" if s_ < fl else ""
        fails += 1 if mark else 0
        if refl:
            r = abs(T.apca(room[x], room[y]))
            print(f"  {x + '/' + y:<34} {i:6.1f}  {r:6.1f}  {s_:6.1f}"
                  f"  {s_ - i:+6.1f}  floor {fl}{mark}")
        else:
            print(f"  {x + '/' + y:<34} {i:6.1f}   {s_:6.1f}   {s_ - i:+6.1f}"
                  f"  floor {fl}{mark}")
    keys = ["bg", "surface_1", "surface_2", "surface_3"]
    for p_, q in zip(keys, keys[1:]):
        di = abs(T.rgb_to_oklch(tok[q])[0] - T.rgb_to_oklch(tok[p_])[0])
        ds = abs(T.rgb_to_oklch(sim[q])[0] - T.rgb_to_oklch(sim[p_])[0])
        print(f"  ladder {p_}->{q:<10} dL {di:.3f} -> {ds:.3f}"
              f"{'  UNDER 0.030' if ds < 0.030 else ''}")
    return 1 if (fails and a.strict) else 0


def cmd_still(a):
    prof = profile(a.cls)
    w, h, rows = read_png(a.src)
    if prof["kind"] == "emissive":
        cache = {}
        for r in rows:
            for x in range(0, len(r), 3):
                k = (r[x], r[x + 1], r[x + 2])
                v = cache.get(k) or cache.setdefault(k, sim_rgb(k, prof))
                r[x], r[x + 1], r[x + 2] = v
        write_png(a.dst, w, h, rows)
        print(f"{a.dst}  class={a.cls}  colours={len(cache)}")
        return 0
    snap = None if a.no_snap else snapper_for(prof, a.display)
    frame = to_frame(rows, w, h, prof, snap)
    grain = None if a.no_grain else grain_field(w, h, prof, dpi_for(prof, a.dpi))
    out = to_rows(frame, prof, a.ambient, grain)
    write_png(a.dst, w, h, out)
    lo = min(min(r) for r in frame)
    hi = max(max(r) for r in frame)
    print(f"{a.dst}  class={a.cls}  reflectance {lo:.3f}..{hi:.3f}  "
          f"on-screen {round(T.lin_to_srgb(min(1, lo * a.ambient)) * 255)}.."
          f"{round(T.lin_to_srgb(min(1, hi * a.ambient)) * 255)}  "
          f"ambient={a.ambient}  dpi={dpi_for(prof, a.dpi):g}  "
          f"grain={'off' if a.no_grain else 'on'}")
    return 0


def _load_targets(sources, panel_profile, snap):
    """The run's images as panel frames, all one size."""
    width = height = None
    targets = []
    for src in sources:
        image_width, image_height, rows = read_png(src)
        if width is None:
            width, height = image_width, image_height
        elif (image_width, image_height) != (width, height):
            raise SystemExit(f"{src} is {image_width}x{image_height}, not {width}x{height}")
        targets.append(to_frame(rows, image_width, image_height, panel_profile, snap))
    return width, height, targets


def _refuses_partial(arguments, panel_profile):
    """Whether the class has no partial mode: says so, and refuses `--mode partial` on it."""
    if panel_profile["partial_s"] is not None:
        return False
    if arguments.mode == "partial":
        raise SystemExit(f"{arguments.cls}: {panel_profile['partial_note']}")
    print(f"note: {arguments.cls} has no partial mode, so every update below is a "
          f"full refresh.\n  {panel_profile['partial_note']}\n")
    return True


def _partial_box(mode, before, target, width, height):
    """The window a partial update drives: what changed, or the whole screen when nothing did."""
    if mode != "partial":
        return None
    box = changed_box(before, target, width, height)
    return (0, 0, width, height) if box is None else box


def _ghost_residue(shown, target, width, height, threshold):
    """How wrong the glass is once settled, as (peak, area in px, sum of squares).

    The peak does not grow with partials (D = T + r(D_prev-T)); the area is what accumulates, so the peak alone teaches the wrong lesson.
    """
    peak, area, squared_sum = 0.0, 0, 0.0
    for y in range(height):
        shown_row, target_row = shown[y], target[y]
        for x in range(width):
            delta = max(abs(shown_row[x * 3 + channel] - target_row[x * 3 + channel]) for channel in range(3))
            squared_sum += delta * delta
            if delta > peak:
                peak = delta
            if delta > threshold:
                area += 1
    return peak, area, squared_sum


def _ghost_map_rows(shown, target, width, height, band, magnify):
    """The ghost amplified until it is visible: a MAGNIFICATION, so quote the table's figures and not these pixels."""
    rows = []
    for y in range(height):
        shown_row, target_row, line = shown[y], target[y], bytearray(width * 3)
        for index in range(width * 3):
            level = 1.0 - min(1.0, abs(shown_row[index] - target_row[index]) * magnify / band)
            line[index] = round(level * 255)
        rows.append(line)
    return rows


def _print_sequence_summary(out, panel_profile, timeline, update_count, frame_count, animation_ms, panel_seconds):
    print(f"{out}/sequence.png  {frame_count} frames, "
          f"{animation_ms / 1000:.2f} s of animation")
    full_count = sum(1 for update in timeline if update["mode"] == "full")
    partial_count = len(timeline) - full_count
    partial_text = ("" if not partial_count
                    else f", {partial_count} partial @ {panel_profile['partial_s']:.2f} s")
    print(f"panel time for {update_count} update(s): {panel_seconds:.2f} s "
          f"({full_count} full @ {panel_profile['full_s']:.2f} s{partial_text})")
    print(f"{'upd':>3} {'mode':<8} {'panel s':>8} {'box px':>8} "
          f"{'peak':>7} {'peak%':>7} {'ghosted':>8} {'of screen':>10}")
    for update in timeline:
        print(f"{update['update']:>3} {update['mode']:<8} {update['panel_seconds']:>8.2f} "
              f"{update['box_px']:>8} {update['ghost_peak_reflectance']:>7.4f} "
              f"{update['ghost_peak_pct_of_band']:>6.1f}% "
              f"{update['ghost_area_px']:>8} {update['ghost_area_pct']:>9.2f}%")
    print("peak is how dark the worst ghost is and does not grow; ghosted is "
          "how much of\nthe screen carries one, and that is what a full "
          "refresh resets.")


def cmd_seq(a):
    """What the update looks like, at the panel's own speed.

    One image is one update. Several images are a run under the ghosting
    policy: update 0 and every `--full-every`-th update are full ("hard"), the
    rest are partial ("soft"), which is the renderer policy the design record
    already states - full refresh every N partials, and a document that changes
    one region (a clock's minutes) uses partial.
    """
    prof = profile(a.cls)
    if prof["kind"] != "reflective":
        raise SystemExit(f"{a.cls} is emissive: it has no update to animate. "
                         f"Use `still`, or pick an epaper_* class.")
    out = Path(a.out); out.mkdir(parents=True, exist_ok=True)
    snap = None if a.no_snap else snapper_for(prof, a.display)

    width, height, targets = _load_targets(a.src, prof, snap)

    grain = None if a.no_grain else grain_field(width, height, prof, dpi_for(prof, a.dpi))
    # A panel that has just been powered up and cleared: uniform white state.
    shown = blank(width, height, prof["white_r"])
    anim, timeline, t_ms, panel_s = [], [], 0.0, 0.0

    no_partial = _refuses_partial(a, prof)

    for i, target in enumerate(targets):
        mode = a.mode or ("full" if i % a.full_every == 0 else "partial")
        if no_partial:
            mode = "full"
        box = _partial_box(mode, targets[i - 1] if i else shown, target, width, height)
        frames, shown, secs = update_frames(
            shown, target, prof, mode, box, a.steps, a.hold)
        panel_s += secs
        band = prof["white_r"] - prof["dark_r"]
        peak, area, squared_sum = _ghost_residue(shown, target, width, height, 0.01 * band)
        timeline.append(dict(
            update=i, mode=mode, source=str(a.src[i]),
            panel_seconds=round(secs, 3),
            box=list(box) if box else None,
            box_px=(box[2] - box[0]) * (box[3] - box[1]) if box else width * height,
            ghost_peak_reflectance=round(peak, 4),
            ghost_peak_pct_of_band=round(100.0 * peak / band, 1),
            ghost_area_px=area,
            ghost_area_pct=round(100.0 * area / (width * height), 2),
            ghost_rms_pct_of_band=round(
                100.0 * math.sqrt(squared_sum / (width * height * 3)) / band, 3),
            anim_start_ms=round(t_ms, 1),
            real_cadence_s=a.cadence))
        for f, ms in frames:
            anim.append((to_rows(f, prof, a.ambient, grain), ms))
            t_ms += ms
        write_png(out / f"update-{i:02d}-{mode}.png", width, height,
                  to_rows(shown, prof, a.ambient, grain))
        if a.ghost_map:
            write_png(out / f"ghost-{i:02d}-{mode}.png", width, height,
                      _ghost_map_rows(shown, target, width, height, band, a.ghost_map))

    write_apng(out / "sequence.png", width, height, anim)
    meta = dict(
        display_class=a.cls, panel=prof["panel"], size=[width, height],
        dpi=dpi_for(prof, a.dpi), ambient=a.ambient,
        full_every=a.full_every, mode=a.mode,
        partial_s=prof["partial_s"], full_s=prof["full_s"],
        panel_seconds_total=round(panel_s, 3),
        anim_ms_total=round(t_ms, 1),
        hold_ms=a.hold,
        note=("Update durations are the panel's real ones. The dwell BETWEEN "
              "updates is compressed to hold_ms so the animation is watchable; "
              "real_cadence_s on each update is the true gap. Nothing else is "
              "compressed."),
        updates=timeline)
    (out / "timeline.json").write_text(json.dumps(meta, indent=2) + "\n")

    _print_sequence_summary(out, prof, timeline, len(targets), len(anim), t_ms, panel_s)
    return 0


def cmd_grade(a):
    """Every piece of text on a real screen, graded on the pixels the panel
    would actually emit.

    `tokens` grades the theme; this grades a DOCUMENT, because "does anything
    we ship become unreadable when black is dark grey and colour is pale" is a
    question about what the renderer put on the glass and not about what the
    deriver would have allowed. Input is a tree dump (`harness.py render
    --dump`), which lumilang/TREEDUMP.md defines; the judging here is deliberately
    only the one thing this file knows about - text contrast before and after
    the panel - and everything else stays uicheck's.

    TWO COLUMNS, AND THE HONEST ANSWER IS BETWEEN THEM. APCA is defined
    against a display's own white, and a reflective panel does not have one -
    it has the room's. So:

      ROOM     contrast measured against a perfect white sheet in the same
               light. This is what "e-paper is greyer than paper" means, and
               it is the number a page must not hide. It is also pessimistic
               about reading, because an eye in that room is not adapted to
               the sheet alone.
      ADAPTED  the same pair with the panel's own white taken as 1.0 - an
               observer looking at nothing else. This is the optimistic bound,
               and it is the one a datasheet's contrast ratio implies.

    Neither is "the" figure and this file does not pick one, because picking
    one is how a simulator starts flattering. A pair that fails BOTH is a real
    finding; a pair that fails only ROOM is a finding about the room.
    """
    prof = profile(a.cls)
    dump = json.loads(Path(a.dump).read_text())
    adapt = 1.0 / prof["white_r"] if prof["kind"] == "reflective" else 1.0
    seen = {}
    for wdg in dump.get("widgets", []):
        if not wdg.get("text") or wdg.get("hidden"):
            continue
        fg, bg = wdg.get("fg"), wdg.get("bg")
        if not fg or not bg or fg == bg:
            continue
        key = (fg, bg, wdg.get("font", ""))
        if key in seen:
            continue
        f, b = T.unhex(fg), T.unhex(bg)
        seen[key] = (abs(T.apca(f, b)),
                     abs(T.apca(sim_rgb(f, prof), sim_rgb(b, prof))),
                     abs(T.apca(sim_rgb(f, prof, adapt),
                                sim_rgb(b, prof, adapt))),
                     wdg.get("text", "")[:18], wdg.get("font", ""),
                     wdg.get("name") or wdg["type"])
    floor = a.floor
    print(f"{Path(a.dump).name}  on {a.cls}  ({prof['_title']})")
    print(f"{'element':<15} {'font':<7} {'text':<19} {'ideal':>6} "
          f"{'room':>6} {'adapt':>6}   verdict")
    bad = both = 0
    for _, (ideal, room, ad, text, font, name) in sorted(
            seen.items(), key=lambda kv: kv[1][1]):
        if ad < floor:
            v, both, bad = "FAILS BOTH", both + 1, bad + 1
        elif room < floor:
            v, bad = "room only", bad + 1
        else:
            v = "ok"
        print(f"{name:<15} {font:<7} {text:<19} {ideal:>6.1f} {room:>6.1f} "
              f"{ad:>6.1f}   {v}")
    print(f"{len(seen)} distinct text pair(s); {bad} under Lc {floor:g} in the "
          f"room, {both} under it even adapted")
    return 1 if (both and a.strict) else 0



def main(argv=None):
    ap = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("sources", help="every figure, and where it came from")
    s.add_argument("--class", dest="cls", default=None)
    s.set_defaults(fn=cmd_sources)

    s = sub.add_parser("classes", help="what profiles exist")
    s.set_defaults(fn=cmd_classes)

    t = sub.add_parser("tokens", help="grade a derived token set on this panel")
    t.add_argument("direction"); t.add_argument("mode")
    t.add_argument("--seed", default="")
    t.add_argument("--class", dest="cls", default="tn")
    t.add_argument("--display", default=None,
                   help="override the theme display class the profile implies")
    t.add_argument("--strict", action="store_true",
                   help="exit non-zero if a pair fails its floor")
    t.set_defaults(fn=cmd_tokens)

    def add_sub_opts(p):
        p.add_argument("--class", dest="cls", default="tn")
        p.add_argument("--display", default=None)
        p.add_argument("--ambient", type=float, default=1.0,
                       help="light in the room, relative to the light the "
                            "substrate figures were measured under")
        p.add_argument("--dpi", type=float, default=None,
                       help="the panel's pixel pitch, which is what decides "
                            "how many capsules a pixel averages; defaults to "
                            "the profile's own, which is a sourced figure")
        p.add_argument("--no-grain", action="store_true")
        p.add_argument("--no-snap", action="store_true",
                       help="do not first snap to what the panel can show")

    g = sub.add_parser("still", help="what the panel settles to")
    g.add_argument("src"); g.add_argument("dst")
    add_sub_opts(g)
    g.set_defaults(fn=cmd_still)

    g = sub.add_parser("png", help="alias of `still`, its name before e-paper")
    g.add_argument("src"); g.add_argument("dst")
    add_sub_opts(g)
    g.set_defaults(fn=cmd_still)

    q = sub.add_parser("seq", help="what the update looks like, timed")
    q.add_argument("out", metavar="OUTDIR")
    q.add_argument("src", nargs="+", metavar="PNG")
    add_sub_opts(q)
    q.add_argument("--mode", choices=("partial", "full"), default=None,
                   help="force every update; default follows --full-every")
    q.add_argument("--full-every", type=int, default=10, metavar="N",
                   help="the ghosting policy: a full refresh every N updates")
    q.add_argument("--steps", type=int, default=3,
                   help="frames inside a partial's transition. The transition "
                        "SHAPE is not verified; only its duration is, so few "
                        "steps is the honest number")
    q.add_argument("--hold", type=float, default=800.0, metavar="MS",
                   help="settled dwell in the animation (not the real cadence)")
    q.add_argument("--cadence", type=float, default=60.0, metavar="S",
                   help="the real gap between updates, recorded in the timeline")
    q.add_argument("--ghost-map", type=float, default=0.0, metavar="X",
                   help="also write ghost-NN.png: the settled error against "
                        "what was asked for, magnified X times so a residue "
                        "of a few sRGB levels is visible at all")
    q.set_defaults(fn=cmd_seq)

    r = sub.add_parser("grade", help="text contrast on a real screen, after "
                                     "the panel has had it")
    r.add_argument("dump", metavar="DUMP.json",
                   help="a tree dump: harness.py render --dump")
    r.add_argument("--class", dest="cls", default="epaper_mono")
    r.add_argument("--floor", type=float, default=60.0,
                   help="APCA Lc floor to flag against")
    r.add_argument("--strict", action="store_true")
    r.set_defaults(fn=cmd_grade)

    a = ap.parse_args(argv)
    return a.fn(a)


main_argv = main


if __name__ == "__main__":
    sys.exit(main())
