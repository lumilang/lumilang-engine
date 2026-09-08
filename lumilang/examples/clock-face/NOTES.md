# clock-face

A classical dial: twelve evenly-spaced tick marks (`lumilang/components.py`'s
`dial()`, a `line` node's `ticks`, UI-32) and one hand (`hand()`, a `line`
node's `needle`, UI-30) that nudges the nearby marks inward as it sweeps
past them - a remark of the owner that is not kept

## What this demonstrates

- **`ticks`, not a connected polyline.** `dial()` builds one `line` node
  whose `ticks: {count: 12, from: 270, to: 270, inner: 70, outer: 92}`
  places twelve independent radial marks - `from == to` (both 270, arc's
  own "degrees clockwise from three o'clock" convention) is the full-circle
  case, with no seam between the twelfth mark and the first, and the first
  mark sitting at twelve o'clock. `line_draw_cb`'s own draw loop (UI-29)
  joins consecutive points into a polyline by default; `ticks` is the one
  case that must NOT do that, which is what `line_draw_t.paired` is for.
- **A shared anchor with no new mechanism.** The dial and the hand are
  both direct children of one `box` (SPEC.md's overlay container, which
  does not flow its children the way a `row`/`col` does), each sized to
  the SAME 200x200 box - so each one's own pivot (always its own box's
  centre, UI-30) is already the same point, by construction.
- **The proximity effect, isolated to the nearby mark.** `hand()`'s own
  `nudge_ticks="dial"` names the dial by its `id`; at `value=48` the hand's
  angle (82 degrees, `line_sweep_angle()`'s exact output for this
  document's range) sits within 15 degrees of the 90-degree mark and more
  than 15 from its neighbours - the one mark this render shows nudged.
- **The bug a host-tier render caught.** The first version of
  `line_nudge_ticks()` (lumilang_style.inc) subtracted `shift` only from a
  nudged tick's `outer`, which inverts the mark once `shift` exceeds
  `outer - inner`. A render_harness pixel diff against a bare-hand control
  document at first showed almost no difference - not because the bug had
  no effect, but because the hand's own stroke happened to cover most of
  the same pixels either way (the hand's `length` in that first draft
  reached out to the dial's own tick radius). Shortening the hand
  (`length=55`, well short of `inner=70`) so its stroke no longer
  overlapped the dial made the real difference - and the inversion -
  visible: 74 pixels, all at the one nudged mark, none anywhere else on the
  dial. The fix moves both `inner` and `outer` inward by `shift`,
  translating the whole mark rather than shrinking it from one end.

## Cost

One `box`, two `line`s (the dial and the hand) - three nodes, well inside
`lumilang/BUDGET.md`'s per-document figures. `LUMILANG_LINE_MAX_POINTS` growing
8 -> 32 (lumilang_style.inc) so a 12-tick ring's 24 points fit costs an extra
192 bytes of PER-INSTANCE HEAP on every `line` node built from here on -
line_draw_t is calloc'd, not a static image buffer - stated in the PR
rather than left for a reader to work out from the diff.

## Look at

```
python3 generate.py            # (re)writes clock-face.lumi.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
./render.sh                    # writes clock-face.png
```

`clock-face.png`: a twelve-mark dial at 200x200, one hand pointing between
the one- and two-o'clock marks, the nearby mark visibly shorter than its
undisturbed neighbours.
