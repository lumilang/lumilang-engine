#pragma once
/* The parts of the engine a build may leave out (lumilang/engine/CLAUDE.md, "Parts a build may leave out"): each LUMILANG_<PART> is 1, which keeps it, in every
 * shipped image; a build that states 0 leaves the part's code out, and a document that needs it is refused or, where
 * the part is a look, drawn without it. LUMILANG_MINIMAL 1 turns every part off that the build does not name. @req UI-208 */
#ifndef LUMILANG_MINIMAL
#define LUMILANG_MINIMAL 0
#endif
#ifndef LUMILANG_SHAPES
#define LUMILANG_SHAPES !LUMILANG_MINIMAL       /* `shapes` groups, `line`, `polygon`, paths, flows, routes */
#endif
#ifndef LUMILANG_SCENE3D
#define LUMILANG_SCENE3D LUMILANG_SHAPES        /* a shapes group's 3D scene */
#endif
#ifndef LUMILANG_CONTROLS
#define LUMILANG_CONTROLS !LUMILANG_MINIMAL     /* `slider`, `bar`, `arc`, `toggle` */
#endif
#ifndef LUMILANG_TEXT_INPUT
#define LUMILANG_TEXT_INPUT !LUMILANG_MINIMAL   /* `input` and the on-screen keyboard */
#endif
#ifndef LUMILANG_IMAGES
#define LUMILANG_IMAGES !LUMILANG_MINIMAL       /* `image` */
#endif
#ifndef LUMILANG_DRAG
#define LUMILANG_DRAG !LUMILANG_MINIMAL         /* `drag` */
#endif
#ifndef LUMILANG_TIMED
#define LUMILANG_TIMED !LUMILANG_MINIMAL        /* a look's `repeat` and `on` motions; 0: refused as part:timed, and fades, reveals and carries land at once */
#endif
#ifndef LUMILANG_EASE
#define LUMILANG_EASE !LUMILANG_MINIMAL         /* a value's `ease`; 0: refused as part:ease */
#endif
#ifndef LUMILANG_FACES
#define LUMILANG_FACES !LUMILANG_MINIMAL        /* the six text faces, the two icon faces and LVGL's fallback face; 0: every role draws hearth_caption_12 */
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
#ifndef LUMILANG_GLOBALS
#define LUMILANG_GLOBALS !LUMILANG_MINIMAL      /* a document's `globals`: values the host feeds (lumilang_value_set_number) */
#endif
#ifndef LUMILANG_FOCUS
#define LUMILANG_FOCUS !LUMILANG_MINIMAL        /* keys and an encoder: focus stops, the ring, edit mode (lumilang_focus_start) */
#endif
#if LUMILANG_CONTROLS && !LUMILANG_DRAG
#error "LUMILANG_CONTROLS 1 needs LUMILANG_DRAG 1: a finger moves a bound slider and an arc through the drag part"
#endif
#if LUMILANG_LISTS && !LUMILANG_SCROLL
#error "LUMILANG_LISTS 1 needs LUMILANG_SCROLL 1: a scrolling list realises its rows as it scrolls"
#endif
#if LUMILANG_SCENE3D && !LUMILANG_SHAPES
#error "LUMILANG_SCENE3D 1 needs LUMILANG_SHAPES 1: a scene is a shapes group"
#endif
#if defined(LUMILANG_LV_NO_PICTURES) && LUMILANG_LV_NO_PICTURES && (LUMILANG_IMAGES || LUMILANG_CONTROLS || LUMILANG_LOOK_SCALE)
#error "LUMILANG_LV_NO_PICTURES cuts LVGL's picture and layer drawing, which an image, a bar and a look's scale draw through"
#endif
