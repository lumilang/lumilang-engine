# CAP-10 — A screen build starts with the pool's corner masks dropped

## need

Rounded corners leave their masks in the LVGL pool after a screen is drawn, up to sixteen blocks that split the free
space, so the next document is refused for a block it would have had if the masks were gone. A screen build should
see the pool as it is without them; a sheet built over a screen should not take them from that screen.

## accepts

- building a screen drops the corner masks the last one left in the pool, and building a sheet over a screen drops none (`panel/test/test_lumilang_dev3.c`)
- on esp32c3 under QEMU at 48 KB, 185 examples loaded one after another in one boot leave a largest free block of 22,828 B or more (median 37,430 B) where it was 15,840 B (median 19,884 B), and five more are admitted (`benchmarks/mask-cache-pins-pool.yml`)
