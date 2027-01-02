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
await browser.close();
await server.close();
console.log(failed ? `${failed} FAILED` : "all passed");
process.exitCode = failed ? 1 : 0;
