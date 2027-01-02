#!/usr/bin/env -S node --no-warnings
// A finger on a screen that stands in a page that scrolls, in a real headless browser with touch: strokes go through the browser's own
// input (CDP), so that the page's scrolling is the browser's. @req WEB-141
//   node web/test/browser/test_touch.mjs PACKAGE_DIR [--work DIR]
import { mkdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { serve } from "./serve.mjs";
import { tools } from "./test_examples.mjs";

const args = process.argv.slice(2), at = args.indexOf("--work");
const work = resolve(at < 0 ? join(process.env.TMPDIR ?? "/tmp", "lumilang-examples") : args.splice(at, 2)[1]), page = join(work, "touch");
const packageDir = resolve(args[0] ?? "web/build/package");
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) failed++; };

// Top: a key. Middle: a slider that goes sideways. Bottom: a list longer than its box.
const DESIGN = { lumilang: 1, id: "touch", root: { type: "col", width: "fill", height: "fill", children: [
    { type: "button", id: "key", width: "fill", height: 80, text: "key", on: { tap: { emit: "key.tap" } } },
    { type: "box", width: "fill", height: 80, padding: 24, children: [{ type: "slider", id: "level", width: "fill", min: 0, max: 100, value: { $: "level" }, on: { change: "level.set" } }] },
    { type: "box", id: "track", width: "fill", height: 60, drag: { x: { set: "pan", min: 0, max: 100 } }, on: { "drag-end": "pan.set" } },
    { type: "col", id: "list", width: "fill", height: 120, scroll: "y", children: Array.from({ length: 12 }, (_, row) => ({ type: "label", text: `row ${row}`, height: 40 })) } ] } };
const turn = (to) => ({ set: { page: `{${to}}` }, emit: "page.show" });
const onPage = (page, children) => ({ type: "col", width: "fill", height: 120, hidden: `{page != ${page}}`, children });
const PAGES = { lumilang: 1, id: "pages", on: { swipe: { left: turn("page >= 1 ? 0 : page + 1"), right: turn("page <= 0 ? 1 : page - 1") } }, root: { type: "col", width: "fill", height: "fill", children: [
    onPage(0, [{ type: "button", id: "first", width: "fill", height: 100, text: "first", on: { tap: { emit: "first" } } }]),
    onPage(1, [{ type: "button", id: "second", width: "fill", height: 100, text: "second", on: { tap: { emit: "second" } } }]),
    { type: "box", width: "fill", height: 80, padding: 24, children: [{ type: "slider", id: "level", width: "fill", min: 0, max: 100, value: { $: "level" }, on: { change: "level.set" } }] } ] } };
mkdirSync(page, { recursive: true });
writeFileSync(join(page, "index.html"), `<!doctype html><meta name="viewport" content="width=device-width, initial-scale=1"><style>body { margin: 0; height: 3000px; padding-top: 200px }</style>
<script type="module">import "/package/element-define.js"; window.heard = []; const el = document.querySelector("lumilang-screen");
el.addEventListener("lumilang-action", (e) => heard.push(e.detail.verb)); el.state = { level: 20 }; el.document = ${JSON.stringify(DESIGN)};</script>
<lumilang-screen width="320" height="340"></lumilang-screen>`);

const { chromium } = await tools(join(work, "tools"));
const server = await serve(page, { mounts: { "/package/": packageDir } });
const browser = await chromium.launch();
const tab = await (await browser.newContext({ viewport: { width: 320, height: 640 }, hasTouch: true, isMobile: true })).newPage();
await tab.goto(server.url);
await tab.waitForFunction(() => document.querySelector("lumilang-screen").status === "ready", null, { timeout: 20000 });
const input = await tab.context().newCDPSession(tab);
const send = (type, x, y) => input.send("Input.dispatchTouchEvent", { type, touchPoints: type === "touchEnd" ? [] : [{ x, y }] });

/** One finger from a place on the screen by (dx, dy) in steps of a frame; what the page and the screen made of it. */
async function stroke(x, y, dx, dy, steps = 12) {
    await tab.evaluate(() => { scrollTo(0, 0); heard.length = 0; });
    await tab.waitForTimeout(100);
    const top = await tab.evaluate(() => document.querySelector("lumilang-screen").getBoundingClientRect().top);
    const row = () => tab.evaluate(() => document.querySelector("lumilang-screen").screen.tree().find((node) => node.name === "list").scroll_y);
    const from = await row();
    await send("touchStart", x, top + y);
    for (let step = 1; step <= steps; step++) { await send("touchMove", x + dx * step / steps, top + y + dy * step / steps); await tab.waitForTimeout(16); }
    await send("touchEnd");
    await tab.waitForTimeout(700);
    return { ...await tab.evaluate(() => ({ page: Math.round(scrollY), heard: [...heard] })), list: await row() - from };
}
const told = (result) => JSON.stringify(result);

let result = await stroke(160, 40, 0, -150);
check(result.page > 80 && !result.heard.length, `up over a key scrolls the page and presses nothing ${told(result)}`);
result = await stroke(160, 120, 0, -150);
check(result.page > 80 && !result.heard.length, `up over a slider that goes sideways scrolls the page and sets nothing ${told(result)}`);
result = await stroke(100, 120, 120, 0);
check(result.page === 0 && result.heard.includes("level.set"), `along the slider sets it and the page stands still ${told(result)}`);
result = await stroke(160, 190, 0, -150);
check(result.page > 80 && !result.heard.length, `up over a part that is dragged sideways scrolls the page ${told(result)}`);
result = await stroke(100, 190, 120, 0);
check(result.page === 0 && result.heard.join() === "pan.set", `along that part drags it ${told(result)}`);
result = await stroke(160, 320, 0, -90);
check(result.page === 0 && result.list > 30, `up over a list moves the list and the page stands still ${told(result)}`);
result = await stroke(160, 40, 0, 0, 0);
check(result.page === 0 && result.heard.join() === "key.tap", `a tap presses the key once ${told(result)}`);
await tab.evaluate(() => scrollTo(0, 0));
const cursor = async (y) => { await tab.mouse.move(160, 200 + y); return tab.evaluate(() => document.querySelector("lumilang-screen").shadowRoot.querySelector("canvas").style.cursor); };
const cursors = [await cursor(40), await cursor(85), await cursor(190)];
check(cursors.join() === "pointer,default,pointer" || cursors.join() === "pointer,default,ew-resize", `the mouse pointer over a key, bare ground and a sideways part: ${cursors.join(", ")}`);
// A framework takes the element out of the page under a finger, the finger lifts, and the element comes back: the next tap counts.
await tab.evaluate(() => { scrollTo(0, 0); const el = document.querySelector("lumilang-screen"), parent = el.parentNode; window.out = () => el.remove(); window.back = () => parent.append(el); });
await tab.waitForTimeout(100);
await send("touchStart", 160, 240);
await tab.waitForTimeout(150);
await tab.evaluate(() => out());
await tab.waitForTimeout(50);
await send("touchEnd");
await tab.evaluate(() => back());
await tab.waitForFunction(() => document.querySelector("lumilang-screen").status === "ready");
await tab.waitForTimeout(600);
result = await stroke(160, 40, 0, 0, 0);
check(result.heard.join() === "key.tap", `a tap counts after the element left the page under a finger ${told(result)}`);

// A design with two pages: a sideways drag turns them, by finger and by mouse.
await tab.evaluate((design) => { const el = document.querySelector("lumilang-screen"); el.state = { page: 0, level: 20 }; el.document = design; return el.ready; }, PAGES);
await tab.waitForTimeout(800);
const shown = () => tab.evaluate(() => document.querySelector("lumilang-screen").screen.tree().filter((node) => !node.hidden && /^(first|second)$/.test(node.name)).map((node) => node.name).join());
async function drag(x, y, dx) {
    await tab.evaluate(() => { heard.length = 0; });
    await tab.mouse.move(x, 200 + y);
    await tab.mouse.down();
    for (let step = 1; step <= 10; step++) { await tab.mouse.move(x + dx * step / 10, 200 + y); await tab.waitForTimeout(16); }
    await tab.mouse.up();
    await tab.waitForTimeout(700);
    return tab.evaluate(() => ({ heard: [...heard] }));
}
const pages = [];
const expectPage = async (act, page, verbs, what) => { const { heard } = await act(), now = await shown(), said = [...new Set(heard)].join(); pages.push(now); check(now === page && said === verbs, `${what}: ${now}, said ${said || "nothing"}`); };
const swipeStroke = async (...path) => { const input = await tab.context().newCDPSession(tab); const touch = (type, x, y) => input.send("Input.dispatchTouchEvent", { type, touchPoints: type === "touchEnd" ? [] : [{ x, y }] });
    await tab.evaluate(() => { scrollTo(0, 0); heard.length = 0; }); const [x, y, dx, dy] = path;
    await touch("touchStart", x, 200 + y); for (let step = 1; step <= 10; step++) { await touch("touchMove", x + dx * step / 10, 200 + y + dy * step / 10); await tab.waitForTimeout(16); } await touch("touchEnd"); await tab.waitForTimeout(700);
    return tab.evaluate(() => ({ heard: [...heard], page: Math.round(scrollY) })); };
await expectPage(() => drag(260, 300, -200), "second", "page.show", "a mouse that drags left over bare ground turns the page");
await expectPage(() => drag(60, 50, 200), "first", "page.show", "and right, from a key, turns it back and presses nothing");
await expectPage(() => swipeStroke(260, 50, -200, 0), "second", "page.show", "a finger that goes left from a key turns the page and presses nothing");
await expectPage(() => swipeStroke(260, 50, -25, 0), "second", "", "one that goes a little way leaves it");
await expectPage(() => swipeStroke(100, 160, 150, 0), "second", "level.set", "one along the slider sets it and turns nothing");
await expectPage(() => drag(100, 160, 150), "second", "level.set", "so does the mouse");
await expectPage(() => swipeStroke(160, 50, 0, 0), "second", "second", "a tap presses the key of the second page");
const up = await swipeStroke(160, 50, 0, -150);
check(up.page > 80 && !up.heard.length && await shown() === "second", `up over it scrolls the page: ${up.page} px`);
await expectPage(() => swipeStroke(20, 50, 200, 0), "second", "", "one from the window's side is the browser's");
// A carousel around the screen listens on the page: it is told of no stroke that turns a page or moves a part, and of every other one.
await tab.evaluate(() => { window.around = 0; for (const type of ["pointermove", "mousemove", "touchmove"]) document.addEventListener(type, () => { around++; }, true); });
const told_ = async (act) => { await tab.evaluate(() => { around = 0; }); await act(); return tab.evaluate(() => around); };
const ours = [await told_(() => swipeStroke(260, 50, -200, 0)), await told_(() => drag(260, 50, -200)), await told_(() => swipeStroke(100, 160, 150, 0))];
check(ours.every((count) => count <= 2), `a carousel around the screen hears none of a page turn by finger and mouse, and none of a slider's stroke: ${ours}`);   // the mouse's way to where it is pressed is two
await tab.evaluate(() => { scrollTo(0, 0); document.querySelector("lumilang-screen").swipe = "off"; });
const theirs = [await told_(() => swipeStroke(260, 50, -200, 0)), await told_(() => drag(260, 50, -200))];
check(theirs.every((count) => count > 5), `with swipe="off" it hears both: ${theirs}`);
await tab.evaluate(() => scrollTo(0, 0));
await expectPage(() => swipeStroke(260, 50, -200, 0), "second", "", 'with swipe="off" a finger turns nothing');
// The page takes the screen away under a press, for good or for a moment: nobody tells of the lift, and the page hears every stroke from then on.
const leaves = async (finger, back) => {
    await tab.evaluate(() => { scrollTo(0, 0); const el = document.querySelector("lumilang-screen"); el.swipe = "on"; window.away = { el, before: el.nextSibling, parent: el.parentNode }; });
    const input = await tab.context().newCDPSession(tab), send = (type, x, y) => input.send("Input.dispatchTouchEvent", { type, touchPoints: type === "touchEnd" ? [] : [{ x, y }] });
    const down = (x, y) => (finger ? send("touchStart", x, y) : tab.mouse.move(x, y).then(() => tab.mouse.down())), move = (x, y) => (finger ? send("touchMove", x, y) : tab.mouse.move(x, y)), up = () => (finger ? send("touchEnd") : tab.mouse.up());
    await down(260, 250);
    for (let step = 1; step <= 5; step++) await move(260 - 10 * step, 250);
    await tab.evaluate((back) => { away.el.remove(); if (back) away.parent.insertBefore(away.el, away.before); around = 0; }, back);
    const counts = [];
    if (!finger) { for (let step = 1; step <= 10; step++) await move(200 - 5 * step, 250); counts.push(await tab.evaluate(() => around)); }   // a finger's events go on at what it touched, in the page or not
    await up();
    await tab.evaluate(() => { around = 0; });
    if (finger) await down(200, 600);
    for (let step = 1; step <= 10; step++) await move(200 - 5 * step, 600);
    if (finger) await up();
    counts.push(await tab.evaluate(() => { if (!away.el.isConnected) away.parent.insertBefore(away.el, away.before); return around; }));
    await tab.waitForTimeout(800);
    return counts;
};
for (const [finger, back] of [[false, false], [false, true], [true, false], [true, true]]) {
    const counts = await leaves(finger, back);
    check(counts.every((count) => count >= 9), `the page hears ${finger ? "fingers" : "the mouse"} again after the screen left it under a press${back ? " and came back" : ""}: ${counts}`);
}
await browser.close();
await server.close();
console.log(failed ? `${failed} FAILED` : "all passed");
process.exitCode = failed ? 1 : 0;
