# CAP-16 — LVGL is built without the glyph, kerning and animation paths no face or caller of the engine reaches

## need

Every image linked LVGL's raw static A8 glyph branch, its kern pair search and its vsync animation arms, though no face
the engine draws is an 8 bpp static bitmap or kerns by pairs and nothing turns vsync animation on. They are flash no
document can reach.

## accepts

- patch 0040 (`host/patches/lvgl/0040-dead-paths.patch`, the firmware's copy beside it) leaves the three paths out under `LUMILANG_LV_NO_STATIC_GLYPHS`, `LUMILANG_LV_NO_KERN_PAIRS` and `LUMILANG_LV_NO_ANIM_VSYNC`, set by every board build, the minimal image and every host build; unset, nothing differs
- a static 8 bpp face draws through the glyph copy, to the same pixels; a host build with `LUMILANG_LV_GUARD_TRAP` asserts on a face that kerns by pairs and on a call that turns vsync animation on
- `python3 lumilang/test_faces.py` fails on an engine face or LVGL built-in face that kerns by pairs; CI's test shards run it
