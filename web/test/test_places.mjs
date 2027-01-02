#!/usr/bin/env -S node --no-warnings
// places.js says what a press does; the renderer does it. On a grid over every design the package's examples show and every example of the language that the
// module draws as it stands, the renderer is pressed and dragged, and what it did is held to what pointerAt() said from the listed places. So a change of the
// engine's input rules that places.js does not follow fails here. @req WEB-141
//   node web/test/test_places.mjs PACKAGE_DIR [points across, 7] [a design]
import { existsSync, readFileSync, readdirSync } from "node:fs";
import { availableParallelism } from "node:os";
import { resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { isMainThread, parentPort, Worker, workerData } from "node:worker_threads";

const dir = resolve(process.argv[2] ?? "web/build/package"), grid = Number(process.argv[3] ?? 7), only = process.argv[4];
const from = (name) => import(pathToFileURL(`${dir}/${name}`).href);
const { resident } = await from("wasi.js"), { frameArgs, tagged } = await from("args.js"), { dragsOf, onThings, placesIn, pointerAt } = await from("places.js");
const module = await WebAssembly.compile(readFileSync(`${dir}/render-1x.wasm`)), encoder = new TextEncoder();
const FEW = 64;   // pixels
const { part, parts } = workerData ?? {};
let failed = 0;
const check = (ok, what) => { if (!ok) failed++; if (!ok || process.env.VERBOSE) console.log(`${ok ? "ok  " : "FAIL"} ${what}`); };
const wayOf = (wide, high) => (wide && high ? "grab" : wide ? "ew-resize" : high ? "ns-resize" : "default");

/** What the renderer does with a press at each point of the grid, against the pointer shown there; null where it does not draw the design by itself. */
async function held(name, text, { size = "480x320", dpi = 130, across = grid } = {}, state = {}) {
    const instance = await resident(module), [width, height] = size.split("x").map(Number), step = width / across, wrong = [], seen = {};
    instance.files.set("doc.lumi.json", encoder.encode(text));
    const frame = (touch, tick, resume = !!touch) => {
        instance.files.set("cmd", encoder.encode(frameArgs({ size, shape: "rect", dpi, density: 1, tick, state, resume, touch }).join("\0")));
        return instance.call();
    };
    const rows = () => tagged(instance.call("lumilang_tree").stdout, "W");
    let last = null;
    const fresh = () => { if (last) frame({ ...last, down: false }, 40); last = null; return frame(null, 1000); };   // the renderer's finger outlives a cold drawing
    if (fresh().code !== 0) return null;
    const design = JSON.parse(text), things = onThings(design), places = placesIn(instance.call("lumilang_tree").stdout, dragsOf(design, dpi), dpi, 1, things);
    const press = (x, y) => { fresh(); last = { x, y }; frame({ x, y, down: true }, 40); return rows().findLast(({ state }) => state.includes("pressed")); };
    const reach = Math.round(dpi / 3);
    // It drags, or tells one value after another on the way: a slider without a `bind` does only that.
    const goes = (x, y, dx, dy) => {
        press(x, y);
        const values = new Set();
        for (const part of [0.5, 1, 1.5, 2]) {
            const { stdout } = frame({ x: Math.round(x + dx * reach * part), y: Math.round(y + dy * reach * part), down: true }, 260);
            if (rows().some(({ state }) => state.includes("dragging"))) return true;
            for (const { value } of tagged(stdout, "FEV")) values.add(value);
        }
        return values.size > 1;
    };
    // A press let go where it landed sets a value: a slider's track, a drag along x or y that is not relative. The picture tells, not only the texts:
    // pressed looks, eases and a spring that goes back are over 4 s after the lift.
    const after = (...touches) => {
        fresh();
        for (const touch of touches) { frame(touch && { ...touch, down: true }, 40, true); frame(touch && { ...touch, down: false }, 40, true); for (let waited = 0; waited < 4; waited++) frame(null, 1000, true); }   // null: as long, untouched
        const { memory, lumilang_fb } = instance.exports;
        return { texts: rows().filter((row) => row.name && row.text).map((row) => `${row.name}=${row.text}`).sort().join("|"), pixels: new Uint32Array(memory.buffer.slice(lumilang_fb(), lumilang_fb() + width * height * 4)) };
    };
    // A press leaves a few pixels of something that moves by itself in another phase; a control that was set moves more.
    const differs = (one, other) => { let count = 0; for (let i = 0; i < one.pixels.length; i++) if (one.pixels[i] !== other.pixels[i]) count++; return one.texts !== other.texts || count > FEW; };
    // A tap where the value already is changes nothing, so it is tried once more after a tap elsewhere on the same thing.
    const taken = (x, y, row) => { const other = { x: Math.round(row.x + row.w * (x < row.cx ? 0.8 : 0.2)), y: Math.round(row.y + row.h * (y < row.cy ? 0.8 : 0.2)) }; return differs(after({ x, y }), after(null)) || differs(after(other, { x, y }), after(other, null)); };
    const bothWays = (row) => places.find(({ name }) => name === row.name)?.drag?.lock === null;   // a pad a tap sets too: the hand says more
    for (let y = Math.round(step / 2); y < height; y += step) for (let x = Math.round(step / 2); x < width; x += step) {
        const at = [Math.round(x), Math.round(y)], shown = pointerAt({ places, width, height }, ...at), row = press(...at);
        // The ground of a picture says how it is dragged, if it is. A box pressed on things of a 3D scene is as large as the scene but is not its ground.
        const inert = /^layer scrim: modal, dismiss/.test(row?.note) || row?.name.endsWith(".sheet"), ground = row && !things.has(row.name) && row.w * row.h > (width * height) / 2 && (goes(...at, 1, 0) || goes(...at, 0, 1));
        let does = "default";
        if (row && !row.clickable) does = "default";   // it reports nothing with the values it has
        else if (row && !ground && !inert && (row.emit || row.emit_hold || !(row.drag || row.type === "slider" || row.type === "arc"))) does = "pointer";
        else if (row && !ground && !inert && row.type !== "arc" && !bothWays(row) && taken(...at, row)) does = "pointer";
        else if (row || shown !== "default") { does = wayOf(goes(...at, 1, 0) || goes(...at, -1, 0), goes(...at, 0, 1) || goes(...at, 0, -1)); if (row?.type === "arc" && !row.drag && does !== "default") does = "grab"; }   // an arc without a `bind` tells its values only, and one that moves straight away
        seen[does] = (seen[does] ?? 0) + 1;
        if (does === "pointer" && shown !== "pointer" && things.has(row?.name)) continue;   // a thing of a 3D scene beside its name: the page cannot know its shape, so it may say less, never more
        if (does !== shown) wrong.push(`${at}: ${shown}, but ${does}${row ? ` of ${row.name || row.type}` : ""}`);
    }
    check(!wrong.length, `${name}: ${Object.entries(seen).map(([kind, count]) => `${count} ${kind}`).join(", ")}${wrong.length ? `; ${wrong.length} wrong: ${wrong.slice(0, 6).join("; ")}` : ""}`);
    return seen;
}

/* Each kind once, on and off, beside a list whose rows go on beyond it. */
const thing = (type, id, more = {}) => ({ type, id, width: "30mm", height: "8mm", ...more }), value = (id) => ({ bind: { $: `${id}_v`, min: 0, max: 100 } }), free = { x: { set: "x", min: 0, max: 9 }, y: { set: "y", min: 0, max: 9 } };
const row = (...children) => ({ type: "row", gap: "3mm", children }), tap = { text: "T", on: { tap: "t" } }, round = { width: "22mm", height: "22mm" };
const KINDS = { lumilang: 1, id: "kinds", root: { type: "col", width: "fill", height: "fill", gap: "3mm", children: [
    row(thing("button", "tap", tap), thing("button", "tap_off", { ...tap, disabled: true }), thing("slider", "across", value("a")),
        // Along x, but no tap sets them: relative, and released to spring back. They keep the axis.
        thing("box", "nudge", { width: "20mm", drag: { x: { set: "n", min: 0, max: 9 }, mode: "relative" } }), thing("box", "scrub", { width: "20mm", drag: { x: { set: "s", min: 0, max: 9 }, release: "spring" } })),
    row(thing("slider", "up", { ...value("u"), width: "8mm", height: "24mm" }), thing("slider", "slider_off", { ...value("o"), disabled: true }), thing("arc", "ring", { ...value("r"), ...round }), thing("arc", "knob", { ...round, bind: { ...value("k").bind, gesture: "vertical" } })),
    row(thing("box", "free", { height: "14mm", drag: free }), thing("box", "free_off", { height: "14mm", disabled: true, drag: free }), thing("toggle", "toggle", { value: { $: "z" }, on: { change: "c" } })),
    { type: "col", id: "list", scroll: "y", width: "40mm", height: "14mm", children: [1, 2, 3, 4, 5, 6].map((index) => thing("button", `row${index}`, index % 2 ? tap : { text: "-" })) }] } };
const PLAIN = { lumilang: 1, id: "plain", root: { type: "col", width: "fill", height: "fill", gap: "3mm", children: [
    thing("slider", "level", { value: { $: "l", min: 0, max: 100 }, on: { change: "l.set" } }), thing("arc", "turn", { ...round, value: { $: "t", min: 0, max: 100 }, on: { change: "t.set" } }),
    row({ ...thing("button", "small", tap), width: "4mm", height: "4mm", zone: { pad: "2mm" } }, thing("box", "near", { width: "4mm", height: "4mm", drag: { ...free, zone: { pad: "2mm" } } }))] } };
async function kinds() {
    await held("without a bind, and pads that overlap", JSON.stringify(PLAIN), { size: "320x240", dpi: 150 });
    const seen = await held("each kind", JSON.stringify(KINDS), { size: "800x480", dpi: 130, across: 10 });
    check(["pointer", "ns-resize", "ew-resize", "grab", "default"].every((kind) => seen?.[kind]), `each kind has its pointer (${Object.keys(seen ?? {}).join(", ")})`);
}
const read = (file) => readFileSync(file, "utf8"), own = fileURLToPath(new URL("../examples/designs/", import.meta.url)), language = fileURLToPath(new URL("../../lumilang/examples/", import.meta.url));
// A German twin (`-de`) has the layout of its design.
const designs = [own, ...readdirSync(language, { withFileTypes: true }).filter((entry) => entry.isDirectory()).map(({ name }) => `${language}${name}/`)]
    .flatMap((folder) => readdirSync(folder).filter((name) => name.endsWith(".lumi.json") && !name.endsWith("-de.lumi.json")).map((name) => `${folder}${name}`));

if (isMainThread) {
    const began = performance.now(), count = Math.min(availableParallelism(), 8);
    const told = await Promise.all(Array.from({ length: count }, (_, part) => new Promise((resolve, reject) => {
        const worker = new Worker(new URL(import.meta.url), { argv: process.argv.slice(2), workerData: { part, parts: count } });
        worker.once("message", resolve);
        worker.once("error", reject);
    })));
    const sum = (key) => told.reduce((all, one) => all + one[key], 0), left = told.flatMap((one) => one.left);
    failed = sum("failed");
    console.log(`${sum("drawn")} of ${designs.length} designs pressed in ${Math.round((performance.now() - began) / 1000)} s`);
    if (!sum("drawn") || left.length) { failed++; console.log(`FAIL not drawn by the module alone: ${left.join(", ") || "any"}`); }
    console.log(failed ? `${failed} FAILED` : "all passed");
    process.exitCode = failed ? 1 : 0;
} else {
    let drawn = 0;
    const left = [];
    if (!only && part === 0) await kinds();
    for (const [index, file] of designs.entries()) {
        const name = file.split("/").pop().replace(".lumi.json", ""), states = file.replace(".lumi.json", ".state.json");
        if (only ? name !== only || part : index % parts !== part) continue;
        const seen = await held(name, read(file), {}, existsSync(states) ? JSON.parse(read(states)) : {});
        if (seen) drawn++; else left.push(name);
    }
    parentPort.postMessage({ failed, drawn, left });
}
