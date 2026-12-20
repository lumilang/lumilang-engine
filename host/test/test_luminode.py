#!/usr/bin/env python3
"""Build and run test_luminode.c: luminode parses what cJSON parses.

    python3 host/test/test_luminode.py                 build and run
    python3 host/test/test_luminode.py --help          this text
    python3 host/test/test_luminode.py --where         the cc, the cJSON, the corpus
    python3 host/test/test_luminode.py --keep          keep the binary, and say where
    python3 host/test/test_luminode.py --no-gencheck   skip the staleness check on
                                                     lumilang/engine/generated/ (it
                                                     needs gperf installed)

`lumilang/engine/luminode.c` turns LwJSON's stream events into a flat array of typed
nodes, with every key and every closed-vocabulary value already an
integer, using the tables `tools/lumilanggen.py` generates from
`lumilang-tools/packages/lumilangcheck/lumilang.schema.json`. This test says it holds the same document cJSON
does, that it refuses what RFC 8259 and SEC-7 refuse (its own cases and
nst/JSONTestSuite, at host/deps/jsontestsuite.json's pin), that hostile
shapes parse inside a CPU-time budget, and nothing about what it costs - a cost claim gets measured once, with
the suite, when there is one to make.

The oracle is cJSON (host/deps/cjson.json's pin) on this tree's own documents, so the suite grows when the
tree does; it is the only engine test that links cJSON.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "host"))
sys.path.insert(0, str(ROOT / "tools"))

import fetchdep  # noqa: E402
import harness  # noqa: E402

LUMINODE_SOURCES = [   # the parser, LwJSON and the tables
    harness.ENGINE / "luminode.c",
    harness.lwjson_source(),
    harness.ENGINE / "luminode_merge.c",
    harness.ENGINE / "generated" / "lumilang_words.c",
    harness.ENGINE / "generated" / "lumilang_value.c",
    harness.PORT_HOST_SRC,   # its memory: the shim's heap a test sizes
]
SOURCES = [HERE / "test_luminode.c", *LUMINODE_SOURCES]

INCLUDES = [*harness.ENGINE_INCS, harness.HOST / "shim"]   # the shim's esp_heap_caps.h: a heap a test sizes, PSRAM too

# Every root is passed to the binary, which sweeps each one and one level below it - enough for `lumilang/fixtures/`
# and `lumilang/examples/<name>/`, and not so much that it wanders into a build tree.
CORPUS = [ROOT / "lumilang"]

WARN = ["-Wall", "-Wextra", "-Werror"]
# LeakSanitizer at exit, and a counting allocator in between: a refused
# document must hand back every byte it took (CAP-6).
# AddressSanitizer and UBSan over the parser: no out-of-bounds access or use after free. @req DEV-23
SANITIZE = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
# LeakSanitizer and the counting allocator: every parse hands back what it took. @req DEV-22
WRAP = ["-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free"]


def cjson():
    """cJSON at host/deps/cjson.json's pin; the test cannot be built without it."""
    try:
        return fetchdep.source_dir(harness.HOST / "deps" / "cjson.json")
    except fetchdep.FetchError as error:
        sys.exit(f"cJSON, the oracle this test compares luminode with: {error}")


def generated_is_current(purpose="testing"):
    """A stale table is a silent wrong answer, not a build error: the parser
    would resolve a key the schema has since renamed. So the test refuses to
    run against generated output the schema has moved past."""
    checked = subprocess.run([sys.executable, str(ROOT / "tools" / "lumilanggen.py"), "--check"], capture_output=True, text=True)
    if checked.returncode:
        sys.stdout.write(checked.stdout)
        sys.stderr.write(checked.stderr)
        sys.exit(f"lumilang/engine/generated/ is stale - regenerate before {purpose}")


def main():
    args = sys.argv[1:]
    if "-h" in args or "--help" in args:
        print(__doc__)
        return 0
    cj = cjson()
    if "--where" in args:
        print(f"cc     {harness.CC}")
        print(f"cJSON  {cj}")
        for source in SOURCES:
            print(f"src    {source} ({'present' if source.exists() else 'MISSING'})")
        for root in CORPUS:
            print(f"docs   {root} ({'present' if root.exists() else 'MISSING'})")
        return 0

    if "--no-gencheck" not in args:
        generated_is_current()

    if "--keep" in args:
        return build_and_run(tempfile.mkdtemp(prefix="luminode-"), cj, keep=True)
    with tempfile.TemporaryDirectory(prefix="luminode-") as tmp:
        return build_and_run(tmp, cj, keep=False)


def build_and_run(tmp, cj, keep):
    out = Path(tmp) / "test_luminode"
    cmd = [harness.CC, *WARN, "-O1", *SANITIZE, *WRAP, "-o", str(out)]
    cmd += [f"-I{p}" for p in INCLUDES] + [f"-I{cj}", f"-I{harness.lwjson_dir()}"]
    cmd += [str(s) for s in SOURCES] + [str(cj / "cJSON.c"), "-lm"]
    build = subprocess.run(cmd)
    if build.returncode:
        return build.returncode

    suite = fetchdep.source_dir(harness.HOST / "deps" / "jsontestsuite.json") / "test_parsing"
    run = subprocess.run([str(out)] + [str(c) for c in CORPUS if c.exists()]
                         + ["--jsontestsuite", str(suite)])
    if keep:
        print(f"binary kept at {out}")
    return run.returncode


if __name__ == "__main__":
    sys.exit(main())
