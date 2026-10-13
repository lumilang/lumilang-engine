# lumilang/fuzz — fuzzing the renderer

Five libFuzzer targets drive the real `lumilang.c` on the real host LVGL at 480x480, under ASan and UBSan
(CI-32). Run them in a lab, never on the orchestrator pod.

| target | input |
|---|---|
| `doc` | a document: parsed, laid out, drawn |
| `state` | a document, then state patches, NUL-separated |
| `image` | a flags byte, a box size, an LVGL binary image (inline or delivered to a link slot) |
| `scene3d` | a 3D document, loaded and dragged once |
| `expr` | an expression, compiled and evaluated |

## Running one

```bash
apt-get install -y clang llvm                     # once per lab
python3 lumilang/fuzz/fuzz_lumilang.py --build          # all five, objects kept in lumilang/fuzz/build/
python3 lumilang/fuzz/fuzz_lumilang.py doc --time 600 --keep-going --artifacts /tmp/art
python3 lumilang/fuzz/triage.py doc /tmp/art         # minimised, one directory per unique stack
```

`--jobs 2` forks two workers; `--corpus-dir DIR` keeps what a run learns; `--merge DIR` cuts a kept corpus
down. `fuzz_lumilang.py --help` has the rest. The dictionary `lumilang.dict` is generated:
`python3 lumilang/fuzz/mkdict.py` after a schema or SPEC.md change (`--check` says whether it is stale).

## Every night

`.github/workflows/lumilang-fuzz.yml` runs at 02:17 UTC on the fuzz pool (`k8s/ci-runners/fuzz-runner.yml`),
two targets at a time, 25 minutes each. The corpus lives on the pool's volume at
`/runner/fuzz-corpus/lumilang_<target>`. A finding is minimised, deduplicated by stack and filed as an issue
labelled `fuzz` carrying `fuzz-signature: <sig>`; a stack already filed is not filed again. A new one turns
the run red.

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
