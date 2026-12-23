/* @req CAP-15 The frame list (lumilang/include/lumilang_frame_list.h) drawn by WebGL2: the engine's records, slots and clip
 * table as they lie in the module's memory, read by one program (lumilang/frame_list/shaders/, the OpenGL ES host's too) as textures,
 * six vertices a slot, the list in draw order in one call, and the CPU's own frame, its sealed pieces, the glyphs and the hull table as textures. */
const TEXEL_BYTES = 16, TEXTURE_ROW = 1024, GLYPH_ATLAS = 1024, KIND_PICTURE = 4, HULL_TEXELS = 64;
const QUAD_SHAPE = 32, QUAD_COLOUR = 48, QUAD_KIND = 64, TRIANGLE_COLOUR = 24;   // frame_quad_t's and frame_triangle_t's offsets
const SAMPLERS = ["under", "pieces", "glyphs", "hulls", "records", "slots", "clips"];
const UNITS = [0, 1, 2, 3, 5, 6, 7];   // each sampler's unit: 4 is left to a page that shares the context, whose float picture no integer list may meet
const LIST_TEXTURES = [["records", "RGBA32UI", "RGBA_INTEGER", "UNSIGNED_INT", TEXEL_BYTES], ["slots", "R32UI", "RED_INTEGER", "UNSIGNED_INT", 4],
    ["clips", "RGBA16I", "RGBA_INTEGER", "SHORT", 8]];   // units 5 to 7, FRAME_TEXTURE_ROW texels a row

/* The words of lumilang_frame_list_frame() (frame_list_wasm.c) as one frame, its arrays views into `memory`. */
export function frameOf(memory, exports) {
    const [records, recordTexels, slots, slotItems, slotCount, clips, clipCount, pixels, solid, width, height, pieces, pieceRows, glyphs,
        glyphRows, glyphStamp, number, lost, hulls, hullRows] = new Uint32Array(memory, exports.lumilang_frame_list_frame(), 20);
    return { recordTexels, slotCount, clipCount, solid, width, height, pieceRows, glyphRows, glyphStamp, number, lost, hullRows,
        hulls: hullRows ? new Int32Array(memory, hulls, hullRows * HULL_TEXELS * 4) : null,
        records: new Uint32Array(memory, records, recordTexels * 4), slots: new Uint32Array(memory, slots, slotCount),
        slotItems: new Uint32Array(memory, slotItems, slotCount), clips: new Int16Array(memory, clips, clipCount * 4),
        pixels: pixels ? new Uint8Array(memory, pixels, width * height * 4) : null, pieces: pieceRows ? new Uint8Array(memory, pieces, width * pieceRows * 4) : null,
        glyphs: new Uint8Array(memory, glyphs, GLYPH_ATLAS * GLYPH_ATLAS) };
}

function program(gl, shaders) {   // namecheck: ok gl, the name every WebGL sample and spec gives the context
    const made = gl.createProgram();
    for (const [type, source] of [[gl.VERTEX_SHADER, shaders["frame_list.vert"]], [gl.FRAGMENT_SHADER, shaders["frame_list.frag"]]]) {
        const shader = gl.createShader(type);
        gl.shaderSource(shader, source);
        gl.compileShader(shader);
        if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(`a shader did not compile: ${gl.getShaderInfoLog(shader)}`);
        gl.attachShader(made, shader);
    }
    gl.bindAttribLocation(made, 0, "item");
    gl.linkProgram(made);
    if (!gl.getProgramParameter(made, gl.LINK_STATUS)) throw new Error(`a program did not link: ${gl.getProgramInfoLog(made)}`);
    return made;
}

/* The program in use on `gl`, its vertex array (which reads nothing but in the items pass) and the seven textures (UNITS;
 * the hull table's and the list's integers are never filtered). */
function pipelineOf(gl, shaders) {   // namecheck: ok gl, as above
    const made = program(gl, shaders);
    gl.useProgram(made);
    SAMPLERS.forEach((name, index) => gl.uniform1i(gl.getUniformLocation(made, name), UNITS[index]));
    gl.uniform1i(gl.getUniformLocation(made, "row"), TEXTURE_ROW);
    const vertexArray = gl.createVertexArray(), itemBuffer = gl.createBuffer();
    gl.bindVertexArray(vertexArray);
    const textures = SAMPLERS.map((name, index) => {
        const unit = UNITS[index];
        gl.activeTexture(gl.TEXTURE0 + unit);
        const texture = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, texture);
        const filter = unit >= 3 ? gl.NEAREST : gl.LINEAR;
        for (const [name, value] of [["MIN_FILTER", filter], ["MAG_FILTER", filter], ["WRAP_S", gl.CLAMP_TO_EDGE], ["WRAP_T", gl.CLAMP_TO_EDGE]])
            gl.texParameteri(gl.TEXTURE_2D, gl[`TEXTURE_${name}`], value);
        return texture;
    });
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    gl.activeTexture(gl.TEXTURE3);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32I, 1, 1, 0, gl.RGBA_INTEGER, gl.INT, new Int32Array(4));   /* complete before the first hull */
    gl.activeTexture(gl.TEXTURE2);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.R8, GLYPH_ATLAS, GLYPH_ATLAS, 0, gl.RED, gl.UNSIGNED_BYTE, null);
    gl.clearColor(0, 0, 0, 0);
    return { made, vertexArray, itemBuffer, textures, uniform: (name) => gl.getUniformLocation(made, name) };
}

/* The hull table into unit 3, when the frame holds a hull shadow. */
function hullsFilled(gl, held) {   // namecheck: ok gl, as above
    gl.activeTexture(gl.TEXTURE3);
    if (held.hulls) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32I, HULL_TEXELS, held.hullRows, 0, gl.RGBA_INTEGER, gl.INT, held.hulls);
}

/* The CPU's own frame into unit 0, only in the boxes of this frame's pieces that read it, each grown by the texel that linear
 * filtering at a scale other than 1 reads past its edge. `size`: the texture's, "" for none yet; the size it has after. */
function underFilled(gl, held, size) {   // namecheck: ok gl, as above
    const words = held.records, floats = new Float32Array(words.buffer, words.byteOffset, words.length);
    const now = `${held.width}x${held.height}`;
    gl.activeTexture(gl.TEXTURE0);
    if (!held.pixels) return size;
    if (now !== size) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, held.width, held.height, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.pixelStorei(gl.UNPACK_ROW_LENGTH, held.width);
    for (const word of held.slots) {
        const at = (word >>> 1) * (TEXEL_BYTES / 4);
        if (!(word & 1) || (words[at + QUAD_KIND / 4] & 255) !== KIND_PICTURE || floats[at + QUAD_SHAPE / 4] > 0.5) continue;   /* sealed: it reads its copy aside */
        const left = Math.max(0, floats[at] - 1), top = Math.max(0, floats[at + 1] - 1), right = Math.min(held.width, floats[at + 2] + 1), bottom = Math.min(held.height, floats[at + 3] + 1);
        if (right <= left || bottom <= top) continue;
        gl.pixelStorei(gl.UNPACK_SKIP_PIXELS, left);
        gl.pixelStorei(gl.UNPACK_SKIP_ROWS, top);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, left, top, right - left, bottom - top, gl.RGBA, gl.UNSIGNED_BYTE, held.pixels);
    }
    for (const name of ["ROW_LENGTH", "SKIP_PIXELS", "SKIP_ROWS"]) gl.pixelStorei(gl[`UNPACK_${name}`], 0);
    return now;
}

/* A target of one sample a pixel at the canvas's size, for the map of items and the count of shaded pixels. */
function plainTarget(gl, width, height) {   // namecheck: ok gl, as above
    const plain = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, plain);
    for (const [format, attachment] of [[gl.RGBA8, gl.COLOR_ATTACHMENT0]]) {
        gl.bindRenderbuffer(gl.RENDERBUFFER, gl.createRenderbuffer());
        gl.renderbufferStorage(gl.RENDERBUFFER, format, width, height);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, attachment, gl.RENDERBUFFER, gl.getParameter(gl.RENDERBUFFER_BINDING));
    }
    return plain;
}

/* The records, slots and clip table into units 5 to 7, TEXTURE_ROW texels a row: the full rows, then the last; a texture grows to its `rows`. */
function listFilled(gl, held, rows) {   // namecheck: ok gl, as above
    const counts = [held.recordTexels, held.slotCount, held.clipCount], arrays = [held.records, held.slots, held.clips];
    LIST_TEXTURES.forEach(([, inner, format, type, texelBytes], index) => {
        const count = counts[index], words = arrays[index], perTexel = texelBytes / words.BYTES_PER_ELEMENT;
        const needed = Math.max(1, Math.ceil(count / TEXTURE_ROW)), full = Math.floor(count / TEXTURE_ROW), last = count % TEXTURE_ROW;
        gl.activeTexture(gl.TEXTURE0 + UNITS[4 + index]);
        if (needed > rows[index]) {
            gl.texImage2D(gl.TEXTURE_2D, 0, gl[inner], TEXTURE_ROW, needed, 0, gl[format], gl[type], null);
            rows[index] = needed;
        }
        if (full) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, TEXTURE_ROW, full, gl[format], gl[type], words.subarray(0, full * TEXTURE_ROW * perTexel));
        if (last) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, full, last, 1, gl[format], gl[type], words.subarray(full * TEXTURE_ROW * perTexel, count * perTexel));
    });
}

/* The bound target's rows as read; top first when `flipped` is asked (the canvas's bottom row comes first). */
function pixelsRead(gl, canvas, flipped) {   // namecheck: ok gl, as above
    const raw = new Uint8Array(canvas.width * canvas.height * 4);
    gl.readPixels(0, 0, canvas.width, canvas.height, gl.RGBA, gl.UNSIGNED_BYTE, raw);
    const failed = gl.getError();
    if (failed) throw new Error(`WebGL error 0x${failed.toString(16)}`);
    if (!flipped) return raw;
    const upright = new Uint8Array(raw.length), row = canvas.width * 4;
    for (let line = 0; line < canvas.height; line++) upright.set(raw.subarray((canvas.height - 1 - line) * row, (canvas.height - line) * row), line * row);
    return upright;
}

/* A slot's record as bytes, and whether it is a quad. */
function recordOf(frame, slot) {
    const word = frame.slots[slot], at = (word >>> 1) * TEXEL_BYTES;
    return [new DataView(frame.records.buffer, frame.records.byteOffset + at), (word & 1) === 1];
}

/* 255 where a frame's picture pieces lie (what the CPU drew), a byte a document pixel. */
function pieceMask(frame) {
    const mask = new Uint8Array(frame.width * frame.height);
    for (let slot = 0; slot < frame.slotCount; slot++) {
        const [fields, quad] = recordOf(frame, slot);
        if (!quad || fields.getUint8(QUAD_KIND) !== KIND_PICTURE) continue;
        const [left, top, right, bottom] = [0, 4, 8, 12].map((offset) => fields.getFloat32(offset, true));
        for (let y = Math.max(0, top); y < Math.min(frame.height, bottom); y++) mask.fill(255, y * frame.width + Math.max(0, left), y * frame.width + Math.min(frame.width, right));
    }
    return mask;
}

/* A context of its own on `canvas`; `attributes` over the ones the list needs. */
function contextOn(canvas, attributes) {
    const gl = canvas.getContext("webgl2", { alpha: true, premultipliedAlpha: true, antialias: true, depth: false, stencil: false, ...attributes });   // namecheck: ok gl, as above
    if (!gl) throw new Error("no WebGL 2");
    return gl;
}

/* Each slot's item number plus one in R, G, B, and its colour's alpha, six times over (a slot's vertices), for the map of items. */
function itemNumbers(held) {
    const numbers = new Uint8Array(held.slotCount * 24);
    for (let slot = 0; slot < held.slotCount; slot++) {
        const item = held.slotItems[slot] + 1, [fields, quad] = recordOf(held, slot), alpha = fields.getUint8((quad ? QUAD_COLOUR : TRIANGLE_COLOUR) + 3);
        for (let corner = 0; corner < 6; corner++) numbers.set([item & 255, item >> 8 & 255, item >> 16 & 255, alpha], slot * 24 + corner * 4);
    }
    return numbers;
}

/* Draws frames with WebGL2. `canvas` is the one the context draws on, sized to each frame; `gl` a context to share (it then
 * draws only into the targets `draw` is given), else one is made with `attributes`. `shaders`: the two sources by name.
 * `panel`: blend as the panel's RGB565 does, into RGB565 targets only, which then hold 1 - colour. */
export function listPainter({ canvas, shaders, attributes = {}, gl: shared = null, panel = false }) {
    const gl = shared || contextOn(canvas, attributes);   // namecheck: ok gl, as above
    const { made, vertexArray, itemBuffer, textures, uniform } = pipelineOf(gl, shaders);
    const places = Object.fromEntries(["flip", "screen", "scale", "solid", "panel", "piece_size", "glyph_size", "items", "tally"].map((name) => [name, uniform(name)]));
    let held = null, calls = 0, glyphStamp = 0, glyphMemory = null, plain = null, underSize = "", listRows = [0, 0, 0];   /* the atlas's stamp and memory; the list's texture rows */

    /* The list in draw order; `upright` when row 0 is the target's first row (the plain target), not the canvas's top. */
    function inOrder(upright) {
        gl.uniform1f(places.flip, upright ? 1 : -1);
        if (held.slotCount) { gl.drawArrays(gl.TRIANGLES, 0, 6 * held.slotCount); calls++; }
    }

    function textured() {
        textures.forEach((texture, index) => { gl.activeTexture(gl.TEXTURE0 + UNITS[index]); gl.bindTexture(gl.TEXTURE_2D, texture); });
        underSize = underFilled(gl, held, underSize);
        gl.activeTexture(gl.TEXTURE1);
        if (held.pieces) gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, held.width, held.pieceRows, 0, gl.RGBA, gl.UNSIGNED_BYTE, held.pieces);
        gl.activeTexture(gl.TEXTURE2);
        /* a shared painter draws several modules' frames: an equal stamp from another memory is another atlas */
        if (held.glyphStamp !== glyphStamp || held.glyphs.buffer !== glyphMemory) gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, GLYPH_ATLAS, held.glyphRows, gl.RED, gl.UNSIGNED_BYTE, held.glyphs.subarray(0, held.glyphRows * GLYPH_ATLAS));
        [glyphStamp, glyphMemory] = [held.glyphStamp, held.glyphs.buffer];
        hullsFilled(gl, held);
        gl.uniform2f(places.piece_size, held.width, Math.max(held.pieceRows, 1));
        gl.uniform1f(places.glyph_size, GLYPH_ATLAS);
    }

    /* A pass into the plain target with the uniform `mode` on, summed when `adding`; blended: the shader writes zero for nothing. */
    function pass(mode, adding) {
        const size = `${canvas.width}x${canvas.height}`;
        if (plain?.size !== size) plain = { size, framebuffer: plainTarget(gl, canvas.width, canvas.height) };
        gl.bindFramebuffer(gl.FRAMEBUFFER, plain.framebuffer);
        gl.clear(gl.COLOR_BUFFER_BIT);
        gl.enable(gl.BLEND), gl.blendFunc(gl.ONE, adding ? gl.ONE : gl.ONE_MINUS_SRC_ALPHA);
        gl.uniform1i(places[mode], 1);
        inOrder(true);
        gl.uniform1i(places[mode], 0);
        const read = pixelsRead(gl, canvas, false);
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        return read;
    }

    return {
        /* `frame` is frameOf()'s; its arrays must still be the module's memory (no advance in between). `target`: a
         * framebuffer and its size to draw into, rows as the canvas's; else the canvas, sized to the frame. `scale`: output
         * pixels a document pixel, whatever the document was laid out at. A lost context throws, as a frame that lost draws does:
         * the host draws that frame another way, and makes a new painter once the canvas says `webglcontextrestored`. */
        draw(frame, { target = null, scale = 1 } = {}) {
            held = frame;
            calls = 0;
            if (gl.isContextLost()) throw new Error("the WebGL context is lost");
            if (frame.lost) throw new Error(`the frame list lost ${frame.lost} draws in this frame`);
            const width = Math.round(frame.width * scale), height = Math.round(frame.height * scale);
            if (!target && (canvas.width !== width || canvas.height !== height)) { canvas.width = width; canvas.height = height; }
            gl.useProgram(made);
            gl.bindVertexArray(vertexArray);
            gl.bindFramebuffer(gl.FRAMEBUFFER, target ? target.framebuffer : null);
            gl.viewport(0, 0, target ? target.width : canvas.width, target ? target.height : canvas.height);
            gl.clearColor(+panel, +panel, +panel, 0);   /* a panel target holds 1 - colour: black */
            gl.clear(gl.COLOR_BUFFER_BIT);
            gl.enable(gl.BLEND);
            gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            gl.uniform2f(places.screen, frame.width, frame.height);
            gl.uniform1f(places.scale, scale);
            gl.uniform1i(places.solid, frame.solid);
            gl.uniform1i(places.panel, panel ? 1 : 0);
            textured();
            listFilled(gl, frame, listRows);
            inOrder(false);
            gl.disable(gl.BLEND);
            return { drawCalls: calls, slots: frame.slotCount, bytes: frame.records.byteLength + frame.slots.byteLength + frame.clips.byteLength };
        },
        /* Top row first, premultiplied R, G, B, A. */
        read() { return pixelsRead(gl, canvas, true); },
        /* Which item drew each pixel last: its number plus one in R, G, B; 0 where none did. Top row first. */
        items() {
            gl.bindVertexArray(vertexArray);   /* a shared context may have drawn with its own since */
            gl.bindBuffer(gl.ARRAY_BUFFER, itemBuffer);
            gl.bufferData(gl.ARRAY_BUFFER, itemNumbers(held), gl.STREAM_DRAW);
            gl.vertexAttribPointer(0, 4, gl.UNSIGNED_BYTE, true, 4, 0);
            gl.enableVertexAttribArray(0);   /* only for this pass: an enabled array must cover every vertex drawn */
            const map = pass("items", false);
            gl.disableVertexAttribArray(0);
            return map;
        },
        /* How many canvas pixels the list shades, each fragment one (up to 255 a pixel). */
        shaded() { return pass("tally", true).reduce((sum, value, at) => at % 4 ? sum : sum + value, 0); },
        pieces() { return pieceMask(held); },
        sync() { gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(4)); },
        renderer() {
            const info = gl.getExtension("WEBGL_debug_renderer_info");
            return { renderer: gl.getParameter(info ? info.UNMASKED_RENDERER_WEBGL : gl.RENDERER), vendor: gl.getParameter(info ? info.UNMASKED_VENDOR_WEBGL : gl.VENDOR), samples: gl.getParameter(gl.SAMPLES) };
        },
    };
}
