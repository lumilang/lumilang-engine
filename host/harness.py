#!/usr/bin/env python3
"""harness - the host build of LumiLang's renderer: LVGL 9.6.1 for this machine, configured and patched as the panel
firmware builds it, and the small make that compiles the engine against it.

A trimmed copy of display-fleet's plugin/host/harness.py (the render tier only), so the engine's tests run from this
repository alone. lumilang/render_harness/build.py and lumilang/fuzz/fuzz_lumilang.py import it by path.
LVGL comes from $LVGL_DIR when set, else host/deps/lvgl.json's pin through tools/fetchdep.py.
"""

import concurrent.futures
import functools
import hashlib
import os
import re
import subprocess
import sys
import tempfile
import textwrap
import threading
import time
from pathlib import Path

HOST = Path(__file__).resolve().parent
ROOT = HOST.parent
CHECKOUT = f"{ROOT}{os.sep}"   # a file under it is judged by its bytes (_fingerprints)
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(HOST / "patches"))
import fetchdep                                             # noqa: E402
import lvglpatch                                             # noqa: E402
from labcpu import cpu_quota                                 # noqa: E402

PANEL_MAIN = HOST   # the include root of images/icons_compiled.h, as the firmware's main/ is
ENGINE = ROOT / "lumilang" / "engine"     # the LumiLang engine's sources (sources.cmake lists them)
LUMILANG_INCLUDE = ROOT / "lumilang" / "include"
PORT_HOST = ROOT / "lumilang" / "ports" / "host"   # the engine's host port (FMT-12): every host build links it
PORT_HOST_SRC = PORT_HOST / "lumilang_port_host.c"
ENGINE_INCS = [LUMILANG_INCLUDE, ENGINE / "generated", ENGINE, PORT_HOST]   # what a build that compiles or includes the engine adds
BUILD = HOST / "build"
LVGL_PIN = HOST / "deps" / "lvgl.json"

# --------------------------------------------------------------------------
# host dependencies that sit in more than one place
# --------------------------------------------------------------------------
#
# A Dep keeps its whole candidate list rather than collapsing to the winner,
# because a refusal and `doctor` both have to name every place looked in.
# Collapsed, they name only the last candidate tried, and a missing
# dependency reads as an absent one rather than an unfetched one (#709).

def env_dir(var):
    """A directory named by an environment variable, or None when unset."""
    v = os.environ.get(var)
    return Path(v) if v else None


class Dep:
    """A host dependency, every place it may sit, and what to do when it is in
    none of them. A candidate is (short name, why this place, Path or None)."""

    def __init__(self, name, candidates, fixes):
        self.name = name
        self.candidates = candidates
        self.fixes = fixes
        # Resolved once: re-resolving per call would let one run compile a
        # dependency's source from one candidate while its headers come from
        # another, the moment a build step fills a directory mid-process.
        self.found = next((p for _, _, p in candidates if p and p.exists()),
                          None)

    @property
    def path(self):
        """Where this is, or the candidate to aim at when it is nowhere - never
        the last fallback that happened to be tried."""
        return self.found or self.candidates[0][2]

    def where(self):
        """The short name of the candidate that answered, if one did."""
        return next((s for s, _, p in self.candidates
                     if self.found and p == self.found), "")

    def report(self, width=72):
        """Where this looked, in order, and what to do. One text, used by both
        the refusal and `doctor`, so the two cannot drift. `doctor` indents
        it, so it passes the width that leaves."""
        out = [f"{self.name} is not on this machine. Looked in, in order:"]
        for i, (short, why, p) in enumerate(self.candidates, 1):
            out.append(f"  {i}. {short}")
            out.append(f"     {p if p else '(unset)'}")
            out += textwrap.wrap(why, width, initial_indent="     ",
                                 subsequent_indent="     ")
        out.append("Any one of these fixes it:")
        for f in self.fixes:
            prose, cmd = f if isinstance(f, tuple) else (f, None)
            out += textwrap.wrap(prose, width, initial_indent="  - ",
                                 subsequent_indent="    ")
            if cmd:
                # Verbatim and unwrapped: a command broken over two lines by
                # the wrapper is one that cannot be pasted, which is most of
                # what this report is for.
                out.append(f"      {cmd}")
        return "\n".join(out)

    def require(self):
        """The directory, or a refusal that says where this looked."""
        if not self.found:
            raise Refused(self.report())
        return self.found



def _fetched_lvgl():
    """LVGL at host/deps/lvgl.json's pin, fetched once into tools/fetchdep.py's cache; None when it cannot be."""
    try:
        return fetchdep.source_dir(LVGL_PIN)
    except fetchdep.FetchError as error:
        print(f"LVGL: {error}", file=sys.stderr)
        return None


LVGL_DEP = Dep(
    "LVGL",
    (("$LVGL_DIR", "a checkout of LVGL at the version host/deps/lvgl.json pins, for example a lab's read-only mount",
      env_dir("LVGL_DIR")),
     ("host/deps/lvgl.json", "the pinned release, fetched by tools/fetchdep.py into its cache",
      None if os.environ.get("LVGL_DIR") else _fetched_lvgl())),
    (("fetch the pin by hand", "python3 tools/fetchdep.py host/deps/lvgl.json"),
     "point $LVGL_DIR at a checkout of lvgl at the version host/deps/lvgl.json pins"))
LVGL = LVGL_DEP.path


@functools.cache
def lwjson_dir():
    """luminode.c's LwJSON include directory, at lumilang/engine/deps/lwjson.json's pin (REG-7)."""
    pin = ENGINE / "deps" / "lwjson.json"
    try:
        return fetchdep.source_dir(pin) / "lwjson" / "src" / "include"
    except fetchdep.FetchError as e:
        raise Refused(f"LwJSON, for lumilang/engine/luminode.c, pinned by {rel(pin)}: "
                      f"{e}\n  fetch it once with: "
                      f"python3 tools/fetchdep.py {rel(pin)}") from None


def lwjson_source():
    """LwJSON's stream parser at the pin, the one copy a build links beside luminode.c (and json_stream.c)."""
    return lwjson_dir().parent / "lwjson" / "lwjson_stream.c"


@functools.cache
def mdi_dir():
    """images/icons_compiled.c's lumilang_mdi.h, the MDI subset at host/deps/mdi.json's pin (UI-63)."""
    sys.path.insert(0, str(PANEL_MAIN / "images"))
    import mdigen
    try:
        return mdigen.cached(LVGL_DEP.require() / "src" / "libs" / "tiny_ttf")
    except (fetchdep.FetchError, OSError) as e:
        raise Refused(f"the MDI subset for host/images/icons_compiled.c: {e}") from None


CC = os.environ.get("HOSTCC", "cc")


def libc_has_strlcpy():
    """@req CI-68 Whether this host's libc declares and links strlcpy and strlcat (glibc since 2.38, musl, the BSDs; not Debian 12's
    2.36), found by compiling and linking a program that calls them, never by the distribution's name."""
    probe = ('#include <string.h>\nint main(void) { char b[4] = ""; return (int) (strlcpy(b, "ab", sizeof b)'
             ' + strlcat(b, "c", sizeof b)); }\n')
    try:
        with tempfile.TemporaryDirectory() as scratch:
            r = subprocess.run([CC, "-std=gnu17", "-Werror=implicit-function-declaration", "-x", "c", "-", "-o", str(Path(scratch) / "probe")],
                               input=probe, capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.TimeoutExpired):   # no compiler or no scratch space: every build says so itself
        return True
    return r.returncode == 0


if not libc_has_strlcpy():   # the engine's parts call them, as the chips' newlib provides them: host/compat/string.h defines them for this build only
    ENGINE_INCS.append(HOST / "compat")
# e.g. `ccache`: the android job sets it, since its widget renders rebuild three variants from a wiped build tree each run (CI-12)
LAUNCH = os.environ.get("CC_LAUNCHER", "").split()
JOBS = int(os.environ.get("HOST_JOBS", cpu_quota()))   # the container's CPUs: os.cpu_count() names the node's
OPT = os.environ.get("HOST_OPT", "-O1")

# designated-init: lumiv_t's field order differs by target, so a positional initialiser fails here too.
WARN = ["-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror=designated-init"]

class Refused(Exception):
    pass


def rel(p: Path):
    """A path to print. Relative to the checkout when it is inside it.

    LVGL is not, in a tinylab: one read-only copy is mounted for every lab on
    the node and $LVGL_DIR points at it, which is the whole reason tier 2 runs
    in the cheapest lab there is. `doctor` assumed otherwise and raised
    ValueError before it printed a single check - so the one command whose job
    is to say whether this machine can run the harness could not run in the
    lab the harness is meant to run in. (PLG-30)
    """
    try:
        return p.relative_to(ROOT)
    except ValueError:
        return p


# --------------------------------------------------------------------------
# a very small make
# --------------------------------------------------------------------------

def _fingerprints():
    """A memoised fingerprint per file, empty when missing: one build looks at each header once, however it is spelt."""
    seen = {}

    def fingerprint(path):
        if path not in seen:
            real = os.path.abspath(path)
            if real not in seen:
                try:
                    # Bytes inside the checkout, whose mtimes CI's panel job back-dates (#3135); mtime outside, where LVGL's 20 MB is.
                    seen[real] = (hashlib.blake2b(Path(real).read_bytes(), digest_size=16).hexdigest()
                                  if real.startswith(CHECKOUT) else str(os.stat(real).st_mtime_ns))
                except OSError:
                    seen[real] = ""
            seen[path] = seen[real]
        return seen[path]
    return fingerprint


def _sources_digest(source: Path, dependencies: Path, fingerprint, flags=()):
    """What an object was compiled from: its source, every header gcc's -MMD list names, and `flags`."""
    words = dependencies.read_text().replace("\\\n", " ").split(":", 1)[-1].split()
    lines = [f"{path} {fingerprint(path)}" for path in [str(source), *words]] + [str(flag) for flag in flags]
    return hashlib.blake2b("\n".join(lines).encode(), digest_size=16).hexdigest()


def _stale(object_file: Path, source: Path, dependencies: Path, fingerprint, flags=()):
    if not object_file.exists():
        return True
    try:
        return object_file.with_suffix(".sum").read_text() != _sources_digest(source, dependencies, fingerprint, flags)
    except OSError:
        return True


def _record(object_file: Path, source: Path, dependencies: Path, fingerprint, flags=()):
    """After `object_file` is in place: a .sum written first would vouch for the object it replaces."""
    object_file.with_suffix(".sum").write_text(_sources_digest(source, dependencies, fingerprint, flags))


def compile_all(units, flags, outdir: Path, label):
    """units: (src, tag) or (src, tag, extra_flags). Returns the object paths.

    The third element exists for the one thing that is per-source rather than
    per-set: a component's own -D. cap_keep gives a plugin a namespace out of
    its id, and the id arrives as CAP_KEEP_ID from the plugin's CMakeLists, so
    two plugins in one set compile with two different values of it and a
    single flags list cannot say that.
    """
    outdir.mkdir(parents=True, exist_ok=True)
    todo, objects, fingerprint = [], [], _fingerprints()
    for unit in units:
        src, tag = unit[0], unit[1]
        extra = list(unit[2]) if len(unit) > 2 else []
        obj = outdir / (tag + ".o")
        dep = outdir / (tag + ".d")
        objects.append(obj)
        if _stale(obj, src, dep, fingerprint, flags + extra):
            obj.with_suffix(".sum").unlink(missing_ok=True)
            todo.append((src, obj, dep, extra))
    if not todo:
        return objects, 0

    errors = []

    def one(job):
        src, obj, dep, extra = job
        # Compile to a private name and rename into place. Several processes
        # may build this same shared outdir at once - `wasmsim check` runs 35
        # `harness.py render` calls for one plugin id, which is one set of
        # object paths - and a half-written .o or .d that another process
        # reads is a wrong answer, not a failed one. os.replace is atomic on
        # POSIX, so a reader sees either the old file or the new one.
        stem = f".{os.getpid()}.{threading.get_ident():x}.tmp"
        otmp, dtmp = Path(str(obj) + stem), Path(str(dep) + stem)
        command = ([*LAUNCH, CC, "-c", str(src), "-o", str(otmp), "-MMD", "-MF", str(dtmp)]
               + flags + extra)
        r = subprocess.run(command, capture_output=True, text=True)   # namecheck: ok the name of the unchanged lines below, as in its wasmsim twin
        if r.returncode != 0:
            otmp.unlink(missing_ok=True)
            dtmp.unlink(missing_ok=True)
            errors.append((src, r.stderr.strip()))
            return
        # The .d first: _stale() treats a missing .d as stale, so publishing
        # the .o first would leave a window where the object looks current
        # and its dependency list is not there yet.
        if dtmp.exists():
            os.replace(dtmp, dep)
        os.replace(otmp, obj)
        _record(obj, src, dep, fingerprint, flags + extra)
        if r.stderr.strip():
            print(r.stderr.strip(), file=sys.stderr)

    with concurrent.futures.ThreadPoolExecutor(max_workers=JOBS) as pool:
        list(pool.map(one, todo))

    if errors:
        src, msg = errors[0]
        raise Refused(f"{label}: {src} did not compile\n{msg}"
                      + (f"\n  ({len(errors) - 1} more failed)" if len(errors) > 1 else ""))
    return objects, len(todo)


def link(objs, out: Path, extra=()):
    """Link, unless `out` was linked from these inputs and is newer than each.

    Two reasons, one of which is correctness. The relink used to be
    unconditional, so a tier-2 render paid it on every call even when nothing
    had changed; and because `wasmsim check` runs many `harness.py render`
    calls against the one path this writes, an unconditional in-place relink
    let one process rewrite the executable another was about to exec. The
    skip removes most of that window and the rename closes the rest: a
    process that already opened the old inode keeps running it, and one that
    opens the path afterwards gets a complete file either way.
    """
    ins = [Path(o) for o in objs] + [Path(e) for e in extra
                                     if not str(e).startswith("-")]
    # A dropped object makes no input newer: without the list, another branch's executable survives.
    record, inputs = Path(f"{out}.inputs"), "\n".join(map(str, [*objs, *extra]))
    if out.exists() and record.exists() and record.read_text() == inputs:
        stamp = out.stat().st_mtime
        if all(p.exists() and p.stat().st_mtime <= stamp for p in ins):
            return
    tmp = Path(str(out) + f".{os.getpid()}.{threading.get_ident():x}.tmp")
    cmd = [CC] + [str(o) for o in objs] + list(extra) + ["-o", str(tmp), "-lm"]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        tmp.unlink(missing_ok=True)
        raise Refused(f"link failed for {out.name}\n{r.stderr.strip()}")
    os.replace(tmp, out)
    record.write_text(inputs)


# --------------------------------------------------------------------------
# LVGL, once
# --------------------------------------------------------------------------

def depth_suffix(depth):
    """The path fragment a reference build's own artefacts carry - `_32`,
    or nothing for the real depth-16 build. One spelling for build.py,
    wasmsim.py and this file's own build_lvgl(), so `_32` vs `-32` is never
    a question two of the three answer differently."""
    return f"_{depth}" if depth else ""


def _write_config(out, text):
    """Only when it changed, so make-style rebuilds see an untouched header untouched."""
    if not out.exists() or out.read_text() != text:
        BUILD.mkdir(parents=True, exist_ok=True)
        out.write_text(text)
    return out


# @req APP-28 The Android libraries' LVGL: 32 bits, with a pool that holds what the board's 96 KB holds at 16 bits (twice the bytes a pixel;
# the 2x one four times the pixels on top). The key is the `depth` build_lvgl() and lv_flags() take; the phone has the memory.
ANDROID_COLOUR = {"android": 2, "android-2x": 8}

# What a 24-bit and a 32-bit image's Kconfig turns on over the 16-bit config, as the firmware's Kconfig does.
FULL_COLOUR_SUPPORT = {24: ("CONFIG_LV_DRAW_SW_SUPPORT_RGB888",), 32: ("CONFIG_LV_DRAW_SW_SUPPORT_RGB888", "CONFIG_LV_DRAW_SW_SUPPORT_XRGB8888")}


@functools.lru_cache(maxsize=None)
def ref_lv_config(depth):
    """The real lv_target_config.h with only its colour-depth options
    changed, for a full-depth *reference* build (lumilang/render_harness,
    tools/wasmsim's docs module) - never a real target, which is
    LV_COLOR_DEPTH=16 always. Cached per depth: build_lvgl() and lv_flags() each ask for this within the same
    build, and it is pure I/O plus a dict patch, not a compile.
    """
    pairs = committed_pairs()
    if depth == "2x":
        return _pooled_config(pairs, "2x", 4)
    if depth in ANDROID_COLOUR:
        return _pooled_config(_full_colour_pairs(pairs, 32), depth, ANDROID_COLOUR[depth])
    if depth == WITH_OBJECTS:
        return HOST / "lv_target_config.h"
    patched = _full_colour_pairs(pairs, depth)
    lines = [f"/* A synthetic LV_COLOR_DEPTH={depth} comparison config, derived",
            f" * from {HOST / 'lv_target_config.h'}. No real target",
            " * this project ships is ever anything but 16; see harness.py's",
            " * ref_lv_config(). */", "#pragma once", ""]
    lines += [f"#define {k} {v}" for k, v in patched]
    text = "\n".join(lines) + "\n"
    return _write_config(BUILD / f"lv_target_config_{depth}.h", text)


def _full_colour_pairs(pairs, depth):
    """`pairs` with LVGL's colour depth and draw format at `depth` (24 or 32), and the draw support that depth adds."""
    found_flag, found_depth, found_format = False, False, False
    patched = []
    for k, v in pairs:
        if k == "CONFIG_LV_COLOR_DEPTH_16":
            k, v, found_flag = f"CONFIG_LV_COLOR_DEPTH_{depth}", "1", True
        elif k == "CONFIG_LV_COLOR_DEPTH":
            v, found_depth = str(depth), True
        elif k == "CONFIG_LV_COLOR_FORMAT_RGB565":   # LVGL 9.6 draws in this, not LV_COLOR_DEPTH
            k, v, found_format = "CONFIG_LV_COLOR_FORMAT_" + {24: "RGB888", 32: "XRGB8888"}[depth], "1", True
        patched.append((k, v))
    if not (found_flag and found_depth and found_format):
        raise Refused("lv_target_config.h no longer has the 16-bit depth "
                      f"option(s) this needed to patch for depth={depth} - "
                      "it changed shape upstream; update ref_lv_config()")
    return list({**dict(patched), **dict.fromkeys(FULL_COLOUR_SUPPORT[depth], "1")}.items())   # an option the real config leaves out is added



HOST_POOL = HOST / "lv_host_pool.h"   # the pool a 64-bit host needs to admit what a board admits
# LVGL's failed asserts abort rather than spin forever, as the firmware's build makes them restart the panel.
LV_ASSERT_HOOK = HOST / "lvhook"
LV_ASSERT_FLAGS = [f"-I{LV_ASSERT_HOOK}", "-DLV_ASSERT_USE_CUSTOM_INCLUDE=1",
                   '-DLV_ASSERT_CUSTOM_INCLUDE="lv_assert_hook.h"']


def _pooled_config(pairs, name, pool_factor):
    """`pairs` with a pool `pool_factor` times the board's: --density 2's LVGL (a `depth` of "2x", 4x the pixels - a d=2 draw
    of a 1x-sized gradient bar outgrew the panel's 96 KB and LVGL skipped the fill, test_parity.py) and the Android libraries'.
    Its figures are never printed (host_render.c's MEASURED()), so the size claims nothing."""
    patched = [(key, str(int(value) * pool_factor) if key == "CONFIG_LV_MEM_SIZE" else value) for key, value in pairs]
    if dict(pairs).get("CONFIG_LV_MEM_SIZE") in (None, "0"):
        raise Refused("lv_target_config.h has no CONFIG_LV_MEM_SIZE to scale for a larger pool")
    text = "\n".join([f"/* lv_target_config.h with a {pool_factor}x LV_MEM pool, for the {name} build only;",
                      " * see harness.py's _pooled_config(). */", "#pragma once", ""]
                     + [f"#define {key} {value}" for key, value in patched]) + "\n"
    return _write_config(BUILD / f"lv_target_config_{name.replace('-', '_')}.h", text)


# lvglcmp's reference LVGL (UI-124, CAP-3): the real config with lv_scale, lv_line, lv_flex and the widget classes a hand-written
# screen uses (arc, bar, slider, button, label) on, and LVGL patch 0015 over it, so the stock arm can draw what the firmware drew
# until the repeat-built scale replaced it and what LumiLang's widgets are compared with. Not a target's config.

# @req MEA-8. The pixel meter (lumilang_debug.h) in LVGL's blend (patches/lvgl/0020) and the engine: every host build counts,
# no board image does. LUMILANG_PIXEL_METER=0 in the environment builds the host without it, as a board's image is.
PIXEL_METER_FLAGS = [] if os.environ.get("LUMILANG_PIXEL_METER") == "0" else ["-DLUMILANG_PIXEL_METER=1"]
# The LVGL guards the firmware's build sets (LUMILANG_LV_GUARDS there), here too, with the trap that fails a run reaching one.
LV_GUARDS = ["SHADOW", "BLUR", "TRIANGLE", "TILED_IMAGE", "FS", "CACHE_STORE", "LINE", "OBJECTS", "GRADIENT", "ARC", "UNREAD"]
# @req UI-180. The capability flags (PANEL_LVGL_<FLAG>, the firmware's FLAG:GUARD pairs) a build turns off: PANEL_LVGL_<FLAG>=0
# turns one off; the default keeps the code, as every shipped image does.
LV_CAPABILITIES = {"BLEND_MODES": "BLEND_MODES", "PREMULTIPLIED": "PREMUL_DEST", "A8_TARGET": "A8_DEST", "RECOLOUR": "RECOLOR",
                   "IMAGE_CACHE": "IMAGE_CACHE", "SWAP_RGB565": "SWAP_RGB565", "PICTURES": "PICTURES"}   # the panel firmware's PANEL_LVGL_CAPABILITIES


def lv_flags_off(environment):
    """The capability flags the environment turns off, by name."""
    return sorted(flag for flag in LV_CAPABILITIES if environment.get(f"PANEL_LVGL_{flag}") == "0")


LV_FLAGS_OFF = lv_flags_off(os.environ)
LV_GUARDS += ["STATIC_GLYPHS", "KERN_PAIRS", "ANIM_VSYNC"]   # patch 0040: paths no face or caller reaches, in every image
LV_GUARDS += [LV_CAPABILITIES[flag] for flag in LV_FLAGS_OFF]
# HW-193: SWAP_RGB565's cut is LVGL's own switch (Kconfig.projbuild sets it on a board), not a patch guard.
LV_SWAP_OFF = ["-DLV_DRAW_SW_SUPPORT_RGB565_SWAPPED=0"] if "SWAP_RGB565" in LV_FLAGS_OFF else []
# @req CAP-8. LVGL's object system, not compiled with the OBJECTS guard (the firmware's pattern): a call into it fails the link.
LV_OBJECT_SOURCES = re.compile(r"/src/(core/lv_(obj|group)[a-z_]*|misc/lv_style[a-z_]*)[.]c$|/src/(indev|layouts|themes|widgets)/")   # the firmware's LV_OBJECT_SOURCES
# The real config with LVGL's objects compiled, for the tests that drive LVGL itself through them.
WITH_OBJECTS = "objects"
LV_GUARD_FLAGS = [] if os.environ.get("LUMILANG_LV_GUARDS") == "0" else [f"-DLUMILANG_LV_NO_{guard}=1" for guard in LV_GUARDS] + ["-DLUMILANG_LV_GUARD_TRAP=1"]
# LVGL's side of the meter: a patch over the firmware's, applied only with the flag, so a board's LVGL files and their paths are untouched.
PIXEL_METER_PATCHES = (HOST / "patches" / "host" / "0020-pixel-meter.patch",) if PIXEL_METER_FLAGS else ()


def _kept_by(depth):
    """The guards a build of LVGL leaves off: its objects, arcs and the arms LumiLang never asks for, for the tests that drive LVGL itself."""
    kept = {"-DLUMILANG_LV_NO_OBJECTS=1", "-DLUMILANG_LV_NO_ARC=1", "-DLUMILANG_LV_NO_UNREAD=1"} if depth == WITH_OBJECTS else set()
    if depth in ANDROID_COLOUR:
        kept.add("-DLUMILANG_LV_NO_GRADIENT=1")   # @req APP-28 the phone draws a ramp with LVGL's gradient in 8 bits (lumilang_paint.inc)
    return kept


def lv_flags(depth=None):
    conf = HOST / "lv_target_config.h" if not depth else ref_lv_config(depth)
    return [f"-I{LVGL}", f"-I{LVGL / 'src'}", f"-I{LVGL.parent}",
            f"-include{conf}", f"-include{HOST_POOL}", *LV_ASSERT_FLAGS, *PIXEL_METER_FLAGS,
            *(guard for guard in LV_GUARD_FLAGS if guard not in _kept_by(depth)),
            "-DCONFIG_LV_DRAW_SW_SUPPORT_I1=1", *LV_SWAP_OFF,   # the host's --color i1 preview; no target draws I1
            *(["-DLUMILANG_FULL_COLOUR=1", "-DLUMILANG_EXACT_MOTION=1"] if depth in ANDROID_COLOUR else [])]


def _lvgl_is_current(library, root):
    """True when `library`'s mtime already covers every LVGL source under `root`, a
    checkout no job back-dates - see build_lvgl() for why this one pass beats
    stat-ing all 459 dependency files. The tracked config and hook are judged
    by their bytes, in lvgl_relink()'s record."""
    if not library.exists():
        return False
    stamp = library.stat().st_mtime
    newest = 0.0
    for f in root.rglob("*.[ch]"):
        m = f.stat().st_mtime
        if m > newest:
            newest = m
            if newest > stamp:
                return False
    return newest <= stamp


def lvgl_units(root, depth=None):
    """lvglpatch.units() and the assert report LV_ASSERT_HANDLER calls, a patch that no longer applies refused."""
    also = PIXEL_METER_PATCHES
    try:
        units = lvglpatch.units(root, also) + [(LV_ASSERT_HOOK / "lv_assert_hook.c", "panel_assert_hook", [])]
    except lvglpatch.PatchError as e:
        raise Refused(f"{e}\n  host/patches/lvgl/ is written against the "
                      "LVGL host/deps/lvgl.json pins") from None
    objects = "-DLUMILANG_LV_NO_OBJECTS=1" not in lv_flags(depth)
    return [unit for unit in units if objects or not LV_OBJECT_SOURCES.search(str(unit[0]))]


def lvgl_relink(library, units, built=0, inputs=(), flags=()):
    """Whether `library` needs linking: objects `built`, or last linked from other
    sources than `units`' - a patch added, dropped or edited changes those
    paths, not any object's mtime - or from other bytes of `inputs`.
    record_lvgl_link() after linking."""
    record, text = _lvgl_link_record(library, units, inputs, flags)
    return built or not library.exists() or not record.exists() or record.read_text() != text


def record_lvgl_link(library, units, inputs=(), flags=()):
    record, text = _lvgl_link_record(library, units, inputs, flags)
    record.write_text(text)


def _lvgl_link_record(library, units, inputs, flags=()):
    fingerprint = _fingerprints()
    return Path(f"{library}.srcs"), "\n".join([str(unit[0]) for unit in units] + [f"{path} {fingerprint(path)}" for path in inputs]
                                               + [str(flag) for flag in flags])


def build_lvgl(quiet=False, depth=None):
    """Compile LVGL for this machine into one archive.

    Every .c under src/, which is what the ESP-IDF component does
    (env_support/cmake/esp.cmake globs exactly this), with
    host/patches/lvgl/ applied as the board build applies it. Files
    belonging to features the configuration turns off compile to nothing, so
    the set of sources is not a place the host and the target can differ.

    `depth`, when given, builds the full-colour-depth reference library
    instead (see ref_lv_config()) into its own archive and object
    directory - never the same path as the real depth-16 build, so a stale
    object never gets served across the two.
    """
    if not (HOST / "lv_target_config.h").exists():
        raise Refused("host/lv_target_config.h is missing: copy it from the panel firmware's plugin/host/")
    root = LVGL_DEP.require()
    srcs = sorted(root.glob("src/**/*.c"))
    if not srcs:
        # Not LVGL_DEP.report(): that text opens "LVGL is not on this
        # machine", and something plainly is. A directory that resolved and
        # holds no sources is its own fault to describe.
        raise Refused(f"{root} is there but holds no src/**/*.c, so it is not "
                      f"an LVGL checkout. Point $LVGL_DIR at one, or unset it to fetch host/deps/lvgl.json's pin.")

    # The fast path, and it is most of what this function does.
    #
    # Checking 459 objects properly means reading 459 dependency files and
    # stat-ing every header in each - about forty thousand stats to conclude
    # that a library which has not changed since the first run has not
    # changed. Measured: 1.9 s of the 2.3 s a render took, against 0.08 s to
    # link and 8 ms to draw. So: one pass over LVGL's own sources and headers,
    # and if none is newer than the library, there is nothing to check. A
    # tinylab mounts LVGL read-only, where that is not merely a shortcut but
    # the truth.
    suffix = depth_suffix(depth) + "".join(f"_off-{flag.lower()}" for flag in LV_FLAGS_OFF)   # a cut build never reuses the default's objects
    lib = BUILD / f"liblvgl_host{suffix}.so"
    # The derived header for a depth build, not the real one: its bytes carry
    # ref_lv_config()'s own patching, which the real file's do not.
    conf = HOST / "lv_target_config.h" if not depth else ref_lv_config(depth)
    units = lvgl_units(root, depth)
    inputs = [conf, HOST_POOL, LV_ASSERT_HOOK / "lv_assert_hook.c", *sorted(LV_ASSERT_HOOK.glob("*.h"))]   # LVGL includes lvhook headers (color_fill_rgb565.h)
    # -fPIC because the result is a shared object. That is not a packaging
    # preference: linking an executable against 459 members of a static
    # archive was 1.8 s of the 2.3 s a render took, every time, for a library
    # that had not changed since the first run. Against one .so the linker has
    # one file to look at and the cost is gone.
    flags = [OPT, "-std=gnu17", "-w", "-fPIC"] + lv_flags(depth)
    if not lvgl_relink(lib, units, inputs=inputs, flags=flags) and _lvgl_is_current(lib, root):
        if not quiet:
            print(f"lvgl: {rel(lib)} is current")
        return lib
    t0 = time.time()
    objs, built = compile_all(units, flags, BUILD / f"lvgl{suffix}", "lvgl")
    if lvgl_relink(lib, units, built, inputs, flags):
        # Same rename-into-place as link(): every tier-2 executable carries an
        # -rpath to this .so, so a concurrent render is liable to be loading it
        # at the moment another process would otherwise truncate it.
        tmp = Path(str(lib) + f".{os.getpid()}.{threading.get_ident():x}.tmp")
        r = subprocess.run([CC, "-shared", "-o", str(tmp)]
                           + [str(o) for o in objs] + ["-lm"],
                           capture_output=True, text=True)
        if r.returncode != 0:
            tmp.unlink(missing_ok=True)
            raise Refused("could not link host LVGL:\n" + r.stderr.strip())
        os.replace(tmp, lib)
        record_lvgl_link(lib, units, inputs, flags)
    if not quiet:
        print(f"lvgl: {len(objs)} objects, {built} compiled, "
              f"{time.time() - t0:.1f}s -> {rel(lib)}")
    return lib


# --------------------------------------------------------------------------
# composing a set for the host
# --------------------------------------------------------------------------

SRCS_RE = re.compile(r"SRCS\s+((?:\"[^\"]+\"\s*)+)")

def committed_pairs():
    """(name, value) of every CONFIG_LV_ option host/lv_target_config.h defines."""
    return re.findall(r"^#define (CONFIG_LV_[A-Za-z0-9_]+) (.*)$", (HOST / "lv_target_config.h").read_text(), re.M)


ENGINE_SET_RE = re.compile(r'set\(LUMILANG_ENGINE_SRCS\s+((?:\s*"[^"]+")+)\s*\)')


def engine_sources():
    """The LumiLang engine's sources, from lumilang/engine/sources.cmake (the list the panel's build appends)."""
    listing = ENGINE / "sources.cmake"
    m = ENGINE_SET_RE.search(listing.read_text())
    if not m:
        raise Refused(f"{rel(listing)} no longer sets LUMILANG_ENGINE_SRCS the way the host tiers read it.")
    paths = [ENGINE / n for n in re.findall(r'"([^"]+)"', m.group(1))]
    missing = [rel(p) for p in paths if not p.exists()]
    if missing:
        raise Refused(f"{rel(listing)} names {missing}, which do not exist.")
    return paths


def theme_sources():
    """The compiled theme and icons a render links, as the firmware links them (icons_compiled.c includes the images). @req UI-11"""
    return [p for p in engine_sources() if p.parent.name == "theme"] + [HOST / "images" / "icons_compiled.c"]


def records_parts(name):
    """(set name, flags) of the records-only engine when LUMILANG_RECORDS=1 (UI-157); its own name keeps its objects apart."""
    if os.environ.get("LUMILANG_RECORDS") != "1":
        return name, []
    return name + "-records", ["-DLUMILANG_RECORDS=1", "-DLV_USE_CHART=0"]   # as a records image builds LVGL (the lumilang component)
