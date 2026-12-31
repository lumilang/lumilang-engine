#!/usr/bin/env python3
"""enginegate - a pull request's engine against main's: speed and heap per document, code and static RAM per chip, and caps.

    enginegate.py measure [--documents band|corpus|NAME,...] [--profile] [--out FILE] [--jobs N]
    enginegate.py size [--out FILE] [--chips esp32c3,esp32s3]
    enginegate.py ci speed|size                           a CI job's figures into $RUNNER_TEMP/main and head (env BASE, HIT, SAME)
    enginegate.py affected --base SHA --main FILE         the documents outside the band the diff can move, at most 10
    enginegate.py key [--ref REF] [--kind speed|size]     the content key a tree's figures are cached under
    enginegate.py compare --main FILE --head FILE [--report FILE]   exit 1 on a slower row or a figure over its cap
    enginegate.py comment --pr N --report FILE...         post or edit the one report comment of a pull request
    enginegate.py band --write                            benchmarks/band.json from the corpus: EMPTY, every sixth, the controls
    enginegate.py freeze --main FILE --at SHA --reason TEXT   the caps of FILE's kind at its level plus 0.5 %
    enginegate.py selftest                                the comparison's controls, and each mutant of it must fail one

Speed: callgrind Ir of render_harness --phases' ph_build, ph_draw, ph_patch and ph_settle per document [host, 480x480]; the
patch is the first scalar state key whose change draws pixels. A row more than ROW_SHARE of main's and ROW_FLOOR Ir slower fails,
and so does a phase summed over the band above benchmarks/instruction-cap.json. RAM: LumiLang's heap after the build and its
peak, summed over the band [host, 64-bit], against benchmarks/ram-cap.json, and with `size` each chip's static RAM. Flash: the
engine's sources (lumilang/engine/sources.cmake) compiled alone, -Os, by each chip's compiler: text + rodata against
benchmarks/flash-cap.json, .data + .bss against ram-cap.json; not the linked image, which the firmware's size report measures.
While main itself is over a flash cap, only a pull request that makes that chip's code larger than main's fails.
A `Cause:` line in the pull request body accepts slower rows; a cap only rises with the owner's `flash-go` label and a `Cause:`
line; `critical-fix` with a `Critical:` line passes over a cap, loudly. Labels and body come from GITHUB_EVENT_PATH.
@req CI-64 @req CI-65
"""
import argparse
import concurrent.futures
import hashlib
import importlib.util
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BAND_FILE = ROOT / "benchmarks" / "band.json"
CAP_FILES = {"instructions": ROOT / "benchmarks" / "instruction-cap.json", "ram": ROOT / "benchmarks" / "ram-cap.json",
             "flash": ROOT / "benchmarks" / "flash-cap.json"}
VERSION = 1
PHASES = ("build", "draw", "patch", "settle")
HEAPS = ("heap_after_build", "heap_peak")
ROW_SHARE = 0.01    # a row 1 % slower than main's ...
ROW_FLOOR = 10_000  # ... and by more than this many Ir fails
ROOM_PER_THOUSAND = 5
CONTROLS = ("thermostat", "turntable_house_v2", "sonos_mixer")
AFFECTED_LIMIT = 10
SIZE = "480x480"
HARNESS = Path("lumilang/render_harness/build/render_harness")
COMMON = ["--size", SIZE, "--dpi", "150", "--partial", "--band", "51", "--phases"]
WORK = Path(".tmp/enginegate")
EMPTY_DOCUMENT = '{"lumilang":1,"id":"empty","root":{"type":"col","width":"fill","height":"fill"}}\n'
MEASURED = {"PATH": "/usr/bin:/bin", "LANG": "C", "HOME": "/nonexistent"}   # one environment: its size moves Ir
CHIPS = {"esp32c3": ("riscv32-esp-elf-", ["-march=rv32imc_zicsr_zifencei", "-mabi=ilp32", "-DLUMILANG_FILL=1"]),
         "esp32s3": ("xtensa-esp32s3-elf-", ["-mlongcalls", "-DLUMILANG_FILL=2"])}
CHIP_FLAGS = ["-Os", "-std=gnu17", "-ffunction-sections", "-fdata-sections", "-fno-jump-tables", "-fstrict-volatile-bitfields",
              "-ffp-contract=off", "-DLUMILANG_LAZY=0", "-DLUMILANG_CACHE=0", "-DLUMILANG_SHADOW=1", "-DLUMILANG_OVERSCROLL=1",
              "-DLUMILANG_EPAPER=1", "-DLUMILANG_IGNORED_COUNT=0", "-DLUMILANG_TREE_DUMP=0", "-DLV_USE_CHART=0",
              "-DLOG_LOCAL_LEVEL=3", '-DLUMILANG_PORT_CONFIG="lumilang_port_esp_config.h"']
KEY_PATHS = {"speed": ("host", "lumilang", "lumilang-tools", "tools/enginegate.py", "benchmarks/band.json"),
             "size": ("host", "lumilang/engine", "lumilang/include", "lumilang/ports/esp-idf", "tools/enginegate.py")}
MARKER = "<!-- enginegate -->"
CODE_SUFFIXES = (".c", ".inc", ".h")


class Refused(Exception):
    pass


def run(command, cwd=ROOT, environment=None, timeout=600):
    return subprocess.run(command, cwd=cwd, env=environment, capture_output=True, text=True, timeout=timeout, check=False)


def git(*words, cwd=ROOT):
    done = run(["git", *words], cwd=cwd, environment=dict(os.environ, GIT_LFS_SKIP_SMUDGE="1"))   # no picture is measured
    if done.returncode:
        raise Refused(f"git {' '.join(words)}: {done.stderr.strip()[:300]}")
    return done.stdout


def cap_of(level):
    return level * (1000 + ROOM_PER_THOUSAND) // 1000


def first_line(command):
    try:
        return run(command).stdout.splitlines()[0]
    except (OSError, IndexError):
        return "absent"


# ---------------------------------------------------------------- the content key

def toolchain(kind):
    """What, besides the tree, moves a figure: the compilers, valgrind and the CPU features glibc picks its string code by."""
    if kind == "size":
        return [first_line([prefix + "gcc", "--version"]) for prefix, _ in CHIPS.values()]
    flags = next((line.split(":", 1)[1].split() for line in Path("/proc/cpuinfo").read_text().splitlines()
                  if line.startswith("flags")), []) if Path("/proc/cpuinfo").is_file() else []
    features = sorted(set(flags) & {"avx", "avx2", "avx512f", "erms", "fsrm", "sse4_2", "bmi2"})
    return [first_line(["cc", "--version"]), first_line(["valgrind", "--version"]), " ".join(features)]


def content_key(reference="HEAD", kind="speed", cwd=ROOT):
    """A hash of the tracked trees KEY_PATHS names at REFERENCE and of toolchain(): equal keys measure equal."""
    listing = git("ls-tree", reference, "--", *KEY_PATHS[kind], cwd=cwd)
    if not listing.strip():
        raise Refused(f"{reference} holds none of {', '.join(KEY_PATHS[kind])}")
    text = json.dumps([VERSION, kind, listing, toolchain(kind)])
    return f"{kind}-{hashlib.sha256(text.encode()).hexdigest()[:20]}"


# ---------------------------------------------------------------- documents

def corpus(tree=ROOT):
    """Every tracked document with a root, as corpus_parity has it."""
    names = []
    for name in git("ls-files", "*.lumi.json", cwd=tree).split():
        try:
            document = json.loads((tree / name).read_text())
        except (OSError, ValueError):
            continue
        if isinstance(document, dict) and "root" in document:
            names.append(name)
    return names


def band(tree=ROOT):
    return json.loads((tree / "benchmarks" / "band.json").read_text())["documents"]


def band_id(tree=ROOT):
    path = tree / "benchmarks" / "band.json"
    return hashlib.sha1(path.read_bytes()).hexdigest()[:12] if path.is_file() else None


def write_band():
    names = corpus()
    picked = ["EMPTY"] + [name for position, name in enumerate(names)
                          if position % 6 == 0 or Path(name).name in {f"{control}.lumi.json" for control in CONTROLS}]
    BAND_FILE.parent.mkdir(exist_ok=True)
    BAND_FILE.write_text(json.dumps({"note": "the documents the speed and RAM gate sums (tools/enginegate.py): EMPTY, every sixth "
                                     "tracked document and the controls, chosen once; a change re-freezes instruction-cap.json "
                                     "and ram-cap.json", "documents": picked}, indent=1) + "\n")
    print(f"enginegate: {len(picked)} band documents of {len(names)}")


def tree_module(tree, relative):
    """TREE's own copy of a module: an import by name would hand back the first tree's."""
    path = tree / relative
    specification = importlib.util.spec_from_file_location(f"{path.stem}_{hashlib.sha1(str(path).encode()).hexdigest()[:8]}", path)
    module = importlib.util.module_from_spec(specification)
    sys.modules[specification.name] = module   # a dataclass reads its module back from here
    sys.path.insert(0, str(path.parent))
    try:
        specification.loader.exec_module(module)
    finally:
        sys.path.pop(0)
    return module


def lowered(tree, names):
    """{name: the path, relative to TREE, of the text a panel is sent}: a `use` inlined by the tree's libdoc, alike in every tree."""
    libdoc = tree_module(tree, "lumilang/libdoc.py")
    work = tree / WORK / "documents"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    (work / "empty.lumi.json").write_text(EMPTY_DOCUMENT)
    paths = {"EMPTY": WORK / "documents" / "empty.lumi.json"}
    by_folder = {}
    for name in names:
        if name != "EMPTY":
            by_folder.setdefault(str(Path(name).parent), []).append(name)
    for folder, members in by_folder.items():
        into = work / folder.replace("/", "__")
        into.mkdir()
        for name, path in zip(members, libdoc.resolved_paths([tree / name for name in members], into)):
            paths[name] = Path(path).resolve().relative_to(tree.resolve())
    return paths


def state_of(tree, name):
    path = tree / name.replace(".lumi.json", ".state.json")
    if name == "EMPTY" or not path.is_file():
        return None
    try:
        state = json.loads(path.read_text())
    except ValueError:
        return None
    return state if isinstance(state, dict) else None


def changed_value(value):
    if isinstance(value, bool):
        return not value
    if isinstance(value, int):
        return 1 - value if value in (0, 1) else value + max(1, abs(value) // 10)
    return round(value + max(1.0, abs(value) * 0.1), 2)


def phases_line(output):
    for line in output.splitlines():
        if line.startswith("@@PHASES "):
            try:
                return json.loads(line[len("@@PHASES "):])
            except ValueError:
                return None
    return None


def write_state(tree, slug, readings):
    path = WORK / "states" / f"{slug}.json"
    (tree / path).parent.mkdir(parents=True, exist_ok=True)
    (tree / path).write_text(json.dumps(readings))
    return path


def pick_patch(tree, name, document, slug):
    """(the --state file, the key patched): the first scalar key whose change draws pixels in the settle frames."""
    state = state_of(tree, name)
    if state is None:
        return None, None
    for key, value in state.items():
        if value is None or isinstance(value, (list, dict, str)):
            continue
        path = write_state(tree, slug, [state, dict(state, **{key: changed_value(value)})])
        done = run([str(HARNESS), *COMMON, "--doc", str(document), "--state", str(path)], cwd=tree, environment=MEASURED, timeout=120)
        reported = phases_line(done.stdout)
        if reported and reported.get("ok") and reported.get("settle_px", 0) > 0:
            return path, key
    return write_state(tree, slug, [state]), None


# ---------------------------------------------------------------- measuring speed and heap

def build_harness(tree):
    """The tree's render harness, its own paths written as `.`: a path's length moves Ir through .rodata."""
    wrapper = tree / WORK / "cc"
    wrapper.parent.mkdir(parents=True, exist_ok=True)
    maps = " ".join(shlex.quote(f"-ffile-prefix-map={path}=.") for path in dict.fromkeys((str(tree), str(tree.resolve()))))
    wrapper.write_text(f'#!/bin/sh\nexec {shlex.quote(os.environ.get("HOSTCC", "cc"))} {maps} "$@"\n')
    wrapper.chmod(0o755)
    environment = dict(os.environ, HOSTCC=str(wrapper))
    environment.pop("LVGL_DIR", None)   # the pinned LVGL (host/deps/lvgl.json), never a lab's other copy
    done = run([sys.executable, "lumilang/render_harness/build.py"], cwd=tree, environment=environment, timeout=1800)
    if done.returncode:
        raise Refused(f"{tree}: the render harness did not build:\n{done.stdout[-600:]}{done.stderr[-600:]}")


def inclusive(annotated, phase):
    found = re.search(rf"^\s*([\d,]+) \([^)]*\)\s+\S*:ph_{phase}\b", annotated, re.M)
    return int(found.group(1).replace(",", "")) if found else None


def self_shares(annotated):
    """{function: its own share of the run's Ir}, for the functions holding at least 0.1 % of it."""
    total = re.search(r"^\s*([\d,]+) \([^)]*\)\s+PROGRAM TOTALS", annotated, re.M)
    shares = {}
    for count, function in re.findall(r"^\s*([\d,]+) \([^)]*\)\s+\S*?:([A-Za-z_]\w*)", annotated, re.M):
        share = int(count.replace(",", "")) / max(1, int(total.group(1).replace(",", ""))) if total else 0
        if share >= 0.001:
            shares[function] = max(shares.get(function, 0), round(share, 4))
    return shares


def measure_one(tree, name, document, profile):
    slug = re.sub(r"[^A-Za-z0-9]+", "_", name)
    state, patched = pick_patch(tree, name, document, slug)
    command = [str(HARNESS), *COMMON, "--doc", str(document)] + (["--state", str(state)] if state else [])
    with tempfile.TemporaryDirectory() as scratch:
        output = Path(scratch) / "callgrind.out"
        done = run(["valgrind", "--tool=callgrind", f"--callgrind-out-file={output}", *command], cwd=tree, environment=MEASURED, timeout=900)
        reported = phases_line(done.stdout)
        if not (reported and reported.get("ok")):
            return {"status": "refused" if reported else f"failed {done.returncode}: {done.stderr.strip()[-200:]}"}
        annotated = run(["callgrind_annotate", "--inclusive=yes", "--threshold=100", str(output)]).stdout
        costs = {phase: inclusive(annotated, phase) for phase in PHASES}
        if None in costs.values():
            return {"status": f"failed: callgrind names no ph_{next(phase for phase, cost in costs.items() if cost is None)}"}
        row = {"status": "ok", "patched": patched, **costs, **{heap: reported[heap] for heap in HEAPS}}
        if profile:
            row["functions"] = self_shares(run(["callgrind_annotate", "--threshold=100", str(output)]).stdout)
    return row


def measure(tree, names, profile=False, jobs=None):
    build_harness(tree)
    paths = lowered(tree, names)
    jobs = jobs or int(os.environ.get("HOST_JOBS") or os.cpu_count() or 2)
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        rows = dict(zip(names, pool.map(lambda name: measure_one(tree, name, paths[name], profile), names)))
    return {"kind": "speed", "version": VERSION, "band": band_id(tree), "rows": rows, "toolchain": toolchain("speed")}


def document_names(tree, which):
    if which == "band":
        return band(tree)
    if which == "corpus":
        return list(dict.fromkeys(band(tree) + corpus(tree)))
    return [name for name in which.split(",") if name]


# ---------------------------------------------------------------- measuring code and static RAM per chip

def chip_flags(tree):
    harness = tree_module(tree, "host/harness.py")
    engine = tree / "lumilang" / "engine"
    includes = [tree / "host" / "shim", harness.PANEL_MAIN, tree / "lumilang" / "include", engine / "generated", engine,
                tree / "lumilang" / "ports" / "esp-idf", harness.lwjson_dir(), harness.mdi_dir(), harness.LV_ASSERT_HOOK,
                harness.LVGL, harness.LVGL / "src", harness.LVGL.parent]
    guards = [flag for flag in harness.LV_GUARD_FLAGS if flag != "-DLUMILANG_LV_GUARD_TRAP=1"]
    return harness.engine_sources(), [f"-I{path}" for path in includes] + harness.LV_ASSERT_FLAGS[1:] + [
        f"-include{tree / 'host' / 'lv_target_config.h'}", *guards]


def object_sizes(size_tool, path):
    """(text + rodata, data + bss) of one object, from `size -B`."""
    line = run([size_tool, "-B", str(path)]).stdout.splitlines()[-1].split()
    return int(line[0]), int(line[1]) + int(line[2])


def compile_object(tree, chip, source, flags, scratch):
    """(text + rodata, data + bss) of SOURCE compiled by CHIP's compiler."""
    prefix, own = CHIPS[chip]
    compiler = shutil.which(prefix + "gcc")
    if not compiler:
        raise Refused(f"no {prefix}gcc on PATH: the chip's compiler is ESP-IDF's (. $IDF_PATH/export.sh)")
    padding = ["-fzero-init-padding-bits=standard"] if " 15." in first_line([compiler, "--version"]) else []   # the component's, from gcc 15
    target = scratch / chip / (source.stem + ".o")
    target.parent.mkdir(parents=True, exist_ok=True)
    done = run([compiler, "-c", str(source), "-o", str(target), *CHIP_FLAGS, *own, *padding, *flags], cwd=tree)
    if done.returncode:
        raise Refused(f"{chip}: {source.name} did not compile:\n{done.stderr[-800:]}")
    return object_sizes(prefix + "size", target)


def measure_size(tree, chips):
    os.environ["LUMILANG_PIXEL_METER"] = "0"   # read by host/harness.py at import: the meter is a host build's, no board's
    sources, flags = chip_flags(tree)
    jobs = [(chip, source) for chip in chips for source in sources]
    with tempfile.TemporaryDirectory() as scratch, concurrent.futures.ThreadPoolExecutor(int(os.environ.get("HOST_JOBS") or 4)) as pool:
        sizes = list(pool.map(lambda job: compile_object(tree, job[0], job[1], flags, Path(scratch)), jobs))
    figures = {chip: {"code": 0, "static": 0} for chip in chips}
    for (chip, _), (code, static) in zip(jobs, sizes):
        figures[chip]["code"] += code
        figures[chip]["static"] += static
    return {"kind": "size", "version": VERSION, "chips": figures, "toolchain": toolchain("size")}


# ---------------------------------------------------------------- the documents a diff can move

def touched_functions(base, path):
    """The functions a C file's changed lines fall in, at the base and at HEAD."""
    import loopscan   # tools/, this script's own folder
    lines = {"base": set(), "head": set()}
    for hunk in re.finditer(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@", git("diff", "-U0", base, "HEAD", "--", path), re.M):
        for side, start, count in (("base", hunk[1], hunk[2]), ("head", hunk[3], hunk[4])):
            many = 1 if count is None else int(count)
            lines[side].update(range(int(start), int(start) + max(many, 1)))
    names = set()
    for side, reference in (("base", base), ("head", "HEAD")):
        shown = run(["git", "show", f"{reference}:{path}"])
        if shown.returncode or not lines[side]:
            continue
        tokens, _ = loopscan.lex(shown.stdout)
        for name, first, _, close in loopscan.definitions(tokens):
            if any(tokens[first][2] <= line <= tokens[close][2] for line in lines[side]):
                names.add(name)
    return names


def affected(base, main):
    """(documents outside the band the diff changes or whose profiled functions it touches, most Ir first; what was not attributed)."""
    in_band, picked, functions = set(band()), {}, set()
    for path in git("diff", "--name-only", base, "HEAD").split():
        if path.endswith((".lumi.json", ".state.json")):
            name = path.replace(".state.json", ".lumi.json")
            if name not in in_band and (ROOT / name).is_file():
                picked[name] = "the diff changes it"
        elif path.startswith(("lumilang/engine/", "lumilang/include/")) and path.endswith(CODE_SUFFIXES):
            functions |= touched_functions(base, path)
    shares = {}
    for name, row in main.get("rows", {}).items():
        held = sum(row.get("functions", {}).get(function, 0) for function in functions)
        if held and name not in in_band:
            shares[name] = held
    for name in sorted(shares, key=lambda name: -shares[name]):
        picked.setdefault(name, f"runs {', '.join(sorted(set(main['rows'][name]['functions']) & functions)[:3])}")
    profiled = {function for row in main.get("rows", {}).values() for function in row.get("functions", {})}
    unseen = sorted(functions - profiled)
    return dict(list(picked.items())[:AFFECTED_LIMIT]), unseen


# ---------------------------------------------------------------- a CI run

def base_tree(base):
    """A worktree of BASE whose path is as long as this tree's (a path's length moves Ir), with this tree's packages."""
    tree = ROOT.parent / (ROOT.name[:-1] + ("b" if ROOT.name[-1] != "b" else "c"))
    if tree.exists():
        git("worktree", "remove", "--force", str(tree))
    git("worktree", "add", "--detach", "-q", str(tree), base)
    for shared in ("node_modules", "lumilang-tools"):   # lowering reads them; a pin change is lowered by head's
        if (tree / shared).is_dir() and not any((tree / shared).iterdir()):
            (tree / shared).rmdir()
        if not (tree / shared).exists() and (ROOT / shared).exists():
            (tree / shared).symlink_to(ROOT / shared)
    return tree


def figures_of(kind, tree, names, profile=False):
    return measure(tree, names, profile) if kind == "speed" else measure_size(tree, list(CHIPS))


def ci(kind):
    """What a CI job measures: on main the corpus with its profile, cached for the pull requests after it; on a pull request
    the band and the documents it can move, against main's cached figures or, without them, main measured here."""
    temporary, base = Path(os.environ["RUNNER_TEMP"]), os.environ.get("BASE") or None
    main_file, head_file = temporary / "main" / "figures.json", temporary / "head" / "figures.json"
    head_file.parent.mkdir(parents=True, exist_ok=True)
    main_file.parent.mkdir(parents=True, exist_ok=True)
    if not base:
        figures = figures_of(kind, ROOT, document_names(ROOT, "corpus"), profile=True)
        write(figures, main_file)
        write(figures, head_file)
        return
    hit = os.environ.get("HIT") == "true" and main_file.is_file()
    main = json.loads(main_file.read_text()) if hit else {}
    names = band()
    if kind == "speed":
        moved, unseen = affected(base, main)
        names += [name for name in moved if name not in names]
        for name, why in moved.items():
            print(f"enginegate: also {name}: {why}")
        if unseen:
            print(f"enginegate: touched functions no profiled document runs (inlined or new): {', '.join(unseen[:8])}")
    if hit and os.environ.get("SAME") == "true":
        print("enginegate: head's measured trees are main's: main's figures stand for head")
        write(main, head_file)
        return
    write(figures_of(kind, ROOT, names), head_file)
    if not hit:
        print(f"enginegate: no cached figures of main {base[:12]}: main is measured here")
        tree = base_tree(base)
        try:
            write(figures_of(kind, tree, [name for name in names if name == "EMPTY" or (tree / name).is_file()]), main_file)
        finally:
            git("worktree", "remove", "--force", str(tree))


# ---------------------------------------------------------------- the verdict

def event():
    path = os.environ.get("GITHUB_EVENT_PATH")
    pull = json.loads(Path(path).read_text()).get("pull_request") or {} if path and Path(path).is_file() else {}
    return {label["name"] for label in pull.get("labels", [])}, pull.get("body") or ""


def line_of(body, word):
    return any(line.strip().startswith(word) and line.strip()[len(word):].strip() for line in body.splitlines())


def signed(value):
    return f"{value:+,}"


def percent(change, whole):
    return f"{100 * change / whole:+.2f} %" if whole else "new"


def slower_rows(main_rows, head_rows):
    """[(document, phase, main Ir, head Ir, fails)] of every row slower than main's, the largest share first."""
    found = []
    for name, head in head_rows.items():
        main = main_rows.get(name)
        if not main or main.get("status") != "ok" or head.get("status") != "ok":
            continue
        for phase in PHASES:
            if phase in ("patch", "settle") and main.get("patched") != head.get("patched"):
                continue
            before, after = main[phase], head[phase]
            if after > before:
                found.append((name, phase, before, after, after - before > max(ROW_FLOOR, before * ROW_SHARE)))
    return sorted(found, key=lambda row: -(row[3] - row[2]) / max(1, row[2]))


def lost_documents(main_rows, head_rows):
    return sorted(name for name, head in head_rows.items()
                  if main_rows.get(name, {}).get("status") == "ok" and head.get("status") != "ok")


def sums(rows, names, fields):
    return {field: sum(rows[name][field] for name in names if rows.get(name, {}).get("status") == "ok") for field in fields}


def cap_rows(kind, tree=ROOT):
    path = tree / CAP_FILES[kind].relative_to(ROOT)
    return json.loads(path.read_text()) if path.is_file() else None


def base_cap_rows(kind, base):
    if not base:
        return None
    shown = run(["git", "show", f"{base}:{CAP_FILES[kind].relative_to(ROOT)}"])
    return json.loads(shown.stdout) if not shown.returncode else None


def cap_problems(kind, base, labels, body):
    """A cap this pull request raises without the owner's `flash-go` and a `Cause:` line."""
    now, before = cap_rows(kind), base_cap_rows(kind, base)
    if not now or not before:
        return []
    raised = [row for row, value in now["rows"].items() if value["cap"] > before["rows"].get(row, {}).get("cap", value["cap"])]
    if raised and not ("flash-go" in labels and line_of(body, "Cause:")):
        return [f"{CAP_FILES[kind].name} raises {', '.join(raised)}: only the owner's `flash-go` label with a `Cause:` line raises a cap"]
    return []


def over_caps(kind, figures, labels, body, problems, notes, main=None):
    """Judge `figures` against the caps of `kind`. With `main`, a row over its cap fails only where it is larger than main's."""
    caps = cap_rows(kind)
    if caps is None:
        problems.append(f"{CAP_FILES[kind].relative_to(ROOT)} is missing: `enginegate.py freeze` writes it from main's figures")
        return
    if kind != "flash" and caps.get("band") not in (None, band_id()):
        problems.append(f"{CAP_FILES[kind].name} was frozen for another band: re-freeze it with the band change")
        return
    for row, value in figures.items():
        cap = caps["rows"].get(row, {}).get("cap")
        if cap is None:
            continue
        if value > cap:
            if "critical-fix" in labels and line_of(body, "Critical:"):
                notes.append(f"**over its cap, passed as a critical fix**: {row} {value:,} > {cap:,}")
            elif value <= (main or {}).get(row, 0):
                notes.append(f"**over its cap, as main already is**: {row} {value:,} > {cap:,}, not larger than main's {main[row]:,}")
            else:
                problems.append(f"{row} {value:,} is {value - cap:,} over its cap {cap:,} ({CAP_FILES[kind].name})")


def row_counts(main_rows, head_rows, names):
    counts = {"lower": 0, "equal": 0, "higher": 0}
    for name in names:
        for phase in PHASES:
            before, after = main_rows[name][phase], head_rows[name][phase]
            counts["lower" if after < before else "higher" if after > before else "equal"] += 1
    return counts


def compare_speed(main, head, labels, body, problems, notes, lines):
    in_band = band()
    for name in lost_documents(main["rows"], head["rows"]):
        problems.append(f"{name} drew at main and does not now: {head['rows'][name]['status']}")
    found = slower_rows(main["rows"], head["rows"])
    failing = [row for row in found if row[4]]
    if failing and line_of(body, "Cause:"):
        notes.append(f"{len(failing)} rows over the threshold, accepted by the `Cause:` line")
    elif failing:
        problems.append(f"{len(failing)} rows more than {ROW_SHARE:.0%} and {ROW_FLOOR:,} Ir slower than main's (a `Cause:` line accepts them)")
    compared = [name for name in head["rows"] if main["rows"].get(name, {}).get("status") == "ok" == head["rows"][name].get("status")]
    banded = [name for name in compared if name in in_band]
    before, after = sums(main["rows"], banded, PHASES + HEAPS), sums(head["rows"], banded, PHASES + HEAPS)
    caps = {**(cap_rows("instructions") or {}).get("rows", {}), **(cap_rows("ram") or {}).get("rows", {})}
    whole = sums(head["rows"], in_band, PHASES + HEAPS)
    if not banded:
        notes.append("main has no figures to compare with (no band document drew at main): only the caps are judged")
    lines += [f"**Speed**: callgrind Ir per phase, summed over the {len(banded)} band documents that draw at both [host, {SIZE}], main → head; "
              f"the cap holds head summed over every band document that draws now:",
              "| phase | main | head | change | head, whole band | cap |", "|---|---:|---:|---:|---:|---:|"]
    lines += [f"| {phase} | {before[phase]:,} | {after[phase]:,} | {signed(after[phase] - before[phase])} ({percent(after[phase] - before[phase], before[phase])}) "
              f"| {whole[phase]:,} | {caps.get(phase, {}).get('cap', 0):,} |" for phase in PHASES]
    counts = row_counts(main["rows"], head["rows"], compared)
    lines.append(f"Rows (document × phase, {len(compared) - len(banded)} of the {len(compared)} documents outside the band): {counts['lower']} lower, "
                 f"{counts['equal']} equal, {counts['higher']} higher, of {sum(counts.values())}. A row fails above +{ROW_SHARE:.0%} and +{ROW_FLOOR:,} Ir.")
    lines += [f"- {'**fails** ' if fails else ''}{name} {phase}: {before_ir:,} → {after_ir:,} Ir ({signed(after_ir - before_ir)}, "
              f"{percent(after_ir - before_ir, before_ir)} of the row)" for name, phase, before_ir, after_ir, fails in found] or ["- no row is slower"]
    over_caps("instructions", {phase: whole[phase] for phase in PHASES}, labels, body, problems, notes)
    lines.append(f"**RAM**: LumiLang heap summed over the same band documents [host, 64-bit, {SIZE}], main → head: " + "; ".join(
        f"{heap.replace('_', ' ')} {before[heap]:,} → {after[heap]:,} B ({signed(after[heap] - before[heap])} B; whole band {whole[heap]:,} B, cap "
        f"{caps.get(heap, {}).get('cap', 0):,} B)" for heap in HEAPS))
    grew = sorted((name for name in compared if head["rows"][name]["heap_after_build"] > main["rows"][name]["heap_after_build"]),
                  key=lambda name: main["rows"][name]["heap_after_build"] - head["rows"][name]["heap_after_build"])
    lines += [f"- {name} heap after build: {main['rows'][name]['heap_after_build']:,} → {head['rows'][name]['heap_after_build']:,} B" for name in grew]
    over_caps("ram", {heap: whole[heap] for heap in HEAPS}, labels, body, problems, notes)


def compare_size(main, head, labels, body, problems, notes, lines):
    lines.append("**Flash and static RAM**: the engine's sources compiled alone, -Os, per chip [chip compiler, not the linked image], main → head:")
    lines.append("| chip | code (text + rodata) | static RAM (.data + .bss) |")
    lines.append("|---|---:|---:|")
    for chip, now in head["chips"].items():
        then = main["chips"].get(chip, now)
        lines.append(f"| {chip} | {then['code']:,} → {now['code']:,} B ({signed(now['code'] - then['code'])} B) "
                     f"| {then['static']:,} → {now['static']:,} B ({signed(now['static'] - then['static'])} B) |")
    over_caps("flash", {f"code_{chip}": now["code"] for chip, now in head["chips"].items()}, labels, body, problems, notes,
              main={f"code_{chip}": then["code"] for chip, then in main["chips"].items()})
    over_caps("ram", {f"static_{chip}": now["static"] for chip, now in head["chips"].items()}, labels, body, problems, notes)


def compare(main, head, base=None, labels=frozenset(), body=""):
    """(problems, report lines): what fails, and the report the step summary and the comment carry."""
    problems, notes, lines = [], [], []
    if main.get("kind") != head.get("kind"):
        raise Refused(f"main's figures are {main.get('kind')}, head's {head.get('kind')}")
    if main.get("toolchain") != head.get("toolchain"):
        raise Refused(f"main was measured by {main.get('toolchain')}, head by {head.get('toolchain')}: measure main again here")
    (compare_speed if head["kind"] == "speed" else compare_size)(main, head, labels, body, problems, notes, lines)
    for kind in ("instructions", "ram") if head["kind"] == "speed" else ("flash",):
        problems += cap_problems(kind, base, labels, body)
    verdict = ["**Gate: fails**"] + [f"- {problem}" for problem in problems] if problems else ["**Gate: passes**"]
    return problems, verdict + [f"- {note}" for note in notes] + lines


# ---------------------------------------------------------------- caps

def freeze(main, at, reason):
    if main["kind"] == "speed":
        written = {"instructions": {phase: sums(main["rows"], band(), PHASES)[phase] for phase in PHASES},
                   "ram": sums(main["rows"], band(), HEAPS)}
        units = {"instructions": "callgrind Ir [host, 480x480]", "ram": "B [host, 64-bit]"}
    else:
        written = {"flash": {f"code_{chip}": figures["code"] for chip, figures in main["chips"].items()},
                   "ram": {f"static_{chip}": figures["static"] for chip, figures in main["chips"].items()}}
        units = {"flash": "B [chip compiler, engine objects alone]", "ram": "B [chip compiler, engine objects alone]"}
    for kind, levels in written.items():
        held = cap_rows(kind) or {"schema": 1, "rows": {}}
        held.update({"band": band_id()} if kind != "flash" else {})
        held.update({"frozen_at": at, "reason": reason,
                     "note": "cap = floor(main x 1.005); only the owner raises one (`flash-go` label and a `Cause:` line), and none moves by itself"})
        held["rows"].update({row: {"unit": units[kind], "main": level, "cap": cap_of(level)} for row, level in levels.items()})
        CAP_FILES[kind].write_text(json.dumps(held, indent=1) + "\n")
        print(f"enginegate: {CAP_FILES[kind].name}: " + ", ".join(f"{row} {level:,} -> cap {cap_of(level):,}" for row, level in levels.items()))


# ---------------------------------------------------------------- the comment

def api(method, path, payload=None):
    request = urllib.request.Request(f"https://api.github.com/repos/{os.environ['GITHUB_REPOSITORY']}/{path}", method=method,
                                     data=json.dumps(payload).encode() if payload else None,
                                     headers={"Authorization": f"Bearer {os.environ['GH_TOKEN']}", "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(request, timeout=30) as answer:
        return json.loads(answer.read() or b"null")


def post_comment(number, text):
    """Edit the pull request's one report comment in place, or write it."""
    body = f"{MARKER}\n{text}"
    for page in range(1, 20):
        comments = api("GET", f"issues/{number}/comments?per_page=100&page={page}")
        mine = [comment for comment in comments if comment["body"].startswith(MARKER) and comment["user"]["type"] == "Bot"]
        if mine:
            api("PATCH", f"issues/comments/{mine[0]['id']}", {"body": body})
            return "edited"
        if len(comments) < 100:
            break
    api("POST", f"issues/{number}/comments", {"body": body})
    return "written"


# ---------------------------------------------------------------- selftest

def selftest():
    """The comparison's controls, and mutants of the thresholds and caps that must each turn one of them."""
    row = {"status": "ok", "patched": "k", "build": 1_000_000, "draw": 2_000_000, "patch": 50_000, "settle": 300_000,
           "heap_after_build": 4_000, "heap_peak": 6_000}
    names = band()
    main = {"kind": "speed", "toolchain": ["t"], "rows": {name: dict(row) for name in names}}
    head = json.loads(json.dumps(main))
    fixed_caps = {"instructions": {"band": band_id(), "rows": {phase: {"cap": cap_of(row[phase] * len(names))} for phase in PHASES}},
                  "ram": {"band": band_id(), "rows": {**{heap: {"cap": cap_of(row[heap] * len(names))} for heap in HEAPS}, "static_esp32c3": {"cap": 1_005}}},
                  "flash": {"rows": {"code_esp32c3": {"cap": 100_500}}}}
    global cap_rows
    real = cap_rows
    cap_rows = lambda kind, tree=ROOT: fixed_caps.get(kind)   # noqa: E731
    try:
        cases = []
        cases.append(("main against itself passes", not compare(main, head)[0]))
        slow = json.loads(json.dumps(head)); slow["rows"][names[1]]["patch"] += 20_000
        cases.append(("a row 40 % and 20,000 Ir slower fails", bool(compare(main, slow)[0])))
        cases.append(("... and a Cause: line accepts it", not compare(main, slow, body="Cause: a wanted cost")[0]))
        small = json.loads(json.dumps(head)); small["rows"][names[1]]["draw"] += 9_000
        cases.append(("a row 9,000 Ir slower passes, and is listed", not compare(main, small)[0] and "9,000" in "\n".join(compare(main, small)[1])))
        heavy = json.loads(json.dumps(head))
        for name in names:
            heavy["rows"][name]["heap_after_build"] += 100
        cases.append(("heap summed over the band above its cap fails", bool(compare(main, heavy)[0])))
        lost = json.loads(json.dumps(head)); lost["rows"][names[2]] = {"status": "refused"}
        cases.append(("a document that no longer draws fails", bool(compare(main, lost)[0])))
        drift = json.loads(json.dumps(head))
        for name in names:
            drift["rows"][name]["settle"] += 2_000
        cases.append(("a phase sum over its cap fails, though no row does", bool(compare(main, drift)[0])))
        cases.append(("... and passes loudly as a critical fix", not compare(main, drift, labels={"critical-fix"}, body="Critical: the fix")[0]))
        repatched = json.loads(json.dumps(slow)); repatched["rows"][names[1]]["patched"] = "other"
        cases.append(("a row patched by another key is not compared", not compare(main, repatched)[0]))
        try:
            compare(main, dict(head, toolchain=["other"]))
            cases.append(("figures of another toolchain are refused", False))
        except Refused:
            cases.append(("figures of another toolchain are refused", True))
        chip = {"kind": "size", "toolchain": ["t"], "chips": {"esp32c3": {"code": 100_000, "static": 1_000}}}
        cases.append(("a chip's code and static RAM under their caps pass", not compare(chip, chip)[0]))
        grown = json.loads(json.dumps(chip)); grown["chips"]["esp32c3"]["code"] += 600
        cases.append(("code over its cap fails", bool(compare(chip, grown)[0])))
        def built(code, static=1_000):
            return {"kind": "size", "toolchain": ["t"], "chips": {"esp32c3": {"code": code, "static": static}}}
        cases.append(("main over the flash cap: equal code passes, with a note",
                      not compare(built(100_600), built(100_600))[0] and "as main already is" in "\n".join(compare(built(100_600), built(100_600))[1])))
        cases.append(("... smaller code passes", not compare(built(100_600), built(100_590))[0]))
        cases.append(("... larger code fails", bool(compare(built(100_600), built(100_601))[0])))
        cases.append(("... and a chip main has no figure for fails", bool(compare(dict(built(0), chips={}), built(100_600))[0])))
        cases.append(("static RAM over its cap fails", bool(compare(chip, built(100_000, 1_006))[0])))
        cases.append(("... also where main's is over it too", bool(compare(built(100_000, 1_006), built(100_000, 1_006))[0])))
        cases.append(("a Cause: line needs words after it", not line_of("Cause:", "Cause:") and line_of("x\nCause: y", "Cause:")))
    finally:
        cap_rows = real
    for name, ok in cases:
        print(f"{'ok  ' if ok else 'FAIL'} {name}")
    return 0 if all(ok for _, ok in cases) else 1


# ---------------------------------------------------------------- command line

def arguments(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    measuring = sub.add_parser("measure", help="callgrind Ir per phase and heap per document of this tree")
    measuring.add_argument("--documents", default="band", help="band, corpus or a comma list of document paths")
    measuring.add_argument("--profile", action="store_true", help="also each document's functions, for `affected`")
    measuring.add_argument("--out", default="-")
    measuring.add_argument("--jobs", type=int)
    sizing = sub.add_parser("size", help="the engine's code and static RAM per chip, compiled alone")
    sizing.add_argument("--out", default="-")
    sizing.add_argument("--chips", default=",".join(CHIPS))
    moving = sub.add_parser("affected", help="the documents outside the band this diff can move")
    moving.add_argument("--base", required=True)
    moving.add_argument("--main", required=True, help="main's figures of the corpus, measured with --profile")
    keying = sub.add_parser("key", help="the content key of a tree's figures")
    keying.add_argument("--ref", default="HEAD")
    keying.add_argument("--kind", default="speed", choices=KEY_PATHS)
    comparing = sub.add_parser("compare", help="head against main and the caps; exit 1 when the gate fails")
    comparing.add_argument("--main", required=True)
    comparing.add_argument("--head", required=True)
    comparing.add_argument("--base", help="the commit whose cap files a raise is judged against")
    comparing.add_argument("--report", help="also write the report here")
    commenting = sub.add_parser("comment", help="post or edit the pull request's one report comment")
    commenting.add_argument("--pr", required=True, type=int)
    commenting.add_argument("--report", nargs="+", required=True)
    banding = sub.add_parser("band", help="choose benchmarks/band.json")
    banding.add_argument("--write", action="store_true", required=True)
    freezing = sub.add_parser("freeze", help="write the caps of FILE's kind at its level plus 0.5 %%")
    freezing.add_argument("--main", required=True)
    freezing.add_argument("--at", required=True)
    freezing.add_argument("--reason", required=True)
    sub.add_parser("selftest", help="the comparison's controls and mutants")
    running = sub.add_parser("ci", help="a CI job's figures: main's (cached or measured here) and head's")
    running.add_argument("kind", choices=("speed", "size"))
    return parser.parse_args(argv)


def write(data, out):
    text = json.dumps(data, indent=1, sort_keys=True) + "\n"
    sys.stdout.write(text) if out == "-" else Path(out).write_text(text)


def main(argv=None):
    options = arguments(argv)
    if options.command == "selftest":
        return selftest()
    if options.command == "band":
        write_band()
    elif options.command == "ci":
        ci(options.kind)
    elif options.command == "key":
        print(content_key(options.ref, options.kind))
    elif options.command == "measure":
        write(measure(ROOT, document_names(ROOT, options.documents), options.profile, options.jobs), options.out)
    elif options.command == "size":
        write(measure_size(ROOT, options.chips.split(",")), options.out)
    elif options.command == "affected":
        picked, unseen = affected(options.base, json.loads(Path(options.main).read_text()))
        for name, why in picked.items():
            print(f"# {name}: {why}", file=sys.stderr)
        if unseen:
            print(f"# touched functions no profiled document runs (inlined or new): {', '.join(unseen[:8])}", file=sys.stderr)
        print(",".join(picked))
    elif options.command == "compare":
        labels, body = event()
        problems, lines = compare(json.loads(Path(options.main).read_text()), json.loads(Path(options.head).read_text()), options.base, labels, body)
        text = "\n".join(lines) + "\n"
        print(text)
        for target in filter(None, (options.report, os.environ.get("GITHUB_STEP_SUMMARY"))):
            Path(target).parent.mkdir(parents=True, exist_ok=True)
            with open(target, "a") as handle:
                handle.write(text)
        if os.environ.get("GITHUB_OUTPUT"):   # the report job's input: the organisation's artifact storage can be full
            with open(os.environ["GITHUB_OUTPUT"], "a") as handle:
                handle.write(f"report<<{MARKER}\n{text}{MARKER}\n")
        return 1 if problems else 0
    elif options.command == "comment":
        print(f"enginegate: comment {post_comment(options.pr, chr(10).join(Path(path).read_text() for path in options.report if Path(path).is_file()))}")
    elif options.command == "freeze":
        freeze(json.loads(Path(options.main).read_text()), options.at, options.reason)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Refused as refusal:
        print(f"enginegate: {refusal}", file=sys.stderr)
        sys.exit(2)
