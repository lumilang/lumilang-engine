# DES-4 — A text covered, lying on another, crossed by a mark of its colour or too faint is named by a host render check

## need

An agent that builds a screen through the MCP sees the picture only after it has drawn it. It cannot see a label that a later box, picture or
translucent veil draws over, nor text whose colour is lost against the pixels under it: a gradient, a stipple, a photograph, a needle.
The existing checks catch text that is cut off or truncated, and a token pair's contrast on the dump, never the pixels as drawn. The
corpus shows both faults today: a label crossed by a needle, one hidden under a button, white text on orange. Two texts set on each other,
and dots or lines of a text's colour running through it, pass both a colour check and a cover check. A check on the final pixels
names them before anyone looks at glass. It must stay out of every board image and release image, and must not flag readable text, since a
false flag teaches the agent to ignore the report.

## accepts

- a label with a later node over it (an opaque box, a picture, or a translucent veil of half its colour or more) is reported covered, with the share of its ink hidden and the nodes drawn after it that meet the lost pixels (`lumilang/test_label_check.py`)
- a veil of a fifth of the label's colour or less, and a label cut at its parent's edge, are not reported
- two texts that ink 4 pixels or more in common are reported `overlap`, naming the other: a label's text and a text drawn in a `shapes` group alike, with no pair reported twice; texts apart and an engraving's copy of the same words are not (`lumilang/test_label_check.py`)
- a text with 2 % or more of its glyph pixels on ground that cannot be told from its colour, under or over it (a dot or a line of the text's colour), is reported `crossed`; the same marks clear of the glyphs are not (`lumilang/test_label_check.py`)
- a label whose tenth-worst pixel has under 3.0:1 against its text colour is reported, on flat, gradient, stippled and picture grounds alike; text of normal size (a line box under 6 mm at the render's dpi) between 3.0 and 4.5 is counted as near the floor, not reported
- ratios are WCAG's relative-luminance ratio in 32-bit integers: white on black reads 21.00, #767676 on white 4.54, and the luminance table is its formula's (`lumilang/test_label_check.py`)
- the check is linked only into a harness built to carry it; board images, `render.wasm` and the plugin host build from unchanged sources, and a harness without it draws the same frame
- every document in a folder of `lumilang/examples/` is drawn at each size its renders.conf names, in each state file and in lumen-dark and lumen-light, and a label under 4.5:1, covered, on another or crossed turns the engine's required tests red before the merge (`lumilang/test_example_labels.py`); so does a harness that cannot draw one
- a document that already had such labels when this check began is listed in `lumilang/examples/label-baseline.json` with their number and its digest: a higher number, an edit of the document that leaves a finding, or a lower number not recorded is red, and `record` adds no document and raises no number

## not covered

- readings a document can reach but no state file holds: a needle over a numeral is seen only at the readings the state files give
- the listed documents' own faint labels, until each is redrawn
- a mark of another colour under a text that stays readable, and text drawn by a `camera` scene's faces (UI-135), which is not a label draw
- an intended strike-through drawn as a line of the text's colour is reported `crossed`
