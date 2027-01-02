#!/usr/bin/env -S node --no-warnings
// The engine in a worker beside the engine on the page, in a real headless browser: the same designs, values and taps give the same pixels, while
// the page's own thread is busy the worker's screen goes on, and a page that does not ask for a worker loads none. @req WEB-141
//   node web/test/browser/test_worker.mjs PACKAGE_DIR [--work DIR]      BROWSER=firefox runs it there
import { cpSync, mkdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { serve } from "./serve.mjs";
import { tools } from "./test_examples.mjs";

const args = process.argv.slice(2), at = args.indexOf("--work");
const work = resolve(at < 0 ? join(process.env.TMPDIR ?? "/tmp", "lumilang-examples") : args.splice(at, 2)[1]), page = join(work, "worker");
const packageDir = resolve(args[0] ?? "web/build/package"), browserName = process.env.BROWSER ?? "chromium";
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) failed++; };

mkdirSync(page, { recursive: true });
cpSync(fileURLToPath(new URL("../../examples/designs/", import.meta.url)), join(page, "designs"), { recursive: true });
writeFileSync(join(page, "index.html"), `<!doctype html><meta charset="utf-8"><body></body>`);
writeFileSync(join(page, "element.html"), `<!doctype html><script type="module">import { setEngine, defineLumilangScreen } from "/package/index.js"; import { createWorkerEngine } from "/package/worker-engine.js";
setEngine(createWorkerEngine()); defineLumilangScreen(); window.heard = []; document.addEventListener("lumilang-action", (e) => heard.push(e.detail.verb));</script>
<lumilang-screen src="designs/counter.lumi.json" state='{"name":"desk","count":3}' width="240" height="160"></lumilang-screen>`);

const launcher = (await tools(join(work, "tools")))[browserName];
const server = await serve(page, { mounts: { "/package/": packageDir } });
const browser = await launcher.launch();
const tab = await (await browser.newContext()).newPage();
tab.on("pageerror", (error) => check(false, `no error on the page: ${error.message}`));
await tab.goto(server.url);

await tab.evaluate(async () => {
    const { createEngine } = await import("/package/index.js");
    window.wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
    window.design = async (name) => (await fetch(name)).text();
    window.canvasOf = () => document.body.appendChild(document.createElement("canvas"));
    window.pixels = (canvas) => {
        const copy = Object.assign(document.createElement("canvas"), { width: canvas.width, height: canvas.height }), context = copy.getContext("2d", { willReadFrequently: true });
        context.drawImage(canvas, 0, 0);
        return context.getImageData(0, 0, copy.width, copy.height).data;
    };
    window.differing = (one, other) => {
        const a = pixels(one), b = pixels(other);
        let count = a.length === b.length ? 0 : -1;
        if (!count) for (let i = 0; i < a.length; i += 4) if (a[i] !== b[i] || a[i + 1] !== b[i + 1] || a[i + 2] !== b[i + 2]) count++;
        return count;
    };
    window.pageEngine = createEngine();
});
await tab.evaluate(async () => { const screen = pageEngine.open({ canvas: canvasOf() }); await screen.show({ document: await design("designs/counter.lumi.json"), size: "240x160" }); screen.close(); });
check(!server.requests.some((path) => path.includes("worker")), "a page that does not ask for a worker loads none");

const SHOWN = [["designs/counter.lumi.json", { name: "a", count: 1 }, { count: 7 }], ["designs/thermostat.lumi.json", { temp: 21 }, { temp: 24 }], ["designs/counter.lumi.json", { name: "b", count: 2 }, { name: "c" }]];
const seen = await tab.evaluate(async (shown) => {
    const { createWorkerEngine } = await import("/package/worker-engine.js");
    window.workerEngine = createWorkerEngine({ wasm: "/package/render.wasm" });
    const result = { first: [], patched: [], tapped: [], actions: [], places: [] };
    const pairs = [];
    for (const [name, state] of shown) {
        const pair = [];
        for (const engine of [pageEngine, workerEngine]) {
            const screen = engine.open({ canvas: canvasOf() }), heard = [];
            screen.on("action", (action) => heard.push(action));
            await screen.show({ document: await design(name), state, size: "240x160" });
            pair.push({ screen, heard });
        }
        pairs.push(pair);
    }
    const compare = () => pairs.map(([one, other]) => differing(one.screen.canvas, other.screen.canvas));
    await wait(1500);
    result.first = compare();
    pairs.forEach((pair, index) => pair.forEach(({ screen }) => screen.patch(shown[index][2])));
    await wait(1500);
    result.patched = compare();
    for (const [one, other] of pairs) {
        const key = one.screen.places().find((place) => place.tap && !place.off);
        result.places.push(JSON.stringify(one.screen.places()) === JSON.stringify(other.screen.places()) && one.screen.places().length);
        for (const { screen } of [one, other]) { screen.touch(key.x + key.w / 2, key.y + key.h / 2, "down"); screen.touch(key.x + key.w / 2, key.y + key.h / 2, "up"); }
    }
    await wait(1500);
    result.tapped = compare();
    result.actions = pairs.map(([one, other]) => [JSON.stringify(one.heard), JSON.stringify(other.heard)]);
    window.pairs = pairs;
    return result;
}, SHOWN);
check(seen.first.every((count) => count === 0), `three screens: the worker's first pictures are the page engine's (differing pixels ${seen.first})`);
check(seen.patched.every((count) => count === 0), `and after new values (${seen.patched})`);
check(seen.places.every((count) => count > 0), `and the places where they take a finger (${seen.places} of each)`);
check(seen.tapped.every((count) => count === 0) && seen.actions.every(([one, other]) => one === other && one !== "[]"), `and after a tap, with the same action (${seen.tapped}; ${seen.actions.map(([one]) => one)})`);

const TURNED = { lumilang: 1, id: "pages", on: { swipe: { left: { emit: "page.show", set: { page: "{page + 1}" } } } }, root: { type: "col", width: "fill", height: "fill", children: [0, 1].map((page) => (
    { type: "col", width: "fill", height: "fill", hidden: `{page != ${page}}`, children: [{ type: "label", text: `page ${page}` }] })) } };
const turned = await tab.evaluate(async (document) => {
    const screens = [], answers = [], heard = [];
    for (const engine of [pageEngine, workerEngine]) {
        const screen = engine.open({ canvas: canvasOf() });
        screen.on("action", ({ verb, value }) => heard.push(`${verb} ${value ?? ""}`));
        await screen.show({ document, state: { page: 0 }, size: "240x160" });
        screens.push(screen);
    }
    await wait(300);
    const before = pixels(screens[1].canvas);
    for (const screen of screens) answers.push(screen.swipe("left"), screen.swipe("right"));
    await wait(1200);
    const after = pixels(screens[1].canvas);
    return { answers, heard, differing: differing(screens[0].canvas, screens[1].canvas), changed: before.some((value, index) => value !== after[index]) };
}, TURNED);
check(turned.answers.join() === "true,false,true,false" && turned.heard.length === 2 && turned.heard[0] === turned.heard[1] && turned.differing === 0 && turned.changed, `a page swipe turns the page in both alike: ${JSON.stringify(turned)}`);

const SEEN = { lumilang: 1, id: "seen", root: { type: "box", width: "fill", height: "fill", children: [{ type: "box", at: [50, 50], width: 60, height: 40, style: { "background-color": "#ff0000" } }] } };
const away = await tab.evaluate(async (document) => {
    const screen = workerEngine.open({ canvas: canvasOf() }), spot = (x, y) => [...pixels(screen.canvas).subarray((y * 240 + x) * 4, (y * 240 + x) * 4 + 4)].join();
    await screen.show({ document, size: "240x160", density: 1, alpha: true });
    await wait(300);
    const clear = [spot(2, 2), spot(120, 80)];
    screen.visible(false);
    screen.near(false);
    await wait(300);
    screen.near(true);
    await wait(500);
    const result = [...clear, screen.canvas.width, spot(120, 80)];
    screen.close();
    return result;
}, SEEN);
check(away.join("|") === "0,0,0,0|255,0,0,255|240|255,0,0,255", `a screen with its own density and nothing under it, far from the window and near again: ${away.join("|")}`);

const refused = await tab.evaluate(async () => {
    const [, { screen }] = pairs[0], errors = [], say = (error) => error.code;
    workerEngine.on("error", ({ code }) => errors.push(code));
    const wrong = await screen.show({ document: "{ not json", size: "240x160" }).then(() => "drawn", say);
    const counter = await design("designs/counter.lumi.json"), thermostat = await design("designs/thermostat.lumi.json");
    const first = screen.show({ document: counter, size: "240x160" }).then(() => "drawn", say), second = screen.show({ document: thermostat, size: "240x160" }).then(() => "drawn", say);
    return [wrong, await first, await second, errors.join()];
});
check(refused.join() === "design,replaced,drawn,design", `a refused design, one that was replaced, and the next are told apart: ${refused}`);

const passed = await tab.evaluate(async () => {
    const screen = workerEngine.open({ canvas: canvasOf() }), said = [], counter = await design("designs/counter.lumi.json");
    await screen.show({ document: counter, size: "240x160" });
    for (const type of ["ready", "frame", "places"]) screen.on(type, () => said.push(type));
    await wait(200);
    const went = said.length, slow = { lumilang: 1, id: "slow", root: { type: "label", text: "slow" } };
    screen.patch({ count: 5 });
    await wait(40);
    const from = said.length, shown = screen.show({ document: slow, size: "240x160" }), until = performance.now() + 150;
    while (performance.now() < until);   // the worker's frames of the design before and its news lie waiting
    await shown;
    const first = said[from];
    screen.close();
    return [went > 0, first];
});
check(passed.join() === "true,ready", `after another design is shown nothing is heard of the one before: ${passed}`);

const again = await tab.evaluate(async () => {
    const [[, { screen }]] = pairs, { canvas } = screen;
    screen.close();
    const next = workerEngine.open({ canvas });
    return [screen.status, await next.show({ document: await design("designs/counter.lumi.json"), state: { name: "a", count: 9 }, size: "240x160" }).then(() => next.status, (error) => error.message)];
});
check(again.join() === "closed,ready", `another screen draws on a canvas whose screen was closed: ${again}`);

const busy = await tab.evaluate(async () => {
    const count = async (engine) => {
        const screen = engine.open({ canvas: canvasOf() });
        let frames = 0;
        await screen.show({ document: await design("designs/counter.lumi.json"), size: "240x160" });
        screen.on("frame", () => { frames++; });
        await wait(300);
        screen.patch({ count: 4 });   // new values are drawn at the full pace for a second
        const before = frames, until = performance.now() + 600;
        while (performance.now() < until);   // the page's thread does nothing else
        await wait(100);   // Firefox delivers what the worker said meanwhile a little later
        screen.close();
        return frames - before;
    };
    return [await count(pageEngine), await count(workerEngine)];
});
check(busy[1] > busy[0] + 12, `in 700 ms of which the page is busy for 600 the page's engine draws ${busy[0]} frames, the worker ${busy[1]}`);

await tab.evaluate(() => { HTMLCanvasElement.prototype.transferControlToOffscreen = undefined; });
const posted = await tab.evaluate(async () => {
    const screens = [];
    for (const engine of [pageEngine, workerEngine]) { const screen = engine.open({ canvas: canvasOf() }); await screen.show({ document: await design("designs/thermostat.lumi.json"), state: { temp: 20 }, size: "240x160" }); screen.patch({ temp: 23 }); screens.push(screen); }
    await wait(1500);
    return differing(screens[0].canvas, screens[1].canvas);
});
check(posted === 0, `a browser that cannot hand a canvas over gets the same picture (${posted})`);

await tab.goto(`${server.url}/element.html`);
await tab.waitForFunction(() => document.querySelector("lumilang-screen").status === "ready", null, { timeout: 20000 });
await tab.waitForFunction(() => document.querySelector("lumilang-screen").screen.places().length);
const spot = await tab.evaluate(() => { const el = document.querySelector("lumilang-screen"), box = el.getBoundingClientRect(), key = el.screen.places().find((place) => place.tap); return [box.left + key.x + key.w / 2, box.top + key.y + key.h / 2]; });
await tab.mouse.click(...spot);
await tab.waitForFunction(() => heard.length, null, { timeout: 5000 }).catch(() => {});
const element = await tab.evaluate(async () => {
    const el = document.querySelector("lumilang-screen"), parent = el.parentNode;
    el.remove();
    await new Promise((resolve) => setTimeout(resolve, 50));
    parent.append(el);
    await new Promise((resolve) => setTimeout(resolve, 1000));
    return [heard.length, el.status];
});
check(element.join() === "1,ready", `<lumilang-screen> on the worker: one click gives one action, and it comes back after it was taken out of the page: ${element}`);

const broke = await tab.evaluate(async () => {
    const { createWorkerEngine } = await import("/package/worker-engine.js");
    const code = `import "${location.origin}/package/worker.js"; addEventListener("message", ({ data }) => { if (data.breaks) throw new Error("broke"); });`;
    const worker = new Worker(URL.createObjectURL(new Blob([code], { type: "text/javascript" })), { type: "module" }), engine = createWorkerEngine({ worker, wasm: "/package/render.wasm" });
    worker.addEventListener("error", (event) => event.preventDefault());
    const screen = engine.open({ canvas: document.body.appendChild(document.createElement("canvas")) }), document_ = { lumilang: 1, id: "one", root: { type: "label", text: "one" } }, heard = [];
    await screen.show({ document: document_, size: "240x160" });
    screen.on("error", ({ code }) => heard.push(code));
    const before = screen.status;
    worker.postMessage({ breaks: true });
    await new Promise((resolve) => setTimeout(resolve, 500));
    return [before, screen.status, heard.join(), await screen.show({ document: document_, size: "240x160" }).then(() => "drawn", ({ code }) => code)];
});
check(broke.join() === "ready,error,unsupported,unsupported", `a screen whose worker broke says so, and so does the next design: ${broke}`);
await browser.close();
await server.close();
console.log(failed ? `${failed} FAILED (${browserName})` : `all passed (${browserName})`);
process.exitCode = failed ? 1 : 0;
