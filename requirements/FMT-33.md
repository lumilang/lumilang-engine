# FMT-33 — A `live:` picture source is a place the host keeps filling, so moving pictures show without a document or script touching pixels

## need

A camera preview or a far panel's picture changes many times a second. A document must be able to say where it
appears and lay out around it, while the frames reach the screen from the host, not through the document, its
state or its script. A document alone must never be able to turn a camera on.

## accepts

- an image whose `src` is `live:<name>` offers the host a slot with its box size; lumilangcheck accepts it, SPEC.md states it, and the engine fetches nothing
- a new frame redraws only that image's box, with no layout, rebuild or state change, and after the first two frames a stream allocates nothing (host test)
- with no frame, no source or a refused one it draws the placeholder with `alt`, and a source taken away leaves no old frame (host test)
- naming a source starts nothing and only the host fills a slot, so an ungranted app's document stays a placeholder (host test)
- layers and the system chrome draw over it as over any image (host screenshot)
- the LumiLang flash it adds is stated per chip (lumilangcensus)

## note

Decided 2026-11-29: reuse the image node's slot rather than add a video node. A direct hardware path past the
engine is reopened only if a Tab5 cannot hold 15 frames a second through the slot.
