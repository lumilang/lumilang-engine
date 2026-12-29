// What a server does at each request, done once: the page's markup is rendered in Node and put into the built index.html.
import { readFileSync, writeFileSync } from "node:fs";
import { render } from "./dist-server/server.js";

const page = readFileSync("dist/index.html", "utf8");
writeFileSync("dist/index.html", page.replace("<!--app-->", () => render()));
