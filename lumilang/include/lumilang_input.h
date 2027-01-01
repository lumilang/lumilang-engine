#pragma once
/* LumiLang's input group: keys, swipes, keypad focus and a finger on the glass. Optional beside lumilang.h. @req FMT-12 */
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "lumilang_keys.h"


/* The screen document's `on.swipe` verb for `dir` ("left", "right", "up"), "" for a claim with a `set` and no
 * emit, or NULL. lumilang_swipe() writes the `set` locally, emits the verb, and answers whether the document claimed
 * the swipe; false leaves it to the system. @req UI-53 */
const char *lumilang_swipe_verb(const char *dir);
bool lumilang_swipe(const char *dir);

/* @req HW-33 @req UI-100. Keypad focus. Once started, every record with a tap, hold or set is a stop in tree order,
 * and a built document takes focus. lumilang_focus_key moves focus by a key's role or acts on the focused record, and
 * returns 0: void costs esp32c3 412 B, a register restore before each tail call. */
void lumilang_focus_start(bool animate, bool can_back);
uint32_t lumilang_focus_key(lumilang_key_role_t role);
/* A knob (a rotary encoder): lumilang_focus_knob() once, after lumilang_focus_start(); then lumilang_focus_turn() from the
 * key read with the clicks since the last one, clockwise above 0. Its press is a LUMILANG_KEY_ACT. */
void lumilang_focus_knob(void);
void lumilang_focus_turn(int clicks);
/* BACK's first rungs: the keyboard, slider edit mode (restoring the value), a focus group, then the topmost layer
 * shown when its `dismiss` is `tap-outside`. False: the system's back. */
bool lumilang_focus_back(void);
/* A touch panel's back gesture, first: the keyboard closes, else the topmost tap-outside layer is dismissed as a tap
 * on its scrim. False: the app's back. @req UI-111 */
bool lumilang_back(void);
/* A slider or arc being edited goes back to its value; the panel calls this as it goes off. */
void lumilang_focus_cancel_edit(void);
/* The focus ring shown (a key) or hidden (a touch); whether it also hides after ten idle seconds (a touch screen
 * that is not e-paper); a key held from 300 ms thickens it. @req UI-101 */
void lumilang_focus_ring(bool show);
void lumilang_focus_ring_idles(bool on);
void lumilang_focus_hold(bool held);
/* The port's key read, run on LumiLang's key clock from now on (a read period of the display's refresh); a focus move
 * inside it is a key's, which shows the ring. lumilang_keys_read() runs it now. False: no memory for the clock. */
typedef void (*lumilang_keys_read_t)(void);
bool lumilang_keys_start(lumilang_keys_read_t read);
void lumilang_keys_read(void);
/* The named layer (the navigation bar) is one stop: act enters it, back leaves; call it before the layer loads. */
void lumilang_focus_group(const char *layer);

/* The on-screen keyboard a text field opened (lumilang/SPEC.md 7, Text entry): whether it is up, and the system's
 * back closing it first; false when there was none. @req UI-106 */
bool lumilang_keyboard_open(void);
bool lumilang_keyboard_back(void);

/* Every record scroller held still (true) until released (false): the bottom strip's stroke is the gesture layer's,
 * as an object is held by taking its LV_OBJ_FLAG_SCROLLABLE off. @req UI-5 */
void lumilang_scroll_hold(bool hold);

/* What owns a press at (`x`, `y`) on the screen's document, from the topmost node there that is either: LUMILANG_CLAIM_STRIP,
 * one that claimed its gesture strip back (a drag, or `touch-action: none`; a shaped one its shape); LUMILANG_CLAIM_SIDEWAYS,
 * a scroller that scrolls sideways and has room to; 0, neither. Asked once a press. @req UI-4 @req UI-88 @req UI-98 */
enum { LUMILANG_CLAIM_STRIP = 1, LUMILANG_CLAIM_SIDEWAYS = 2 };
unsigned lumilang_claims_at(int32_t x, int32_t y);

/* The screen's document drawn and pressed `dx` px to the side of where it was laid out, 0 back in place: a page drag
 * following the finger. @req UI-98 */
void lumilang_screen_shift(int32_t dx);

/* Whether a finger is on the glass: a screen that redraws on a timer waits for it to lift, or the press is lost
 * with the widget it landed on (lumilang/TOUCH.md rule 6). */
bool lumilang_touch_down(void);

/* Called on the UI task around a live drag's write of its values: `after` false just before it, true just after
 * with `moved` saying whether a value changed; the board's touch instrument times it. NULL costs one compare.
 * @req UI-90 */
typedef void (*lumilang_drag_probe_t)(bool after, bool moved);
void lumilang_set_drag_probe(lumilang_drag_probe_t probe);
