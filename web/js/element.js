/* <lumilang-screen>: a LumiLang design as an element. Every input is an attribute and a property, every output a DOM event, and every
 * screen of a page draws through one engine (engine.js): a further screen costs its design.
 *
 *   <script type="module" src="lumilang-engine/element"></script>
 *   <lumilang-screen src="thermostat.lumi.json" state='{"temp":21}' width="480" height="320"></lumilang-screen>
 *   el.state = { temp: 22 };  el.addEventListener("lumilang-action", (e) => e.detail.verb);
 *
 * The element has the attributes, the pointer handling, the `lumilang-action` and `lumilang-frame` events and the view observer;
 * engine.js has the loop and the Screen interface. Importing this file on a server touches no browser object. @req WEB-141
 */
import { createEngine } from "./engine.js";
import { listen } from "./touch.js";

const Base = globalThis.HTMLElement ?? class {};
const PLACEHOLDER = { width: 320, height: 240 };   // a box with no size of its own and no width and height

let page = null;
/** The page's engine, made at the first screen that needs it. */
export function pageEngine() { return page ??= createEngine(); }
/** Replaces the page's engine, before the first screen (an engine made with options, or one of a test's). */
export function setEngine(engine) { if (page && page !== engine) throw new Error("the page's engine is already in use"); page = engine; }

const STYLE = `:host{display:block;position:relative;contain:layout paint;touch-action:pan-x pan-y pinch-zoom}
canvas{position:absolute;inset:0;width:100%;height:100%;display:block;touch-action:inherit}
slot[name=placeholder]{display:block;position:absolute;inset:0}
:host([status=ready]) slot[name=placeholder],:host([status=error]) slot[name=placeholder],:host([status=unsupported]) slot[name=placeholder]{display:none}
slot[name=fallback]{display:none;position:absolute;inset:0}
:host([status=unsupported]) slot[name=fallback]{display:block}
slot[name=error]{display:none;position:absolute;inset:0}
:host([status=error]) slot[name=error]{display:block}`;

const intersections = typeof IntersectionObserver === "function"
    ? new IntersectionObserver((entries) => { for (const entry of entries) entry.target._seen(entry.isIntersecting); }, { rootMargin: "200px" })
    : null;

export class LumilangScreen extends Base {
    static observedAttributes = ["src", "state", "theme", "width", "height", "dpi", "shape", "engine", "loading"];

    #canvas; #screen = null; #document = null; #state = null; #fetching = null; #seen = false; #started = false; #boxed = null;
    #status = "empty"; #ready; #settle; #unsubscribe = []; #frames = false; #sizing = null; #grid = null; #error = null; #turn = 0; #size = null;

    constructor() {
        super();
        const root = this.attachShadow({ mode: "open" });
        if (typeof CSSStyleSheet === "function" && "adoptedStyleSheets" in root) {
            const sheet = new CSSStyleSheet();
            sheet.replaceSync(STYLE);
            root.adoptedStyleSheets = [sheet];   // no <style>: a page policy without 'unsafe-inline' still styles it
        } else root.innerHTML = `<style>${STYLE}</style>`;
        // Made one by one, not as markup: a page that requires trusted types refuses innerHTML.
        const slot = (name) => Object.assign(document.createElement("slot"), { name });
        this.#canvas = Object.assign(document.createElement("canvas"), { part: "canvas" });
        root.append(slot("placeholder"), this.#canvas, slot("fallback"), slot("error"));
        this.#newReady();
        const place = ({ clientX, clientY }) => {
            const r = this.#canvas.getBoundingClientRect(), [w, h] = this.#panel();
            return [(clientX - r.left) * w / (r.width || w), (clientY - r.top) * h / (r.height || h)];
        };
        listen(this.#canvas, { screen: () => this.#screen, place, size: () => this.#panel(), turns: () => this.swipe });
    }

    // ---- inputs: each is an attribute and a property ----
    get src() { return this.getAttribute("src"); }
    set src(value) { value == null ? this.removeAttribute("src") : this.setAttribute("src", value); }
    get theme() { return this.getAttribute("theme"); }
    set theme(value) { value == null ? this.removeAttribute("theme") : this.setAttribute("theme", value); }
    get shape() { return this.getAttribute("shape") === "round" ? "round" : "rect"; }
    set shape(value) { this.setAttribute("shape", value); }
    get dpi() { return Number(this.getAttribute("dpi")) || 96; }
    set dpi(value) { this.setAttribute("dpi", value); }
    get width() { return Number(this.getAttribute("width")) || null; }
    set width(value) { value == null ? this.removeAttribute("width") : this.setAttribute("width", value); }
    get height() { return Number(this.getAttribute("height")) || null; }
    set height(value) { value == null ? this.removeAttribute("height") : this.setAttribute("height", value); }
    get engine() { return this.getAttribute("engine") === "own" ? "own" : "shared"; }
    set engine(value) { this.setAttribute("engine", value); }
    get loading() { return ["eager", "idle"].includes(this.getAttribute("loading")) ? this.getAttribute("loading") : "visible"; }
    set loading(value) { this.setAttribute("loading", value); }

    /** Whether a sideways drag turns the pages of a design that has them (`on.swipe`), as on a panel; `swipe="off"` leaves it to the page. */
    get swipe() { return this.getAttribute("swipe") !== "off"; }
    set swipe(value) { value === false || value === "off" ? this.setAttribute("swipe", "off") : this.removeAttribute("swipe"); }

    /** The design as text, an object or bytes; wins over `src`. */
    get document() { return this.#document; }
    set document(value) { this.#document = value; this.#show(); }

    /** The values the design reads: an object, or JSON text. Setting replaces them; `patch(values)` merges. */
    get state() { return this.#state; }
    set state(value) {
        try {
            this.#state = value == null ? null : typeof value === "string" ? JSON.parse(value) : value;
        } catch (error) {   // an attribute written by hand: said as an event, the values stay as they were
            this.#error = { code: "design", message: `state is not JSON: ${error.message}` };
            this.dispatchEvent(new CustomEvent("lumilang-error", { detail: this.#error, bubbles: true, composed: true }));
            return;
        }
        this.#screen?.patch(this.#state ?? {}, { replace: true });
    }

    get status() { return this.#status; }
    get screen() { return this.#screen; }
    get error() { return this.#error; }
    /** Resolves with {ms} at the first picture; rejects with the error before it. */
    get ready() { return this.#ready; }

    patch(values) { this.#state = { ...this.#state, ...values }; this.#screen?.patch(values); }
    touch(x, y, phase = "down") { return this.#screen?.touch(x, y, phase) ?? false; }
    /** Draws the whole screen again from its design. */
    refresh() { this.#show(); }

    // ---- life ----
    connectedCallback() {
        // A property set before the element was defined (server-rendered markup, a framework that ran first) is an own property that hides the
        // accessor: put its value through the accessor.
        for (const name of ["src", "document", "state", "theme", "width", "height", "dpi", "shape", "engine", "loading", "swipe"]) {
            if (Object.hasOwn(this, name)) { const value = this[name]; delete this[name]; this[name] = value; }
        }
        intersections?.observe(this);
        if (this.loading === "eager" || !intersections) this.#seen = true;
        else if (this.loading === "idle") (globalThis.requestIdleCallback ?? ((f) => setTimeout(f, 1)))(() => { this.#seen = true; this.#start(); }, { timeout: 3000 });
        this.#start();
    }

    disconnectedCallback() {
        intersections?.unobserve(this);
        queueMicrotask(() => { if (!this.isConnected) this.#stop(); });   // a node moved in the page disconnects and connects in one task: that costs nothing
    }

    attributeChangedCallback(name, old, value) {
        if (old === value) return;
        if (name === "src") { this.#fetching?.abort(); this.#fetching = null; this.#show(); }
        else if (name === "state") this.state = value;
        else if (["theme", "width", "height", "dpi", "shape", "engine"].includes(name)) { if (name === "width" || name === "height") this.#sizeBox(); this.#show(); }
    }

    addEventListener(type, ...rest) {
        super.addEventListener(type, ...rest);
        if (type === "lumilang-frame" && !this.#frames) { this.#frames = true; this.#subscribeFrames(); }
    }

    _seen(on) { this.#seen = on; this.#screen?.visible(on); if (on) this.#start(); }

    #newReady() { this.#ready = new Promise((resolve, reject) => { this.#settle = { resolve, reject }; }); this.#ready.catch(() => {}); }

    #setStatus(status) { this.#status = status; if (this.isConnected || this.hasAttribute("status")) this.setAttribute("status", status); }

    /** Width and height in panel pixels: the attributes, else the element's box in CSS pixels. */
    #panel() {
        const { width, height } = this;
        if (width && height) return [Math.round(width), Math.round(height)];
        const box = this.getBoundingClientRect?.();
        return [Math.round(width || box?.width || PLACEHOLDER.width), Math.round(height || box?.height || PLACEHOLDER.height)];
    }

    /** With a width and a height and no CSS box of its own, the element keeps their proportion, so the layout does not jump. */
    #sizeBox() {
        const { width, height } = this;
        if (typeof CSSStyleSheet !== "function") return;
        const root = this.shadowRoot;
        if (!this.#boxed) { this.#boxed = new CSSStyleSheet(); root.adoptedStyleSheets = [...root.adoptedStyleSheets, this.#boxed]; }
        // With no size at all the element is as high as a screen of 4:3 is wide (a page's own CSS height or aspect-ratio wins): never 0 px high.
        this.#boxed.replaceSync(width && height ? `:host{width:${width}px;max-width:100%;aspect-ratio:${width}/${height}}` : `:host{aspect-ratio:${PLACEHOLDER.width}/${PLACEHOLDER.height}}`);
    }

    #start() {
        if (this.#started || !this.isConnected || !this.#seen) return;
        this.#started = true;
        this.#sizeBox();
        const engine = pageEngine();
        const screen = this.#screen = engine.open({ canvas: this.#canvas });
        const tell = (type) => (detail) => this.dispatchEvent(new CustomEvent(`lumilang-${type}`, { detail, bubbles: true, composed: true }));
        this.#unsubscribe = [
            screen.on("ready", (detail) => { this.#error = null; this.#setStatus("ready"); this.#settle?.resolve(detail); this.#settle = null; tell("ready")(detail); }),
            screen.on("action", tell("action")),
            screen.on("error", (detail) => {
                this.#error = detail;
                if (!screen.pictured) this.#setStatus(detail.code === "unsupported" ? "unsupported" : "error");
                this.#settle?.reject(Object.assign(new Error(detail.message), detail)); this.#settle = null;
                tell("error")(detail);
            }),
        ];
        if (this.#frames) this.#subscribeFrames();
        if (!this.#seen) screen.visible(false);
        this.#show();
        if (typeof ResizeObserver === "function") {
            this.#sizing = new ResizeObserver(() => {
                if (this.width && this.height) return;
                const [w, h] = this.#panel();
                if (this.#size && (this.#size[0] !== w || this.#size[1] !== h)) this.#show();
            });
            this.#sizing.observe(this);
        }
    }

    #subscribeFrames() {
        if (this.#screen) this.#unsubscribe.push(this.#screen.on("frame", (detail) => this.dispatchEvent(new CustomEvent("lumilang-frame", { detail, bubbles: true, composed: true }))));
    }

    #stop() {
        this.#started = false;
        this.#fetching?.abort();
        this.#fetching = null;
        this.#sizing?.disconnect();
        this.#sizing = null;
        for (const off of this.#unsubscribe) off();
        this.#unsubscribe = [];
        this.#screen?.close();   // its context goes back to the engine; the next screen takes it
        this.#screen = null;
        this.#turn++;
        this.#size = null;
        this.#setStatus("empty");
    }

    /** Draws what the element has: its document, else the one at `src`. */
    async #show() {
        const screen = this.#screen;
        if (!screen) return;
        const turn = ++this.#turn;
        let document = this.#document;
        if (document == null) {
            if (!this.src) { this.#setStatus("empty"); return; }
            this.#setStatus("loading");
            this.#fetching?.abort();
            const control = this.#fetching = new AbortController();
            try {
                const response = await fetch(new URL(this.src, globalThis.document?.baseURI), { signal: control.signal });
                if (!response.ok) throw new Error(`${this.src}: HTTP ${response.status}`);
                document = await response.text();
            } catch (error) {
                if (turn !== this.#turn || control.signal.aborted) return;
                this.#error = { code: "load", message: String(error?.message ?? error) };
                if (!screen.pictured) this.#setStatus("error");
                this.#settle?.reject(Object.assign(new Error(this.#error.message), this.#error)); this.#settle = null;
                this.dispatchEvent(new CustomEvent("lumilang-error", { detail: this.#error, bubbles: true, composed: true }));
                return;
            }
            if (turn !== this.#turn) return;
        }
        if (!this.#settle) this.#newReady();
        if (!screen.pictured) this.#setStatus("loading");
        const [width, height] = this.#size = this.#panel();
        screen.show({ document, state: this.#state, theme: this.theme ?? undefined, size: `${width}x${height}`, shape: this.shape, dpi: this.dpi, engine: this.engine }).catch(() => {});   // `lumilang-error` is how a failure is heard
    }
}

/** Registers `<lumilang-screen>`; no effect where there are no custom elements (a server) or it is registered. */
export function defineLumilangScreen(name = "lumilang-screen") {
    if (typeof customElements === "undefined" || customElements.get(name)) return LumilangScreen;
    customElements.define(name, LumilangScreen);
    return LumilangScreen;
}
