# lumilang/fuzz — fuzzing the renderer

Seven libFuzzer targets drive the real `lumilang.c` on the real host LVGL at 480x480, under ASan and UBSan
(CI-32, CI-33). Run them in a lab, never on the orchestrator pod.

| target | input |
|---|---|
| `doc` | a document: parsed, laid out, drawn |
| `state` | a document, then state patches, NUL-separated |
| `image` | a flags byte, a box size, an LVGL binary image (inline or delivered to a link slot) |
| `scene3d` | a 3D document, loaded and dragged once |
| `expr` | an expression, compiled and evaluated |
| `perf` | a document, kept when it raises a counter below, per input byte, past every earlier input |
| `estimate` | a document, kept when real cost over budget_check()'s estimate rises; one over it aborts |

## Running one

```bash
apt-get install -y clang llvm g++-multilib        # once per lab; estimate is built 32-bit
python3 lumilang/fuzz/fuzz_lumilang.py --build          # all seven, objects kept in lumilang/fuzz/build/
python3 lumilang/fuzz/fuzz_lumilang.py doc --time 600 --keep-going --artifacts /tmp/art
python3 lumilang/fuzz/triage.py doc /tmp/art         # minimised, one directory per unique stack
```

`--jobs 2` forks two workers; `--corpus-dir DIR` keeps what a run learns; `--merge DIR` cuts a kept corpus
down. `fuzz_lumilang.py --help` has the rest. The dictionary `lumilang.dict` is generated:
`python3 lumilang/fuzz/mkdict.py` after a schema or SPEC.md change (`--check` says whether it is stale).

## What a render costs (MEA-8)

`cost_probe.c` counts one render, the same numbers on every run of an input in a fresh process (after a fixed
warm-up document, the device's unload and a blank screen); in one long fuzzing process an engine buffer kept at
an earlier input's size moves pool and work by about 1 %, so rankings and findings are re-measured a process each.
`render_harness --counters` prints the same line, without work units or peak.

| counter | counts |
|---|---|
| `invalidated_pixels`, `drawn_pixels`, `frame_pixels_max`, `frames` | area LVGL was asked to redraw (outside a refresh, overlaps counted each), area flushed, the largest frame, frames that drew |
| `work_units` | code edges executed, engine and LVGL: `perf`'s build compiles both with `-fsanitize-coverage=trace-pc` and renames each object's hook to `cost_probe_edge()` (libFuzzer owns the original); a clang count, not comparable with any other build or with instructions |
| `pool_built`, `pool_peak` | the pool's free bytes' drop once drawn, and the most taken meanwhile, against the screen before; the fuzz allocator charges a block its TLSF size without its header (2-4 % under the host's real TLSF). `estimate` is built 32-bit (`-m32`): its figures came within 1-3 % of an esp32s3's under QEMU on four documents, where a 64-bit host's run 27-38 % over |
| `pool_estimate`, `nodes_estimate`, `nodes` | budget_check()'s charge (every page when all fit) and widgets counted, and widgets built |
| `layouts` ... `scope_compiles` | the engine's own counters, `lumilang/include/lumilang_debug.h` |

`perf` and `estimate` feed libFuzzer through its extra counters: each counter has a row of bytes, one a step of
2^(1/8) (`perf`, count per byte) or 2^(1/32) (`estimate`, real over estimated), and every step up to the input's
is set, so an input is new exactly when it sets a new maximum. `estimate` aborts on a document the engine admitted
whose pool, peak (beyond the 2 KB draw reserve) or widgets exceed the estimate; triage keeps it only if lumilangcheck
accepts it on the 4848S040 (`4848s040.manifest.json`).

```bash
python3 lumilang/fuzz/fuzz_lumilang.py perf --rank DIR                    # every input's counts, a process each
python3 lumilang/fuzz/triage.py perf DIR --out OUT                      # worst per counter, minimised: OUT/perf.md
FUZZ_LUMILANG_COUNTERS=1 FUZZ_LUMILANG_HOT=1 lumilang/fuzz/build/fuzz_perf -runs=1 case   # one input, its hottest functions
```

## Every night

`.github/workflows/lumilang-fuzz.yml` runs at 02:17 UTC on the fuzz pool (`k8s/ci-runners/fuzz-runner.yml`),
two targets at a time, 25 minutes each. The corpus lives on the pool's volume at
`/runner/fuzz-corpus/lumilang_<target>`. A finding is minimised, deduplicated by stack and filed as an issue
labelled `fuzz` carrying `fuzz-signature: <sig>`; a stack already filed is not filed again. A new one turns
the run red. An estimate finding is deduplicated by its counter and the widget kinds of the minimised document
and labelled `fuzz` and `perf`; `perf`'s worst cases, deduplicated by counter and hottest engine function, go
to the run's summary and artifact, not to issues.

## Reproducing a nightly finding

The issue holds the minimised input (the `lumilang-fuzz-<target>-<run>` artifact too). Save it as `case`, then:

```bash
python3 lumilang/fuzz/fuzz_lumilang.py <target> --repro case               # the sanitizer report again
FUZZ_LUMILANG_LOG=1 python3 lumilang/fuzz/fuzz_lumilang.py <target> --repro case   # with the engine's warnings
python3 research/lumilang-hardening-2026-10/s3confirm.py doc:case       # on an esp32s3 with PSRAM, in QEMU
```

## Keeping a finding found

Add the minimised document to `regress/` as `NAME.doc.json` (a `NAME.state.json` beside it is applied), and,
while the finding is open, `"NAME": "<finding id>"` to `regress.json`. `python3 lumilang/fuzz/test_regress.py`
runs on every pull request; when a fix makes such a case pass, the test fails until its line goes.
`ubsan.supp` holds UB that is filed but too common to stop every input; each line names its finding.

A worst case goes in `worst/` as `NAME.doc.json` with the counters it bounds in `worst.json`;
`python3 lumilang/fuzz/test_worst.py --write` sets each bound 10 % over its count. `test_worst.py` runs on every pull
request and fails a case over a bound; raise one in the change that explains why.
