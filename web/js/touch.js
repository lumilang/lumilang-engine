/* A finger on a screen that stands in a page that scrolls: the screen's where something under it goes the finger's way, else the page's.
 * The browser asks once, at the finger's first move, so the answer comes from the nodes of the last frame (Screen.tree()). @req WEB-141 */

/** Which ways the nodes under (x, y) go with a finger, both in the tree's pixels: "", "x", "y" or "xy". */
export function dragsAt(nodes, x, y) {
    const open = [];   // the box its ancestors leave of a node, by depth: what lies outside it is not there
    let ways = "", away = Infinity;
    for (const node of nodes) {
        if (node.depth > away) continue;   // in a view that is put away
        away = node.hidden ? node.depth : Infinity;
        if (node.hidden) continue;
        const up = open[node.depth - 1] ?? [-Infinity, -Infinity, Infinity, Infinity];
        const [left, top, right, bottom] = open[node.depth] = [Math.max(up[0], node.x), Math.max(up[1], node.y), Math.min(up[2], node.x + node.w), Math.min(up[3], node.y + node.h)];
        if (x < left || x >= right || y < top || y >= bottom || node.enabled === false) continue;
        if (node.drag || node.gesture === "exclude" || node.type === "arc" && node.clickable) ways += "xy";
        else if (node.type === "slider") ways += node.w >= node.h ? "x" : "y";
        if (node.scroll_x_max > 0) ways += "x";
        if (node.scroll_y_max > 0) ways += "y";
    }
    return (ways.includes("x") ? "x" : "") + (ways.includes("y") ? "y" : "");
}

const MOVED_PX = 3;      // less tells no direction
const PRESS_MS = 90;     // a finger that scrolls the page has moved by then, and the screen never hears of it
const OFF = -1000;       // off the glass: a press lifted there presses nothing

/** Sends the pointers on `target` to a screen: `touch(x, y, phase)` in panel pixels, `place(event)` where one is, `drags(x, y)` as dragsAt. */
export function listen(target, { touch, place, drags }) {
    let press = null;   // {id, at: [x, y], told, timer}: the one finger or button the screen follows
    let finger = null;  // {x, y, ways, mine}: where a touch began in the window, and whose it is once known
    const tell = () => { if (!press || press.told) return; press.told = true; clearTimeout(press.timer); touch(...press.at, "down"); };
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
        press = { id: event.pointerId, at: place(event), told: false, timer: 0 };
        if (event.pointerType === "touch") press.timer = setTimeout(tell, PRESS_MS); else tell();
    });
    target.addEventListener("pointermove", (event) => {
        if (event.pointerId !== press?.id) return;
        if (press.told) touch(...place(event), "move");
    });
    target.addEventListener("pointerup", (event) => {
        if (event.pointerId !== press?.id) return;
        tell();
        touch(...place(event), "up");
        press = null;
    });
    target.addEventListener("pointercancel", (event) => { if (event.pointerId === press?.id) drop(); });   // the browser scrolls the page with it
    target.addEventListener("touchstart", (event) => {
        if (event.touches.length > 1) { finger = null; drop(); return; }   // two fingers zoom the page
        const [{ clientX, clientY }] = event.touches;
        finger = { x: clientX, y: clientY, ways: drags(...place({ clientX, clientY })), mine: false };
    }, { passive: true });
    target.addEventListener("touchmove", (event) => {
        if (!finger) return;
        const across = Math.abs(event.touches[0].clientX - finger.x), down = Math.abs(event.touches[0].clientY - finger.y);
        if (!finger.mine) {
            if (Math.max(across, down) < MOVED_PX) return;
            finger.mine = finger.ways.includes(across > down ? "x" : "y");
            if (finger.mine) tell(); else { finger = null; return; }
        }
        if (event.cancelable) event.preventDefault();
    }, { passive: false });
}
