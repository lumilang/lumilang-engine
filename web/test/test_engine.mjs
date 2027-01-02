#!/usr/bin/env -S node --no-warnings
// The JavaScript interface in plain Node, against a built package folder: many screens of two designs in one instance, each picture held to a one-shot
// render of its own design and values after every step (a patch, a tap, a removal, a refused design, a design that traps the module). @req WEB-141
// usage: test_engine.mjs PACKAGE_DIR
import { readFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

const dir = resolve(process.argv[2] ?? "web/build/package");
const here = new URL("../examples/designs/", import.meta.url);
const { createEngine } = await import(pathToFileURL(`${dir}/engine.js`).href);
const { tagged } = await import(pathToFileURL(`${dir}/args.js`).href);
const { reference, rgb, same } = await import("./reference.mjs");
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
for (const name of ["index.js", "element.js", "element-define.js", "engine.js", "args.js", "worker-engine.js"]) {
    let error = null;
    try { await import(pathToFileURL(`${dir}/${name}`).href); } catch (e) { error = e; }
    check(!error && typeof window === "undefined" && typeof customElements === "undefined", `Node imports ${name} without a window${error ? `: ${error.message}` : ""}`);
}
{
    const { LumilangScreen, defineLumilangScreen, version } = await import(pathToFileURL(`${dir}/index.js`).href);
    check(typeof LumilangScreen === "function" && defineLumilangScreen() === LumilangScreen && /^\d+\.\d+\.\d+/.test(version), `defineLumilangScreen() is a no-op where there are no custom elements; version ${version}`);
}


// what a text field and a number say reaches the listener whole: the line is parsed with every key it carries
{
    const [field] = tagged('@@FEV {"verb":"wifi.ssid","from":"ssid","text":"h\\u00e9llo"}\n@@FEV {"verb":"code","from":"pin","length":4}\nnoise\n', "FEV");
    check(field?.text === "h\u00e9llo" && field.from === "ssid", `a text field's event carries its text: ${JSON.stringify(field)}`);
}

// with alpha, the page shows where a design draws nothing, and a soft edge keeps the colour of its shape
{
    const { resident } = await import(pathToFileURL(`${dir}/wasi.js`).href);
    const see = { lumilang: 1, id: "see", root: { type: "box", width: "fill", height: "fill", children: [
        { type: "box", at: [50, 50], width: 60, height: 40, style: { "background-color": "#ff0000", "border-radius": 12 } }] } };
    const fresh = async () => resident(await WebAssembly.compile(readFileSync(`${dir}/render-1x.wasm`)), { files: new Map() });
    const draw = (host, text, ...more) => {
        const args = ["--size", "120x80", "--dpi", "96", "--shape", "rect", "--nav", "gesture", "--scale", "1", "--tick", "1000", "--doc", "/doc.lumi.json", "--partial", "--no-tree", ...more];
        host.files.set("doc.lumi.json", Buffer.from(JSON.stringify(text)));
        host.files.set("cmd", Buffer.from(args.join("\0")));
        const { code, stdout, stderr } = host.call();
        return { code, said: stdout + stderr, pixels: new Uint8Array(host.exports.memory.buffer, host.exports.lumilang_fb(), 120 * 80 * 4).slice() };
    };
    const one = await fresh(), { pixels: clear } = draw(one, see, "--fb", "--color", "argb8888"), { pixels: solid } = draw(await fresh(), see, "--fb"), soft = [];
    for (let i = 0; i < clear.length; i += 4) if (clear[i + 3] && clear[i + 3] < 255) soft.push(clear[i]);
    const middle = [...clear.subarray((40 * 120 + 60) * 4, (40 * 120 + 60) * 4 + 4)].join();
    check(clear[3] === 0 && middle === "255,0,0,255" && soft.length > 0 && soft.every((red) => red > 240), `with alpha a design has nothing under it: corner ${clear[3]}, middle ${middle}, ${soft.length} soft pixels`);
    check(solid.every((v, i) => i % 4 !== 3 || v === 255), "and without it every pixel is solid");
    const kept = { lumilang: 1, id: "kept", root: { type: "box", width: "fill", height: "fill", cache: true, style: { "background-color": "#203040", "gradient-to": "#a0b0c0" }, children: [{ type: "label", text: "kept" }] } };
    const phases = ["--fb", "--phases", "2"], counts = (frame) => /"cache_fills":\d+,"cache_blits":\d+,"cache_bytes":\d+/.exec(frame.said)?.[0];
    const after = draw(one, kept, ...phases), alone = draw(await fresh(), kept, ...phases);
    const beside = draw(one, kept, "--fb"), first = draw(await fresh(), kept, "--fb");
    check(alone.code === 0 && counts(alone) === counts(after) && !/"cache_bytes":0\b/.test(counts(alone)) && new Set(first.pixels).size > 10 && Buffer.compare(first.pixels, beside.pixels) === 0,
        `a solid screen after one with alpha keeps its caches and its picture: ${counts(after)}, alone ${counts(alone)}`);
    const file = draw(one, see, "--color", "argb8888", "--raw", "/f");
    check(file.code === 2 && file.said.includes("no alpha"), "a file with no alpha is refused, not written without it");
}

const engine = createEngine({ wasm: pathToFileURL(`${dir}/render.wasm`) });
const DESIGNS = [design("counter.lumi.json"), design("thermostat.lumi.json")];
const SIZE = "240x160";
const states = [{ name: "screen 0", count: 0 }, { temp: 21 }, { name: "screen 2", count: 2 }, { temp: 19 }];
const screens = [];
for (let i = 0; i < 4; i++) {
    const sink = sheet(), screen = engine.open({ paint: sink.paint });
    const actions = [];
    screen.on("action", (e) => actions.push(e));
    screens.push({ sink, screen, actions, text: DESIGNS[i % 2], state: states[i] });
}
const rgbOf = ({ sink }) => rgb(sink.image.data);
/** Waits until screen i's picture is the one-shot render of its design and values; false at the timeout. */
async function equalsReference(i, ms = 4000) {
    const item = screens[i], want = await reference(dir, item.text, item.state, SIZE);
    const t0 = Date.now();
    while (Date.now() - t0 < ms) { if (item.sink.image && same(rgbOf(item), want)) return true; await new Promise((r) => setTimeout(r, 10)); }
    return false;
}
const allEqual = async (what, which = [0, 1, 2, 3]) => { const results = await Promise.all(which.map((i) => equalsReference(i))); check(results.every(Boolean), `${what}: ${which.map((i, j) => `screen ${i} ${results[j] ? "=" : "differs from"} its own reference`).join(", ")}`); };
const t0 = performance.now();
const shown = await Promise.all(screens.map(({ screen, text, state }) => screen.show({ document: text, state, size: SIZE })));
check(shown.every(({ ms }) => ms > 0), `four screens of two designs drew a first picture (${Math.round(performance.now() - t0)} ms for all)`);
let info = engine.info();
check(info.hosts.length === 1 && info.hosts[0].screens === 4, `one instance holds four screens: ${JSON.stringify(info.hosts)}`);
await allEqual("first pictures");

// patches on different screens, in turn and together: each lands on its own tree
screens[1].state = { temp: 25 }; screens[1].screen.patch(screens[1].state);
screens[0].state = { name: "screen 0", count: 5 }; screens[0].screen.patch({ count: 5 });
screens[3].state = { temp: 12 }; screens[3].screen.patch(screens[3].state);
screens[2].state = { name: "screen 2", count: 6 }; screens[2].screen.patch({ count: 6 });
await allEqual("after four patches, one on each screen");
screens[0].screen.patch({ count: 7 }); screens[0].state = { name: "screen 0", count: 7 };
await allEqual("after a second patch on screen 0 alone");
screens[0].state = { name: "renamed", count: 8 }; screens[0].screen.patch(screens[0].state);
await allEqual("after a patch that changes two places of screen 0 in one frame");

// a tap gives its event on its own screen, then the screen is as before
const target = screens[2];
for (const phase of ["down", "up"]) { target.screen.touch(120, 130, phase); await new Promise((r) => setTimeout(r, 160)); }
await until("tap event", () => target.actions.length > 0);
check(target.actions[0].verb === "counter.more", `a tap on the counter gives its event: ${JSON.stringify(target.actions[0])}`);
check(screens.filter((_, i) => i !== 2).every(({ actions }) => actions.length === 0), "no other screen heard it");
const warmer = screens[1];
for (const phase of ["down", "up"]) { warmer.screen.touch(190, 130, phase); await new Promise((r) => setTimeout(r, 160)); }
await until("thermostat event", () => warmer.actions.length > 0);
check(warmer.actions[0].verb === "setpoint.up" && screens[2].actions.length === 1 && screens[0].actions.length === 0 && screens[3].actions.length === 0, `a tap on the thermostat gives its own event: ${JSON.stringify(warmer.actions[0])}`);
await allEqual("after the taps");

// a page swipe turns the page of its own screen and says its verb; a design without one says no
{
    const turn = (to) => ({ set: { page: `{${to}}` }, emit: "page.show" });
    const label = (text, page) => ({ type: "label", id: text, text, hidden: `{page != ${page}}` });
    const text = JSON.stringify({ lumilang: 1, id: "pages", on: { swipe: { left: turn("page >= 1 ? 0 : page + 1"), right: { emit: "page.back" } } }, root: { type: "col", width: "fill", height: "fill", children: [label("one", 0), label("two", 1)] } });
    const pair = [0, 1].map(() => engine.open({ paint: sheet().paint })), said = [];
    await Promise.all(pair.map((screen) => screen.show({ document: text, state: { page: 0 }, size: SIZE })));
    const shows = (screen) => screen.tree().filter((node) => /^(one|two)$/.test(node.name) && !node.hidden).map((node) => node.name).join();
    pair[0].on("action", (action) => said.push(JSON.stringify(action)));
    const swiped = pair[0].swipe("left");
    await until("the page to turn", () => shows(pair[0]) === "two");
    pair[0].patch({ other: 1 });   // values that come after it leave the page
    pair[0].swipe("right");
    await until("the swipe back to be said", () => said.length > 1);
    check(swiped && shows(pair[0]) === "two" && shows(pair[1]) === "one", `a swipe turns its own screen's page, and other values leave it there: ${shows(pair[0])}, its neighbour shows ${shows(pair[1])}`);
    check(said.join() === '{"verb":"page.show","from":"page","value":1},{"verb":"page.back","from":"swipe.right"}', `it says its verb: ${said.join(" ")}`);
    check(!screens[1].screen.swipe("left"), "a design without pages takes no swipe");
    for (const screen of pair) screen.close();
}

// removing one leaves the others
screens[0].screen.close();
await new Promise((r) => setTimeout(r, 200));
check(engine.info().hosts[0].screens === 3, "removing one leaves three in the instance");
await allEqual("after removing screen 0", [1, 2, 3]);
const again = engine.open({ paint: sheet().paint });
await again.show({ document: DESIGNS[0], state: { name: "again", count: 7 }, size: SIZE });
check(engine.info().hosts.length === 1 && engine.info().hosts[0].screens === 4, "a new screen takes the freed place in the same instance");

// contexts are given back: opening and closing screens does not grow the instance
{
    const churn = async (n) => { for (let i = 0; i < n; i++) { const one = engine.open({ paint: sheet().paint }); await one.show({ document: DESIGNS[1], state: { temp: i }, size: SIZE }); one.close(); } };
    await churn(5);
    const before = engine.info().hosts[0].memory;
    await churn(60);
    check(engine.info().hosts[0].memory === before, `sixty screens opened and closed in turn take no memory of their own: ${before} B before, ${engine.info().hosts[0].memory} B after`);
}

// a window dragged by its own 40 px title bar stays under the finger: `travel` is the finger's distance over the range, whatever the bar's size
{
    const sink = sheet(), dragged = engine.open({ paint: sink.paint }), reports = [];
    dragged.on("action", (event) => reports.push(event));
    const bar = { type: "box", width: "fill", height: 16, on: { "drag-end": "win.set" },
        drag: { mode: "relative", x: { set: "wx", min: 0, max: 100, travel: 200 }, y: { set: "wy", min: 0, max: 100, travel: 120 } } };
    const text = JSON.stringify({ lumilang: 1, id: "window", root: { type: "box", width: 200, height: 120, children: [
        { type: "col", width: 40, height: 40, style: { background: "accent" }, at: { x: "{wx}", y: "{wy}" }, children: [bar] }] } });
    await dragged.show({ document: text, state: { wx: 20, wy: 20 }, size: SIZE });
    const [x, y] = [40, 32];   // on the bar: the window's centre is at 20 % of 200 x 120, its bar the top 16 px
    dragged.touch(x, y - 12, "down");
    for (let i = 1; i <= 5; i++) { await new Promise((r) => setTimeout(r, 40)); dragged.touch(x + 20 * i, y - 12 + 12 * i, "move"); }
    await new Promise((r) => setTimeout(r, 40));
    dragged.touch(x + 100, y + 48, "up");
    await until("the window's report", () => reports.length > 1);
    const ends = reports.map((event) => event.value).join(" ");
    check(ends === "70 70", `a window dragged 100/60 px over a travel of 200/120 px moves by half its range: ${ends}, want 70 70`);
    dragged.close();
}

// what a screen holds that no value of the page does: a place written by a tap (`set`), which a restart would lose
const local = { sink: sheet(), text: JSON.stringify({ lumilang: 1, id: "local", root: { type: "col", width: "fill", height: "fill", children: [
    { type: "label", id: "at", text: "page {page}", width: "fill" }, { type: "button", id: "next", width: "fill", height: "fill", text: "next", on: { tap: { set: { page: "{page + 1}" } } } }] } }) };
local.screen = engine.open({ paint: local.sink.paint });
await local.screen.show({ document: local.text, state: { page: 2 }, size: SIZE });
const settle = () => new Promise((r) => setTimeout(r, 900));
await settle();
const fresh = hash(local.sink.image);
for (const phase of ["down", "up"]) { local.screen.touch(120, 100, phase); await new Promise((r) => setTimeout(r, 160)); }
await settle();
const turned = hash(local.sink.image);
check(turned !== fresh, "a tap that writes a value on the screen itself is drawn");

// a design the renderer refuses: the others stay as they are
const bad = engine.open({ paint: sheet().paint });
const errors = [];
bad.on("error", (e) => errors.push(e));
let rejected = null;
const framesBefore = screens.map(({ sink }) => sink.frames);
const instancesBefore = JSON.stringify(engine.info().hosts.map(({ own, screens }) => [own, screens]));
let restarts = 0;
for (const { screen } of screens.slice(1)) screen.on("ready", () => restarts++);
await bad.show({ document: design("broken.json"), size: SIZE }).catch((e) => { rejected = e; });
check(rejected && errors.length === 1 && errors[0].code === "design", `a refused design is rejected with code design: ${JSON.stringify(errors[0])}`);
await new Promise((r) => setTimeout(r, 300));
await allEqual("after the refused design", [1, 2, 3]);
for (let i = 0; i < 100; i++) await bad.show({ document: `{"lumilang": 1, "root": {"type": ${i}`, size: SIZE }).catch(() => {});
await settle();
check([1, 2, 3].every((i) => screens[i].sink.frames === framesBefore[i]) && restarts === 0 && hash(local.sink.image) === turned,
    "after a hundred more refused designs no other screen was drawn again, and the value a tap wrote is still there");
bad.close();
check(JSON.stringify(engine.info().hosts.map(({ own, screens }) => [own, screens])) === instancesBefore && engine.info().ended === 0,
    `a refused design ends no instance and makes none: ${JSON.stringify(engine.info())}`);
{
    const refusedThenGood = engine.open({ paint: sheet().paint });
    await refusedThenGood.show({ document: "{", size: SIZE }).catch(() => {});
    const sink = sheet(), item = { sink, text: DESIGNS[0], state: { name: "after a refusal", count: 1 }, screen: engine.open({ paint: sink.paint }) };
    await refusedThenGood.show({ document: DESIGNS[1], state: { temp: 1 }, size: SIZE });
    refusedThenGood.close();
    await item.screen.show({ document: item.text, state: item.state, size: SIZE });
    screens.push(item);
    await allEqual("a design shown in a place a refused one was in", [4]);
    item.screen.close();
}
// a show() that another one overtakes is answered, not left waiting
{
    const quick = engine.open({ paint: sheet().paint });
    const [first, second] = await Promise.allSettled([quick.show({ document: DESIGNS[0], size: SIZE }), quick.show({ document: DESIGNS[1], state: { temp: 1 }, size: SIZE })]);
    check(first.reason?.code === "replaced" && second.value?.ms > 0, `a show() overtaken by another is rejected with code replaced: ${first.reason?.code}`);
    quick.close();
}
local.screen.close();

// a design that traps the module (a screen of 20000x20000 panel pixels runs it out of memory): in a shared instance every other screen starts again
// from its own design and values, and the one that trapped is told so
const frames = screens.map(({ sink }) => sink.frames);
const TRAPPER = DESIGNS[0].replace('"id": "counter"', '"id": "trapper"');   // its own text: the engine remembers a design that ended an instance by its text
const trap = engine.open({ paint: sheet().paint });
const trapped = [];
trap.on("error", (e) => trapped.push(e));
let crashed = null;
await trap.show({ document: TRAPPER, state: states[0], size: "20000x20000" }).catch((e) => { crashed = e; });
check(crashed?.code === "crash" && trapped[0]?.code === "crash", `a design that traps the module is rejected with code crash: ${crashed?.message}`);
await until("restart", () => [1, 2, 3].every((i) => screens[i].sink.frames > frames[i]));
await allEqual("after the trap, the other screens started again and are drawn", [1, 2, 3]);
info = engine.info();
check(info.ended === 1 && info.hosts.some((h) => !h.own && h.screens >= 3), `the engine counts one ended instance and the others share a new one: ${JSON.stringify(info)}`);
// the same design again goes to an instance of its own: the shared one is not touched
const frames2 = screens.map(({ sink }) => sink.frames);
const again2 = engine.open({ paint: sheet().paint });
let crashed2 = null;
await again2.show({ document: TRAPPER, state: states[0], size: "20000x20000" }).catch((e) => { crashed2 = e; });
await new Promise((r) => setTimeout(r, 300));
check(crashed2?.code === "crash" && [1, 2, 3].every((i) => screens[i].sink.frames === frames2[i]), "the same design again traps in an instance of its own and the shared one is not redrawn");
await allEqual("and the others are still right", [1, 2, 3]);
check(engine.info().ended === 1, "a design that traps alone does not count as another ended shared instance");

// a bad call leaves the screen as it was
const keep = screens[1];
let threw = [];
for (const call of [{ document: DESIGNS[1], size: "not WxH" }, { document: DESIGNS[1], state: "{not json", size: SIZE }]) await keep.screen.show(call).catch((e) => threw.push(e.code));
check(threw.join() === "design,design" && keep.screen.status === "ready", `a state that is not JSON and a size that is not WxH are rejected before anything changes: ${threw}`);
screens[1].state = { temp: 30 }; keep.screen.patch({ temp: 30 }, { replace: true });
await allEqual("and it still takes its own patches", [1]);

// the same where the next version must start cold, because another screen ended the engine: refused, the last version starts again
{
    const shared = createEngine({ wasm: pathToFileURL(`${dir}/render.wasm`) }), sink = sheet(), screen = shared.open({ paint: sink.paint }), other = shared.open({ paint: () => {} });
    const key = (text) => ({ lumilang: 1, id: "key", root: { type: "button", id: "key", width: "fill", height: 60, text, on: { tap: { emit: text } } } }), wrong = { ...key("x"), root: 7 }, heard = [], said = [];
    screen.on("action", ({ verb }) => heard.push(verb));
    await screen.show({ document: key("one"), size: SIZE });
    const trap = other.show({ document: TRAPPER, state: states[0], size: "20000x20000" }).catch(() => {});
    while (!shared.info().ended) await new Promise((r) => setImmediate(r));
    said.push(screen.drawn, await screen.show({ document: wrong, size: SIZE, grow: true }).then(() => "drawn", ({ code }) => code));
    await until("the last version", () => screen.status === "ready" && screen.tree().length, 4000).catch(() => {});
    screen.touch(60, 30, "down");
    screen.touch(60, 30, "up");
    await until("the tap", () => heard.length, 2000).catch(() => {});
    check(said.join() === "false,design" && heard.join() === "one" && screen.status === "ready", `a version refused at a cold start leaves the last one working: refused with ${said}, said ${heard}, ${screen.status}`);
    await trap;
    shared.close();
}

// pixels for each screen, a screen that is far away, and a clock with seconds
{
    const sink = sheet(), screen = engine.open({ paint: sink.paint });
    await screen.show({ document: DESIGNS[0], state: states[0], size: SIZE, density: 1 });
    check(sink.image.width === 240 && await screen.show({ document: DESIGNS[0], size: SIZE, density: 3 }).then(() => false, ({ code }) => code === "design"), `a screen has its own density: ${sink.image.width} pixels across`);
    screen.close();
    const through = sheet(), solid = sheet(), before = sheet(), some = engine.open({ paint: through.paint }), other = engine.open({ paint: solid.paint }), same = engine.open({ paint: before.paint });
    const bare = { lumilang: 1, id: "bare", root: { type: "box", width: "fill", height: "fill", children: [{ type: "box", at: [50, 50], width: 60, height: 40, style: { "background-color": "#ff0000" } }] } };
    await same.show({ document: bare, size: SIZE });
    await some.show({ document: bare, size: SIZE, alpha: true });
    await other.show({ document: bare, size: SIZE });
    const at = ({ image }, x, y) => [...image.data.subarray((y * image.width + x) * 4, (y * image.width + x) * 4 + 4)].join();
    check(at(through, 2, 2).endsWith(",0") && at(through, 240, 160) === "255,0,0,255" && at(solid, 2, 2).endsWith(",255") && solid.image.data.every((value, index) => value === before.image.data[index]),
        `with alpha the page shows beside the design, and a solid screen next to it stays solid: ${at(through, 2, 2)} and ${at(solid, 2, 2)}`);
    for (const one of [some, other, same]) one.close();
    const put = [], canvas = { width: 0, height: 0, getContext: () => ({ putImageData: (image, x, y, ...area) => put.push(area) }) }, far = engine.open({ canvas });
    globalThis.ImageData ??= class { constructor(data, width, height) { Object.assign(this, { data, width, height }); } };
    await far.show({ document: DESIGNS[0], state: states[0], size: SIZE });
    far.visible(false);
    far.near(false);
    const gone = canvas.width;
    put.length = 0;
    far.near(true);
    await until("the picture", () => canvas.width, 2000).catch(() => {});
    await new Promise((r) => setTimeout(r, 300));
    check(gone === 0 && canvas.width === 480 && put.length === 1 && put[0].join() === "0,0,480,320", `far away it holds no pixels; near again it is drawn whole once, still out of sight: ${gone}, ${canvas.width}, ${put.length} times`);
    far.close();
    const clock = engine.open({ paint: sheet().paint }), seconds = new Set();
    await clock.show({ document: { lumilang: 1, id: "clock", globals: { "g.time.second": 0 }, root: { type: "label", id: "s", text: "{g.time.second}" } }, size: SIZE, clock: true });
    const end = Date.now() + 3200;
    while (Date.now() < end) { seconds.add(clock.tree().find(({ name }) => name === "s")?.text); await new Promise((r) => setTimeout(r, 100)); }
    check(seconds.size >= 3, `a clock with seconds goes on: ${[...seconds]}`);
    clock.close();
}

// the next version of a design goes on from the one on the screen with its values; a press that began on the last one says nothing; a refused one leaves the screen working
{
    const version = (extra) => ({ lumilang: 1, id: "draft", root: { type: "col", width: "fill", height: "fill", children: [
        { type: "button", id: "key", width: "fill", height: 60, text: "{name}", on: { tap: { emit: "key.tap" } } }, { type: "label", text: "{count}" }, ...extra] } });
    const one = version([]), two = version([{ type: "label", text: "more" }]), wrong = { ...one, root: 7 };
    for (const place of ["shared", "own"]) {
        const sink = sheet(), screen = engine.open({ paint: sink.paint }), heard = [], errors = [];
        screen.on("action", ({ verb }) => heard.push(verb));
        screen.on("error", ({ code }) => errors.push(code));
        const is = async (values, doc) => { const want = await reference(dir, JSON.stringify(doc), values, SIZE), t0 = Date.now(); while (Date.now() - t0 < 4000) { if (same(rgb(sink.image.data), want)) return true; await new Promise((r) => setTimeout(r, 10)); } return false; };
        const options = { size: SIZE, engine: place, grow: true };
        await screen.show({ ...options, document: one, state: { name: "a", count: 1 } });   // nothing is there yet: a new design
        screen.patch({ count: 2 });
        const drawn = [await is({ name: "a", count: 2 }, one)];
        screen.touch(60, 30, "down");
        await new Promise((r) => setTimeout(r, 200));
        await screen.show({ ...options, document: two, state: { name: "b" } });
        screen.touch(60, 30, "up");
        await new Promise((r) => setTimeout(r, 300));
        const across = heard.length;
        screen.touch(60, 30, "down");
        screen.touch(60, 30, "up");
        await until("the tap", () => heard.length, 2000).catch(() => {});
        drawn.push(await is({ name: "b", count: 2 }, two));
        const refused = await screen.show({ ...options, document: wrong, state: { count: 5 } }).then(() => "drawn", (error) => error.code);
        drawn.push(await is({ name: "b", count: 5 }, two));
        screen.patch({ count: 6 });
        drawn.push(await is({ name: "b", count: 6 }, two));
        const replaced = screen.show({ ...options, document: wrong }).catch((error) => error.code);
        await screen.show({ ...options, document: one });
        drawn.push(await replaced === "replaced" && await is({ name: "b", count: 6 }, one));
        check(drawn.every(Boolean) && across === 0 && heard.join() === "key.tap" && refused === "design" && errors.join() === "design" && screen.status === "ready",
            `${place}: the next version goes on with the values, the next tap counts, and a refused one leaves the last: pictures ${drawn}, said ${heard}, refused with ${refused}, errors ${errors}, ${screen.status}`);
        screen.close();
    }
}

engine.close();
console.log(failed ? `${failed} FAILED` : "all passed");
process.exit(failed ? 1 : 0);
