/* The pointers on a screen that stands in a page that scrolls: who gets a stroke is places.js's rule, this tells the screen and the browser. A finger
 * is the page's unless something under it goes its way; the browser asks at the finger's first move and never again. @req WEB-141 */
import { atPageEdge, claim, pointerAt, reached } from "./places.js";

const MOVED_PX = 3;      // less tells no direction
const REST_MS = 120;     // a finger at rest so long on something that answers a long press means it
const OFF = -1000;       // off the glass: a press lifted there presses nothing

/** Follows one pointer on `target`. `screen()`: the Screen, or null; `place(event)`: where one is, in panel pixels; `size()`: the screen's [width, height]. */
export function listen(target, { screen, place, size }) {
    let press = null;   // {id, from, told, drag, timer, begun: [x, y] in the window, whose: "wait" | "take"}
    const touch = (x, y, phase) => screen()?.touch(x, y, phase);
    const tell = () => { if (!press || press.told) return; press.told = true; clearTimeout(press.timer); touch(...press.from, "down"); };
    const drop = () => {
        if (!press) return;
        clearTimeout(press.timer);
        if (press.told) { touch(OFF, OFF, "move"); touch(OFF, OFF, "up"); }
        press = null;
    };
    target.addEventListener("pointerdown", (event) => {
        if (event.button) return;
        if (event.isPrimary) drop();   // a press whose lift never came: the canvas was out of the page by then
        if (press) return;
        target.setPointerCapture?.(event.pointerId);
        const from = place(event), finger = event.pointerType === "touch";
        press = { id: event.pointerId, from, told: false, drag: null, timer: 0, begun: [event.clientX, event.clientY], whose: "wait" };
        if (!finger) { tell(); return; }
        const places = screen()?.places() ?? [], { tap, drag: bound } = reached(places, ...from.map(Math.round)), box = target.getBoundingClientRect();
        const own = tap?.moves && !tap.off ? { ...tap.moves, atPress: true } : null, drag = bound ?? own;   // a slider or an arc without a `bind` goes with a finger too
        if (drag && !atPageEdge(places, box, document.documentElement.clientWidth, size()[0], event.clientX, from)) press.drag = drag;
        // A press the screen knows of ends as a tap wherever the finger lifts, so it hears of one at once only where a drag may take it, and not where
        // that would set its value now while the page may still scroll.
        if (press.drag && !(press.drag.atPress && press.drag.lock)) tell(); else if (tap?.hold) press.timer = setTimeout(tell, REST_MS);
    });
    target.addEventListener("pointermove", (event) => {
        if (!press && event.pointerType === "mouse") {
            const places = screen()?.places() ?? [], [width, height] = size();
            target.style.cursor = pointerAt({ places, width, height }, ...place(event).map(Math.round));
        }
        if (event.pointerId === press?.id && press.told) touch(...place(event), "move");
    });
    target.addEventListener("pointerup", (event) => {
        if (event.pointerId !== press?.id) return;
        tell();
        touch(...place(event), "up");
        press = null;
    });
    target.addEventListener("pointercancel", (event) => { if (event.pointerId === press?.id) drop(); });   // the browser scrolls the page with it
    target.addEventListener("touchstart", (event) => { if (event.touches.length > 1) drop(); }, { passive: true });   // two fingers zoom the page
    target.addEventListener("touchmove", (event) => {
        if (!press || event.touches.length > 1) return;
        if (press.whose === "wait") {
            const across = event.touches[0].clientX - press.begun[0], down = event.touches[0].clientY - press.begun[1];
            if (Math.hypot(across, down) < MOVED_PX) return;
            if (claim(press.drag, across, down, 0) !== "take") { drop(); return; }
            press.whose = "take";
            tell();
        }
        if (event.cancelable) event.preventDefault();
    }, { passive: false });
}
