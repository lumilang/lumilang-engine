#!/usr/bin/env -S node --no-warnings
// The examples, built from the packed file and run in a real headless browser. @req WEB-141
//
//   node web/test/browser/test_examples.mjs PACKAGE_DIR [--work DIR] [--only plain,vite-ts,react-vite,react-ssr]
//
// For each example: `npm pack` the built package once, install that .tgz into a copy of the example, build it, serve its output and
// drive it in Chromium (playwright, installed into DIR/tools; the browser itself by `npx playwright install chromium`).
// Every example but react-ssr has the same page: eight <lumilang-screen> of the counter design, three buttons (#bump, #remove, #add-broken) and a log.
// What is checked, per example: a screen appears; its pixels are those a one-shot native render of the same design draws; one WebAssembly
// instance serves the eight; a tap gives its event on that screen only; a state change is drawn on the screen it is for; removing one leaves the
// other seven drawn and a new one takes its place; a broken design leaves the others drawn and still answering. react-ssr is one screen, rendered in
// Node and hydrated: its values are drawn and its tap is heard.
import { execFileSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { serve } from "./serve.mjs";
import { reference, rgb } from "../reference.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const EXAMPLES = resolve(HERE, "../../examples");
const args = process.argv.slice(2);
const flag = (name, fallback) => { const at = args.indexOf(name); return at < 0 ? fallback : args.splice(at, 2)[1]; };
const work = resolve(flag("--work", join(process.env.TMPDIR ?? "/tmp", "lumilang-examples")));
const only = (flag("--only", "plain,vite-ts,react-vite,react-ssr")).split(",");
const packageDir = resolve(args[0] ?? "web/build/package");

const sh = (command, argv, cwd) => execFileSync(command, argv, { cwd, stdio: ["ignore", "pipe", "inherit"], encoding: "utf8" });
let failed = 0;
const check = (ok, what) => { console.log(`${ok ? "ok  " : "FAIL"} ${what}`); if (!ok) failed++; };

export function tools(dir) {
    if (!existsSync(join(dir, "node_modules", "playwright"))) {
        mkdirSync(dir, { recursive: true });
        writeFileSync(join(dir, "package.json"), '{"name":"tools","private":true}');
        sh("npm", ["install", "--no-audit", "--no-fund", "playwright@1.66.1"], dir);
    }
    return import(pathToFileURL(join(dir, "node_modules", "playwright", "index.mjs")).href);
}

/** The package, packed: the file an app installs. */
export function pack(dir, into) {
    mkdirSync(into, { recursive: true });
    const name = sh("npm", ["pack", "--silent", "--pack-destination", into], dir).trim().split("\n").pop();
    return join(into, name);
}

/** What a one-shot render of the counter design draws: the reference the browser's pixels are held to. Returns RGB bytes. */
const native = (dir, state, size, density) => reference(dir, readFileSync(join(EXAMPLES, "designs", "counter.lumi.json")), state, size, density);

const COUNT_INSTANCES = `(() => {
  window.__instances = 0;
  const instantiate = WebAssembly.instantiate;
  WebAssembly.instantiate = function (...a) { window.__instances++; return instantiate.apply(this, a); };
  const Instance = WebAssembly.Instance;
  WebAssembly.Instance = new Proxy(Instance, { construct(target, a, nt) { window.__instances++; return Reflect.construct(target, a, nt); } });
})();`;

/** A screen's pixels from the page: its canvas as RGBA, hashed, and as RGB for the comparison. */
const PIXELS = `(index) => {
  const el = document.querySelector("#screens").children[index], canvas = el.shadowRoot.querySelector("canvas");
  const { data, width, height } = canvas.getContext("2d").getImageData(0, 0, canvas.width, canvas.height);
  let bytes = ""; for (let i = 0; i < data.length; i += 4096) bytes += String.fromCharCode(...data.subarray(i, i + 4096));
  return { width, height, status: el.status, base64: btoa(bytes) };
}`;

async function scenario(browser, url, name, reference) {
    const page = await browser.newPage({ viewport: { width: 1100, height: 760 } });
    const problems = [];
    page.on("pageerror", (error) => problems.push(String(error)));
    page.on("console", (message) => { if (message.type() === "error" && !/Failed to load resource/.test(message.text())) problems.push(message.text()); });
    await page.addInitScript(COUNT_INSTANCES);
    await page.goto(url);
    const screens = page.locator("#screens > lumilang-screen");
    const readyAll = (n) => page.waitForFunction((n) => { const all = [...document.querySelectorAll("#screens > lumilang-screen")]; return all.length === n && all.every((el) => el.status === "ready"); }, n, { timeout: 20000 });
    const pixels = (index) => page.evaluate(`(${PIXELS})(${index})`);
    const hash = async (index) => createHash("sha256").update((await pixels(index)).base64).digest("hex").slice(0, 12);
    const wait = (ms) => page.waitForTimeout(ms);

    await readyAll(8);
    check(await screens.count() === 8, `${name}: eight screens appear and every one is ready`);
    const first = await pixels(0);
    const mine = Buffer.from(first.base64, "base64"), rgb = Buffer.alloc(first.width * first.height * 3);
    for (let i = 0, j = 0; i < mine.length; i += 4, j += 3) { rgb[j] = mine[i]; rgb[j + 1] = mine[i + 1]; rgb[j + 2] = mine[i + 2]; }
    check(first.width === 480 && first.height === 320 && Buffer.compare(rgb, Buffer.from(reference)) === 0,
        `${name}: screen 0 is the picture a native render of the same design draws (${first.width}x${first.height}, ${rgb.length.toLocaleString("en")} B compared)`);
    // an element made before its tag was defined (server-rendered markup, a framework that ran first) keeps the property it was given, and an element with no size is not 0 px high
    const early = await page.evaluate(async () => {
        const template = document.createElement("template");
        template.innerHTML = `<lumilang-screen src="${document.querySelector("#screens > lumilang-screen").getAttribute("src")}"></lumilang-screen>`;
        const el = template.content.firstChild;
        el.state = { name: "early", count: 3 };   // no accessor yet: an own property
        const own = Object.hasOwn(el, "state");
        document.body.append(el);
        await el.ready;
        const result = { own, kept: JSON.stringify(el.state), unowned: !Object.hasOwn(el, "state"), height: el.getBoundingClientRect().height, status: el.status };
        el.remove();
        return result;
    });
    check(early.own && early.unowned && early.kept === '{"name":"early","count":3}' && early.status === "ready", `${name}: a property set before the element was defined reaches it (${early.kept})`);
    check(early.height > 100, `${name}: an element with no width, height or CSS size is ${Math.round(early.height)} px high, not 0`);
    const hashes = await Promise.all([0, 1, 2, 3, 4, 5, 6, 7].map(hash));
    check(new Set(hashes).size === 8, `${name}: eight different states draw eight different pictures`);
    check(await page.evaluate(() => window.__instances) === 1, `${name}: one WebAssembly instance serves the eight (instances made: ${await page.evaluate(() => window.__instances)})`);

    // a tap on screen 3: the button fills the lower part
    const box = await (await screens.nth(3).elementHandle()).boundingBox();
    await page.mouse.move(box.x + box.width / 2, box.y + box.height * 0.85);
    await page.mouse.down(); await wait(140); await page.mouse.up();
    await page.waitForFunction(() => /screen 3 action counter\.more/.test(document.querySelector("#log").textContent), null, { timeout: 8000 });
    const log = await page.locator("#log").textContent();
    check(/screen 3 action counter\.more/.test(log) && !/screen [^3] action/.test(log), `${name}: a tap on screen 3 gives its event and no other screen's`);

    // a state change on all: each picture changes
    await wait(300);
    const before = await Promise.all([0, 1, 2, 3, 4, 5, 6, 7].map(hash));
    await page.click("#bump");
    await page.waitForFunction(async (before) => {
        const all = [...document.querySelector("#screens").children];
        return all.every((el, i) => el.shadowRoot.querySelector("canvas") && el.state && el.state.count >= 10);
    }, before, { timeout: 4000 });
    await wait(500);
    const after = await Promise.all([0, 1, 2, 3, 4, 5, 6, 7].map(hash));
    check(after.every((h, i) => h !== before[i]), `${name}: a state change is drawn on every screen it is for`);

    // removing the first leaves the other seven
    const kept = await Promise.all([1, 2, 3, 4, 5, 6, 7].map(hash));
    await page.click("#remove");
    await wait(600);
    const rest = await Promise.all([0, 1, 2, 3, 4, 5, 6].map(hash));
    check(await screens.count() === 7 && rest.every((h, i) => h === kept[i]) && await page.evaluate(() => window.__instances) === 1,
        `${name}: removing one leaves the other seven as they were, still one instance`);

    // a broken design among them
    await page.click("#add-broken");
    await page.waitForFunction(() => /broken error (design|crash)/.test(document.querySelector("#log").textContent), null, { timeout: 8000 });
    await wait(800);
    const status = await page.evaluate(() => [...document.querySelectorAll("#screens > lumilang-screen")].map((el) => el.status));
    check(status.slice(0, 7).every((s) => s === "ready") && status[7] === "error", `${name}: a broken design is refused (${status[7]}) and the other seven stay ready`);
    const settled = await hash(0);
    await page.click("#bump");
    await wait(800);
    check(await hash(0) !== settled, `${name}: and they still answer a state change after it`);
    if (await page.locator("#switch").count()) {   // switching the design of live screens: same engine, other design
        const withBroken = await Promise.all([0, 1, 2, 3, 4, 5, 6].map(hash));
        const made = await page.evaluate(() => window.__instances);
        await page.click("#switch");
        await page.waitForFunction(() => [...document.querySelectorAll("#screens > lumilang-screen")].slice(0, 7).every((el) => el.getAttribute("src").includes("thermostat") && el.status === "ready"), null, { timeout: 8000 });
        await wait(800);
        const switched = await Promise.all([0, 1, 2, 3, 4, 5, 6].map(hash));
        check(switched.every((h, i) => h !== withBroken[i]) && await page.evaluate(() => window.__instances) === made,
            `${name}: switching the design of seven live screens draws the other design on each, in the same instances (made: ${made})`);
    }
    check(problems.length === 0, `${name}: no script error or console error${problems.length ? ": " + problems.slice(0, 3).join(" | ") : ""}`);
    await page.close();
}

/** React markup rendered in Node and hydrated, under a strict content security policy: the values are drawn, the tap is heard, and React reports no mismatch. */
async function hydrated(browser, url, name, dir) {
    const markup = readFileSync(join(dir, "dist", "index.html"), "utf8");
    check(/<lumilang-screen[^>]*src="\.\/counter\.lumi\.json"/.test(markup), `${name}: the server's markup holds the element`);
    const page = await browser.newPage();
    const problems = [];
    page.on("pageerror", (error) => problems.push(String(error)));
    page.on("console", (message) => { if (["error", "warning"].includes(message.type()) && !/willReadFrequently/.test(message.text())) problems.push(message.text()); });
    await page.goto(url);
    const drawn = async (count) => {
        const want = Buffer.from(await native(packageDir, JSON.stringify({ name: "from the server", count }), "240x160", 2));
        for (let i = 0; i < 80; i++) {
            const { status, base64 } = await page.evaluate((read) => { const el = document.querySelector("lumilang-screen"), canvas = el.shadowRoot?.querySelector("canvas");
                if (!canvas?.width) return {};
                const { data } = canvas.getContext("2d").getImageData(0, 0, canvas.width, canvas.height);
                let bytes = ""; for (let i = 0; i < data.length; i += 4096) bytes += String.fromCharCode(...data.subarray(i, i + 4096));
                return { status: el.status, base64: btoa(bytes) }; });
            if (status === "ready" && Buffer.compare(Buffer.from(rgb(Buffer.from(base64, "base64"))), want) === 0) return true;
            await page.waitForTimeout(50);
        }
        return false;
    };
    check(await drawn(3), `${name}: after hydration the screen shows its values, the picture a native render of them draws`);
    const box = await page.locator("lumilang-screen").boundingBox();
    await page.mouse.move(box.x + box.width / 2, box.y + box.height * 0.85);
    await page.mouse.down(); await page.waitForTimeout(140); await page.mouse.up();
    check(await drawn(4) && await page.locator("#log").textContent() === "counter.more", `${name}: a tap is heard by React, and the value it changes is drawn`);
    await page.evaluate(() => document.querySelector("lumilang-screen").patch({ count: 9 }));
    const written = await drawn(9);
    await page.locator("#again").click(); await page.waitForTimeout(300);
    check(written && /2/.test(await page.locator("#again").textContent()) && await drawn(9), `${name}: the page rendered again with equal values keeps what the screen wrote since`);
    check(problems.length === 0, `${name}: no error or warning${problems.length ? ": " + problems.slice(0, 3).join(" | ") : ""}`);
    await page.close();
}

async function main() {
    const { chromium } = await tools(join(work, "tools"));
    const tgz = pack(packageDir, join(work, "pack"));
    console.log(`packed: ${basename(tgz)} ${statSync(tgz).size.toLocaleString("en")} B (npm pack of ${packageDir})`);
    const reference = await native(packageDir, JSON.stringify({ name: "screen 0", count: 0 }), "240x160", 2);
    const browser = await chromium.launch();
    for (const name of only) {
        const dir = join(work, name);
        rmSync(dir, { recursive: true, force: true });
        cpSync(join(EXAMPLES, name), dir, { recursive: true });
        sh("npm", ["install", "--no-audit", "--no-fund", tgz], dir);
        let root = dir;
        mkdirSync(join(dir, "public"), { recursive: true });
        for (const file of readdirSync(join(EXAMPLES, "designs"))) cpSync(join(EXAMPLES, "designs", file), join(dir, "public", file));   // what Vite serves at /
        if (existsSync(join(dir, "package.json")) && JSON.parse(readFileSync(join(dir, "package.json"), "utf8")).scripts?.build) {
            sh("npm", ["run", "build"], dir);
            root = join(dir, "dist");
        } else for (const file of readdirSync(join(EXAMPLES, "designs"))) cpSync(join(EXAMPLES, "designs", file), join(dir, file));   // a page with no build: beside it
        // this page has no inline script, so it is served as a strict one: scripts of its own origin, the module, no markup from strings
        const server = await serve(root, name === "react-ssr" ? { headers: { "content-security-policy": "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; require-trusted-types-for 'script'" } } : {});
        try { await (name === "react-ssr" ? hydrated(browser, server.url, name, dir) : scenario(browser, server.url, name, reference)); } catch (error) { check(false, `${name}: ${error.message.split("\n")[0]}`); }
        await server.close();
    }
    await browser.close();
    console.log(failed ? `${failed} FAILED` : "all passed");
    process.exitCode = failed ? 1 : 0;
}

if (process.argv[1] === fileURLToPath(import.meta.url)) await main();
