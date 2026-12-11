# @req UI-137
"""The steps of the shadow torture test that are not one document: the kernel's properties, memory, a cache surface, a finger, a second density and an image
without shadows. Each returns its failures as (invariant, message)."""
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

import generate
import kind_table
import shadow_measure as measure
import runner
from render_test_util import clock_faces_render_binary, render_binary
from runner import Session, differing
sys.path.insert(0, str(Path(__file__).absolute().parents[2] / "tools"))
from lumilangvalues import calc, read  # noqa: E402

LUMILANG = Path(__file__).absolute().parent.parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), LUMILANG.parent)
KERNEL = Path(__file__).absolute().parent / "kernel_sweep.c"
MUTANTS = {   # a broken kernel the sweep must see: the text, its replacement, the property that catches it ("UB": a signed overflow report)
    "an interior test with no lower bound": ("along > edge->before &&", "along > 0 &&", "MODEL"),
    "a signed vertex square": ("uint32_t square = shadow_square_sum(from_x, from_y);", "int32_t square = from_x * from_x + from_y * from_y;", "UB"),
    "the quick root's guess": ("(big * 31 + small * 13) >> 5", "(big * 31 + small * 5) >> 5", "MODEL"),
    "a span one unit short": ("(shape->straight_x + reach) * SHADOW_TURN_ONE", "(shape->straight_x + reach - SHADOW_UNIT) * SHADOW_TURN_ONE", "SPAN"),
    "the smoothstep": ("768 - 2 * ramp", "760 - 2 * ramp", "MODEL"),
    "the level path": ("(own < row ? own : row);", "(own < row ? own : row - 1);", "LEVEL"),
    "a polygon's span": ("polygon->fall.reach * SHADOW_TURN_ONE + edge->offset", "(polygon->fall.reach - 8) * SHADOW_TURN_ONE + edge->offset", "SPAN"),
    "a shape's centre": ("shape->centre_x = centre_x;", "shape->centre_x = centre_x + 1;", "MIRROR"),
    "the hull's collinear point": ("<= 0) size--;", "< 0) size--;", "EXTRA"),
    "an edge's middle at its start": ("edge->middle_x = start.x + (edge_x >> 1);", "edge->middle_x = start.x;", "MODEL"),
}


def sweep_failures(output, errors, code):
    """The violations a kernel_sweep run printed, a sanitizer's report, or its bare failure."""
    failures = [("KERNEL", line[10:300]) for line in output.splitlines() if line.startswith("VIOLATION")]
    if "runtime error" in errors or "AddressSanitizer" in errors:
        failures.append(("KERNEL", f"a sanitizer report: {errors.strip()[:300]}"))
    if code and not failures:
        failures.append(("KERNEL", f"kernel_sweep exits {code}"))
    return failures


def caught(scratch, name, old, new, property_name):
    """A message if the sweep does not see the kernel with `old` replaced by `new`, else None."""
    source = (LUMILANG / "engine" / "lumilang_shadow_math.h").read_text()
    folder = scratch / "mutant" / "engine"
    folder.mkdir(parents=True, exist_ok=True)
    shutil.copy(LUMILANG / "engine" / "lumilang_math.h", folder / "lumilang_math.h")
    (folder / "lumilang_shadow_math.h").write_text(source.replace(old, new, 1))
    built = subprocess.run(["cc", "-O1", "-fsanitize=signed-integer-overflow", "-I", str(scratch / "mutant"), "-I", str(LUMILANG / "include"), str(KERNEL), "-o", str(scratch / "kernel_mutant"), "-lm"],
                           capture_output=True, text=True)
    if source.count(old) == 0 or built.returncode:
        return f"the mutant '{name}' cannot be built: its text is gone from lumilang_shadow_math.h or does not compile"
    try:
        ran = subprocess.run([str(scratch / "kernel_mutant"), "ci"], capture_output=True, text=True, timeout=900)
    except subprocess.TimeoutExpired:
        return f"the kernel with {name} broken did not finish in 900 s"
    if ran.returncode < 0:
        return f"the kernel with {name} broken was killed by signal {-ran.returncode}"
    quiet = "runtime error" not in ran.stderr if property_name == "UB" else not any(line.startswith(f"PROPERTY {property_name} ") and int(line.split()[5]) for line in ran.stdout.splitlines())
    return f"the sweep does not see a kernel with {name} broken ({property_name} stays quiet)" if quiet else None


def kernel(scratch, full, report):
    """lumilang_shadow_math.h held to its properties over seeded shapes (kernel_sweep.c) under ASan and UBSan, and a broken kernel caught."""
    binary = scratch / "kernel_sweep"
    built = subprocess.run(["cc", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-I", str(LUMILANG), "-I", str(LUMILANG / "include"),
                            str(KERNEL), "-o", str(binary), "-lm"], capture_output=True, text=True)
    if built.returncode:
        return [("KERNEL", f"kernel_sweep.c does not compile: {built.stderr[-400:]}")]
    environment = dict(os.environ, UBSAN_OPTIONS="halt_on_error=0", ASAN_OPTIONS="detect_leaks=0")
    run = subprocess.run([str(binary), "full" if full else "ci"], capture_output=True, text=True, env=environment, timeout=1800)
    report["kernel"] = run.stdout.splitlines()[-30:]
    failures = sweep_failures(run.stdout, run.stderr, run.returncode)
    for name, (old, new, property_name) in list(MUTANTS.items())[: len(MUTANTS) if full else 4]:
        missed = caught(scratch, name, old, new, property_name)
        if missed:
            failures.append(("KERNEL", missed))
    return failures


def resources(session, scratch, full, report):
    """What the checker charges and the engine draws, in memory: the charges cover the pool a shadow takes, a pool too small for a document
    is refused whole or drawn with every shadow, and a document loaded again and again holds the pool and heap it held."""
    counts = (1, 2, 4, 8, 16, 32, 64, 100, 126) if full else (1, 8, 40, 100)
    pools, nodes = ((16384, 24576, 32768, 49152, 65536), (1, 4, 16, 40, 100, 250)) if full else ((24576, 49152), (4, 40, 100))
    steps = (("pool", "POOL", lambda: measure.pool_rows(session, counts), measure.pool_failures),
             ("exhaustion", "EXHAUST", lambda: measure.exhaustion(session, pools, nodes), measure.exhaustion_failures),
             ("thresholds", "EXHAUST", lambda: measure.thresholds(session, (24576, 49152)), measure.threshold_failures))
    failures = []
    for name, invariant, rows_of, failures_of in steps:
        report[name] = rows = rows_of()
        failures += [(invariant, problem) for problem in failures_of(rows)]
    plain = Session.__new__(Session)
    plain.__dict__.update(session.__dict__, binary=runner.pick_binary(plain=True))
    report["leak"] = rows = measure.leak_rows(plain, 40 if full else 12)
    return failures + [("LEAK", problem) for problem in measure.leak_failures(rows)]


def cache_documents(full):
    """(name, the class, the surface's children): a shadowed node, hand and line in a `cache` surface, still and moving, over a sweep of the keys."""
    soft = {"background-color": "#f4f6fa", "border-radius": 14, "shadow-blur": 10, "shadow-y": 6, "shadow-opacity": 60, "shadow-color": "#000000"}
    variants = {"soft": {}, "hard": {"shadow-blur": 0, "shadow-x": 4, "shadow-y": 4}, "blur64": {"shadow-blur": 64}, "spread32": {"shadow-spread": 32}, "spread_minus": {"shadow-spread": -20, "shadow-x": 20},
                "far": {"shadow-x": 64, "shadow-y": 64}, "square": {"border-radius": 0}, "disc": {"border-radius": 40}}
    if full:
        variants.update({f"blur{blur}": {"shadow-blur": blur} for blur in (1, 2, 5, 20, 32)})
        variants.update({"far_back": {"shadow-x": -64, "shadow-y": -64}, "opaque": {"shadow-opacity": 100}, "faint": {"shadow-opacity": 1}, "spread_far": {"shadow-spread": 32, "shadow-x": 64}})
    for name, keys in variants.items():
        for moving in (False, True):
            node = {"type": "box", "width": 80, "height": 80, "at": [calc("30 + a / 4") if moving else 30, 45], "class": "f"}
            group = {"type": "shapes", "width": 160, "height": 140, "at": [72, 50], "children": [
                {"type": "polygon", "class": "f", "rotate": read("a") if moving else 20, "points": [[56, 72], [57, 46], [50, 8], [43, 46], [44, 72]]},
                {"type": "line", "class": "f", "points": [[10, 90], [60, 95]]}]}
            yield f"{name}{'_moving' if moving else ''}", {**soft, **keys, "fill-color": "#ffffff", "stroke-color": "#ffffff", "stroke-width": 4}, [node, group]


def surface_phases(binary, path):
    """(@@PHASES of the tier-2 render of `path`, or None, what it said)."""
    done = subprocess.run([str(binary), "--size", "480x320", "--dpi", "165", "--partial", "--no-tree", "--phases-hash", "--doc", str(path), "--state", '{"a": 0}', "--again-state",
                           '{"a": 60}', "--phases", "10"], capture_output=True, text=True)
    line = next((line for line in done.stdout.splitlines() if line.startswith("@@PHASES ")), None)
    if done.returncode or not line:
        return None, f"exit {done.returncode}: {done.stderr[-200:]}"
    return json.loads(line[len("@@PHASES "):]), ""


def cache(scratch, full):
    """A shadowed node, hand and line inside a `cache` surface draw the pixels a direct draw does, in every phase of a patch, and the surface is cached."""
    failures = []
    binary = clock_faces_render_binary(ROOT, "480x320")
    for name, body, children in cache_documents(full):
        runs = []
        for cached in (True, False):
            wall = {"type": "box", "id": "q", "width": 300, "height": 220, "at": [50, 50], "style": {"background-color": "#aab0bc"}, "children": children, **({"cache": True} if cached else {})}
            document = {"lumilang": 1, "id": "cache", "classes": {"f": body}, "root": {"type": "box", "width": "fill", "height": "fill", "style": {"background-color": "#c8ccd4"}, "children": [wall]}}
            path = scratch / f"cache_{name}_{cached}.lumi.json"
            path.write_text(json.dumps(document))
            runs.append(surface_phases(binary, path))
        (cached, said), (direct, said_direct) = runs
        if cached is None or direct is None:
            failures.append(("CACHE", f"{name}: the tier-2 render fails: {said or said_direct}"))
        elif cached["hash"] != direct["hash"]:
            failures.append(("CACHE", f"{name}: a cached surface draws other pixels than a direct draw"))
        elif not cached["cache_fills"] and not cached["cache_blits"]:
            failures.append(("CACHE", f"{name}: the surface was not cached, so nothing is proved"))
    return failures


def finger_documents(full):
    """(style name, gesture name, document, the arguments of the finger) for a list of cards a finger scrolls and a thumb it drags."""
    soft = {"background-color": generate.CARD, "border-radius": 14, "shadow-blur": 12, "shadow-y": 8, "shadow-opacity": 70, "shadow-color": generate.INK}
    styles = {"soft": soft, "hard": {**soft, "shadow-blur": 0, "shadow-x": 4}, "blur64": {**soft, "shadow-blur": 64}, "spread": {**soft, "shadow-spread": 20}}
    if full:
        styles.update({"far": {**soft, "shadow-x": -64, "shadow-y": 64}, "faint": {**soft, "shadow-opacity": 5}, "tight": {**soft, "shadow-blur": 2, "shadow-y": 1}})
    scroller = {"type": "col", "id": "q", "width": 200, "height": 160, "at": [50, 50], "scroll": "y", "gap": 10, "padding": 10, "style": {"background-color": "#aab0bc"},
                "children": [{"type": "box", "class": "f", "width": "fill", "height": 40} for _ in range(12)]}
    track = {"type": "box", "id": "track", "width": 240, "height": 50, "at": [50, 70], "style": {"background-color": "#aab0bc", "border-radius": 10},
             "drag": {"x": {"set": "px", "min": 10, "max": 90}}, "children": [{"type": "box", "class": "f", "width": 40, "height": 30, "at": [read("px"), 50]}]}
    gestures = {"scroll": (scroller, ["--drag", "160,190,70,12"]), "thumb": (track, ["--drag-xy", "60,170,260,170,12"])}
    if full:
        gestures["scroll_far"] = (scroller, ["--drag", "160,200,20,30"])
    for style, body in styles.items():
        for gesture, (node, arguments) in gestures.items():
            yield style, gesture, generate.page([node], {"f": body}), arguments


def tier_two_frame(binary, path, prefix, arguments):
    """The RGB bytes the tier-2 render writes for `path` (None when it fails) and what it said."""
    done = subprocess.run([str(binary), "--size", "320x240", "--dpi", "165", "--doc", str(path), "--raw", str(prefix), "--no-tree", *arguments], capture_output=True, text=True)
    raw = Path(f"{prefix}-320x240.rgb")
    return (raw.read_bytes() if done.returncode == 0 and raw.exists() else None), f"exit {done.returncode}: {done.stderr[-160:]}"


def finger(scratch, full):
    """A finger scrolling a list of shadowed cards and dragging a shadowed thumb through the indev (the tier-2 render): the last frame is the same bytes whole and in draw
    buffers of 1, 7, 24 and 51 lines, and the finger moved something."""
    failures = []
    binary = clock_faces_render_binary(ROOT, "320x240")
    for style, gesture, document, arguments in finger_documents(full):
        path = scratch / f"finger_{style}_{gesture}.lumi.json"
        path.write_text(json.dumps(document))
        frames = {}
        for label, more in (("whole", arguments), ("still", []), *((f"b{lines}", [*arguments, "--partial", "--band-lines", str(lines)]) for lines in (1, 7, 24, 51))):
            frames[label], said = tier_two_frame(binary, path, scratch / f"finger_{style}_{gesture}_{label}", more)
            if frames[label] is None:
                failures.append(("FINGER", f"{style} {gesture} {label}: the tier-2 render fails: {said}"))
        if frames["whole"] is not None and frames["whole"] == frames["still"]:
            failures.append(("FINGER", f"{style} {gesture}: the finger moved nothing, so nothing is proved"))
        failures += [("FINGER", f"{style} {gesture}: a draw buffer of {label[1:]} lines differs from the whole draw after the finger")
                     for label in ("b1", "b7", "b24", "b51") if frames["whole"] is not None and frames[label] is not None and frames[label] != frames["whole"]]
    return failures


def density(scratch, full):
    """The 2x-density renderer (the web preview's) draws the shadow a panel draws, twice the size: a key lumilangcheck accepts is held to its range in document pixels."""
    failures = []
    binaries = {1: clock_faces_render_binary(ROOT, "320x240"), 2: render_binary(ROOT, "clock-faces", "320x240", twice=True)}
    for blur, offset, spread in (((10, 10, 0), (32, 32, 0), (33, 33, 0), (40, 20, 10), (64, 64, 32)) if full else ((10, 10, 0), (33, 33, 0), (64, 64, 32))):
        document = generate.card(60, 60, 14, **{"shadow-blur": blur}, **{"shadow-y": offset}, **{"shadow-spread": spread}, **{"shadow-color": generate.INK}, **{"shadow-opacity": 80})
        boxes, label = {}, f"blur {blur} offset {offset} spread {spread}"
        for scale, binary in binaries.items():
            frames = []
            for name, doc in (("shadow", document), ("plain", generate.plain(document))):
                path = scratch / f"density_{scale}_{name}.lumi.json"
                path.write_text(json.dumps(doc))
                prefix = scratch / f"density_{scale}_{name}"
                run = subprocess.run([str(binary), "--size", "320x240", "--dpi", "165", "--doc", str(path), "--raw", str(prefix), "--no-tree"] + (["--density", "2"] if scale == 2 else []),
                                     capture_output=True, text=True)
                raw = Path(f"{prefix}-{320 * scale}x{240 * scale}.rgb")
                frames.append(raw.read_bytes() if run.returncode == 0 and raw.exists() else None)
            boxes[scale] = None if None in frames else differing(frames[0], frames[1], 320 * scale, 240 * scale)[1]
        failure = density_failure(boxes)
        if failure:
            failures.append(("DENSITY", f"{label}: {failure}"))
    return failures


def density_failure(boxes):
    """What is wrong with the shadow's box at density 2 against twice the box at density 1, or None."""
    one, two = boxes[1], boxes[2]
    if one is None or two is None:
        return "a tier-2 render failed or there is no shadow at one density"
    want = (one[0] * 2 - 2, one[1] * 2 - 2, one[2] * 2 + 3, one[3] * 2 + 3)
    too_wide = two[0] < want[0] or two[1] < want[1] or two[2] > want[2] or two[3] > want[3]
    too_narrow = two[2] - two[0] < one[2] * 2 - one[0] * 2 - 6
    return f"the shadow at density 2 spans {two}, not twice the {one} of density 1" if too_wide or too_narrow else None


def without_shadows(scratch, full, reference):
    """An image built without shadows (`build.py --shadow 0`, the tight panels') refuses a document that states one, whole and with a word, and draws one that states none as the full image does."""
    binary = runner.BUILD / "render_harness-shadow0"
    if not binary.exists():
        built = subprocess.run([sys.executable, str(LUMILANG / "render_harness" / "build.py"), "--shadow", "0"], capture_output=True, text=True)
        if built.returncode or not binary.exists():
            return [("IMAGE", f"render_harness --shadow 0 does not build: {built.stderr[-300:]}")]
    lacking = json.loads(reference.manifests["rect320"].read_text())
    lacking["features"] = [feature for feature in lacking["features"] if feature != "shadow"]
    lacking_path = scratch / "manifest-without-shadow.json"
    lacking_path.write_text(json.dumps(lacking))
    session, failures = Session(scratch, binary), []
    try:
        chosen = [case for case in generate.cases(full) if case.axis in ("parameters", "shapes", "groups", "context") and case.board != "mono" and case.accept]
        for case in chosen[:: 1 if full else 6]:
            failures += image_failures(case, scratch, session, reference, lacking_path)
    finally:
        session.server.stop()
    return failures


def image_failures(case, scratch, session, reference, lacking_path):
    """What an image without shadows, and lumilangcheck for a panel without them, get wrong of one case."""
    source, twin = scratch / f"image_{case.name}.lumi.json", scratch / f"image_{case.name}.plain.lumi.json"
    source.write_text(json.dumps(case.doc))
    twin.write_text(json.dumps(generate.plain(case.doc)))
    shadowed = session.render(source, case.board, f"image_{case.name}")
    bare, full_image = session.render(twin, case.board, f"image_{case.name}_bare"), reference.render(twin, case.board, f"image_{case.name}_full")
    result = (shadowed.verdict or {}).get("result")
    found = []
    if reference.lumilangcheck(source, case.board, manifest=lacking_path)["accepted"] or not reference.lumilangcheck(twin, case.board, manifest=lacking_path)["accepted"]:
        found.append("lumilangcheck does not refuse a shadow for a panel whose features lack it, and accept the document with none")
    if shadowed.crash or bare.crash:
        found.append("the image without shadows crashes")
    elif result != "ESP_ERR_NOT_SUPPORTED" or "without shadows" not in shadowed.text:
        found.append(f"the image without shadows takes a document that states a shadow ({result})")
    elif bare.rgb != full_image.rgb:
        found.append("the image without shadows draws a document with none other than the full image does")
    return [("IMAGE", f"{case.name}: {message}") for message in found]


def table_guard(session, scratch):
    """The TABLE invariant fires: lumilangcheck refuses a key a spacer never reads (`grow`) with the table's rule, and the generator's tidy takes it out."""
    stated = generate.page([{"type": "spacer", "id": "s", "grow": 2}])
    path = Path(scratch) / "table_guard.lumi.json"
    path.write_text(json.dumps(stated))
    rules = {rule for rule, _ in session.lumilangcheck(path, "rect320").get("findings", [])}
    failures = [] if "kind-key" in rules else [("TABLE", f"lumilangcheck did not refuse a spacer's grow with rule kind-key (it said {sorted(rules)}): the guard would pass every document")]
    tidy = kind_table.tidy_node({"type": "spacer", "id": "s", "grow": 2}, "spacer")
    return failures if "grow" not in tidy else failures + [("TABLE", "tidy_node left a spacer its grow")]
