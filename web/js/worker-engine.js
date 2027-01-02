/* The engine in a worker: a page that scrolls and answers while its screens draw. The same interface as engine.js, drawn by the same code.
 *
 *   import { createWorkerEngine } from `lumilang-engine/worker`:
 *   const engine = createWorkerEngine();          // or setEngine(createWorkerEngine()), before the first <lumilang-screen>
 *   const screen = engine.open({ canvas });  await screen.show({ document, state, size: "480x320" });
 *
 * Only a page that imports this file loads the worker. What differs: a canvas is handed over, so nothing else can draw on it; what a screen
 * says comes a message later; and there is no `tree()`, the places are sent instead. @req WEB-141 */

const MADE = ["ready", "action", "error", "places"];   // told by every screen; the others only once somebody listens

class Listeners {
    #lists = new Map();
    on(type, listener) {
        if (!this.#lists.has(type)) this.#lists.set(type, new Set());
        this.#lists.get(type).add(listener);
        return () => this.#lists.get(type).delete(listener);
    }
    _emit(type, detail) { for (const listener of this.#lists.get(type) ?? []) listener(detail); }
}

/** What a worker can be sent of a module's source: an absolute URL, bytes or a compiled module. */
async function sendable(source) {
    source = await source;
    if (typeof source === "string" || source instanceof URL) return new URL(source, globalThis.document?.baseURI).href;
    if (typeof Response === "function" && source instanceof Response) {
        if (!source.ok) throw new Error(`${source.url}: HTTP ${source.status}`);
        return source.arrayBuffer();
    }
    return source;
}

export class WorkerEngine extends Listeners {
    #worker; #screens = new Map(); #next = 1; #keys = new WeakMap(); #gone; #broken = null;

    constructor({ worker = null, wasm = null, ...options } = {}) {
        super();
        this.#worker = worker ?? new Worker(new URL("./worker.js", import.meta.url), { type: "module" });
        this.#worker.onmessage = ({ data }) => (data.kind === "alone" ? this._emit("alone") : this.#screens.get(data.id)?._hear(data));
        // A worker that never loads (a page policy, an old browser): every screen says so, and the page's placeholder stays.
        this.#worker.onerror = (event) => {
            this.#broken = { code: "unsupported", message: event.message || "the worker did not start" };
            for (const screen of this.#screens.values()) screen._broken(this.#broken);
        };
        this.#gone = typeof FinalizationRegistry === "function" ? new FinalizationRegistry((key) => this.#worker.postMessage({ kind: "forget", key })) : null;
        this.#worker.postMessage({ kind: "engine", options, given: wasm != null });
        if (wasm != null) sendable(wasm).then((source) => this.#worker.postMessage({ kind: "wasm", source }), (error) => this.#worker.postMessage({ kind: "wasm", error: String(error?.message ?? error) }));
    }

    open({ canvas } = {}) {
        if (!this.#worker) throw new Error("the engine is closed");
        if (!canvas) throw new TypeError("a worker's screen needs a canvas");
        const id = this.#next++, screen = new WorkerScreen(this, id, canvas);
        this.#screens.set(id, screen);
        let key = this.#keys.get(canvas), handed = null;
        if (!key && typeof OffscreenCanvas === "function" && canvas.transferControlToOffscreen) {
            handed = canvas.transferControlToOffscreen();
            this.#keys.set(canvas, key = id);
            this.#gone?.register(canvas, key);
        }
        this._post({ id, kind: "open", key, canvas: handed }, handed ? [handed] : []);
        if (this.#broken) queueMicrotask(() => screen._broken(this.#broken));
        return screen;
    }

    close() {
        for (const screen of [...this.#screens.values()]) screen.close();
        this.#worker?.terminate();
        this.#worker = null;
    }

    get _fault() { return this.#broken; }
    _post(message, transfer = []) { this.#worker?.postMessage(message, transfer); }
    _forget(id) { this.#screens.delete(id); }
}

/** A screen of the worker, as engine.js's Screen. */
export class WorkerScreen extends Listeners {
    #engine; #id; #turn = 0; #waiting = null; #places = []; #asked = new Set(MADE); #failed = false;

    constructor(engine, id, canvas) {
        super();
        this.#engine = engine;
        this.#id = id;
        this.canvas = canvas;
        this.closed = false;
        this.pictured = false;
        this.swipes = { left: false, right: false };   // the ways a sideways drag turns a page of the design on the screen
    }

    show(options = {}) {
        if (this.closed) return Promise.reject(new Error("the screen is closed"));
        const turn = ++this.#turn;
        this.#reject("replaced", "another design was shown before this one was drawn");
        this.#failed = false;
        const shown = new Promise((resolve, reject) => { this.#waiting = { turn, resolve, reject }; });
        shown.catch(() => {});   // `error` is the other way to hear
        this.#engine._post({ id: this.#id, kind: "show", turn, options });
        if (this.#engine._fault) queueMicrotask(() => this._broken(this.#engine._fault));
        return shown;
    }
    patch(...args) { this.#call("patch", args); }
    touch(...args) { if (this.pictured) this.#call("touch", args); return this.pictured; }
    visible(...args) { this.#call("visible", args); }
    near(...args) { this.#call("near", args); }
    /** Turns a page as a sideways drag does; false if the design has none that way. */
    swipe(way) { if (this.swipes[way]) this.#call("swipe", [way]); return !!this.swipes[way]; }
    /** Where the screen takes a finger, as the worker sent it last. */
    places() { return this.#places; }
    on(type, listener) {
        if (!this.#asked.has(type)) { this.#asked.add(type); this.#engine._post({ id: this.#id, kind: "listen", type }); }
        return super.on(type, listener);
    }
    close() {
        if (this.closed) return;
        this.#call("close", []);
        this.closed = true;
        this.#reject("closed", "the screen was closed");
        this.#engine._forget(this.#id);
    }
    get status() { return this.closed ? "closed" : this.pictured ? "ready" : this.#failed ? "error" : this.#turn ? "loading" : "empty"; }

    #call(name, args) { if (!this.closed) this.#engine._post({ id: this.#id, kind: "call", name, args }); }
    #reject(code, text) { this.#waiting?.reject(Object.assign(new Error(text), { code })); this.#waiting = null; }

    _hear(data) {
        if (data.kind === "event") {
            if (data.turn !== this.#turn && ["ready", "frame", "places"].includes(data.type)) return;   // of the design before, said while this one was on its way
            if (data.type === "ready") this.pictured = true;
            else if (data.type === "places") this.#places = data.detail;
            else if (data.type === "error") { this.#failed = true; this.#engine._emit("error", data.detail); }
            this._emit(data.type, data.detail);
        } else if (data.kind === "pixels") {
            const { canvas } = this, { width, height } = data;
            if (canvas.width !== width || canvas.height !== height) { canvas.width = width; canvas.height = height; }
            canvas.getContext("2d").putImageData(new ImageData(data.pixels, data.w, data.h), data.x, data.y);
        } else if (data.turn === this.#waiting?.turn) {
            if (data.kind === "shown") { this.swipes = data.swipes ?? this.swipes; this.#waiting.resolve({ ms: data.ms }); this.#waiting = null; }
            else this.#reject(data.error.code, data.error.message);
        }
    }
    _broken(error) {
        this.#failed = true;
        this.pictured = false;
        this._emit("error", error);
        this.#engine._emit("error", error);
        this.#reject(error.code, error.message);
    }
}

export const createWorkerEngine = (options) => new WorkerEngine(options);
