import { defineConfig } from "vite";

// The designs (examples/designs) are copied into public/ by the test run, or by hand: cp ../designs/* public/
export default defineConfig({ build: { target: "es2022" } });
