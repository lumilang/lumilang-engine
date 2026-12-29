// What a one-shot render of a design draws: the reference every picture of the package is held to. @req WEB-141
// reference(packageDir, documentText, state, size, density, theme) -> RGB bytes (width * height * 3), by the module's own command line, no host loop.
import { readFileSync } from "node:fs";
import { join } from "node:path";
import { pathToFileURL } from "node:url";

export async function reference(dir, text, state, size, density = 2, theme = "hearth-dark") {
    const { run } = await import(pathToFileURL(join(dir, "wasi.js")).href);
    const { frameArgs, themeEnv } = await import(pathToFileURL(join(dir, "args.js")).href);
    const module = await WebAssembly.compile(readFileSync(join(dir, density === 2 ? "render.wasm" : "render-1x.wasm")));
    const live = frameArgs({ size, shape: "rect", dpi: 96, density, tick: 1000, state: typeof state === "string" ? state : JSON.stringify(state), globals: null, resume: false });
    const argv = live.filter((a, i, all) => a !== "--fb" && a !== "--partial" && !(all[i - 1] === "--color")).concat(["--raw", "/f"]);
    const files = new Map([["doc.lumi.json", typeof text === "string" ? Buffer.from(text) : text]]);
    const done = await run(module, { args: ["render", ...argv], env: themeEnv(theme), files });
    if (done.code !== 0) throw new Error(`reference render: ${done.stderr}`);
    const [file] = [...done.files.keys()].filter((name) => name.endsWith(".rgb"));
    return done.files.get(file);
}

/** RGBA bytes (a canvas, a sink's image) as the RGB bytes of a reference. */
export function rgb(rgba) {
    const out = new Uint8Array((rgba.length / 4) * 3);
    for (let i = 0, o = 0; i < rgba.length; i += 4) { out[o++] = rgba[i]; out[o++] = rgba[i + 1]; out[o++] = rgba[i + 2]; }
    return out;
}

export const same = (a, b) => a.length === b.length && Buffer.compare(Buffer.from(a), Buffer.from(b)) === 0;
