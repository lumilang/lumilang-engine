/* The worker's side of worker-engine.js: the package's own engine (engine.js), told by messages. Nothing here draws or keeps a rule of its own.
 * To it: {kind: "engine", options} first, {kind: "wasm", source | error}, {kind: "forget", key}, and with a screen's `id`: open, show, call, listen.
 * From it: {id, kind: "shown" | "failed", turn, ...}, {id, kind: "event", type, detail, turn}, {id, kind: "pixels", ...}. @req WEB-141 */
import { createEngine } from "./engine.js";

const screens = new Map(), turns = new Map(), canvases = new Map();   // a canvas is handed over once in its life, and its next screen draws on it again
let engine = null, moduleCame = null;

const plain = ({ code, message }) => ({ code, message: String(message) });
/** For a page that cannot hand its canvas over: the box around what changed, copied out of the module's memory. */
const posting = (id) => ({ data, width, height }, areas) => {
    const x = Math.min(...areas.map((area) => area[0])), y = Math.min(...areas.map((area) => area[1]));
    const w = Math.max(...areas.map((area) => area[0] + area[2])) - x, h = Math.max(...areas.map((area) => area[1] + area[3])) - y;
    const pixels = new Uint8ClampedArray(w * h * 4);
    for (let row = 0; row < h; row++) pixels.set(data.subarray(((y + row) * width + x) * 4, ((y + row) * width + x + w) * 4), row * w * 4);
    self.postMessage({ id, kind: "pixels", x, y, w, h, width, height, pixels }, [pixels.buffer]);
};

const tells = {
    engine({ options, given }) { engine = createEngine({ ...options, wasm: given ? new Promise((resolve, reject) => { moduleCame = { resolve, reject }; }) : null }); engine.on("alone", () => self.postMessage({ kind: "alone" })); },
    wasm({ source, error }) { if (error) moduleCame.reject(new Error(error)); else moduleCame.resolve(source); },
    forget({ key }) { canvases.delete(key); },
    open({ id, key, canvas }) {
        if (canvas) canvases.set(key, canvas);
        const screen = engine.open(key ? { canvas: canvases.get(key) } : { paint: posting(id) });
        screens.set(id, screen);
        for (const type of ["ready", "action", "error", "places"]) tells.listen({ id, type });
    },
    listen({ id, type }) { screens.get(id)?.on(type, (detail) => self.postMessage({ id, kind: "event", type, detail, turn: turns.get(id) })); },
    show({ id, turn, options }) {
        turns.set(id, turn);
        screens.get(id)?.show(options).then(({ ms }) => self.postMessage({ id, kind: "shown", turn, ms, swipes: screens.get(id)?.swipes }), (error) => self.postMessage({ id, kind: "failed", turn, error: plain(error) }));
    },
    call({ id, name, args }) {
        screens.get(id)?.[name](...args);
        if (name === "close") { screens.delete(id); turns.delete(id); }
    },
};
self.onmessage = ({ data }) => tells[data.kind]?.(data);
