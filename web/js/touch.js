/* The pointers on a screen that stands in a page that scrolls: who gets a stroke is places.js's rule, this tells the screen and the browser. A finger
 * is the page's unless something under it goes its way; the browser asks at the finger's first move and never again. @req WEB-141 */
import { atPageEdge, atWindowSide, claim, pointerAt, reached } from "./places.js";

const MOVES = ["pointermove", "mousemove", "touchmove"];
const MOVED_PX = 3;      // less tells no direction
const REST_MS = 120;     // a finger at rest so long on something that answers a long press means it
const OFF = -1000;       // off the glass: a press lifted there presses nothing
// A page turn, in shares of the screen's width: a sideways drag from where nothing else goes sideways, as far as this, or a flick (a second's way).
const CLAIM_SHARE = 0.04, TURN_SHARE = 0.25, FLICK_SHARE = 0.6, FLICK_LEAST = 0.08;

/** Follows one pointer on `target`. `screen()`: the Screen, or null; `place(event)`: where one is, in panel pixels; `size()`: the screen's [width, height];
 * `turns()`: whether a sideways drag turns the design's pages. */
export function listen(target, { screen, place, size, turns = () => true }) {
    let press = null;   // {id, finger, from, told, drag, turns, timer, begun: [x, y] in the window, box: the screen's then, at: when, whose: "wait" | "take" | "turn" | "free"}
    const touch = (x, y, phase) => screen()?.touch(x, y, phase);
    const tell = () => { if (!press || press.told) return; press.told = true; clearTimeout(press.timer); touch(...press.from, "down"); };
    /** What was told of the press presses nothing. */
    const untell = () => { clearTimeout(press.timer); if (press.told) { touch(OFF, OFF, "move"); touch(OFF, OFF, "up"); } press.told = false; };
    const end = () => { press = null; for (const type of MOVES) window.removeEventListener(type, moved, { capture: true }); };
    const drop = () => { if (press) { untell(); end(); } };
    const turned = (event) => {
        const across = (place(event)[0] - press.from[0]) / size()[0], far = Math.abs(across), quick = far * 1000 / Math.max(1, event.timeStamp - press.at);
        if (far >= TURN_SHARE || (far >= FLICK_LEAST && quick >= FLICK_SHARE)) screen()?.swipe(across < 0 ? "left" : "right");
    };
    /** Whose the stroke is, once its way is known: a part's under it, the page turn's, or somebody else's. */
    const settle = ({ clientX, clientY }) => {
        const across = clientX - press.begun[0], down = clientY - press.begun[1];
        if (Math.hypot(across, down) < (press.finger ? MOVED_PX : CLAIM_SHARE * press.box.width)) return;
        if (claim(press.drag, across, down, 0) === "take") { press.whose = "take"; tell(); }
        else if (press.turns && Math.abs(across) > Math.abs(down)) { untell(); press.whose = "turn"; }
        else if (press.finger) drop(); else press.whose = "free";
    };
    /* Heard first, on the window: something around the screen may go sideways by the same stroke (a carousel), and is told of it only where the screen has no use for it. */
    const moved = (event) => {
        if (!target.isConnected || event.buttons === 0) return drop();   // it ended where nobody told: the canvas left the page under it
        if (event.type === "pointermove" ? event.pointerId !== press.id : event.touches?.length > 1) return;
        if (press.whose === "wait") settle(event.touches?.[0] ?? event);
        if (!press) return;
        if (press.told && event.type === "pointermove") touch(...place(event), "move");
        if (press.whose === "free" || (press.whose === "wait" && !press.drag && !press.turns)) return;
        event.stopPropagation();
        if (press.whose !== "wait" && event.type === "touchmove" && event.cancelable) event.preventDefault();   // the page stands still
    };
    target.addEventListener("pointerdown", (event) => {
        if (event.button) return;
        if (event.isPrimary) drop();   // a press whose lift never came: the canvas was out of the page by then
        if (press) return;
        target.setPointerCapture?.(event.pointerId);
        const from = place(event), finger = event.pointerType === "touch", box = target.getBoundingClientRect(), wide = document.documentElement.clientWidth, { left, right } = screen()?.swipes ?? {};
        press = { id: event.pointerId, finger, from, told: false, drag: null, timer: 0, begun: [event.clientX, event.clientY], box, whose: "wait", at: event.timeStamp };
        press.turns = !!(left || right) && turns() && !(finger && atWindowSide(event.clientX, wide));   // a finger from there is the browser's: back to the page before
        for (const type of MOVES) window.addEventListener(type, moved, { capture: true, passive: false });
        const places = screen()?.places() ?? [], { tap, drag: bound } = reached(places, ...from.map(Math.round));
        const own = tap?.moves && !tap.off ? { ...tap.moves, atPress: true } : null, drag = bound ?? own;   // a slider or an arc without a `bind` goes with a finger too
        if (!finger) { press.drag = drag; tell(); return; }
        if (drag && !atPageEdge(places, box, wide, size()[0], event.clientX, from)) press.drag = drag;
        // A press the screen knows of ends as a tap wherever the finger lifts, so it hears of one at once only where a drag may take it, and not where
        // that would set its value now while the page may still scroll.
        if (press.drag && !(press.drag.atPress && press.drag.lock)) tell(); else if (tap?.hold) press.timer = setTimeout(tell, REST_MS);
    });
    target.addEventListener("pointermove", (event) => {
        if (press || event.pointerType !== "mouse") return;
        const places = screen()?.places() ?? [], [width, height] = size();
        target.style.cursor = pointerAt({ places, width, height }, ...place(event).map(Math.round));
    });
    target.addEventListener("pointerup", (event) => {
        if (event.pointerId !== press?.id) return;
        const { x, y } = target.getBoundingClientRect(), { box, whose } = press;
        if (whose === "turn") turned(event);
        else if (whose === "free" && Math.hypot(x - box.x, y - box.y) > MOVED_PX) untell();   // what is around it went with the stroke
        else { tell(); touch(...place(event), "up"); }
        end();
    });
    target.addEventListener("pointercancel", (event) => { if (event.pointerId === press?.id) drop(); });   // the browser scrolls the page with it
    target.addEventListener("lostpointercapture", (event) => { if (event.pointerId === press?.id) drop(); });   // after a lift the press is over already
    target.addEventListener("touchstart", (event) => { if (event.touches.length > 1) drop(); }, { passive: true });   // two fingers zoom the page
}
