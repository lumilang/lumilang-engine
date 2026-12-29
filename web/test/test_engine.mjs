#!/usr/bin/env -S node --no-warnings
// The JavaScript interface in plain Node, against a built package folder: many screens in one instance, their pictures, a press, a refused design. @req WEB-141
// usage: test_engine.mjs PACKAGE_DIR
import { readFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const dir = resolve(process.argv[2] ?? "web/build/package");
const here = new URL("../examples/designs/", import.meta.url);
const { createEngine } = await import(pathToFileURL(`${dir}/engine.js`).href);
const design = (name) => readFileSync(new URL(name, here), "utf8");
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) failed++; };
const hash = (image) => createHash("sha256").update(image.data).digest("hex").slice(0, 12);
const until = async (what, test, ms = 4000) => { const t0 = Date.now(); while (!test()) { if (Date.now() - t0 > ms) throw new Error(`timeout: ${what}`); await new Promise((r) => setTimeout(r, 5)); } };

/** A screen that keeps its last full picture: the areas drawn are copied over it. */
function sheet() {
    const sink = { image: null, frames: 0, paint(image, areas) {
        if (!sink.image) sink.image = { width: image.width, height: image.height, data: new Uint8ClampedArray(image.width * image.height * 4) };
        for (const [x, y, w, h] of areas) for (let row = y; row < y + h; row++) {
            const from = (row * image.width + x) * 4;
            sink.image.data.set(image.data.subarray(from, from + w * 4), from);
        }
        sink.frames++;
    } };
    return sink;
}

// importing every entry on a server touches no browser object
for (const name of ["index.js", "element.js", "element-define.js", "engine.js", "args.js"]) {
    let error = null;
    try { await import(pathToFileURL(`${dir}/${name}`).href); } catch (e) { error = e; }
    check(!error && typeof window === "undefined" && typeof customElements === "undefined", `Node imports ${name} without a window${error ? `: ${error.message}` : ""}`);
}
{
    const { LumilangScreen, defineLumilangScreen, version } = await import(pathToFileURL(`${dir}/index.js`).href);
    check(typeof LumilangScreen === "function" && defineLumilangScreen() === LumilangScreen && /^\d+\.\d+\.\d+/.test(version), `defineLumilangScreen() is a no-op where there are no custom elements; version ${version}`);
}

const engine = createEngine({ wasm: pathToFileURL(`${dir}/render.wasm`) });
const screens = [];
for (let i = 0; i < 4; i++) {
    const sink = sheet(), screen = engine.open({ paint: sink.paint });
    const actions = [];
    screen.on("action", (e) => actions.push(e));
    screens.push({ sink, screen, actions });
}
const t0 = performance.now();
const shown = await Promise.all(screens.map(({ screen }, i) => screen.show({ document: design("counter.lumi.json"), state: { name: `screen ${i}`, count: i }, size: "240x160" })));
check(shown.every(({ ms }) => ms > 0), `four screens drew a first picture (${Math.round(performance.now() - t0)} ms for all)`);
let info = engine.info();
check(info.hosts.length === 1 && info.hosts[0].screens === 4, `one instance holds four screens: ${JSON.stringify(info.hosts)}`);
const hashes = new Set(screens.map(({ sink }) => hash(sink.image)));
check(hashes.size === 4, "four different states draw four different pictures");

// a state change is drawn on that screen only
const before = screens.map(({ sink }) => hash(sink.image));
screens[1].screen.patch({ count: 99 });
await until("patch drawn", () => hash(screens[1].sink.image) !== before[1]);
check(screens.filter((_, i) => i !== 1).every(({ sink }, i) => hash(sink.image) === before[i >= 1 ? i + 1 : i]), "a patch redraws its own screen and no other");

// a tap gives its event: the button is in the lower part
const target = screens[2];
const settled = target.sink.frames;
for (const phase of ["down", "up"]) { target.screen.touch(120, 130, phase); await new Promise((r) => setTimeout(r, 160)); }
await until("tap event", () => target.actions.length > 0);
check(target.actions[0].verb === "counter.more", `a tap gives its event: ${JSON.stringify(target.actions[0])}`);
check(screens.filter((_, i) => i !== 2).every(({ actions }) => actions.length === 0), "no other screen heard it");

// removing one leaves the others
const kept = [0, 1, 3].map((i) => hash(screens[i].sink.image));
screens[0].screen.close();
await new Promise((r) => setTimeout(r, 200));
check([1, 3].every((i, j) => hash(screens[i].sink.image) === kept[j + 1]) && engine.info().hosts[0].screens === 3, "removing one leaves the others");
const again = engine.open({ paint: sheet().paint });
await again.show({ document: design("counter.lumi.json"), state: { name: "again", count: 7 }, size: "240x160" });
check(engine.info().hosts.length === 1 && engine.info().hosts[0].screens === 4, "a new screen takes the freed place in the same instance");

// a broken document: the others stay
const bad = engine.open({ paint: sheet().paint });
const errors = [];
bad.on("error", (e) => errors.push(e));
let rejected = null;
await bad.show({ document: design("broken.lumi.json"), size: "240x160" }).catch((e) => { rejected = e; });
check(rejected && errors.length === 1 && ["design", "crash"].includes(errors[0].code), `a broken design is refused: ${JSON.stringify(errors[0])}`);
await new Promise((r) => setTimeout(r, 600));
check([1, 2, 3].every((i) => screens[i].screen.status === "ready" && screens[i].sink.image), "the others are still drawn after it");
const later = hash(screens[3].sink.image);
screens[3].screen.patch({ count: 5 });
await until("still alive", () => hash(screens[3].sink.image) !== later);
check(true, "and still answer a patch");
info = engine.info();
console.log("hosts after the broken design:", JSON.stringify(info));

engine.close();
console.log(failed ? `${failed} FAILED` : "all passed");
process.exit(failed ? 1 : 0);
