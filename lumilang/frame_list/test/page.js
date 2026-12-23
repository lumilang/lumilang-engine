/* @req CAP-15 The page test_frame_list.py opens: each job's list file drawn by WebGL2, its pictures sent back. A job: {name, list, scale, fault}. */
import { frameOf, listPainter } from "/webgl/frame_list_painter.js";

const text = async (path) => (await fetch(path)).text();
const send = (path, body) => fetch(path, { method: "POST", body });
const QUAD_KIND = 64, QUAD_RADIUS = 40, QUAD_COLOUR = 48, TRIANGLE_COLOUR = 24, KIND_BOX = 2, KIND_RING = 3;

/* A fault planted in a frame's own records, which the comparison must catch. */
const FAULTS = {
    square(fields, quad) { if (quad && [KIND_BOX, KIND_RING].includes(fields.getUint8(QUAD_KIND))) fields.setFloat32(QUAD_RADIUS, 0, true); },
    shift(fields, quad) { if (!quad) for (const offset of [0, 8, 16]) fields.setFloat32(offset, fields.getFloat32(offset, true) + 1, true); },
    colour(fields, quad) {
        const at = quad ? QUAD_COLOUR : TRIANGLE_COLOUR, red = fields.getUint8(at);
        fields.setUint8(at, fields.getUint8(at + 2));
        fields.setUint8(at + 2, red);
    },
    grain(fields, quad) { if (quad && fields.getUint8(QUAD_KIND) === KIND_BOX) fields.setUint8(QUAD_KIND + 1, fields.getUint8(QUAD_KIND + 1) >> 1); },
};

function planted(frame, fault) {
    if (!fault) return;
    for (const word of frame.slots) FAULTS[fault](new DataView(frame.records.buffer, frame.records.byteOffset + (word >>> 1) * 16), (word & 1) === 1);
}

/* The context lost and given back: a draw meanwhile must throw, and a new painter on the same canvas draw the same bytes. */
async function lostAndBack(canvas, painter, made, frame, scale) {
    const before = painter.read(), loss = canvas.getContext("webgl2").getExtension("WEBGL_lose_context");
    const told = (name) => new Promise((resolve) => canvas.addEventListener(name, (event) => { event.preventDefault(); resolve(); }, { once: true }));
    const lost = told("webglcontextlost"), restored = told("webglcontextrestored");
    loss.loseContext();
    await lost;
    let threw = false;
    try { painter.draw(frame, { scale }); } catch { threw = true; }
    await new Promise((resolve) => setTimeout(resolve, 0));
    loss.restoreContext();
    await restored;
    const again = made();
    again.draw(frame, { scale });
    const after = again.read();
    return threw && after.length === before.length && after.every((value, at) => value === before[at]);
}

try {
    const shaders = { "frame_list.vert": await text("/shaders/frame_list.vert.glsl"), "frame_list.frag": await text("/shaders/frame_list.frag.glsl") };
    const canvas = document.getElementById("glass");
    const made = () => listPainter({ canvas, shaders, attributes: { preserveDrawingBuffer: true } });
    const painter = made();
    let frame = null, scale = 1;
    for (const job of await (await fetch("/jobs")).json()) {
        const words = await (await fetch(`/list/${job.name}`)).arrayBuffer();
        [frame, scale] = [frameOf(words, { lumilang_frame_list_frame: () => 0 }), job.scale];
        planted(frame, job.fault);
        painter.draw(frame, { scale });
        await send(`/picture/${job.name}/gpu`, painter.read());
        await send(`/picture/${job.name}/items`, painter.items());
        await send(`/picture/${job.name}/pieces`, painter.pieces());
    }
    await send("/done", JSON.stringify({ ...painter.renderer(), survivesLoss: await lostAndBack(canvas, painter, made, frame, scale) }));
} catch (error) {
    await send("/done", JSON.stringify({ failed: String(error.stack || error) }));
}
