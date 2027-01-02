/* One engine, many screens: the JavaScript interface of the package.
 *
 *   const engine = createEngine();
 *   const screen = engine.open({ canvas });
 *   await screen.show({ document, state: { temp: 21 }, size: "480x320" });
 *   screen.patch({ temp: 22 });  screen.touch(10, 10, "down");  screen.on("action", ({ verb }) => {});  screen.close();
 *
 * One module is compiled and one instance made per theme and density, and every screen is a context in it (contexts.js): its own tree,
 * clock and touch, while the code, the theme, the fonts and one framebuffer are shared. A further screen costs its document.
 *
 * What it holds, in one place (the pages that drew screens before took this over):
 *   - the engine pool, `ENDED_MOST`, the faulty documents, and "a trap ends the engine, the others start again";
 *   - the frame loop (pacing, the press and its lift, `resume`, cold ticks) and the command line of a frame, reduced to the
 *     processor's live frame;
 *   - painting only the areas a frame changed, and the names show/patch/touch/visible/close;
 *   - the queue of screens drawn in turn within a time budget, the `@@FEV` verbs and the press report.
 * It draws on the thread it is imported on; worker-engine.js runs it in a worker. No `await` lies between select() and reading the picture. @req WEB-141
 */
import { Contexts } from "./contexts.js";
import { frameArgs, tagged, themeEnv } from "./args.js";
import { dragsOf, onThings, placesIn } from "./places.js";
import { resident, timeGlobals } from "./wasi.js";

/** The version of this build of the package (web/VERSION), written in by the build. */
export const version = "0.1.0";

const ENDED_MOST = 3;       // this many shared engines ended by their screens, and the page's screens go back to one each (web engine.js)
const FAULTY_MOST = 256;    // designs remembered as ending an engine, as 64-bit fingerprints
const BUDGET_MS = 12;       // frames drawn in one turn of the loop; the rest wait for the next (the widget's runtime)
// 60 frames a second under a finger and for a moment after it, 30 for a screen that moves by itself, then slower and slower (screen-worker.js).
const TOUCHED_FRAME_MS = 16, FRAME_MS = 33, STILL_MS = 125, ASLEEP_MS = 1000, STEP_MAX_MS = 100, PRESS_TICK_MS = 40, PRESS_SHOWN_MS = 100;
const REDRAW_TICK_MS = 40, SETTLED_TICK_MS = 1000, TOUCHED_FOR_MS = 1200, ASLEEP_AFTER_FRAMES = 40;
// What can move by itself after a long rest: the clock, a path with a period, a movement without end (screen-worker.js).
const MOVES_BY_ITSELF = /(?<![\w.])g\.|"period"|"repeat"\s*:\s*-1/;
// Spelled out, so that a bundler (Vite, webpack 5, Parcel) sees the file and emits it beside the script.
const DEFAULT_WASM = { 2: () => new URL("./render.wasm", import.meta.url), 1: () => new URL("./render-1x.wasm", import.meta.url) };

const PLACES_MS = 200, PLACES_ALONE_MS = 1000;   // between two listings of where a screen takes a finger

const encoder = new TextEncoder();
const textOf = (document) => document instanceof Uint8Array ? new TextDecoder().decode(document) : typeof document === "string" ? document : JSON.stringify(document);
const message = (error) => String(error?.message ?? error);
/** A 64-bit FNV-1a fingerprint of a design's text (two 32-bit lanes), so that the faulty set holds a few bytes per design, not the design. */
function fingerprint(text) {
    let a = 0x811c9dc5, b = 0x01000193 ^ text.length;
    for (let i = 0; i < text.length; i++) { const c = text.charCodeAt(i); a = Math.imul(a ^ c, 0x01000193); b = Math.imul(b ^ c, 0x85ebca6b) ^ (b >>> 13); }
    return `${text.length}:${(a >>> 0).toString(36)}${(b >>> 0).toString(36)}`;
}

/** A screen of another size, density or theme is another tree: the next frame is a cold one. */
const identityOf = ({ size, shape, dpi, density, theme, alpha }) => `${size}|${shape}|${dpi}|${density}|${theme}|${alpha}`;

/** What a design says of its drags that the renderer's list does not (places.js). */
function rulesOf(text, dpi) {
    let design = {};
    try { design = JSON.parse(text) ?? {}; } catch { /* the renderer says what is wrong with it */ }
    const swipe = design.on?.swipe ?? {};
    const verbs = Object.fromEntries(["left", "right"].map((way) => [way, typeof swipe[way] === "string" ? swipe[way] : swipe[way]?.emit]));
    return { verbs, swipes: { left: !!swipe.left, right: !!swipe.right }, drags: dragsOf(design, dpi), things: onThings(design) };
}

/** A compiled module from a URL, a Response, bytes, a Module or a promise of any. Node reads a file: URL itself, which fetch cannot. */
async function compiled(source) {
    source = await source;
    if (source instanceof WebAssembly.Module) return source;
    if (source instanceof Uint8Array || source instanceof ArrayBuffer) return WebAssembly.compile(source);
    if (typeof Response === "function" && source instanceof Response) return WebAssembly.compileStreaming(source).catch(async () => { throw new Error(`${source.url}: HTTP ${source.status}`); });
    const url = new URL(source, globalThis.document?.baseURI ?? undefined);
    if (url.protocol === "file:") {
        const read = "node:fs/promises";
        return WebAssembly.compile(await (await import(/* @vite-ignore */ read)).readFile(url));
    }
    const response = await fetch(url);
    if (!response.ok) throw new Error(`${url}: HTTP ${response.status}`);
    return WebAssembly.compile(await response.arrayBuffer());
}

/** A place in the page's engine for one module (density and theme): one instance, many screens, or one screen's own. */
class Host {
    constructor(key, own) {
        this.key = key;
        this.own = own;
        this.screens = new Set();
        this.taken = 0;          // places given, counting those whose screen is still waiting for the instance
        this.over = false;
        this.instance = null;
        this.contexts = null;    // null: one screen's own instance
        this.live = null;        // without contexts: the screen whose tree the instance holds
        this.ready = null;
    }

    start(module, env) {
        this.ready = resident(module, { env }).then((instance) => {
            this.instance = instance;
            if (!this.own) {
                this.contexts = Contexts.of(module, instance);
                if (!this.contexts) throw new Error("this renderer cannot hold several screens");
            }
            return this;
        });
        return this.ready;
    }
}

export class Engine {
    #options; #modules = new Map(); #pools = new Map(); #due = new Map(); #timer = 0; #listeners = new Map();
    #faulty = new Set(); #owned = new Set(); #ended = 0; #sharing = true; #closed = false; #screens = new Set();

    constructor(options = {}) {
        const { maxScreens = 200, start = "first", density = 2, theme = "hearth-dark", wasm = null } = options;
        if (!(maxScreens >= 1)) throw new RangeError("maxScreens is at least 1");
        if (!DEFAULT_WASM[density]) throw new RangeError("density is 1 or 2");
        if (!["first", "now"].includes(start)) throw new RangeError('start is "first" or "now"');
        this.#options = { maxScreens, start, density, theme, wasm };
        if (start === "now") this.#module(density).catch((error) => this.#emit("error", { code: "engine", message: message(error) }));
    }

    /** A screen of this engine. `canvas`: an HTMLCanvasElement or anything with getContext("2d").putImageData, or `paint(image, areas)`
     * instead, where `image` is {data, width, height} over the module's memory (valid in the call only) and `areas` the [x, y, w, h] that changed. A canvas is clear until its first picture. */
    open({ canvas = null, paint = null } = {}) {
        if (this.#closed) throw new Error("the engine is closed");
        const screen = new Screen(this, canvas, paint);
        this.#screens.add(screen);
        return screen;
    }

    on(type, listener) {
        if (!this.#listeners.has(type)) this.#listeners.set(type, new Set());
        this.#listeners.get(type).add(listener);
        return () => this.#listeners.get(type).delete(listener);
    }

    /** The options in force, with their defaults. */
    get defaults() { return { ...this.#options }; }

    /** What the engine holds: for tests, and to measure. `memory` is each instance's wasm memory in bytes. */
    info() {
        const hosts = [...this.#pools.values()].flat().concat([...this.#owned]).filter((host) => !host.over && host.instance);
        return { screens: this.#screens.size, sharing: this.#sharing, ended: this.#ended,
            hosts: hosts.map((host) => ({ own: host.own, density: host.density, screens: host.screens.size, memory: host.instance.exports.memory.buffer.byteLength })) };
    }

    /** Closes every screen and lets go of every instance; the engine opens no more. */
    close() {
        this.#closed = true;
        for (const screen of [...this.#screens]) screen.close();
        clearTimeout(this.#timer);
        this.#pools.clear();
        this.#owned.clear();
        this.#due.clear();
        this.#faulty.clear();
    }

    // FIRST-SWITCH: the result of the first-switch workflow (why the first further screen is slow) enters here: the default of a
    // `prepare` option and the body of `prepare(document, options)`, which builds a screen ahead of its being shown. Nothing is
    // built here before that result is read; see web/README.md "Not yet".

    // ---- the pool ----

    #module(density) {
        if (!this.#modules.has(density)) {
            const made = compiled(this.#options.wasm ?? DEFAULT_WASM[density]());
            made.catch(() => { if (this.#modules.get(density) === made) this.#modules.delete(density); });   // a failure is not kept: the next screen fetches again
            this.#modules.set(density, made);
        }
        return this.#modules.get(density);
    }

    /** A place for `screen` in an engine: a shared one with room, else a new one; its own when it is asked to be alone, or its document ended an engine before. */
    async _join(screen) {
        const { density, env, alone, text, alpha } = screen;
        const own = alone || !this.#sharing || this.#faulty.has(fingerprint(text));
        const key = [density, alpha, ...env].join("\n");
        let host;
        if (own) { host = new Host(key, true); this.#owned.add(host); }
        else {
            const pool = this.#pools.get(key) ?? this.#pools.set(key, []).get(key);
            host = pool.find((one) => !one.over && one.taken < this.#options.maxScreens);
            if (!host) { host = new Host(key, false); pool.push(host); }
        }
        host.density = density;
        host.taken++;
        try {
            if (!host.ready) { const module = await this.#module(density); host.ready ??= host.start(module, env); }
            await host.ready;
        } catch (error) {
            host.taken--;
            host.over = true;
            this.#owned.delete(host);
            const pool = this.#pools.get(key);
            if (pool) pool.splice(pool.indexOf(host) >>> 0, 1);
            throw error;
        }
        if (host.over) { host.taken--; return null; }   // it ended while this screen waited
        return host;   // a place is kept for the screen; _take puts it in, _unreserve gives the place back
    }

    /** The screen is still wanted: it joins `host`, in a context of its own where the instance has contexts. False: the host ended meanwhile. */
    _take(screen, host) {
        if (host.over) { host.taken--; return false; }
        host.screens.add(screen);
        if (host.contexts) screen.ctx = host.contexts.open();
        return true;
    }

    _unreserve(host) { host.taken--; if (host.own && !host.screens.size) this.#owned.delete(host); }

    _leave(screen, host) {
        if (!host) return;
        if (host.screens.delete(screen)) {
            host.taken--;
            if (host.contexts && !host.over) host.contexts.free(screen.ctx);
            if (host.own) this.#owned.delete(host);   // its one screen is gone
        }
        screen.ctx = null;
    }

    /** After a trap the memory is in the middle of a frame, and after an exit it answers no more: `screen`, which was drawing, ended it for every
     * screen in it. The others start again from their documents and newest values; the document is remembered and gets an engine of its own. */
    _end(host, screen, crashed) {
        if (host.over) return;
        host.over = true;
        this.#owned.delete(host);
        this.#faulty.add(fingerprint(screen.text));
        if (this.#faulty.size > FAULTY_MOST) this.#faulty.delete(this.#faulty.values().next().value);   // the oldest goes: an editor that types designs keeps no history
        // Only a crash counts: a refused design leaves the instance as it was (#refused), and an exit is not a reason for the page's screens to stop sharing.
        if (host.contexts && crashed && ++this.#ended >= ENDED_MOST && this.#sharing) {
            this.#sharing = false;
            this.#emit("alone");
            console.warn("LumiLang: three shared engines ended; the page's screens now have one engine each");
        }
        const pool = this.#pools.get(host.key);
        if (pool) pool.splice(pool.indexOf(host) >>> 0, 1);
        for (const other of [...host.screens]) { host.screens.delete(other); other.ctx = null; if (other !== screen) other._lost(); }
        host.screens.clear();
    }

    // ---- the loop, screens due are drawn in turn within a budget ----

    _schedule(screen, delay = 0) {
        if (this.#closed) return;
        const at = performance.now() + delay;
        const was = this.#due.get(screen);
        if (was !== undefined && was <= at) return;
        this.#due.set(screen, at);
        this.#arm();
    }

    _unschedule(screen) { this.#due.delete(screen); }

    #arm() {
        clearTimeout(this.#timer);
        this.#timer = 0;
        if (!this.#due.size) return;
        const next = Math.min(...this.#due.values());
        this.#timer = setTimeout(() => this.#turn(), Math.max(0, next - performance.now()));
    }

    #turn() {
        this.#timer = 0;
        const began = performance.now();
        const ready = [...this.#due].filter(([, at]) => at <= began).sort((a, b) => a[1] - b[1]);
        for (const [screen] of ready) {
            if (performance.now() - began > BUDGET_MS) break;   // the rest draw in the next turn
            if (this.#due.get(screen) === undefined) continue;
            this.#due.delete(screen);
            const wait = screen._frame();
            if (wait != null && !screen.closed) this._schedule(screen, wait);
        }
        this.#arm();
    }

    _emit(type, detail) { this.#emit(type, detail); }
    #emit(type, detail) { for (const listener of this.#listeners.get(type) ?? []) listener(detail); }
    _forget(screen) { this.#screens.delete(screen); this.#due.delete(screen); }
}

/** One screen: a document, its values, a size, and the picture of them on a canvas. */
export class Screen {
    #engine; #sink; #listeners = new Map(); #host = null; #turn = 0;

    constructor(engine, canvas, paint) {
        this.#engine = engine;
        this.canvas = canvas;
        this.#sink = paint ?? (canvas ? this.#toCanvas.bind(this) : null);
        this.closed = false;
        this.pictured = false;   // a picture has reached the sink: a refused design then leaves it
        this.ctx = null;
        this.visibleNow = true;
        this.bytes = null;
        this.queue = [];
    }

    /** Shows a design. `document`: text, an object or bytes. Options: state (object or JSON text), theme, size ("480x320", panel pixels), shape ("rect"|"round"), dpi (96), density (the engine's), alpha (nothing under the design: the page shows through),
     * clock (feed g.time.*), engine ("shared"|"own"), grow (the next version of the design on the screen, as while somebody writes it: laid over it on the
     * same clock with its values; a press begun on the last version says nothing; refused, the screen goes on as it was). Resolves with {ms} when its first picture is drawn; rejects with the error the same moment `error` is emitted,
     * and with code `replaced` or `closed`, which are no `error` event, when another show() or close() comes first. */
    show({ document, state = null, theme, size = "480x320", shape = "rect", dpi = 96, clock = false, engine: place = "shared", grow = false, density = this.#engine.defaults.density, alpha = false } = {}) {
        if (this.closed) return Promise.reject(new Error("the screen is closed"));
        if (document == null) return Promise.reject(Object.assign(new Error("show needs a document"), { code: "design" }));
        const defaults = this.#engine.defaults;
        // Everything that can be refused is read before any field changes: a bad call leaves the screen as it was.
        let values;
        try { values = state == null ? null : typeof state === "string" ? JSON.parse(state) : { ...state }; }
        catch (error) { return Promise.reject(Object.assign(new Error(`state is not JSON: ${message(error)}`), { code: "design" })); }
        const [width, height] = typeof size === "string" ? size.split("x").map(Number) : [];
        if (!(width > 0 && height > 0)) return Promise.reject(Object.assign(new Error(`size "${size}" is not WxH`), { code: "design" }));
        if (!DEFAULT_WASM[density]) return Promise.reject(Object.assign(new Error("density is 1 or 2"), { code: "design" }));
        // Over the last version that was drawn, or else as a new design.
        const under = grow && this.identity === identityOf({ size, shape, dpi, density, alpha, theme: theme ?? defaults.theme })
            ? this.under ?? { text: this.text, bytes: this.bytes, state: this.state, clock: this.clock } : null;
        this.under = under;
        this.text = textOf(document);
        this.bytes = encoder.encode(this.text);
        this.theme = theme ?? defaults.theme;
        this.density = density;
        this.alpha = alpha;
        this.env = themeEnv(this.theme);
        this.size = size;
        this.shape = shape;
        this.dpi = dpi;
        this.clock = clock;
        this.alone = place === "own";
        this.state = under && values ? { ...under.state, ...values } : under ? under.state : values;
        this.stateText = this.state && JSON.stringify(this.state);
        this.rests = !clock && !MOVES_BY_ITSELF.test(this.text);
        this.beats = clock && this.text.includes("g.time.second");
        this.width = width * this.density;
        this.height = height * this.density;
        this.rules = this.listed = null;
        this.sameFrames = 0;
        this.failed = false;
        if (!under) {
            this.drawn = false;
            this.drawing = 0;      // counts the pictures
            this.placesTold = this.placesMoved = undefined;
            this.identity = null;
            this.whole = true;
            this.touchSample = this.swiped = null;
            this.queue = [];
            this.touchedAt = -TOUCHED_FOR_MS;
            this.heldMs = 0;
            this.pressedAt = -PRESS_SHOWN_MS;
            this.last = performance.now();
            this.minute = null;
            this.missed = false;
        }
        const replaced = this.#settle;
        this.first = new Promise((resolve, reject) => { this.#settle = { resolve, reject }; });
        this.first.catch(() => {});   // the caller may not wait for it; `error` is the other way to hear
        replaced?.reject(Object.assign(new Error("another design was shown before this one was drawn"), { code: "replaced" }));
        const shown = this.first;
        if (under && this.#host) this.#wake(); else this.#acquire(++this.#turn);
        return shown;
    }
    #settle = null;

    /** Joins an engine, then draws. A fault of the module (network, a policy, no WebAssembly) is `engine`. */
    async #acquire(turn) {
        if (this.#host) { this.#engine._leave(this, this.#host); this.#host = null; }
        try {
            const host = await this.#engine._join(this);
            if (turn !== this.#turn || this.closed) { if (host) this.#engine._unreserve(host); return; }
            if (!host || !this.#engine._take(this, host)) return this.#acquire(turn);   // the engine ended while this screen waited
            this.#host = host;
            if (this.visibleNow) this.#engine._schedule(this, 0);
        } catch (error) {
            if (turn !== this.#turn) return;
            this.#fail(error instanceof WebAssembly.CompileError || /Content Security Policy|unsafe-eval/i.test(message(error)) ? "unsupported" : "engine", message(error));
        }
    }

    /** New values: merged into the screen's own, or with `replace` the only ones; it moves to them. */
    patch(values, { replace = false } = {}) {
        if (!this.bytes) return;
        const state = replace ? { ...values } : { ...this.state, ...values }, text = JSON.stringify(state);
        if (text === this.stateText) return;   // the same values again (a framework renders them on every pass): nothing to draw
        this.state = state;
        this.stateText = text;
        this.touchedAt = performance.now();
        this.sameFrames = 0;
        if (!this.visibleNow) this.missed = true;
        this.#wake();
    }

    /** A pointer sample in panel pixels: "down", "move" or "up". Before the first picture there is nothing to press: dropped. A move replaces an undrawn move. */
    touch(x, y, phase = "down") {
        if (!this.drawn) return false;
        const sample = { x, y, down: phase !== "up", move: phase === "move" };
        if (sample.move && this.queue.at(-1)?.move) this.queue.pop();
        this.queue.push(sample);
        this.touchedAt = performance.now();
        if (!sample.move) this.#wake();
        return true;
    }

    /** The sideways swipes the design answers: {left, right}, each true where it does; a panel turns its pages with them. */
    get swipes() {
        if (!this.text) return { left: false, right: false };
        this.rules ??= rulesOf(this.text, this.dpi);
        return this.rules.swipes;
    }

    /** A page swipe, "left" or "right" as the finger went, as a panel's own system layer tells the engine: the page turns and its verb is an `action`. */
    swipe(way) {
        if (!this.drawn || !this.swipes[way]) return false;
        this.swiped = way;
        this.touchedAt = performance.now();
        this.#wake();
        return true;
    }

    /** The nodes of the last frame as the renderer lists them (lumilang/TREEDUMP.md), their x, y, w and h in panel pixels; empty before the first picture. */
    tree() {
        const nodes = tagged(this.#listing(), "W");
        if (this.density !== 1) for (const node of nodes) for (const side of ["x", "y", "w", "h"]) node[side] /= this.density;
        return nodes;
    }

    /** Where the screen takes a finger, in the order it is drawn (places.js); asked again at most every PLACES_MS, and only once it has drawn something else. */
    places() {
        const now = performance.now();
        if (this.listed && (this.listed.drawing === this.drawing || now - this.listed.at < PLACES_MS)) return this.listed.places;
        if (!this.drawn) return [];
        this.rules ??= rulesOf(this.text, this.dpi);
        const { drags, things } = this.rules;
        this.listed = { at: now, drawing: this.drawing, places: placesIn(this.#listing(), drags, this.dpi, this.density, things) };
        return this.listed.places;
    }

    /** `places` is told when they changed, for a page on another thread: soon after a movement or a touch, else once a second, and never under a finger. */
    #tellPlaces(now) {
        if (!this.#listeners.get("places")?.size || this.listed?.told === this.drawing || this.touchSample?.down) return;
        const soon = this.placesMoved !== false || now - this.touchedAt < TOUCHED_FOR_MS;
        if (this.listed && this.listed.drawing !== this.drawing && now - this.listed.at < (soon ? PLACES_MS : PLACES_ALONE_MS)) return;
        const places = this.places(), told = JSON.stringify(places);
        if (!this.listed) return;
        this.listed.told = this.listed.drawing;
        this.placesMoved = told !== this.placesTold;
        if (this.placesMoved) { this.placesTold = told; this.#emit("places", places); }
    }

    #listing() {
        const host = this.#host;
        if (!host || !this.drawn || (!host.contexts && host.live !== this)) return "";
        try {
            host.contexts?.select(this.ctx);
            return host.instance.call("lumilang_tree").stdout;
        } catch (error) {
            this.#ended(host, error);
            return "";
        }
    }

    /** Out of sight a screen draws nothing and keeps its place; back in sight it is drawn whole once. */
    visible(on) {
        if (on === this.visibleNow) return;
        this.visibleNow = on;
        if (on) { this.whole = true; this.#wake(); } else { this.#engine._unschedule(this); if (this.far) this.near(false); }
    }

    /** `near(false)`: nobody will see this screen soon. Out of sight, it gives its canvas's pixels back; near again, it is drawn once before it is seen. */
    near(on) {
        this.far = !on;
        const { canvas } = this;
        if (!on && !this.visibleNow && canvas && this.drawn) { canvas.width = canvas.height = 0; this.emptied = true; }
        else if (on && this.emptied) { this.emptied = false; this.whole = this.ahead = true; this.#wake(); }
    }

    /** `type`: ready {ms} | action {verb, from?, value? | text? | length?} | frame {ms, first, still, rests, listed} | places [place] | error {code, message}. Returns what stops listening. */
    on(type, listener) {
        if (!this.#listeners.has(type)) this.#listeners.set(type, new Set());
        this.#listeners.get(type).add(listener);
        return () => this.#listeners.get(type).delete(listener);
    }

    /** Gives the place back: the next screen takes its context. */
    close() {
        if (this.closed) return;
        this.closed = true;
        this.#turn++;
        this.#settle?.reject(Object.assign(new Error("the screen was closed"), { code: "closed" }));
        this.#engine._leave(this, this.#host);
        this.#host = null;
        this.#engine._forget(this);
        this.bytes = null;
    }

    get status() { return this.closed ? "closed" : this.pictured ? "ready" : this.failed ? "error" : this.bytes ? "loading" : "empty"; }

    #wake() { if (this.bytes && (this.visibleNow || this.ahead) && this.#host && !this.closed) this.#engine._schedule(this, 0); }

    /** Its engine ended under another screen: it starts again from its document and newest values. */
    _lost() {
        this.drawn = false;
        this.touchSample = null;
        this.queue = [];
        this.whole = true;
        this.#host = null;
        this.#acquire(++this.#turn);
    }

    #emit(type, detail) { for (const listener of this.#listeners.get(type) ?? []) listener(detail); }

    #fail(code, text) {
        this.failed = true;
        const error = Object.assign(new Error(text), { code });
        this.#emit("error", { code, message: text });
        this.#engine._emit("error", { code, message: text });
        this.#settle?.reject(error);
        this.#settle = null;
    }

    #toCanvas(image, areas) {
        const { canvas } = this;
        if (canvas.width !== image.width || canvas.height !== image.height) { canvas.width = image.width; canvas.height = image.height; }
        const context = canvas.getContext("2d"), data = new ImageData(image.data, image.width, image.height);
        for (const area of areas) context.putImageData(data, 0, 0, ...area);
    }

    /** One frame; the wait before the next, or null when this screen rests until a finger, a patch or a view wakes it. Called by the engine's loop. */
    _frame() {
        const host = this.#host;
        if (!host || this.closed || !this.bytes || !(this.visibleNow || this.ahead)) return null;
        this.ahead = false;
        const { instance, contexts } = host, began = performance.now();
        const elapsed = Math.min(began - this.last, STEP_MAX_MS);
        this.last = began;
        const identity = identityOf(this);
        const resume = this.drawn && this.identity === identity && (contexts || host.live === this);
        const { under } = this, grown = resume && !!under;
        this.under = null;
        let sample = resume ? this.queue.shift() : null;   // a press that meets a cold start waits for its picture
        const lifts = sample && !sample.down && this.touchSample?.down;
        // The engine reads the finger by its own clock: a lift less than a press tick after a move ends the stroke as a tap where it began.
        if (lifts && this.touchSample.move && this.heldMs < PRESS_TICK_MS) { this.queue.unshift(sample); sample = { ...sample, down: true, move: false, again: true }; }
        else if (lifts && !this.touchSample.move && began - this.pressedAt < PRESS_SHOWN_MS) { this.queue.unshift(sample); sample = null; }
        if (sample) { this.touchSample = sample; this.heldMs = 0; }
        const whole = resume && this.whole;   // the canvas does not hold this screen's last picture, and the framebuffer is other screens'
        const tick = !resume || this.missed ? SETTLED_TICK_MS : Math.max(whole ? REDRAW_TICK_MS : sample && !sample.move ? PRESS_TICK_MS : 1, Math.round(elapsed));
        this.missed = false;
        this.heldMs += tick;
        // The page's clock, as a panel's host feeds it (UI-89): once a minute, and each second to a design that reads them.
        const now = new Date(), minute = Math.floor(now.getTime() / (this.beats ? 1000 : 60000));
        const globals = !resume || (this.clock && minute !== this.minute) ? { ...timeGlobals(now), ...(this.beats && { "g.time.second": now.getSeconds() }) } : null;
        const args = frameArgs({ size: this.size, shape: this.shape, dpi: this.dpi, density: this.density, alpha: this.alpha, theme: this.theme, tick, state: this.stateText,
            globals, resume, grown, touch: resume ? this.touchSample : null, swipe: resume ? this.swiped : null });
        const swiped = resume && this.swiped;
        if (resume) this.swiped = null;
        instance.files.set("cmd", encoder.encode(args.join("\0")));
        if (!resume || grown) instance.files.set("doc.lumi.json", this.bytes);
        // No `await` from here until the picture is on the canvas: the module's memory is every screen's.
        let out, trapped = null;
        try {
            contexts?.select(this.ctx);
            if (whole) contexts?.redraw();
            out = instance.call();
        } catch (error) { trapped = error; }
        const ms = performance.now() - began;
        if (trapped || instance.dead) return this.#ended(host, trapped, out);
        if (out.code !== 0 || /^@@LUMILANG \{"ok":false/m.test(out.stdout)) return this.#refused(out, under, grown);
        this.minute = minute;
        this.identity = identity;
        const first = !this.drawn, shown = first || grown;
        this.drawn = true;
        host.live = this;
        const said = tagged(out.stdout, "FEV"), verb = swiped && this.rules?.verbs[swiped];
        if (verb && !said.some((event) => event.verb === verb)) said.push({ verb, from: `swipe.${swiped}` });   // the renderer says a swipe that set a value, its host any other
        for (const event of said) if (event.verb && !event.verb.startsWith("sys.")) this.#emit("action", event);   // verb, from, and value (a number), text (a field) or length (a secret field)
        const { memory, lumilang_fb, lumilang_fb_dirty } = instance.exports;
        const areas = whole || first ? [[0, 0, this.width, this.height]]
            : contexts ? contexts.areas() : [[...new Int32Array(memory.buffer, lumilang_fb_dirty(), 4)]].filter(([, , wide]) => wide);
        const still = !areas.length;
        if (!still && this.#sink) {
            this.#sink({ data: new Uint8ClampedArray(memory.buffer, lumilang_fb(), this.width * this.height * 4), width: this.width, height: this.height }, areas);
            this.whole = false;
            this.pictured = true;
            this.drawing++;
        }
        this.sameFrames = still ? this.sameFrames + 1 : 0;
        if (shown) {
            this.failed = false;
            this.#emit("ready", { ms });
            this.#settle?.resolve({ ms });
            this.#settle = null;
        }
        this.#tellPlaces(began);
        if (!this.#host) return null;   // the listing ended its engine: it starts again
        const held = (this.touchSample?.down) || began - this.touchedAt < TOUCHED_FOR_MS;
        const pace = held ? TOUCHED_FRAME_MS : this.sameFrames > ASLEEP_AFTER_FRAMES ? ASLEEP_MS : this.sameFrames > 2 ? STILL_MS : FRAME_MS;
        if (sample?.down && !sample.move && !sample.again) this.pressedAt = performance.now();   // on the glass from now
        const rests = pace === ASLEEP_MS && this.rests && !this.queue.length;
        if (this.#listeners.get("frame")?.size) this.#emit("frame", { ms, first: shown, still: this.sameFrames > 2, rests, listed: this.listed?.at >= began });
        if (rests || !this.visibleNow) return null;
        const wait = Math.max(0, pace - (performance.now() - began));
        const lifting = this.touchSample?.down && !this.touchSample.move && this.queue[0]?.down === false;
        return lifting ? Math.min(wait, Math.max(0, this.pressedAt + PRESS_SHOWN_MS - performance.now())) : this.queue.length ? 0 : wait;
    }

    /** The module refused this document and goes on: the picture on the canvas stays, and so does every other screen. */
    #refused(out, under, grown) {
        const line = tagged(out.stdout, "LUMILANG").find((one) => one.ok === false)?.err;
        if (under) {   // the version before it is still up, or starts again where this one had to start cold
            const { text, bytes, state, clock } = under;
            Object.assign(this, { text, bytes, clock, state: { ...state, ...this.state }, rules: null, listed: null, rests: !clock && !MOVES_BY_ITSELF.test(text), beats: clock && text.includes("g.time.second") });
            this.stateText = JSON.stringify(this.state);
        }
        if (!grown) this.drawn = false;   // the next frame is a cold one
        this.#fail("design", out.stderr.split("\n").filter(Boolean).slice(0, 3).join(" ") || line || `the renderer stopped (code ${out.code})`);
        return under ? 0 : null;
    }

    /** The instance trapped or exited. In a shared engine, every other screen starts again elsewhere and this one gets an engine of its own;
     * in its own, this design is what the renderer refuses or crashes on. */
    #ended(host, trapped, out) {
        const why = out ? tagged(out.stdout, "LUMILANG").find((one) => one.ok === false)?.err ?? out.stderr.split("\n").filter(Boolean).slice(0, 3).join(" ") : "";
        this.#engine._end(host, this, !!trapped);
        this.#host = null;
        if (host.contexts) {   // once more, in an engine of its own: the faulty design is remembered
            this.drawn = false;
            this.touchSample = null;
            this.queue = [];
            this.whole = true;
            this.#acquire(++this.#turn);
            return null;
        }
        this.#fail(trapped ? "crash" : "design", why || message(trapped) || "the renderer stopped");
        return null;
    }
}

/** An engine. Options (a beginner sets none): maxScreens 200, start "first" | "now", density 2 | 1, theme "hearth-dark", wasm (where the module lies). */
export function createEngine(options) {
    const engine = new Engine(options);
    return engine;
}
