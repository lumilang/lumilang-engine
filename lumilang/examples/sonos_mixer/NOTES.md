# sonos_mixer

A mixer for a household of network speakers: one strip per speaker with its
name, a volume fader, a key showing its colour and number, and a small
play/pause; below the strips, the selected speaker's treble and a larger
play/pause.

## What this demonstrates

- **The speaker count is state.** `strip` is written out once per slot,
  `s1` to `s12`, and each carries `hidden: {"expr": "n < k"}`, so three
  speakers show three strips and twelve show twelve, with no new document.
  Every key is the slot's own (`s3.vol.v`, `s3.play`, `s3.ok`); the server
  says which speaker sits in which slot.
- **How many fit is the glass's answer.** Each strip is `width: fill` with a
  `min-width` of 19 mm: a 7 mm fader grab and 7 mm keys, 2 mm apart. In a
  row with `scroll: x` and `scroll-snap: child`, strips share the width
  while they fit and scroll behind the scrollbar once they do not: seven
  side by side on a 7" panel, three at 480x320, two at 320x240, one on a
  round face.
- **Selecting is local.** The number key's tap is `{"set": {"/sel": k},
  "emit": "/sel"}`: the strip's border and the detail row follow at once,
  and the server hears which slot was picked. `checked` compares `/sel` with
  the instance's own `k`.
- **A colour and a number.** Each key's border is a colour token picked per
  slot, and the number inside it is text, so on a mono or e-paper panel,
  where the colours fall together, the number still names the channel.
- **An unavailable speaker cannot be moved.** `disabled` bound to the slot's
  `ok` greys the strip through a `while` look and takes the finger off its
  fader and play key; the select key still works, and while that speaker
  is the selected one (`sok`) the detail row's treble and play key are
  disabled too.
- **One arrangement, patched by class.** A compact panel drops the name and
  caption from the detail row and tightens padding; a round one hides the
  select keys and the detail row, leaving one strip at a time.

## What it costs

Measured on the host (x86-64), twelve slots built whatever `n` says, since a
hidden strip is still a widget: 44,245 B of heap is this document's own and
76,952 B of LVGL's shared pool is used (78,752 at peak); the 32-bit panel
holds 46,544 B of pool for it. A strip is eleven nodes and about 5.2 KB of
host pool. At rest it redraws nothing: 0.16% of a 160 MHz core, against
0.94% for the audio mixer's resting meters.

## Look at

Six strips on a 7" panel. Living Room, speaker 2, is selected: its strip is
outlined and the detail row shows its name and treble. Speaker 5, Bathroom,
is unavailable and greyed. Every third speaker is paused and shows a play
glyph; the others show pause on a lit key.
