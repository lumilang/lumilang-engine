#!/usr/bin/env node
// A design on this computer, drawn by the panel's own renderer: a page that follows the file, or a picture of it. Nothing to install
// beside Node 18: `npx <this package's .tgz or its URL> design.json --size 480x480`. @req WEB-141
import { createServer } from "node:http";
import { existsSync, readFileSync, writeFileSync } from "node:fs";
import * as zlib from "node:zlib";
import { createEngine } from "./engine.js";

const USAGE = `usage: lumilang-sim DESIGN.json [--size 480x480] [--shape rect|round] [--dpi 150] [--state VALUES.json]
                    [--shot OUT.png] [--port 8900]

Without --shot: a page on http://localhost:8900 that shows the design, follows both files as they are saved, and lists what a press sends.
With --shot: writes the picture and ends. It names what the renderer left out. Exit 1 and the reason when the renderer refuses the design.`;

const options = { "--size": "480x480", "--shape": "rect", "--dpi": "150", "--state": "", "--shot": "", "--port": "8900" };
let design = "";

function quit(message, code) {
    (code ? console.error : console.log)(message);
    process.exit(code);
}

for (let words = process.argv.slice(2), at = 0; at < words.length; at++) {
    if (words[at] in options && at + 1 < words.length) options[words[at]] = words[++at];
    else if (words[at].startsWith("-") || design) quit(USAGE, words[at] === "--help" ? 0 : 2);
    else design = words[at];
}
if (!design) quit(USAGE, 2);
if (!/^\d+x\d+$/.test(options["--size"]) || !/^\d+$/.test(options["--port"]) || !(Number(options["--dpi"]) > 0) || !["rect", "round"].includes(options["--shape"])) quit(USAGE, 2);
for (const file of [design, options["--state"]]) if (file && !existsSync(file)) quit(`${file}: no such file`, 2);

const [width, height] = options["--size"].split("x").map(Number);
/* The clock comes to a design that declares it, as on a panel. */
const clocked = (text) => { try { return Object.keys(JSON.parse(text).globals ?? {}).some((name) => name.startsWith("g.time.")); } catch { return false; } };
const values = () => options["--state"] ? readFileSync(options["--state"], "utf8") : "{}";

/** PNG's CRC; Node before 22 has no crc32 of its own. */
function crc32(bytes) {
    if (zlib.crc32) return zlib.crc32(bytes);
    let crc = ~0;
    for (const byte of bytes) {
        crc ^= byte;
        for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
    }
    return ~crc >>> 0;
}

function chunk(type, data) {
    const out = Buffer.alloc(data.length + 12);
    out.writeUInt32BE(data.length, 0);
    out.write(type, 4, "latin1");
    data.copy(out, 8);
    out.writeUInt32BE(crc32(out.subarray(4, data.length + 8)), data.length + 8);
    return out;
}

function png(image) {
    const head = Buffer.alloc(13), rows = Buffer.alloc((image.width * 4 + 1) * image.height);
    head.writeUInt32BE(image.width, 0);
    head.writeUInt32BE(image.height, 4);
    head.set([8, 6], 8);
    for (let y = 0; y < image.height; y++) rows.set(image.data.subarray(y * image.width * 4, (y + 1) * image.width * 4), y * (image.width * 4 + 1) + 1);
    return Buffer.concat([Buffer.from("\x89PNG\r\n\x1a\n", "latin1"), chunk("IHDR", head), chunk("IDAT", zlib.deflateSync(rows)), chunk("IEND", Buffer.alloc(0))]);
}

async function shot(path) {
    let picture = null, notes = [];
    const engine = createEngine({ density: 1, wasm: new URL("./render-1x.wasm", import.meta.url) });
    const screen = engine.open({ paint: (image) => { picture ??= { ...image, data: image.data.slice() }; } });
    try {
        ({ notes } = await screen.show({ document: readFileSync(design, "utf8"), state: values(), clock: clocked(readFileSync(design, "utf8")), size: options["--size"], shape: options["--shape"], dpi: Number(options["--dpi"]) }));
    } catch (error) {
        quit(`${design}: ${error.message}`, 1);
    }
    if (options["--shape"] === "round") for (let y = 0; y < height; y++) for (let x = 0; x < width; x++)
        if (Math.hypot(x + 0.5 - width / 2, y + 0.5 - height / 2) > Math.min(width, height) / 2) picture.data[(y * width + x) * 4 + 3] = 0;
    writeFileSync(path, png(picture));
    quit([...notes, `${path}: ${width}x${height}`].join("\n"), 0);
}

const PAGE = `<!doctype html><meta charset="utf-8"><title>LumiLang design</title>
<style>body{margin:0;padding:24px;display:grid;justify-items:center;gap:16px;background:#15171a;color:#ccd;font:14px system-ui}
#glass{box-shadow:0 0 0 8px #000;width:${width}px;height:${height}px;${options["--shape"] === "round" ? "border-radius:50%;overflow:hidden" : ""}}
#error{color:#fb8;white-space:pre-wrap}</style>
<div id="glass"></div><div id="error"></div><pre id="log"></pre>
<script type="module">
import "./element-define.js";
const byId = (id) => document.getElementById(id);
let shown = "";
for (;;) {
  try {
    const text = await (await fetch("now")).text();
    if (text !== shown) {
      shown = text;
      const now = JSON.parse(text), screen = document.createElement("lumilang-screen");
      for (const [name, value] of Object.entries({ width: ${width}, height: ${height}, dpi: ${Number(options["--dpi"])}, shape: "${options["--shape"]}", state: now.state, ...(now.clock && { clock: "" }) })) screen.setAttribute(name, value);
      screen.document = now.design;
      byId("error").textContent = "";
      screen.addEventListener("lumilang-action", (event) => { byId("log").prepend(JSON.stringify(event.detail) + "\\n"); });
      screen.addEventListener("lumilang-error", (event) => { byId("error").textContent = event.detail.message; });
      byId("glass").replaceChildren(screen);
    }
  } catch { shown = ""; byId("error").textContent = "lumilang-sim has stopped"; }
  await new Promise((next) => setTimeout(next, 400));
}
</script>`;

const TYPES = { ".js": "text/javascript", ".wasm": "application/wasm" };
/** What a request gets, [type, body]. A file that is being saved is gone for a moment, and a path may be malformed: null then, and the page asks again. */
function answered(request) {
    try {
        const name = new URL(request.url, "http://localhost").pathname.slice(1), local = /^(localhost|127\.0\.0\.1)(:\d+)?$/.test(request.headers.host ?? "");
        const type = /^[\w-]+\.(js|wasm)$/.test(name) ? TYPES[name.slice(name.lastIndexOf("."))] : null;
        if (!local) return null;
        if (!name) return ["text/html; charset=utf-8", PAGE];
        if (name !== "now") return type ? [type, readFileSync(new URL(name, import.meta.url))] : null;
        const text = readFileSync(design, "utf8");
        return ["application/json", JSON.stringify({ design: text, state: values(), clock: clocked(text) })];
    } catch {
        return null;
    }
}

function serve(port) {
    createServer((request, response) => {
        const answer = answered(request);
        response.writeHead(answer ? 200 : 404, { "Content-Type": answer?.[0] ?? "text/plain", "Cache-Control": "no-store" });
        response.end(answer?.[1] ?? "not here");
    }).on("error", (error) => quit(`port ${port}: ${error.message}; choose another with --port`, 2))
        .listen(port, "127.0.0.1", () => console.log(`${design}, ${width}x${height} ${options["--shape"]}: http://localhost:${port}/  (Ctrl-C stops it)`));
}

if (options["--shot"]) await shot(options["--shot"]);
else serve(Number(options["--port"]));
