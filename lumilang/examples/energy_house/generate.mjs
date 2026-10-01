#!/usr/bin/env node
/* Generates energy_house.lumi.json and its state files from @lumilang/scenes; `--check` diffs and validates. */
import { dirname } from "node:path";
import { fileURLToPath } from "node:url";
import { main } from "@lumilang/scenes/harness";

process.exitCode = main(dirname(fileURLToPath(import.meta.url)));
