// A static file server for the browser tests: a folder at /, the right type for .wasm, and where asked a header (CSP, CORS).
import { createServer } from "node:http";
import { readFile, stat } from "node:fs/promises";
import { extname, join, normalize } from "node:path";

const TYPES = { ".html": "text/html", ".js": "text/javascript", ".mjs": "text/javascript", ".json": "application/json", ".wasm": "application/wasm", ".css": "text/css", ".svg": "image/svg+xml" };

/** Serves `root` on a free port of 127.0.0.1; resolves {url, close, requests}. `headers`: added to every answer. */
export async function serve(root, { headers = {}, mounts = {} } = {}) {
    const requests = [];
    const server = createServer(async (request, response) => {
        const path = decodeURIComponent(new URL(request.url, "http://x").pathname);
        requests.push(path);
        const mount = Object.keys(mounts).find((prefix) => path.startsWith(prefix));
        const file = normalize(mount ? join(mounts[mount], path.slice(mount.length)) : join(root, path));
        const base = mount ? mounts[mount] : root;
        try {
            if (!file.startsWith(base)) throw new Error("outside");
            let target = file;
            if ((await stat(target)).isDirectory()) target = join(target, "index.html");
            const body = await readFile(target);
            response.writeHead(200, { "content-type": TYPES[extname(target)] ?? "application/octet-stream", ...headers });
            response.end(body);
        } catch {
            response.writeHead(404, headers);
            response.end("not found");
        }
    });
    await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
    return { url: `http://127.0.0.1:${server.address().port}`, requests, close: () => new Promise((resolve) => server.close(resolve)) };
}
