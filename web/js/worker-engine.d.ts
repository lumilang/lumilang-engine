import type { EngineOptions, Place, ScreenEvents, ScreenStatus, ShowOptions, Values, Phase } from "./index.js";

export interface WorkerEngineOptions extends EngineOptions {
    /** A worker already started from `lumilang-engine/worker.js`. Default: the engine starts its own. */
    worker?: Worker;
}

/** As `Screen` of `lumilang-engine`, drawn by the worker; without `tree()`. */
export class WorkerScreen {
    readonly status: ScreenStatus | "closed";
    readonly pictured: boolean;
    readonly closed: boolean;
    show(options: ShowOptions): Promise<{ ms: number }>;
    patch(values: Values, options?: { replace?: boolean }): void;
    touch(x: number, y: number, phase?: Phase): boolean;
    visible(on: boolean): void;
    near(on: boolean): void;
    readonly swipes: { left: boolean; right: boolean };
    swipe(way: "left" | "right"): boolean;
    /** Where the screen takes a finger, as the worker sent it last. */
    places(): Place[];
    on<K extends keyof ScreenEvents>(type: K, listener: (detail: ScreenEvents[K]) => void): () => void;
    close(): void;
}

export class WorkerEngine {
    /** The canvas is handed to the worker: nothing else can draw on it afterwards. */
    open(options: { canvas: HTMLCanvasElement }): WorkerScreen;
    on(type: "error", listener: (error: ScreenEvents["error"]) => void): () => void;
    on(type: "alone", listener: () => void): () => void;
    close(): void;
}

export function createWorkerEngine(options?: WorkerEngineOptions): WorkerEngine;
