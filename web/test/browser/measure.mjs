#!/usr/bin/env -S node --no-warnings
// What the package costs in a real browser: the first screen, a second one in the running engine, eight screens on one engine against eight with
// their own, and what a refused design costs the others. Each run is a fresh browser, a fresh page and a cold cache. @req WEB-141
//
//   node web/test/browser/measure.mjs PACKAGE_DIR [--runs 7] [--work DIR]
import { join, dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { cpus, totalmem } from "node:os";
import { serve } from "./serve.mjs";
import { tools } from "./test_examples.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const flag = (name, fallback) => { const at = args.indexOf(name); return at < 0 ? fallback : args.splice(at, 2)[1]; };
const runs = Number(flag("--runs", 7));
const work = resolve(flag("--work", join(process.env.TMPDIR ?? "/tmp", "lumilang-examples")));
const packageDir = resolve(args[0] ?? "web/build/package");

const stats = (values) => {
    const sorted = [...values].sort((a, b) => a - b);
    const median = sorted.length % 2 ? sorted[sorted.length >> 1] : (sorted[sorted.length / 2 - 1] + sorted[sorted.length / 2]) / 2;
    return { median, min: sorted[0], max: sorted.at(-1), n: sorted.length };
};
const show = (s, unit = "ms", digits = 0) => `${s.median.toFixed(digits)} ${unit} (range ${s.min.toFixed(digits)} to ${s.max.toFixed(digits)}, ${s.n} runs)`;

const { chromium } = await tools(join(work, "tools"));
const server = await serve(HERE, { mounts: { "/pkg/": packageDir + "/", "/designs/": join(HERE, "../../examples/designs") + "/" } });
const heap = async (cdp) => (await cdp.send("Performance.getMetrics")).metrics.find((m) => m.name === "JSHeapUsedSize").value;

async function fresh(body) {
    const browser = await chromium.launch();
    try {
        const page = await browser.newPage();
        const cdp = await page.context().newCDPSession(page);
        await cdp.send("Performance.enable");
        const problems = [];
        page.on("pageerror", (e) => problems.push(String(e)));
        await page.goto(`${server.url}/measure.html`);
        await page.waitForFunction(() => window.ready === true);
        const result = await body(page, cdp);
        if (problems.length) throw new Error(problems[0]);
        return result;
    } finally { await browser.close(); }
}

const rows = { first: [], second: [], shared8: [], own8: [], shared8Mem: [], own8Mem: [], shared8Heap: [], own8Heap: [], shared8Inst: [], own8Inst: [], refusal: [], afterBroken: [], draw1: [], draw8: [] };
for (let run = 0; run < runs; run++) {
    // the first screen, then a second one in the engine that is running
    await fresh(async (page) => {
        rows.first.push(await page.evaluate(() => window.add(1)));
        rows.second.push(await page.evaluate(() => window.add(1, "shared", 1)));
        const draws = await page.evaluate(() => window.draws);
        rows.draw1.push(draws[0]);
    });
    for (const engine of ["shared", "own"]) {
        await fresh(async (page, cdp) => {
            const before = await heap(cdp);
            rows[`${engine}8`].push(await page.evaluate((e) => window.add(8, e), engine));
            const info = await page.evaluate(() => window.info());
            if (engine === "shared") rows.draw8.push(...(await page.evaluate(() => window.draws)));
            rows[`${engine}8Mem`].push(info.hosts.reduce((sum, h) => sum + h.memory, 0));
            rows[`${engine}8Inst`].push(info.hosts.length);
            rows[`${engine}8Heap`].push((await heap(cdp)) - before);
            if (engine === "shared") {   // a refused design among the eight: the others start again in a new engine
                rows.refusal.push(await page.evaluate(() => window.addBroken()));
                rows.afterBroken.push((await page.evaluate(() => window.info())).hosts.length);
            }
        });
    }
    process.stderr.write(`run ${run + 1}/${runs}\n`);
}
await server.close();

import { readFileSync, readdirSync, statSync } from "node:fs";
import { brotliCompressSync, gzipSync, constants } from "node:zlib";
const sizes = (names) => {
    const buffers = names.map((name) => readFileSync(join(packageDir, name)));
    const raw = buffers.reduce((sum, b) => sum + b.length, 0);
    const gzip = buffers.reduce((sum, b) => sum + gzipSync(b, { level: 9 }).length, 0);
    const brotli = buffers.reduce((sum, b) => sum + brotliCompressSync(b, { params: { [constants.BROTLI_PARAM_QUALITY]: 11 } }).length, 0);
    return `${raw.toLocaleString("en")} B raw, ${gzip.toLocaleString("en")} B gzip -9, ${brotli.toLocaleString("en")} B brotli 11`;
};
const mb = (s) => `${(s.median / 1048576).toFixed(2)} MiB (range ${(s.min / 1048576).toFixed(2)} to ${(s.max / 1048576).toFixed(2)})`;
console.log(`measured [host: ${cpus().length} cpus ${(totalmem() / 2 ** 30).toFixed(0)} GiB, headless Chromium via playwright, the package served from loopback so no transfer time], ${runs} runs each, fresh browser each run, counter design 240x160 panel pixels at density 2, package ${packageDir}`);
console.log(`first screen, from adding the element to its picture, the module fetched and compiled and the instance made in it: ${show(stats(rows.first))}`);
console.log(`second screen in the running engine, from adding the element to its picture: ${show(stats(rows.second), "ms", 1)}`);
console.log(`the renderer's own time for a first frame (lumilang-ready ms): the first screen ${show(stats(rows.draw1), "ms", 1)}; each of the eight shared (${rows.draw8.length} frames) ${show(stats(rows.draw8), "ms", 1)}`);
console.log(`eight screens added at once, one shared engine, all drawn: ${show(stats(rows.shared8))}; wasm memory ${mb(stats(rows.shared8Mem))} in ${stats(rows.shared8Inst).median} instance`);
console.log(`eight screens added at once, each with its own engine, all drawn: ${show(stats(rows.own8))}; wasm memory ${mb(stats(rows.own8Mem))} in ${stats(rows.own8Inst).median} instances`);
console.log(`JavaScript heap added by the eight (CDP JSHeapUsedSize after minus before): shared ${mb(stats(rows.shared8Heap))}, own ${mb(stats(rows.own8Heap))}`);
console.log(`a refused design added among the eight shared: until the other eight are drawn again ${show(stats(rows.refusal))}; instances afterwards ${stats(rows.afterBroken).median}`);
const scripts = ["index.js", "element.js", "element-define.js", "engine.js", "args.js", "contexts.js", "wasi.js"];
console.log(`wire size of the files of a page that uses the element, each compressed by itself [host, node zlib]: render.wasm ${sizes(["render.wasm"])}; the seven scripts ${sizes(scripts)}; render-1x.wasm (only with density 1) ${sizes(["render-1x.wasm"])}`);
