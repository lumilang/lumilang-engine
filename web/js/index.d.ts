/** The version of this build of the package (web/VERSION). */
export const version: string;

export type DesignSource = string | Uint8Array | object;
export type Values = Record<string, unknown>;
export type Phase = "down" | "move" | "up";
export type ScreenStatus = "empty" | "loading" | "ready" | "error" | "unsupported";

/** Where the renderer's module lies: a URL, a Response, its bytes, a compiled module, or a promise of any. */
export type WasmSource = string | URL | Response | ArrayBuffer | Uint8Array | WebAssembly.Module | Promise<string | URL | Response | ArrayBuffer | Uint8Array | WebAssembly.Module>;

export interface EngineOptions {
    /** Screens one shared instance takes before the next opens a second one. Default 200. */
    maxScreens?: number;
    /** `"first"` (default): the module is fetched at the first screen; `"now"`: at createEngine. */
    start?: "first" | "now";
    /** Device pixels per panel pixel: 2 (default, render.wasm) or 1 (render-1x.wasm). */
    density?: 1 | 2;
    /** The theme of a screen that names none. Default `"hearth-dark"`. */
    theme?: string;
    /** Where the module lies. Default: beside this file (`render.wasm`, `render-1x.wasm`). */
    wasm?: WasmSource;
}

export interface ShowOptions {
    document: DesignSource;
    /** The values the design reads: an object or JSON text. */
    state?: Values | string | null;
    theme?: string;
    /** Panel pixels, "WxH". Default "480x320". */
    size?: string;
    shape?: "rect" | "round";
    /** Pixels per inch. Default 96. */
    dpi?: number;
    /** Pixels drawn for each panel pixel, across and down. Default: the engine's. */
    density?: 1 | 2;
    /** Nothing under the design: the page shows wherever it draws nothing. Not with a theme for e-paper. */
    alpha?: boolean;
    /** Feed g.time.* from the page's clock, once a minute, and each second where the design reads g.time.second. */
    clock?: boolean;
    /** `"own"`: an instance of its own instead of a place in the shared one. */
    engine?: "shared" | "own";
    /** The next version of the design on the screen, as while somebody writes it: it is laid over the one there on the same clock;
     * `state` is merged, and a press begun on the last version says nothing. Refused, the promise rejects and the screen goes on as it was. Of another size, shape, dpi, density or theme, or before the first picture, it is a new design. */
    grow?: boolean;
}

export interface ScreenError { code: "load" | "design" | "engine" | "crash" | "unsupported"; message: string }
/** `value`: a number; `text`: what was typed in a text field; `length`: how long a secret field's text is. */
export interface Action { verb: string; from?: string; value?: unknown; text?: string; length?: number }
export interface ScreenEvents {
    ready: { ms: number };
    action: Action;
    /** `still`: nothing has moved for a few frames; `rests`: the last one until a finger, a value or a view wakes the screen; `listed`: the places were looked for anew in this one (`places` says only what changed). */
    frame: { ms: number; first: boolean; still: boolean; rests: boolean; listed: boolean };
    /** Where the screen takes a finger, each time that changed. */
    places: Place[];
    error: ScreenError;
}

/** Pixels over the module's memory: valid for the duration of the call only. */
export interface Pixels { data: Uint8ClampedArray; width: number; height: number }
export interface CanvasLike { width: number; height: number; getContext(kind: "2d", options?: object): { putImageData(image: ImageData, dx: number, dy: number, sx: number, sy: number, w: number, h: number): void } | null }

export interface OpenOptions {
    canvas?: HTMLCanvasElement | CanvasLike | null;
    /** Instead of a canvas: called with each frame's pixels and the [x, y, width, height] areas that changed. */
    paint?: (image: Pixels, areas: number[][]) => void;
}

/** A box that a press or a drag reaches, in panel pixels; `drag.lock`: the one axis it moves along, null for both. The other keys are in places.js. */
export interface Place { name: string; x: number; y: number; w: number; h: number; tap: boolean; hold?: boolean; scrolls?: boolean; off?: boolean; drag: { lock: "x" | "y" | null; slop: number } | null; [key: string]: unknown }

/** A laid-out node; the other keys are in the engine's lumilang/TREEDUMP.md. */
export interface TreeNode { name?: string; type: string; depth: number; x: number; y: number; w: number; h: number; hidden?: boolean; text?: string; [key: string]: unknown }

export class Screen {
    readonly status: ScreenStatus | "closed";
    /** A picture has reached the canvas: a refused design then leaves it. */
    readonly pictured: boolean;
    /** Draws a design. Resolves with {ms} at its first picture; rejects with the error `error` also reports, or with code
     * `replaced` (another show came first) or `closed`, which are no `error` event. */
    show(options: ShowOptions): Promise<{ ms: number }>;
    /** New values, merged into the screen's own (`replace`: the only ones). */
    patch(values: Values, options?: { replace?: boolean }): void;
    /** A pointer sample in panel pixels. False when it was dropped: nothing is drawn to press yet. */
    touch(x: number, y: number, phase?: Phase): boolean;
    /** The nodes of the last frame as the renderer lists them, in panel pixels; empty before the first picture. */
    tree(): TreeNode[];
    /** The sideways swipes the design answers (`on.swipe`): a panel turns its pages with them. */
    readonly swipes: { left: boolean; right: boolean };
    /** A page swipe, as the finger went: the page turns and its verb comes as an `action`. False where the design has none that way. */
    swipe(way: "left" | "right"): boolean;
    /** Where the screen takes a finger, in the order it is drawn, at most 200 ms old; empty before the first picture. */
    places(): Place[];
    /** Out of sight a screen draws nothing and keeps its place. */
    visible(on: boolean): void;
    /** False, out of sight: nobody will see it soon, so its canvas gives its pixels back; true: it is drawn again before it is seen. */
    near(on: boolean): void;
    on<K extends keyof ScreenEvents>(type: K, listener: (detail: ScreenEvents[K]) => void): () => void;
    /** Gives the place back; the next screen takes it. */
    close(): void;
}

export interface EngineInfo {
    screens: number;
    sharing: boolean;
    ended: number;
    hosts: { own: boolean; density: number; screens: number; memory: number }[];
}

export class Engine {
    constructor(options?: EngineOptions);
    readonly defaults: Required<Omit<EngineOptions, "wasm">> & { wasm: WasmSource | null };
    open(options?: OpenOptions): Screen;
    on(type: "error", listener: (detail: ScreenError) => void): () => void;
    /** Its screens no longer share an instance, after three designs ended theirs. */
    on(type: "alone", listener: () => void): () => void;
    /** What the engine holds: screens, instances and each instance's memory in bytes. */
    info(): EngineInfo;
    /** Closes every screen and lets go of every instance. */
    close(): void;
}
export function createEngine(options?: EngineOptions): Engine;

export class LumilangScreen extends HTMLElement {
    src: string | null;
    document: DesignSource | null;
    state: Values | string | null;
    theme: string | null;
    width: number | null;
    height: number | null;
    dpi: number;
    shape: "rect" | "round";
    engine: "shared" | "own";
    loading: "eager" | "visible" | "idle";
    /** Whether a sideways drag turns the pages of a design that has them. Attribute `swipe="off"`: no. */
    swipe: boolean;
    readonly status: ScreenStatus;
    readonly error: ScreenError | null;
    readonly screen: Screen | null;
    readonly ready: Promise<{ ms: number }>;
    patch(values: Values): void;
    touch(x: number, y: number, phase?: Phase): boolean;
    refresh(): void;
    addEventListener<K extends keyof LumilangScreenEventMap>(type: K, listener: (this: LumilangScreen, event: LumilangScreenEventMap[K]) => void, options?: boolean | AddEventListenerOptions): void;
    addEventListener(type: string, listener: EventListenerOrEventListenerObject, options?: boolean | AddEventListenerOptions): void;
}
export interface LumilangScreenEventMap {
    "lumilang-ready": CustomEvent<{ ms: number }>;
    "lumilang-action": CustomEvent<Action>;
    "lumilang-frame": CustomEvent<ScreenEvents["frame"]>;
    "lumilang-error": CustomEvent<ScreenError>;
}
/** Registers <lumilang-screen>. */
export function defineLumilangScreen(name?: string): typeof LumilangScreen;
/** The page's engine, made at the first screen that needs it. */
export function pageEngine(): Engine;
/** Replaces the page's engine before its first screen. */
export function setEngine(engine: Engine | import("./worker-engine.js").WorkerEngine): void;

declare global {
    interface HTMLElementTagNameMap { "lumilang-screen": LumilangScreen }
}
