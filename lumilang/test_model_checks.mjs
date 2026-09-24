/* Smoke test for checkMotionModel()/checkRouteModel() - motion.json's and
 * route.json's own invariants, mirroring `python3 motion.py check` and
 * `python3 route.py check` (both print "ok" on the committed data). Not a
 * document check: lumilangcheck.js's own check()/main() does not call
 * either, the same way `python3 lumilangcheck.py <doc>` never runs them. */
import { checkMotionModel, checkRouteModel } from "./lumilangcheck.js";

const m = checkMotionModel();
const r = checkRouteModel();
console.log("motion:", m.length ? m : "ok");
console.log("route:", r.length ? r : "ok");
process.exitCode = (m.length || r.length) ? 1 : 0;
