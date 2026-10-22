#!/usr/bin/env python3
# @req DEV-21
"""Build and run the LumiLang renderer's libFuzzer targets under ASan+UBSan.

    python3 lumilang/fuzz/fuzz_lumilang.py doc --time 1800      one target, a wall-clock budget
    python3 lumilang/fuzz/fuzz_lumilang.py --build               build all nine, run nothing
    python3 lumilang/fuzz/fuzz_lumilang.py expr --runs 200000    an iteration count instead
    python3 lumilang/fuzz/fuzz_lumilang.py doc --corpus-dir DIR  keep what a run finds in DIR
    python3 lumilang/fuzz/fuzz_lumilang.py doc --artifacts DIR   crashes, timeouts and OOMs written to DIR
    python3 lumilang/fuzz/fuzz_lumilang.py doc --jobs 2          libFuzzer -fork, on past each finding
    python3 lumilang/fuzz/fuzz_lumilang.py doc --keep-going      the same with one worker (-fork=1)
    python3 lumilang/fuzz/fuzz_lumilang.py doc --merge DIR [MORE...]  cut a kept corpus, and others merged in, to what
                                                           still adds coverage
    python3 lumilang/fuzz/fuzz_lumilang.py doc --repro FILE...   run inputs once (a crash's, a corpus')
    python3 lumilang/fuzz/fuzz_lumilang.py doc --prime DIR       the target's seeds into DIR, nothing run
    python3 lumilang/fuzz/fuzz_lumilang.py perf --rank DIR       each input's counters (MEA-8), a process each, as JSON
    python3 lumilang/fuzz/fuzz_lumilang.py seq --replay FILE...  seq built by the host's cc, no libFuzzer (test_regress.py)
    python3 lumilang/fuzz/fuzz_lumilang.py --where               the plan, nothing built

Also runnable through `tools/fuzzcheck.py lumilang_doc lumilang_state ...` - named only, not in its default set, so
the nightly fuzz job's budget does not grow until someone chooses to.

Targets (fuzz_lumilang.c has what each input is):

    doc      a document, and after a NUL the state it loads with: parse, layout, first render at 480x480;
             lumilang_mutation.c mutates it as a document
    state    a document then state patches, NUL-separated: lumilang_patch() / lumilang_values_set_json(); the same
    seq      a document, its state, then a script of steps (patches, time, taps, holds, drags, keys, typing, back,
             reload) with rules a script must never break (CI-35); mutated as a document, a state and a script
    image    an LVGL binary image, inline (base64 `src.data`) or delivered to a link slot; scaled in two boxes
    scene3d  a 3D document, loaded and dragged once through a real pointer
    expr     an expression: lumiexpr_compile() and lumiexpr_eval()
    perf     a document, kept when it raises a cost_probe.h counter per input byte past every input before (CI-33)
    estimate a document, kept when real cost over budget_check()'s estimate rises; one over its estimate aborts
    patchperf a document, its state and a patch of one top-level key: widgets built past those changed, pixels
             invalidated past those changed, work super-linear in unrelated widgets; a cause patchperf.known names
             passes, any other aborts (CI-33)

The real lumilang.c and the real host LVGL (plugin/host/harness.py's LVGL, at its patches), compiled with clang:
the engine with libFuzzer's coverage, LVGL without it (coverage of its draw code would drown the engine's).
LVGL's allocator is lv_mem_core_fuzz.c - a malloc per block so ASan sees each one, the board's 96 KB pool
still the limit. LVGL's own UB is reported and recovered from; the engine's aborts.

Seeds: lumilang/examples, lumilang/fixtures, the plugins' documents, lumilang/fuzz/seeds/ (small 3D scenes - the tree has
one 3D example - and documents for features no other seed has), the differential cases, and research/'s hardening
corpora where present (patchperf: lumilang/examples alone, each state with one top-level key changed); `use`
resolved when node_modules is there (lumilang/libdoc.py), as written otherwise; each byte-identical seed once. States
from the documents' *.state.json, the document's own first: doc carries it, seq one seed per state with a script
written from the document's touchable ids; images made here, one of each format the manifest takes; expressions every
`expr` the tree's documents hold. Dictionaries: lumilang.dict (mkdict.py writes it per run from the schema property
names and SPEC.md keywords) and expr.dict.

Findings replay on an esp32s3 with PSRAM under QEMU through research/lumilang-hardening-2026-10/s3confirm.py.

Needs clang with libFuzzer (`apt-get install -y clang llvm g++-multilib`; estimate is 32-bit). Run it in a lab, never on the orchestrator pod.
"""
import contextlib
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "lumilang" / "render_harness"))
sys.path.insert(0, str(ROOT / "lumilang"))
import mkdict  # noqa: E402
import build as rh  # noqa: E402  - render_harness/build.py: imports plugin/host/harness.py once
harness = rh.harness

TARGETS = ("doc", "state", "seq", "image", "scene3d", "expr", "perf", "estimate", "patchperf")
# lumilang_mutation.c linked: research/lumilang-fuzz-ast-2026-10/BASELINE.md measured it better
MUTATED = ("doc", "state", "seq", "patchperf")
COVERAGE = ["-fprofile-instr-generate", "-fcoverage-mapping"]   # measure.py's llvm-cov build
# Edges counted: engine and LVGL with trace-pc, each call renamed to cost_probe.c's hook (libFuzzer has the original).
EDGE_COUNT = ["-fsanitize-coverage=trace-pc"]
EDGE_HOOK = "__sanitizer_cov_trace_pc=cost_probe_edge"
NARROW = ["-m32"]   # estimate: an esp32s3's pointer width (needs g++-multilib)
BUILD = Path(os.environ.get("FUZZ_LUMILANG_BUILD", HERE / "build"))   # a runner keeps it off the checkout
DICT = {"expr": HERE / "expr.dict"}
MAX_LEN = {"image": 65536, "expr": 1024}
INPUT_SECONDS = {"patchperf": 30}   # five loads and up to 270 frames an input; 5 s elsewhere
LV_SAN = ["-fsanitize=address", "-fno-omit-frame-pointer"]
# Recoverable, so ubsan.supp can hold a filed finding; UBSAN_OPTIONS' halt_on_error=1 stops on every other.
# shift-base off: `-1 << n` is how the fixed-point code (rasteriser, scene3d) floors, all through it (B-F02).
ENGINE_SAN = ["-fsanitize=address,undefined,fuzzer-no-link", "-fno-sanitize=shift-base", "-fno-omit-frame-pointer"]
SUPP = HERE / "ubsan.supp"
KNOWN = HERE / "patchperf.known"   # patchperf's causes already filed, each with its issue
# patchperf counts every widget LVGL creates and keeps the first one's stack (patch_cost.inc).
WRAP = {"patchperf": ["-Wl,--wrap=lv_obj_class_create_obj"]}
# The replay build's, any compiler's: no libFuzzer coverage, every target linked against its own main().
REPLAY_SANITIZERS = ["-fsanitize=address,undefined", "-fno-sanitize=shift-base", "-fno-omit-frame-pointer"]


def timeout_of(target):
    """libFuzzer's -timeout for `target`'s inputs; a binary's name (fuzz_TARGET) does too."""
    return f"-timeout={INPUT_SECONDS.get(str(target).removeprefix('fuzz_').split('-')[0], 5)}"


def clang():
    cc = shutil.which("clang")
    if not cc:
        sys.exit("fuzz_lumilang needs clang with libFuzzer:\n    apt-get install -y clang llvm g++-multilib")
    return cc


def lv_config():
    """lv_target_config.h with LVGL's allocator made lv_mem_core_fuzz.c's and its on-screen monitor off."""
    out = BUILD / "lv_fuzz_config.h"
    keep = [l for l in (harness.HOST / "lv_target_config.h").read_text().splitlines()
            if not l.startswith(("#define CONFIG_LV_USE_STDLIB_MALLOC ", "#define CONFIG_LV_USE_BUILTIN_MALLOC",
                                 "#define CONFIG_LV_USE_SYSMON", "#define CONFIG_LV_USE_PERF_MONITOR",
                                 "#define CONFIG_LV_PERF_MONITOR"))]
    text = "\n".join(keep + ["/* lumilang/fuzz: lv_mem_core_fuzz.c */", "#define CONFIG_LV_USE_STDLIB_MALLOC 255",
                             "#define CONFIG_LV_USE_CUSTOM_MALLOC 1", ""])
    BUILD.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_text() != text:
        out.write_text(text)
    return out


def lv_flags():
    L = harness.LVGL
    return [f"-I{L}", f"-I{L / 'src'}", f"-I{L.parent}", f"-include{lv_config()}", *harness.LV_ASSERT_FLAGS]


def engine_sources():
    E = harness.ENGINE
    return [E / "lumilang.c", E / "lumilang_dump.c", E / "luminode.c", E / "luminode_merge.c", harness.PORT_HOST_SRC,
            E / "generated" / "lumilang_words.c", E / "generated" / "lumilang_value.c",
            rh.HERE / "shim.c"] + harness.theme_sources()


def objdir(name, flags):
    """BUILD/name, emptied when the flags it was compiled with changed: compile_all() judges kept objects by their
    sources' bytes, never by flags."""
    d, want = BUILD / name, json.dumps([harness.CC, flags], default=str)
    stamp = d / ".flags"
    if d.exists() and (not stamp.exists() or stamp.read_text() != want):
        shutil.rmtree(d)
    d.mkdir(parents=True, exist_ok=True)
    stamp.write_text(want)
    return d


def compiled(name, units, flags, edges=False):
    """Objects for `units` in BUILD/name; with `edges`, each edge executed calls cost_probe_edge() (MEA-8)."""
    flags = flags + (EDGE_COUNT if edges else [])
    directory = objdir(name, flags + ([EDGE_HOOK] if edges else []))
    objects, count = harness.compile_all(units, flags, directory, name)
    renamed = directory / ".renamed"   # a build stopped between compiling and renaming leaves no stamp
    if edges and (count or not renamed.exists()):   # renaming an already renamed object changes nothing
        rename = shutil.which("llvm-objcopy") or sys.exit("fuzz_lumilang needs llvm-objcopy: apt-get install -y llvm")
        for object_file in objects:
            subprocess.run([rename, "--redefine-sym", EDGE_HOOK, str(object_file)], check=True)
        renamed.touch()
    print(f"{name}: {len(objects)} objects, {count} compiled")
    return objects


def kind_of(target):
    """Which engine and LVGL objects a target links: perf's and patchperf's count edges, estimate's are 32-bit."""
    return {"perf": "edges", "patchperf": "edges", "estimate": "narrow"}.get(target, "plain")


def compile_settings(compiler=None, sanitizers=ENGINE_SAN):
    """LVGL's units and flags, then the engine's; clang's with libFuzzer's coverage unless another compiler is named."""
    harness.CC = compiler or clang()
    lv = lv_flags()
    lv_units = harness.lvgl_units(harness.LVGL_DEP.require()) + [(HERE / "lv_mem_core_fuzz.c", "lv_mem_core_fuzz", [])]
    incs = [harness.HOST / "shim", harness.PANEL_MAIN, *harness.ENGINE_INCS, harness.lwjson_dir(),
            harness.mdi_dir(), rh.HERE]
    flags = ["-O1", "-g", "-std=gnu17", "-DLUMILANG_PATCH_WHY", *harness.WARN, "-Wno-deprecated-declarations",
             *[f"-I{path}" for path in incs], *lv, *sanitizers]   # LUMILANG_PATCH_WHY: patchperf's cause names
    return lv_units, ["-O1", "-g", "-std=gnu17", "-w", *lv, *LV_SAN], flags


def engine_and_lvgl(kinds, coverage):
    """The engine's and LVGL's objects for each kind asked for; the plain engine's with llvm-cov's flags when
    `coverage`."""
    lv_units, lv_cflags, flags = compile_settings()
    units = [(source, source.stem, []) for source in engine_sources()]
    linked = {}
    if "plain" in kinds:
        linked["plain"] = (compiled("engine-cov" if coverage else "engine", units, flags + (COVERAGE if coverage else []))
                           + compiled("lvgl", lv_units, lv_cflags))
    if "edges" in kinds:
        linked["edges"] = (compiled("engine-edges", units, flags, edges=True)
                           + compiled("lvgl-edges", lv_units, lv_cflags, edges=True))
    if "narrow" in kinds:
        linked["narrow"] = compiled("engine-32", units, flags + NARROW) + compiled("lvgl-32", lv_units, lv_cflags + NARROW)
    return linked


def target_objects(targets, mutated, coverage):
    """Each target's harness object, lumilang_mutation.c's for the mutated ones and cost_probe.c's, by unit name."""
    flags = compile_settings()[2]
    probe = (HERE / "cost_probe.c", "cost_probe", [])

    def unit(target, source="fuzz_lumilang.c", stem="fuzz"):
        return HERE / source, f"{stem}_{target}", [f"-DFUZZ_TARGET_{target.upper()}"]
    wide = [unit(target) for target in targets if target != "estimate"]
    wide += [unit(target, "lumilang_mutation.c", "mutation") for target in mutated] + [probe]
    suffix = "-cov" if coverage else ""
    objects = dict(zip((name for _, name, _ in wide),
                       compiled("targets" + suffix, wide, flags + (COVERAGE if coverage else []))))
    if "estimate" in targets:
        objects["fuzz_estimate"], objects["cost_probe_32"] = compiled("targets-32", [unit("estimate"), probe],
                                                                      flags + NARROW)
    return objects


def build(names=TARGETS, coverage=False):
    """Each binary `names` lists, objects kept under BUILD between runs: a target, or doc's and state's twin without
    lumilang_mutation.c ("doc-bytes"). perf's engine and LVGL count edges; estimate's are 32-bit, the target's pointer
    width, so its pool bytes are a panel's and not a 64-bit host's. `coverage`: plain targets for llvm-cov besides
    (measure.py). Only the objects a name needs are compiled."""
    targets = sorted({name.split("-")[0] for name in names})
    mutated = [target for target in targets if target in MUTATED and target in names]
    linked = engine_and_lvgl({kind_of(target) for target in targets}, coverage)
    objects = target_objects(targets, mutated, coverage)
    binaries = {}
    for name in names:
        target = name.split("-")[0]
        kind = kind_of(target)
        extra = [objects[{"edges": "cost_probe", "narrow": "cost_probe_32"}[kind]]] if kind != "plain" else []
        extra += [objects[f"mutation_{target}"]] if name in mutated else []
        binaries[name] = BUILD / f"fuzz_{name}{'-cov' if coverage else ''}"
        harness.link([objects[f"fuzz_{target}"], *extra, *linked[kind]], binaries[name],
                     extra=["-fsanitize=fuzzer,address,undefined", *(NARROW if kind == "narrow" else []),
                            *(COVERAGE if coverage else []), *WRAP.get(target, [])])
    return binaries


def replay_build(target):
    """`target` built by the host's cc ($HOSTCC) with its own main() and no libFuzzer, under ASan and UBSan, LVGL's
    blocks a malloc each: what test_regress.py replays seq cases with on a runner that has no clang."""
    lv_units, lv_cflags, flags = compile_settings(os.environ.get("HOSTCC", "cc"), REPLAY_SANITIZERS)
    flags = ["-O0" if flag == "-O1" else flag for flag in flags]   # lumilang.c: 20 s at -O0, 70 at -O1, per pull request
    units = [(source, source.stem, []) for source in engine_sources()]
    harness_unit = (HERE / "fuzz_lumilang.c", f"fuzz_{target}",
                    [f"-DFUZZ_TARGET_{target.upper()}", "-DFUZZ_LUMILANG_REPLAY=1"])
    objects = (compiled("targets-replay", [harness_unit], flags) + compiled("engine-replay", units, flags)
               + compiled("lvgl-replay", lv_units, lv_cflags))
    binary = BUILD / f"fuzz_{target}-replay"
    harness.link(objects, binary, extra=REPLAY_SANITIZERS)
    return binary


# ---------------------------------------------------------------- seeds --

def documents():
    """The tree's documents; research/'s hardening corpora too, where they are."""
    docs = sorted(set((ROOT / "lumilang" / "examples").rglob("*.lumi.json"))
                  | set((ROOT / "lumilang" / "fixtures").glob("*.lumi.json"))
                  | set((ROOT / "plugin" / "plugins").rglob("*.lumi.json"))
                  | set((ROOT / "research").glob("lumilang-hardening-*/corpus/*.lumi.json"))
                  | set((HERE / "seeds").glob("*/*.seed.json"))
                  | set((HERE / "differential").glob("*.doc.json"))
                  | set((HERE / "regress").glob("*.doc.json"))
                  | set((HERE / "worst").glob("*.doc.json")))
    return [d for d in docs if "node_modules" not in d.parts]


def resolved(docs, into):
    """Each document with its `use` inlined where node_modules can do it; as written where it cannot."""
    into.mkdir(parents=True, exist_ok=True)
    if not (ROOT / "node_modules" / ".bin" / "lumilanglib").exists():
        print("seeds: no node_modules, documents' `use` left unresolved (npm ci --prefix lumilang-tools && npm ci)")
        return docs
    import libdoc
    out = []
    for d in docs:   # one at a time: a document lumilanglib refuses, or that is no JSON, is still a seed, as written
        try:
            out += libdoc.resolved_paths([d], into)
        except (SystemExit, ValueError):
            out.append(d)
    return out


def exprs(texts):
    found = set()

    def walk(v):
        if isinstance(v, dict):
            for k, x in v.items():
                if k == "expr" and isinstance(x, str):
                    found.add(x)
                else:
                    walk(x)
        elif isinstance(v, list):
            for x in v:
                walk(x)
    for t in texts:
        try:
            walk(json.loads(t))
        except ValueError:
            pass
    return sorted(found)


CF = {"rgb565": (0x12, 16), "rgb565a8": (0x14, 16), "a8": (0x0E, 8), "i1": (0x07, 1), "i2": (0x08, 2),
      "i4": (0x09, 4)}


def lv_image(cf, bpp, w, h):
    stride = (w * bpp + 7) // 8
    hdr = struct.pack("<BBHHHHH", 0x19, cf, 0, w, h, stride, 0)
    pal = (4 << bpp) if bpp < 8 else 0
    body = bytes((i * 37) & 0xFF for i in range(pal + stride * h + (stride // 2 * h if cf == 0x14 else 0)))
    return hdr + body


def image_seeds():
    out = []
    for k, (name, (cf, bpp)) in enumerate(sorted(CF.items())):
        for w, h in ((8, 8), (24, 24), (64, 16)):
            img = lv_image(cf, bpp, w, h)
            for route in (0, 1):
                flags = route | (k % 4) << 1 | (8 if w == 24 else 0)
                out.append((f"{name}_{w}x{h}_{route}", bytes([flags, w // 2 if w != 8 else 0, h]) + img))
    return out


def states_of(document):
    """The states written beside `document`: its name's, without the document's suffix, then any suffix."""
    stem = document.name
    for suffix in (".lumi.json", ".doc.json", ".seed.json"):
        stem = stem.removesuffix(suffix)
    own = document.parent / f"{stem}.state.json"
    return ([own] if own.exists() else []) + sorted(set(document.parent.glob(stem + "*.state.json")) - {own})


TOUCHED = {"button", "slider", "toggle", "arc", "input", "select"}


def nodes_of(value):
    """Every node of a parsed document, depth first."""
    if isinstance(value, dict):
        if isinstance(value.get("type"), str):
            yield value
        for item in value.values():
            yield from nodes_of(item)
    elif isinstance(value, list):
        for item in value:
            yield from nodes_of(item)


def ids_where(nodes, wanted):
    """The ids a script can name (no space in them) of the nodes `wanted` keeps."""
    return [node["id"] for node in nodes if isinstance(node.get("id"), str) and " " not in node["id"] and wanted(node)]


def script_for(text, patches):
    """A seq seed's script: the document's touchable ids tapped, held and dragged, keys, typing, its other states as
    patches, time, back and a reload - the steps fuzz_lumilang.c's seq target reads, which the mutator then varies."""
    try:
        doc = json.loads(text)
    except ValueError:
        doc = {}
    nodes = list(nodes_of(doc))
    touched = ids_where(nodes, lambda node: node.get("on") or node.get("drag") or node["type"] in TOUCHED)
    fields = ids_where(nodes, lambda node: node["type"] == "input")
    repeated = ids_where(nodes, lambda node: isinstance(node.get("on"), dict) and "repeat" in node["on"])
    steps = ["time 1000"] + [f"tap {target}" for target in touched[:8]] + ["tap #0", "tap #3", "tap @500,500"]
    steps += [f"hold {target} 1200" for target in touched[:1]] + [f"hold {target} 11000" for target in repeated[:1]]
    steps += [f"drag {target} 120 0 6" for target in touched[:2]] + ["drag #1 0 -120 6"]
    steps += [f"tap {fields[0]}", "type ab1", "type \n"] if fields else []
    steps += ["key NEXT", "key NEXT", "key ACT", "key RIGHT", "key DOWN", "key PREV", "key JUMP_NEXT", "key BACK",
              "turn 3"]
    shared = doc.get("shared") if isinstance(doc, dict) else None
    if isinstance(shared, list) and shared and isinstance(shared[0], str):
        steps += [f'shared {{"{shared[0]}":2,"~o":"h","~n":7}}', "echo"]
    steps += [patch.decode("utf-8", "replace") for patch in patches[:6]]
    steps += ["swipe left", "back", "time 3000", "reload", "time 500", "unload", "reload"]
    return "\0".join(steps).encode()


def changed_scalar(value):
    """Another value of `value`'s kind, as the over-work survey moved a leaf."""
    if isinstance(value, bool):
        return not value
    if isinstance(value, (int, float)):
        return 1 - value if value in (0, 1) else round(value + max(0.5, abs(value) * 0.1), 2)
    if isinstance(value, str):
        return value + " 2" if value else "x"
    return 1


def changed_row(row):
    """A list row with its first scalar moved."""
    if isinstance(row, dict):
        for name, value in row.items():
            if not isinstance(value, (dict, list)):
                return {**row, name: changed_scalar(value)}
        return row
    return changed_scalar(row)


def leaves_changed(value):
    """`value` once per scalar leaf in it, that leaf moved; each list's first row edited, one added and one dropped."""
    if isinstance(value, dict):
        for name, inner in value.items():
            for changed in leaves_changed(inner):
                yield {**value, name: changed}
    elif isinstance(value, list):
        if value:
            yield [changed_row(value[0])] + value[1:]
            yield value + [changed_row(value[-1])]
            yield value[:-1]
        else:
            yield [{"name": "x", "value": 1}]
    else:
        yield changed_scalar(value)


PATCHES_PER_DOCUMENT = 3   # libFuzzer runs every seed first, at a second or more each


def one_key_patches(state, others):
    """Patches each setting one top-level key of `state`: to a variant state's value, then with one leaf moved."""
    patches = [{name: other[name]} for other in others if isinstance(other, dict)
               for name in other if other[name] != state.get(name)]
    patches += [{name: changed} for name, value in state.items() for changed in leaves_changed(value)]
    unique = []
    for patch in patches:
        if patch not in unique:
            unique.append(patch)
    return unique[:PATCHES_PER_DOCUMENT]


def patch_seeds(path, text, states):
    """patchperf's seeds: the document, the state its name has, and a one-key patch of it, NUL-separated."""
    try:
        parsed = [json.loads(state) for state in states]
    except ValueError:
        return []
    if not parsed or not isinstance(parsed[0], dict):
        return []
    state = json.dumps(parsed[0]).encode()
    return [(f"{path.stem}_{index}", text + b"\0" + state + b"\0" + json.dumps(patch).encode())
            for index, patch in enumerate(one_key_patches(parsed[0], parsed[1:]))]


def seeds_of(target, path, text, states):
    """The (name, bytes) seeds one document gives `target`: with its states where the target reads one."""
    if target == "scene3d" and b'"camera"' not in text:
        return []
    if target == "patchperf":
        return patch_seeds(path, text, states)
    if target == "state":
        return [(path.stem, text + b"".join(b"\0" + state for state in states[:8]))] if states else []
    if target == "seq":
        return [(f"{path.stem}_{index}",
                 text + b"\0" + state + b"\0" + script_for(text, states[:index] + states[index + 1:]))
                for index, state in enumerate(states or [b""])]
    if target == "doc":
        return [(path.stem, text + (b"\0" + states[0] if states else b""))]
    return [(path.stem, text)]


def prime(target, scratch):
    """The target's seed corpus, written into `scratch`; a byte-identical seed once."""
    scratch.mkdir(parents=True, exist_ok=True)
    written = set()

    def put(name, data):
        if data not in written:
            (scratch / f"{len(written):05d}_{name}"[:120]).write_bytes(data)
            written.add(data)

    if target == "image":
        for name, data in image_seeds():
            put(name, data)
        return len(written)
    documents_found = documents()
    texts = {(document, path): path.read_bytes()
             for document, path in zip(documents_found, resolved(documents_found, scratch.parent / "resolved"))}
    if target == "expr":
        for expression in exprs(text.decode("utf-8", "replace") for text in texts.values()):
            put("expr", expression.encode())
        return len(written)
    examples = ROOT / "lumilang" / "examples"
    for (document, path), text in texts.items():
        if target == "patchperf" and examples not in document.parents:
            continue
        for name, data in seeds_of(target, path, text, [state.read_bytes() for state in states_of(document)]):
            put(name, data)
    if target == "seq":   # the kept findings' scripts too
        for case in sorted((HERE / "regress").glob("*.seq")):
            put(case.stem, case.read_bytes())
    return len(written)


# ------------------------------------------------------------------ run --

def sanitizer_env():
    """Leaks off: the engine keeps caches across loads by design, which per-input leak checks read as leaks."""
    # DEBUGINFOD_URLS off: llvm-symbolizer otherwise asks the network about every frame (90 s each in a lab),
    # and ubsan.supp is matched by symbolizing - so every input would read as a timeout.
    return dict(os.environ, DEBUGINFOD_URLS="", FUZZ_LUMILANG_KNOWN=os.environ.get("FUZZ_LUMILANG_KNOWN", str(KNOWN)),
                ASAN_OPTIONS=os.environ.get("ASAN_OPTIONS", "detect_leaks=0"),
                UBSAN_OPTIONS=os.environ.get("UBSAN_OPTIONS",
                                             f"halt_on_error=1:print_stacktrace=1:suppressions={SUPP}"))


def run(target, exe, budget, corpus_dir=None, jobs=1, extra=(), artifacts=None, keep_going=False, log=None):  # namecheck: ok its callers' keywords
    """libFuzzer on `exe`; its output into the file `log` when one is named (measure.py reads it)."""
    import tempfile
    with tempfile.TemporaryDirectory(prefix=f"fuzz-lumilang-{target}-") as tmp:
        seeds = Path(tmp) / "seeds"
        print(f"{target}: {prime(target, seeds)} seeds")
        corp = [str(seeds)]
        if corpus_dir:
            Path(corpus_dir).mkdir(parents=True, exist_ok=True)
            corp = [str(corpus_dir)] + corp
        else:
            work = Path(tmp) / "corpus"
            work.mkdir()
            corp = [str(work)] + corp
        dictionary = DICT.get(target) or Path(tmp) / "lumilang.dict"
        if not dictionary.exists():
            dictionary.write_text(mkdict.text())   # CI-42: generated from the schema and SPEC.md, not committed
        # -detect_leaks=0: with LSan off (sanitizer_env), libFuzzer's leak re-run of an input only doubles its time.
        args = [str(exe), *budget, f"-max_len={MAX_LEN.get(target, 131072)}", timeout_of(target), "-rss_limit_mb=1024",
                "-detect_leaks=0",
                "-malloc_limit_mb=1024", f"-dict={dictionary}", "-print_final_stats=1", *extra]
        art = Path(artifacts) if artifacts else Path(tmp) / "artifacts"
        art.mkdir(parents=True, exist_ok=True)
        before = set(art.iterdir())
        args.append(f"-artifact_prefix={art.resolve()}/")
        if jobs > 1 or keep_going:   # fork mode, past every crash: a campaign finds them all, not the first one
            args += [f"-fork={jobs}", "-ignore_crashes=1", "-ignore_timeouts=1", "-ignore_ooms=1"]
        with open(log, "w") if log else contextlib.nullcontext() as out:
            returncode = subprocess.run(args + corp, env=sanitizer_env(), stdout=out, stderr=out).returncode
        found = sorted(p.name for p in set(art.iterdir()) - before)
        for name in found:
            print(f"{target}: finding {art / name}")
        return 1 if found else returncode


def merge(target, binary, corpus, more=()):
    """`corpus` cut to the inputs that still add coverage, the seeds' and those of `more` (another runner's corpus,
    where it exists) included: libFuzzer's -merge=1."""
    import tempfile
    with tempfile.TemporaryDirectory(prefix=f"fuzz-lumilang-merge-{target}-") as tmp:
        seeds, out = Path(tmp) / "seeds", Path(tmp) / "out"
        prime(target, seeds)
        out.mkdir()
        corpus.mkdir(parents=True, exist_ok=True)
        before = sum(1 for _ in corpus.iterdir())
        others = [str(path) for path in map(Path, more) if path.is_dir()]
        exit_code = subprocess.run([str(binary), "-merge=1", timeout_of(target), "-rss_limit_mb=1024",
                                    f"-max_len={MAX_LEN.get(target, 131072)}", str(out), str(corpus), str(seeds),
                                    *others], env=sanitizer_env(), stdout=subprocess.DEVNULL,
                                   stderr=subprocess.DEVNULL).returncode
        if exit_code:
            print(f"{target}: merge failed ({exit_code}); corpus kept as it was")
            return exit_code
        for f in corpus.iterdir():
            f.unlink()
        for f in out.iterdir():
            shutil.move(str(f), corpus / f.name)
        print(f"{target}: corpus {before} -> {sum(1 for _ in corpus.iterdir())} inputs")
        return 0


def counters(binary, files, hot=False):
    """Each file's cost_probe.h counts, measured in a process of its own: equal on every run (MEA-8)."""
    environment = dict(sanitizer_env(), FUZZ_LUMILANG_COUNTERS="1", **({"FUZZ_LUMILANG_HOT": "1"} if hot else {}))
    measured = []
    for path in files:
        result = subprocess.run([str(binary), "-runs=1", "-timeout=30", "-rss_limit_mb=1024", str(path)],
                                capture_output=True, text=True, errors="replace", env=environment, timeout=300)
        line = next((line for line in result.stderr.splitlines() if line.startswith("@@COUNTERS ")), None)
        if line:
            measured.append(dict(json.loads(line[len("@@COUNTERS "):]), file=str(path)))
        else:   # a crash or timeout: no counts, said rather than dropped
            print(f"fuzz_lumilang: {path}: no counts (exit {result.returncode})", file=sys.stderr)
    return measured


def build_and_run(tmp, budget, corpus_dir=None, target="doc"):
    """tools/fuzzcheck.py's entry point: `budget` a list of libFuzzer flags."""
    return run(target, build()[target], budget, corpus_dir)


def where():
    print(f"clang   {shutil.which('clang') or 'MISSING'}")
    print(f"lvgl    {harness.LVGL}")
    for source in engine_sources():
        print(f"src     {source}")
    print(f"docs    {len(documents())}")
    return 0


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if "--where" in argv:
        return where()
    if "--prime" in argv:   # the seeds alone, into a directory: to time or replay them
        out = Path(argv[argv.index("--prime") + 1])
        print(f"{argv[0]}: {prime(argv[0], out)} seeds -> {out}")
        return 0
    if "--replay" in argv:
        binary = replay_build(argv[0])
        return subprocess.run([str(binary), *argv[argv.index("--replay") + 1:]], env=sanitizer_env()).returncode
    binaries = build()
    if "--build" in argv:
        return 0
    target = argv[0]
    if target not in TARGETS:
        sys.exit(f"unknown target {target!r}; one of {', '.join(TARGETS)}")
    if "--repro" in argv:
        files = argv[argv.index("--repro") + 1:]
        return subprocess.run([str(binaries[target]), timeout_of(target), "-rss_limit_mb=1024", *files],
                              env=sanitizer_env()).returncode

    def opt(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    if "--rank" in argv:
        files = sorted(path for path in Path(opt("--rank")).iterdir() if path.is_file())
        for row in counters(binaries[target], files):
            print(json.dumps(row))
        return 0
    if "--merge" in argv:
        return merge(target, binaries[target], Path(opt("--merge")), argv[argv.index("--merge") + 2:])
    budget = [f"-max_total_time={opt('--time')}"] if "--time" in argv else [f"-runs={opt('--runs', 100000)}"]
    return run(target, binaries[target], budget, opt("--corpus-dir"), int(opt("--jobs", 1)), artifacts=opt("--artifacts"),
               keep_going="--keep-going" in argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
