#pragma once
/* The parts of the engine a build may leave out (lumilang/engine/CLAUDE.md, "Parts a build may leave out"): each LUMILANG_<PART> is 1, which keeps it, in every
 * shipped image; a build that states 0 leaves the part's code out, and a document that needs it is refused or, where
 * the part is a look, drawn without it. LUMILANG_MINIMAL 1 turns every part off that the build does not name. @req UI-208 */
#ifndef LUMILANG_MINIMAL
#define LUMILANG_MINIMAL 0
#endif
#ifndef LUMILANG_SHAPES
#define LUMILANG_SHAPES !LUMILANG_MINIMAL       /* `shapes` groups and the parts below */
#endif
#ifndef LUMILANG_GROUP_BOXES
#define LUMILANG_GROUP_BOXES !LUMILANG_MINIMAL  /* with LUMILANG_SHAPES 0, a group of boxes alone drawn as boxes (tree_node_kind()); 0: kind:shapes */
#endif
#ifndef LUMILANG_LINES
/* a `line` or `polygon`, alone or in a shapes group, and what draws as one; 0: refused as kind:line, kind:polygon, part:lines */
#define LUMILANG_LINES LUMILANG_SHAPES
#endif
#ifndef LUMILANG_SCENE3D
#define LUMILANG_SCENE3D LUMILANG_LINES         /* a shapes group's 3D scene */
#endif
#ifndef LUMILANG_ROUTES
#define LUMILANG_ROUTES LUMILANG_LINES          /* a line's `route`, laid around boxes; 0: refused as part:routes */
#endif
#ifndef LUMILANG_FLOWS
#define LUMILANG_FLOWS LUMILANG_LINES           /* a line's `motion: {kind: flow}`, dots along it; 0: refused as part:flows */
#endif
#ifndef LUMILANG_PATHS
#define LUMILANG_PATHS LUMILANG_LINES           /* a `path` in a shapes group, drawn from its `d`; 0: refused as part:paths */
#endif
#ifndef LUMILANG_SHAPE_TEXT
#define LUMILANG_SHAPE_TEXT LUMILANG_SHAPES     /* a `label` in a shapes group; 0: refused as part:shape-text */
#endif
#ifndef LUMILANG_SCENE_TEXT
#define LUMILANG_SCENE_TEXT LUMILANG_SCENE3D    /* a scene's `label` lying on a face (`lie`); 0: refused as part:scene-text */
#endif
#ifndef LUMILANG_SCENE_SHADOWS
#define LUMILANG_SCENE_SHADOWS LUMILANG_SCENE3D /* a solid's `cast` shadow; 0: refused as part:scene-shadows */
#endif
#ifndef LUMILANG_SCENE_LEADS
#define LUMILANG_SCENE_LEADS LUMILANG_SCENE3D   /* a polyline's `lead` and its `side` key; 0: refused as part:scene-leads */
#endif
#ifndef LUMILANG_SCENE_PRESS
#define LUMILANG_SCENE_PRESS LUMILANG_SCENE3D   /* `hit-items`, a press on 3D items; 0: refused as part:scene-press */
#endif
#ifndef LUMILANG_SCENE_TURN
#define LUMILANG_SCENE_TURN LUMILANG_SCENE3D    /* a camera `angle` that reads state: a turning scene's cheap edges; 0: refused as part:scene-turn */
#endif
#ifndef LUMILANG_CONTROLS
#define LUMILANG_CONTROLS !LUMILANG_MINIMAL     /* the value controls: the four below */
#endif
#ifndef LUMILANG_SLIDER
#define LUMILANG_SLIDER LUMILANG_CONTROLS       /* `slider`; 0: refused as kind:slider */
#endif
#ifndef LUMILANG_BAR
#define LUMILANG_BAR LUMILANG_CONTROLS          /* `bar`; 0: refused as kind:bar */
#endif
#ifndef LUMILANG_ARC
#define LUMILANG_ARC LUMILANG_CONTROLS          /* `arc`; 0: refused as kind:arc */
#endif
#ifndef LUMILANG_TOGGLE
#define LUMILANG_TOGGLE LUMILANG_CONTROLS       /* `toggle`; 0: refused as kind:toggle */
#endif
#ifndef LUMILANG_TEXT_INPUT
#define LUMILANG_TEXT_INPUT !LUMILANG_MINIMAL   /* `input` and the on-screen keyboard */
#endif
#ifndef LUMILANG_INPUT_SELECT
#define LUMILANG_INPUT_SELECT LUMILANG_TEXT_INPUT    /* an `input` of kind select: its chevron and its list of options; 0: refused as part:input-select */
#endif
#ifndef LUMILANG_INPUT_MULTISELECT
#define LUMILANG_INPUT_MULTISELECT LUMILANG_TEXT_INPUT   /* an `input` of kind multiselect: its chevron, its list and ticks; 0: refused as part:input-multiselect */
#endif
#ifndef LUMILANG_INPUT_SEGMENTED
#define LUMILANG_INPUT_SEGMENTED LUMILANG_TEXT_INPUT /* an `input` of kind segmented: its options side by side; 0: refused as part:input-segmented */
#endif
#ifndef LUMILANG_INPUT_NUMBER
#define LUMILANG_INPUT_NUMBER LUMILANG_TEXT_INPUT    /* an `input` of kind number: its pad, range and places; 0: refused as part:input-number */
#endif
#ifndef LUMILANG_INPUT_PATTERNS
#define LUMILANG_INPUT_PATTERNS LUMILANG_TEXT_INPUT  /* a text field's `pattern`, checked before enter; 0: refused as part:input-patterns */
#endif
#ifndef LUMILANG_FILL_KEYS
/* a class's fill keys (`gradient-shape`, `gradient-via`, `fill-dither`, `fill-*`), where LUMILANG_FILL builds fills (2 has only keys); 0: a `gradient-to` ramp is still drawn, a fill key refused as part:fill-keys */
#define LUMILANG_FILL_KEYS (!LUMILANG_MINIMAL || LUMILANG_FILL >= 2)
#endif
#ifndef LUMILANG_FILL_RADIAL
#define LUMILANG_FILL_RADIAL !LUMILANG_MINIMAL  /* a fill's `gradient-shape: radial`; 0: refused as part:fill-radial */
#endif
#ifndef LUMILANG_FILL_GRAIN
#define LUMILANG_FILL_GRAIN !LUMILANG_MINIMAL   /* a fill's `fill-grain`, specks of the far colour; 0: refused as part:fill-grain */
#endif
#ifndef LUMILANG_FILL_GLOW
#define LUMILANG_FILL_GLOW !LUMILANG_MINIMAL    /* a fill's `fill-glow`, fading out from the box's middle, and a shapes light; 0: refused as part:fill-glow */
#endif
#ifndef LUMILANG_IMAGES
#define LUMILANG_IMAGES !LUMILANG_MINIMAL       /* `image`: an icon by name at its own size, tinted */
#endif
#ifndef LUMILANG_IMAGE_PICTURES
#define LUMILANG_IMAGE_PICTURES LUMILANG_IMAGES /* a picture: `src` as inline `data` or a link, or an icon not in A8; 0: refused as part:pictures */
#endif
#ifndef LUMILANG_IMAGE_TRANSFORM
#define LUMILANG_IMAGE_TRANSFORM LUMILANG_IMAGES   /* a picture its fit scales to its box, or a look turns or scales; 0: refused as part:image-transform */
#endif
#ifndef LUMILANG_IMAGE_FORMATS
#define LUMILANG_IMAGE_FORMATS (LUMILANG_IMAGE_PICTURES && !LUMILANG_MINIMAL)   /* a picture in RGB565A8, I1, I2 or I4; 0: only RGB565 and A8, what a server sends */
#endif
#ifndef LUMILANG_DRAG
#define LUMILANG_DRAG !LUMILANG_MINIMAL         /* `drag`: `x` and `y` parts, absolute or relative, snapped to `step` */
#endif
#ifndef LUMILANG_DRAG_POLAR
#define LUMILANG_DRAG_POLAR LUMILANG_DRAG       /* a drag's `angle` and `radius` parts and its ring, and a bound arc; 0: refused as part:drag-polar */
#endif
#ifndef LUMILANG_DRAG_FLING
#define LUMILANG_DRAG_FLING LUMILANG_DRAG       /* a drag's `release: fling`; 0: refused as part:drag-fling */
#endif
#ifndef LUMILANG_DRAG_SPRING
#define LUMILANG_DRAG_SPRING LUMILANG_DRAG      /* a drag's `release: spring` back to `rest`; 0: refused as part:drag-spring */
#endif
#ifndef LUMILANG_DRAG_THRESHOLD
#define LUMILANG_DRAG_THRESHOLD LUMILANG_DRAG   /* a drag part's `threshold`, `past` and `on.threshold`; 0: refused as part:drag-threshold */
#endif
#ifndef LUMILANG_DRAG_EASE
#define LUMILANG_DRAG_EASE LUMILANG_DRAG        /* a drag part's `ease`: the release snap sweeps; 0: refused as part:drag-ease */
#endif
#ifndef LUMILANG_TIMED
#define LUMILANG_TIMED !LUMILANG_MINIMAL        /* a look's `repeat` and `on` motions; 0: refused as part:timed, and fades, reveals and carries land at once */
#endif
#ifndef LUMILANG_EASE
#define LUMILANG_EASE !LUMILANG_MINIMAL         /* a value's `ease`; 0: refused as part:ease */
#endif
#ifndef LUMILANG_FACES
#define LUMILANG_FACES !LUMILANG_MINIMAL        /* every face switch below that the build does not state; hearth_caption_12 is always kept */
#endif
#ifndef LUMILANG_FACE_DISPLAY_62
#define LUMILANG_FACE_DISPLAY_62 LUMILANG_FACES   /* hearth_display_62; 0: the display role draws hearth_caption_12, as every face left out */
#endif
#ifndef LUMILANG_FACE_NUMERAL_44
#define LUMILANG_FACE_NUMERAL_44 LUMILANG_FACES   /* hearth_numeral_44, the numeral role */
#endif
#ifndef LUMILANG_FACE_TITLE_22
#define LUMILANG_FACE_TITLE_22 LUMILANG_FACES     /* hearth_title_22, the title role */
#endif
#ifndef LUMILANG_FACE_BODY_17
#define LUMILANG_FACE_BODY_17 LUMILANG_FACES      /* hearth_body_17, the body role */
#endif
#ifndef LUMILANG_FACE_LABEL_14
#define LUMILANG_FACE_LABEL_14 LUMILANG_FACES     /* hearth_label_14, the label role */
#endif
#ifndef LUMILANG_FACE_ICON_24
#define LUMILANG_FACE_ICON_24 LUMILANG_FACES      /* icons_regular_24, the icon role */
#endif
#ifndef LUMILANG_FACE_ICON_FILL_24
#define LUMILANG_FACE_ICON_FILL_24 LUMILANG_FACES /* icons_fill_24, the icon-fill role */
#endif
#ifndef LUMILANG_FACE_MONTSERRAT_14
/* LVGL's Montserrat 14 behind the text faces: display's and numeral's letters land on it (their subsets carry digits and
 * `: . , - % ° +`); the other text faces carry all of its text, so nothing else reaches it. 0: a letter there draws no glyph */
#define LUMILANG_FACE_MONTSERRAT_14 (LUMILANG_FACE_DISPLAY_62 || LUMILANG_FACE_NUMERAL_44)
#endif
#ifndef LUMILANG_THEME_DERIVE
#define LUMILANG_THEME_DERIVE !LUMILANG_MINIMAL /* a theme derived from direction, seed, mode and display; 0: the default theme, baked by theme.py */
#endif
#ifndef LUMILANG_SCROLL
#define LUMILANG_SCROLL !LUMILANG_MINIMAL       /* `scroll`: scrollers, snapping, a throw, `on.pull`, into view, scrollbars, kept views */
#endif
#ifndef LUMILANG_LISTS
#define LUMILANG_LISTS !LUMILANG_MINIMAL        /* `each`: rows bound to a list, and a list realised as it scrolls */
#endif
#ifndef LUMILANG_LOOK_SCALE
#define LUMILANG_LOOK_SCALE !LUMILANG_MINIMAL   /* a look's `scale` on a box, drawn through a transform layer; 0: the box draws unscaled */
#endif
#ifndef LUMILANG_DIRECT_DISPLAY
#define LUMILANG_DIRECT_DISPLAY !LUMILANG_MINIMAL   /* a direct display with two buffers, kept in step; 0: such a display draws nothing and refuses each document */
#endif
#ifndef LUMILANG_GRID
#define LUMILANG_GRID !LUMILANG_MINIMAL         /* a row's `columns`: the grid, its cells and their `span` */
#endif
#ifndef LUMILANG_DOC_LAYERS
#define LUMILANG_DOC_LAYERS !LUMILANG_MINIMAL   /* a document's `layers`: scrims, sheets, dismiss (not LUMILANG_LAYERS, the host's slots) */
#endif
#ifndef LUMILANG_SHEETS
#define LUMILANG_SHEETS !LUMILANG_MINIMAL       /* the host's layers: lumilang_layer_load() and lumilang_overlay_load() build a document in one */
#endif
#ifndef LUMILANG_COMPONENTS
#define LUMILANG_COMPONENTS !LUMILANG_MINIMAL   /* `components`: instances, their params and scopes */
#endif
#ifndef LUMILANG_MATH
#define LUMILANG_MATH !LUMILANG_MINIMAL         /* cos, sin, tan, asin, acos, sqrt, log10, pow, atan2, hypot in a value */
#endif
#ifndef LUMILANG_COLOR_VALUES
#define LUMILANG_COLOR_VALUES !LUMILANG_MINIMAL /* a class's colour as a value: `#rrggbb`, mix() and ramp() in an expression; 0: refused as part:color-values */
#endif
#ifndef LUMILANG_GLOBALS
#define LUMILANG_GLOBALS !LUMILANG_MINIMAL      /* a document's `globals`: values the host feeds (lumilang_value_set_number) */
#endif
#ifndef LUMILANG_FOCUS
#define LUMILANG_FOCUS !LUMILANG_MINIMAL        /* keys and an encoder: focus stops, the ring, edit mode (lumilang_focus_start) */
#endif
#if (LUMILANG_SLIDER || LUMILANG_BAR || LUMILANG_ARC || LUMILANG_TOGGLE) && !LUMILANG_CONTROLS
#error "LUMILANG_SLIDER, LUMILANG_BAR, LUMILANG_ARC and LUMILANG_TOGGLE need LUMILANG_CONTROLS 1: each is a value control"
#endif
#if (LUMILANG_DRAG_POLAR || LUMILANG_DRAG_FLING || LUMILANG_DRAG_SPRING || LUMILANG_DRAG_THRESHOLD || LUMILANG_DRAG_EASE) && !LUMILANG_DRAG
#error "LUMILANG_DRAG_POLAR, _FLING, _SPRING, _THRESHOLD and _EASE need LUMILANG_DRAG 1: each is a part of a drag"
#endif
#if (LUMILANG_INPUT_SELECT || LUMILANG_INPUT_MULTISELECT || LUMILANG_INPUT_SEGMENTED || LUMILANG_INPUT_NUMBER || LUMILANG_INPUT_PATTERNS) && !LUMILANG_TEXT_INPUT
#error "LUMILANG_INPUT_SELECT, _MULTISELECT, _SEGMENTED, _NUMBER and _PATTERNS need LUMILANG_TEXT_INPUT 1: each is a kind of field"
#endif
#if (LUMILANG_FILL_RADIAL || LUMILANG_FILL_GRAIN || LUMILANG_FILL_GLOW) && !LUMILANG_FILL_KEYS
#error "LUMILANG_FILL_RADIAL, _GRAIN and _GLOW need LUMILANG_FILL_KEYS 1: each is a fill key"
#endif
/* Every part of a fill kept: no class names one (FILL_PART_LEFT_OUT(), tree_parts_kept()). */
#define FILL_PARTS_KEPT (LUMILANG_FILL_KEYS && LUMILANG_FILL_RADIAL && LUMILANG_FILL_GRAIN && LUMILANG_FILL_GLOW)
/* Every kind of field and its pattern kept: no field names a part (input_parts_check(), tree_parts_kept()). */
#define INPUT_PARTS_KEPT (LUMILANG_INPUT_SELECT && LUMILANG_INPUT_MULTISELECT && LUMILANG_INPUT_SEGMENTED && LUMILANG_INPUT_NUMBER && LUMILANG_INPUT_PATTERNS)
#define SHAPE_PARTS_KEPT (LUMILANG_LINES && LUMILANG_ROUTES && LUMILANG_FLOWS && LUMILANG_PATHS && LUMILANG_SHAPE_TEXT)
/* A group of boxes alone is box records read under TK_SHAPES (tree_node_kind()): only without the shapes part. */
#define GROUPS_AS_BOXES (LUMILANG_GROUP_BOXES && !LUMILANG_SHAPES)
#if LUMILANG_LISTS && !LUMILANG_SCROLL
#error "LUMILANG_LISTS 1 needs LUMILANG_SCROLL 1: a scrolling list realises its rows as it scrolls"
#endif
#if (LUMILANG_FACE_ICON_24 || LUMILANG_FACE_ICON_FILL_24) && !LUMILANG_FACE_BODY_17
#error "an icon face needs LUMILANG_FACE_BODY_17 1: its table falls back to hearth_body_17, which a word in `icon` draws"
#endif
#if (LUMILANG_LINES || LUMILANG_SHAPE_TEXT) && !LUMILANG_SHAPES
#error "LUMILANG_LINES and LUMILANG_SHAPE_TEXT need LUMILANG_SHAPES 1: each is a part of shapes"
#endif
#if (LUMILANG_SCENE3D || LUMILANG_ROUTES || LUMILANG_FLOWS || LUMILANG_PATHS) && !LUMILANG_LINES
#error "LUMILANG_SCENE3D, LUMILANG_ROUTES, LUMILANG_FLOWS and LUMILANG_PATHS need LUMILANG_LINES 1: each draws as a line or polygon"
#endif
#if (LUMILANG_SCENE_TEXT || LUMILANG_SCENE_SHADOWS || LUMILANG_SCENE_LEADS || LUMILANG_SCENE_PRESS || LUMILANG_SCENE_TURN) && !LUMILANG_SCENE3D
#error "LUMILANG_SCENE_TEXT, _SHADOWS, _LEADS, _PRESS and _TURN need LUMILANG_SCENE3D 1: each is a part of a 3D scene"
#endif
#define SCENE3D_PARTS_KEPT (LUMILANG_SCENE_TEXT && LUMILANG_SCENE_SHADOWS && LUMILANG_SCENE_LEADS && LUMILANG_SCENE_PRESS && LUMILANG_SCENE_TURN)   /* every part of a 3D scene kept: none refuses a document */
#if (LUMILANG_IMAGE_PICTURES || LUMILANG_IMAGE_TRANSFORM) && !LUMILANG_IMAGES
#error "LUMILANG_IMAGE_PICTURES and LUMILANG_IMAGE_TRANSFORM need LUMILANG_IMAGES 1: each is a part of `image`"
#endif
#if LUMILANG_IMAGE_FORMATS && !LUMILANG_IMAGE_PICTURES
#error "LUMILANG_IMAGE_FORMATS needs LUMILANG_IMAGE_PICTURES 1: it widens the formats a picture may come in"
#endif
#if defined(LUMILANG_LV_NO_TRANSFORM) && LUMILANG_LV_NO_TRANSFORM && (LUMILANG_IMAGE_TRANSFORM || LUMILANG_LOOK_SCALE || LUMILANG_BAR || LUMILANG_SLIDER)
#error "LUMILANG_LV_NO_TRANSFORM cuts LVGL's scaled and turned pictures, which a picture's transform and a look's scale draw through"
#endif
#if defined(LUMILANG_LV_NO_IMAGE_BLEND) && LUMILANG_LV_NO_IMAGE_BLEND && (LUMILANG_IMAGE_PICTURES || LUMILANG_LOOK_SCALE || LUMILANG_BAR || LUMILANG_SLIDER)
#error "LUMILANG_LV_NO_IMAGE_BLEND cuts LVGL's blend of a source buffer, which a picture's pixels and a layer are drawn by"
#endif
#if defined(LUMILANG_LV_NO_PICTURES) && LUMILANG_LV_NO_PICTURES && (LUMILANG_IMAGES || LUMILANG_BAR || LUMILANG_SLIDER || LUMILANG_LOOK_SCALE)
#error "LUMILANG_LV_NO_PICTURES cuts LVGL's picture and layer drawing, which an image, a bar's or a slider's fill and a look's scale draw through"
#endif

/* The host's own screens' text larger on a panel denser than 198 dpi (theme/lumilang_fonts.c), which only an image for such a
 * panel needs (lumilang/ports/esp-idf); 0: the stored sizes on every panel. @req UI-237 */
#ifndef LUMILANG_LARGE_TEXT
#define LUMILANG_LARGE_TEXT !LUMILANG_MINIMAL
#endif
#include <stdbool.h>
#include <stdint.h>
void lumilang_type_dpi(int dpi);
bool lumilang_digits_twice(void);
void lumilang_twice(const uint8_t *bits, int32_t bytes_a_row, int32_t w, int32_t h, uint8_t *out, int32_t stride, int32_t first_row, int32_t end_row);
