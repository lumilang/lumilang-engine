/* The renderer's command line for one live frame, and the theme as the environment the renderer reads it from.
 * Reduced to the live frame the package draws (frameArgs, themeEnv): the picture stays in
 * the module's memory (`--fb`) with the part that changed. @req WEB-141 */

/** `theme` as the renderer's environment: no theme, the document's own look; "hearth-light/mono", that theme derived for a display class (here a 1-bit e-paper's). */
export function themeEnv(theme) {
    if (!theme) return [];
    const [name, display] = theme.split("/");
    return display ? [`LUMILANG_THEME=${name}`, `LUMILANG_THEME_DISPLAY=${display}`] : [`LUMILANG_THEME=${name}`];
}

/** Arguments after argv[0]. `density` 2 draws every panel pixel as two by two finer ones; `resume` patches the tree the instance holds,
 * or with `grown` lays another document over it, which stays if that one is refused; `touch` is {x, y, down}. */
export function frameArgs({ size, shape, dpi, density, tick, state, globals, resume, grown = false, touch, swipe = null, theme = null, alpha = false }) {
    const args = ["--size", size, "--dpi", String(dpi), "--shape", shape, "--nav", "gesture", "--scale", "1",
        "--tick", String(tick), "--seed", "1", "--doc", "/doc.lumi.json", "--board-loop", "--fb", "--partial", "--no-tree"];
    if (theme?.endsWith("/mono")) args.push("--color", "epd");   // the e-paper glass's own frame: every pixel black or white
    else if (alpha) args.push("--color", "argb8888");   // nothing under the design
    if (density === 2) args.push("--density", "2");
    if (globals) args.push("--globals", JSON.stringify(globals));
    if (state != null) args.push("--state", typeof state === "string" ? state : JSON.stringify(state));
    if (resume) args.push("--resume", ...(grown ? [] : ["--same-doc"]));
    if (swipe) args.push("--swipe", swipe);
    if (touch) args.push("--touch", `${Math.round(touch.x)},${Math.round(touch.y)},${touch.down ? 1 : 0}`);
    return args;
}

/** The lines `@@<tag> {json}` a frame printed, parsed; a line the renderer did not escape is skipped. */
export function tagged(stdout, tag) {
    const out = [];
    for (const line of String(stdout).split("\n")) {
        if (!line.startsWith(`@@${tag} `)) continue;
        try { out.push(JSON.parse(line.slice(tag.length + 3))); } catch { /* skipped */ }
    }
    return out;
}
