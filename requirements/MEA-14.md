# MEA-14 — Each paint kernel, each gradient and each way a fill is covered or mixed has a corpus document that isolates it

## need

A kernel's gain is judged on the corpus, where 72 of about 554 documents draw a linear ramp and gradients are
2.3 % of the summed first draw: a change that moves the documents which use a kernel most by 12 % reads as 1 %.
A kernel needs documents in which it fills the panel and nothing else of note is drawn, so its gain or loss
shows undiluted in the build, first-draw and patch phases.

## accepts

- lumilang/fixtures/kernels/ holds a document and a state file per name `generate.py` writes, and `python3 lumilang/fixtures/kernels/generate.py --check` exits 1 when a file differs from it
- one document per paint recipe a document can write (each ramp shape and stop count, banded and dithered, grain, each mark and angle, blur, glow, a round box, a cached fill, the bar's and slider's ramp) fills the panel with it
- one document holds every gradient kind as a region each; the covered and the translucent families draw nine recipes each and the ten ramps in one more document each; three stacks draw kernels one over another
- lumilangcheck accepts every document without a warning, and the render harness draws it at 480x480 and 320x240
- the first key of a state file is a number whose change draws pixels, so lvbase's patch phase picks it
- the functions named paint_ hold at least half of each document's first draw [host callgrind Ir, 480x480 and 320x240]
- `python3 lumilang/test_full_colour.py --set all --only fixtures/kernels` draws every document at 24 and 32 bits within the golden's tolerance, and the ten that lvbase's band takes have their frame hash in `lumilang/full_colour_golden.json`
