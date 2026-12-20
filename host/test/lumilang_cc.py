"""Compile-and-run for the engine's C tests, which differ only in their own translation unit and are otherwise one cc line.

Each source compiles to an object kept in a cache and reused while it, every header it read and its flags are
byte-identical, so the tests that share these sources compile lumilang.c once. An object only enters the cache through
a -Wall -Wextra -Werror compile that passed. A test's own -D and -I flags reach its source, lumilang.c and any source
whose files name one of its macros; the rest (theme faces, parser, rig) is one object for every test.

Every test links the records build over the host LVGL (lumilang_records_rig.h), with the engine's sources as
lumilang/engine/sources.cmake lists them, so a test sees the engine a board links.

    python3 host/test/lumilang_cc.py records    the records build every driver without a -D or -I flag of its own
                                                links, compiled into the cache; CI runs it once before the tests
"""
import argparse
import hashlib
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from functools import lru_cache
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "host"))

import harness  # noqa: E402

INCLUDES = [HERE, harness.HOST / "shim", harness.PANEL_MAIN, *harness.ENGINE_INCS]
WARN = ["-Wall", "-Wextra", "-Werror"]
EXTS = (".o", ".d", ".sum")


def records_sources():
    """What every driver links beside its own source and the host LVGL library."""
    return [HERE / "lumilang_records_rig.c", ROOT / "lumilang" / "render_harness" / "shim.c", *harness.engine_sources(),
            harness.lwjson_source(), harness.PORT_HOST_SRC, harness.PORT_HOST / "lumibundle_host.c",
            harness.PANEL_MAIN / "images" / "icons_compiled.c"]


@lru_cache(maxsize=None)
def _cc_id():
    return subprocess.run([harness.CC, "--version"], capture_output=True, text=True, check=True).stdout


def _cache():
    """$RUNNER_TEMP is per CI job, so a job starts cold; a lab keeps its cache in /tmp."""
    root = os.environ.get("LUMILANG_CC_CACHE") or os.environ.get("RUNNER_TEMP") or tempfile.gettempdir()
    path = Path(root) / f"lumilang-cc-{os.getuid()}"
    path.mkdir(parents=True, exist_ok=True)
    return path


def _read_files(dependency_file):
    """The files a compile read, from the .d file it wrote."""
    return dependency_file.read_text().replace("\\\n", " ").split(":", 1)[1].split()


def _digest(dependency_file):
    """One hash over the files a compile read."""
    digest = hashlib.sha256()
    for path in _read_files(dependency_file):
        digest.update(Path(path).read_bytes())
    return digest.hexdigest()


def _names_any(dependency_file, macros):
    """Whether a file the compile read names one of `macros`."""
    return any(macro.encode() in Path(path).read_bytes() for path in _read_files(dependency_file) for macro in macros)


def _shared_object(source, flags, private):
    """`source` built with `flags` less a test's `private` ones, one object for every test, unless a file it read names
    one of their macros; then with them all."""
    macros = [flag[2:].split("=", 1)[0] for flag in private if flag.startswith("-D")]
    shared = list(flags)
    for flag in private:   # one copy each: a test's -I may name a directory the base flags name too
        shared.remove(flag)
    made = _object(source, shared)
    return _object(source, flags) if _names_any(made.with_suffix(".d"), macros) else made


def _compile(source, flags, mine):
    """`source` compiled to `mine`.o and .d; a failure raises."""
    command = [*harness.LAUNCH, harness.CC, *flags, "-MMD", "-MF", f"{mine}.d", "-c", "-o", f"{mine}.o", str(source)]
    done = subprocess.run(command, capture_output=True, text=True, env=dict(os.environ, LC_ALL="C"))
    sys.stderr.write(done.stderr)
    if done.returncode:
        raise subprocess.CalledProcessError(done.returncode, command)


def _object(source, flags):
    """`source` as an object built with `flags`, from the cache while nothing it read has changed."""
    cache = _cache()
    tag = hashlib.sha256("\0".join([_cc_id(), str(source), *flags]).encode()).hexdigest()[:24]
    obj, dep, seal = (cache / f"{tag}{ext}" for ext in EXTS)
    try:
        if obj.exists() and seal.read_text() == _digest(dep):
            return obj
    except (OSError, IndexError):
        pass
    mine = cache / f"{tag}.{os.getpid()}"
    try:
        _compile(source, flags, mine)
        Path(f"{mine}.sum").write_text(_digest(Path(f"{mine}.d")))
        for ext in EXTS:  # the seal last: a reader that sees it sees both
            os.replace(f"{mine}{ext}", cache / f"{tag}{ext}")
    finally:
        for ext in EXTS:
            Path(f"{mine}{ext}").unlink(missing_ok=True)
    return obj


# The head of a node script that writes component documents out: `expand` is lumilangexpand.js's, `core` the types the schema names.
EXPAND_JS = """import fs from "node:fs";
import { expand } from "@lumilang/check/lumilangexpand";
import { lumilangSchema } from "@lumilang/check/data";
const core = new Set(lumilangSchema.$defs.node.properties.type.enum);
"""


def node(script, *args):
    """The ES module text `script` run by node from the repo root over `args`; what it printed."""
    return subprocess.run(["node", "--input-type=module", "-e", script, *map(str, args)], cwd=ROOT, check=True,
                          stdout=subprocess.PIPE, text=True).stdout


def tmpdir(prefix):
    """A fresh scratch directory for a test to write into."""
    return Path(tempfile.mkdtemp(prefix=prefix))


def example_docs():
    """Every lumilang/examples document that uses components or a library."""
    return sorted(path for path in (ROOT / "lumilang" / "examples").glob("*/*.lumi.json")
                  if '"components"' in path.read_text() or '"use"' in path.read_text())


def resolved_docs(docs, tmp):
    """`docs` with each `use` inlined, as the panel receives them (FMT-5), written under tmp/lib."""
    sys.path.insert(0, str(ROOT / "lumilang"))
    import libdoc
    (tmp / "lib").mkdir(exist_ok=True)
    return libdoc.resolved_paths(docs, tmp / "lib")


def object_flags(cflags):
    """The compile line's flags; an -O in `cflags` replaces -O1. A -Wl, flag is the link's alone and stays out of the
    object's key, so a driver linked with --wrap (test_lumilang_oom) reuses the lumilang.c the records step compiled,
    not one compile each. The test seams (LUMILANG_TEST_HOOKS) are on; the render harness leaves them out."""
    # -ffp-contract=off as the ESP-IDF port compiles lumilang.c: no fused multiply-add, one float answer everywhere (FMT-30)
    flags = [*WARN, "-O1", "-ffp-contract=off", *(flag for flag in cflags if not flag.startswith("-Wl,"))]
    return [*flags, "-DLUMILANG_TEST_HOOKS=1", *(f"-I{path}" for path in INCLUDES), f"-I{harness.lwjson_dir()}",
            f"-I{harness.mdi_dir()}", *harness.lv_flags()]


def _built(build, paths):
    """`build` of each source path, eight at a time; a failed compile raises CalledProcessError."""
    with ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
        return list(pool.map(build, paths))


def build_records():
    """records_sources() and the host LVGL built into the cache, as run() builds them for a driver whose own flags
    are link flags or none; the compile's exit code."""
    harness.build_lvgl(quiet=True)
    flags = object_flags(())
    try:
        _built(lambda source: _object(source, flags), records_sources())
    except subprocess.CalledProcessError as error:
        return error.returncode
    return 0


def run(name, doc, env=None, cflags=(), extra=(), source=None, arguments=()):
    """Build `name`.c with the engine and run it; `env` overlays the child's, `cflags` are added to the compile line
    (a -Wl, flag to the link alone), `extra` (source, its own flags) pairs are compiled and linked beside them,
    `source` is another path to build under that name and `arguments` what the program is run with.
    None: argv asked for help or `--where`, which it printed instead, so the caller has nothing to check."""
    args = sys.argv[1:]
    if "-h" in args or "--help" in args:
        print(doc)
        return None

    sources = [HERE / (source or f"{name}.c"), *records_sources()]
    if "--where" in args:
        print(f"cc     {harness.CC}")
        for path in sources:
            print(f"src    {path}")
        return None

    flags = object_flags(cflags)
    private = [flag for flag in cflags if flag.startswith(("-D", "-I"))]

    def build(path):
        own = path in (sources[0], harness.ENGINE / "lumilang.c") or not private
        return _object(path, flags) if own else _shared_object(path, flags, private)

    library = harness.build_lvgl(quiet=True)
    try:
        objects = _built(build, sources) + _built(lambda pair: _object(pair[0], [*flags, *pair[1]]), list(extra))
    except subprocess.CalledProcessError as error:
        return error.returncode
    out = Path(tempfile.mkdtemp(prefix=f"{name}-")) / name
    linked = subprocess.run([harness.CC, *cflags, "-o", str(out), *map(str, objects), str(library),
                             f"-Wl,-rpath,{library.parent}", "-lm"])
    if linked.returncode:
        return linked.returncode

    finished = subprocess.run([str(out), *arguments], env=dict(os.environ, **(env or {})))
    if "--keep" in args:
        print(f"binary kept at {out}")
    elif out.exists():
        out.unlink()
        os.rmdir(out.parent)
    return finished.returncode


def run_alone(name, variants):
    """`name`.c, a test of an engine maths header alone (no engine, no LVGL), built and run once per flag list in
    `variants`; the first failing exit code, else 0."""
    with tempfile.TemporaryDirectory(prefix=f"{name}-") as scratch:
        for flags in variants:
            program = Path(scratch) / name
            built = subprocess.run([harness.CC, *WARN, *flags, "-o", str(program), str(HERE / f"{name}.c"),
                                    *(f"-I{path}" for path in harness.ENGINE_INCS), "-lm"])
            code = built.returncode or subprocess.run([str(program)]).returncode
            if code:
                return code
    return 0


def case_file(tmp, lines):
    """The `cases` file test_lumilang_templates.c reads, a `template|written out|state0|state1` line per case; its path."""
    (tmp / "cases").write_text("\n".join(lines) + "\n")
    return str(tmp / "cases")


def run_then(name, doc, compare, env=None, cflags=()):
    """run() `name`.c, then `compare()` (the failures it found); the exit code, 0 only if both passed.
    Help and `--where` print and compare nothing."""
    code = run(name, doc, env, cflags)
    return 0 if code is None else code or int(bool(compare()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["records"], help="compile the records build the drivers share")
    parser.parse_args()
    sys.exit(build_records())
