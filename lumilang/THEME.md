# THEME.md - Hearth, this panel's reference theme

A guide and an example, not the format: LumiLang names theme tokens and the
firmware's theme contract says which exist (`SPEC.md` section 5, FMT-8, FMT-9).
This is the design language display-fleet's panel implements behind its
contract - what its twenty colour tokens mean and how it derives them. Another
firmware may publish other tokens; a document written against this one is
checked with `lumilangcheck` and renders with these. The numbers are
`theme.json`, derived by `theme.py` on a host, `lumilang/engine/theme/` on the
panel and lumilang-tools' `@lumilang/theme` in a browser; `python3 lumilang/theme_contract.py check` holds the firmware to the
contract.

The tokens are `SPEC.md`'s table. The first seven are neutrals: `bg` the page; `surface-1..3` cards, each a
measurably lighter (or darker) tint than the last; `outline` a hairline;
`muted` secondary text; `fg` text. Depth is that ladder and nothing else — a
card is a tint, not a border or shadow. `surface-1` is a card that is read,
`surface-2` a thing that is touched, `surface-3` its pressed fill and a track;
`theme.json`'s `ladder.contrast` says how far each stands off (UI-214). The accent four are a family. The last
nine are fixed across seeds on purpose: `warn` is not seedable, because a person
who chose a green theme did not choose a green warning. `ok`..`cool` name a
condition; `water`, `grass`, `light` and `shade` (an open cover or valve) name
what a thing is (UI-45, UI-62).

**The device derives tokens rather than looking them up.** One seed colour
becomes all twenty in OKLCH, gamut mapped into sRGB by shrinking chroma,
never lightness — `lumilang/engine/theme/lumilang_theme.c` on the device,
`lumilang/theme.py` on a host, `lumilang/test_theme.py` holds them to the same
bytes. The derivation happens **on the panel's lattice**: each token's floors
are evaluated on the *representable* value, walking lightness a fixed count
of fixed steps (nearest first, positive before negative on a tie — no
tolerance or optimiser, so two compilers land on the same byte) against
partners already snapped. **A floor no representable colour can reach is
refused, naming the token, constraint, floor and display class** — a near
miss nobody is told about is how a hand-made table starts.

Three **modes**: `dark`, `light`, `night` (amber for every seed). Every token
exists in every mode; mode is a table swap underneath, never a document
concern. Four **display classes**, a property of the panel: `colour` (any 565
screen), `grey` (4-bit e-paper), `mono` (1-bit e-paper, and the
high-contrast accessibility theme on an LCD), `palette` (colour e-paper,
fixed few inks). A reflective panel has no night mode and a 1-bit panel no
surface ladder, so there the renderer draws a hairline for a tint.

Every derived set is checked on the snapped values before use: APCA `Lc` and
a WCAG 2 ratio for every pair `theme.json` lists, and a ladder step that survives the
panel's quantisation. `lumilang/uicheck.py` runs the same check on a real screen
and also sees whether the *document* named a readable pair — four tokens
exist to be read (`fg`, `muted`, `on-accent`, `on-accent-container`), the
other sixteen are marks; a label coloured `accent` is unreadable at night. By day
the accent and the nine condition and kind colours still read as text on the
page (4.5:1 against `bg`), because documents write labels in them.
