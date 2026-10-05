#!/usr/bin/env node
/* One lumilangcheck for a whole check_examples.py run (CI-12): each request is one lumilangcheck command
 * line, run through the package's own cli.js, answered with its exit code, stdout and stderr.
 *
 *     node lumilang/examples/lumilangcheck_server.mjs SOCKET
 *
 * Listens on the Unix socket SOCKET, prints `ready`, exits when stdin closes. A request is one line of
 * JSON, {"argv": [...]}; the reply one line, {"code", "stdout", "stderr"}. _common.py is the client.
 * @req CI-12
 */
import { realpathSync, rmSync } from "node:fs";
import { createServer } from "node:net";
import { fileURLToPath, pathToFileURL } from "node:url";
import { format } from "node:util";

const sock = process.argv[2];
if (!sock || sock === "-h" || sock === "--help") {
  console.log("usage: lumilangcheck_server.mjs SOCKET   (check_examples.py starts it; see the header)");
  process.exit(sock ? 0 : 2);
}
const CLI = pathToFileURL(realpathSync(fileURLToPath(new URL("../../node_modules/.bin/lumilangcheck", import.meta.url)))).href;
let runs = 0;
let queue = Promise.resolve();

async function lumilangcheck(argv) {
  const out = [], err = [];
  const saved = { argv: process.argv, log: console.log, warn: console.warn, error: console.error };
  process.argv = [process.argv[0], "lumilangcheck", ...argv];
  console.log = (...a) => out.push(format(...a) + "\n");
  console.warn = console.error = (...a) => err.push(format(...a) + "\n");
  process.exitCode = undefined;
  try {
    // A new query string runs cli.js's top level again; the modules it imports load once.
    await import(`${CLI}?run=${++runs}`);
    return { code: process.exitCode ?? 0, stdout: out.join(""), stderr: err.join("") };
  } catch (e) {
    return { code: 1, stdout: out.join(""), stderr: err.join("") + `${e.stack}\n` };
  } finally {
    Object.assign(console, { log: saved.log, warn: saved.warn, error: saved.error });
    process.argv = saved.argv;
    process.exitCode = undefined;
  }
}

const server = createServer({ allowHalfOpen: true }, (conn) => {
  let buf = "";
  conn.setEncoding("utf8");
  conn.on("data", (d) => { buf += d; });
  // One at a time: a run swaps the process-wide console and argv.
  conn.on("end", () => {
    queue = queue.then(async () => {
      let reply;
      try { reply = await lumilangcheck(JSON.parse(buf).argv); }
      catch (e) { reply = { code: 2, stdout: "", stderr: `lumilangcheck_server: ${e.message}\n` }; }
      conn.end(JSON.stringify(reply) + "\n");
    });
  });
});
rmSync(sock, { force: true });
server.listen(sock, () => process.stdout.write("ready\n"));
process.stdin.on("end", () => process.exit(0)).resume();
