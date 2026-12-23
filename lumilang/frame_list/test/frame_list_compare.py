#!/usr/bin/env python3
"""@req CAP-15: documents drawn by the frame list on a graphics chip against the CPU's own picture, but for the blending of edges.

    frame_list_compare.py DOCUMENT... [--size WxH] [--ticks MS[,MS]] [--host webgl|opengl] [--out DIR] [-- HARNESS ARGUMENTS]
    frame_list_compare.py --all [--shard K/N] ...          every document under lumilang/examples

The same build of the engine (render_harness/build.py --frame-list, 32-bit colour) draws a document twice: with the list
taking every draw, and with it taking none, which is the CPU's picture. The list goes to WebGL2 in headless Chrome ($CHROME)
or to OpenGL ES on this machine's Mesa. An edge pixel lies within EDGE_REACH px of where one list item meets another, a CPU
piece's border or the screen's, or next to a CPU pixel over STEP_LEVELS off its neighbour; every other pixel is interior.
A document passes when no 2 x 2 block of interior pixels is over INTERIOR_LEVELS off in any channel and at most EDGE_ALLOWED
2 x 2 blocks of edge pixels have 3 x 3 means over EDGE_MEAN_LEVELS off: an edge may blend differently but must cover the same
area. Grain is held apart: away from an item's border the list's texture (each pixel's distance from its 3 x 3 mean) stays within
TEXTURE_RATIO of the CPU's wherever the CPU's averages TEXTURE_LEVELS or more. A document that fails leaves NAME.diff.png and its list files."""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import numpy

HERE = Path(__file__).resolve().parent
FRAME_LIST = HERE.parent
ROOT = FRAME_LIST.parents[1]
HARNESS = ROOT / "lumilang" / "render_harness" / "build"
sys.path.insert(0, str(ROOT / "lumilang"))
import libdoc  # noqa: E402

EDGE_REACH = 2   # px: MSAA's samples against the CPU's exact coverage reach a pixel past an item's last one
STEP_LEVELS = 24   # of 255 between two CPU neighbours: a shape's edge, not a ramp's or a grain's step
INTERIOR_LEVELS = 16   # of 255: the shader's float patterns, grain and glow against the CPU's integer ones
EDGE_MEAN_LEVELS, EDGE_ALLOWED = 80, 4   # lines and slivers under a pixel wide, which 4 samples miss, reach 1 block over 80
TEXTURE_LEVELS, TEXTURE_RATIO = 4.0, (0.8, 1.25)   # the CPU dithers a fill to RGB565 steps, 3.6 levels, where the list draws 8 bits; grain at half strength holds 0.46
BROWSER_FLAGS = ["--no-sandbox", "--disable-dev-shm-usage", "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"]


def window_mean(picture):
    """Each channel's mean over the 3 x 3 pixels around each pixel, the picture's border repeated."""
    padded = numpy.pad(picture, ((1, 1), (1, 1), (0, 0)), mode="edge")
    height, width = picture.shape[:2]
    return sum(padded[down:down + height, across:across + width] for down in range(3) for across in range(3)) / 9.0


def grown(mask, reach):
    """`mask` grown by `reach` pixels in all eight directions."""
    out = mask.copy()
    for _ in range(reach):
        padded = numpy.pad(out, 1)
        out = numpy.zeros_like(mask)
        for down in range(3):
            for across in range(3):
                out |= padded[down:down + mask.shape[0], across:across + mask.shape[1]]
    return out


def borders(items, pieces):
    """The pixels where one list item, a CPU piece or the screen ends."""
    item = (items[:, :, 0] | items[:, :, 1] << 8 | items[:, :, 2] << 16) * 2 + pieces
    boundary = numpy.zeros(item.shape, bool)
    boundary[:, 1:] |= item[:, 1:] != item[:, :-1]
    boundary[1:, :] |= item[1:, :] != item[:-1, :]
    boundary[[0, -1], :] = boundary[:, [0, -1]] = True
    return boundary


def texture(picture, mean, inside):
    """The mean over `inside` of each pixel's largest channel distance from `mean`, its 3 x 3 mean: grain, dither, a pattern's marks."""
    return float(numpy.abs(picture - mean).max(axis=2)[inside].mean()) if inside.any() else 0.0


def edge_mask(cpu, near):
    """The edge pixels (the module's description); `near` the pixels within EDGE_REACH of a border."""
    step = numpy.zeros(near.shape, bool)
    across, down = numpy.abs(cpu[:, 1:] - cpu[:, :-1]).max(axis=2) > STEP_LEVELS, numpy.abs(cpu[1:] - cpu[:-1]).max(axis=2) > STEP_LEVELS
    step[:, 1:] |= across
    step[:, :-1] |= across
    step[1:] |= down
    step[:-1] |= down
    return near | grown(step, 1)


def blocks(mask):
    """The top left pixel of every 2 x 2 block `mask` holds whole: a speck or a hairline is an edge's blend, not a shape."""
    out = numpy.zeros_like(mask)
    out[:-1, :-1] = mask[:-1, :-1] & mask[1:, :-1] & mask[:-1, 1:] & mask[1:, 1:]
    return out


def judged(cpu, gpu, items, pieces, sheet=None):
    """Two pictures' counts: differing pixels by kind, the largest steps, and whether the list's passes; `sheet`: where a failure is drawn."""
    cpu, gpu, items, pieces = cpu[:, :, :3].astype(numpy.int32), gpu[:, :, :3].astype(numpy.int32), items.astype(numpy.int32), pieces > 0
    near = grown(borders(items, pieces), EDGE_REACH)
    edge, inside = edge_mask(cpu, near), ~near
    off = numpy.abs(cpu - gpu).max(axis=2)
    cpu_mean, gpu_mean = window_mean(cpu), window_mean(gpu)
    interior_off = (off > INTERIOR_LEVELS) & ~edge
    edge_off = (numpy.abs(cpu_mean - gpu_mean).max(axis=2) > EDGE_MEAN_LEVELS) & edge
    interior_bad, edge_bad = blocks(interior_off), blocks(edge_off)
    row = {"pixels": int(off.size), "equal": int((off == 0).sum()), "edge_differ": int(((off > 0) & edge).sum()), "interior_differ": int(((off > 0) & ~edge).sum()),
           "edge_largest": int(off[edge].max(initial=0)), "interior_largest": int(off[~edge].max(initial=0)), "interior_over": int(interior_bad.sum()), "edge_over": int(edge_bad.sum()),
           "piece_pixels": int(pieces.sum()), "texture_cpu": round(texture(cpu, cpu_mean, inside), 3), "texture_gpu": round(texture(gpu, gpu_mean, inside), 3)}
    textured = (TEXTURE_RATIO[0] <= row["texture_gpu"] / row["texture_cpu"] <= TEXTURE_RATIO[1] if row["texture_cpu"] >= TEXTURE_LEVELS
                else row["texture_gpu"] < TEXTURE_LEVELS * TEXTURE_RATIO[1])   # grain the CPU lacks fails too
    row["passes"] = not row["interior_over"] and row["edge_over"] <= EDGE_ALLOWED and textured
    if not row["passes"] and sheet:
        drawn_apart(sheet, cpu, gpu, interior_off, interior_bad, edge_bad, (off > 0) & edge)
    return row


def drawn_apart(path, cpu, gpu, specks, interior_bad, edge_bad, edge_differ):
    """CPU, graphics chip and where they differ side by side: red an interior block over the limit (dark red a speck), yellow an
    edge over it, grey any other edge difference."""
    from PIL import Image
    height, width = interior_bad.shape
    sheet = numpy.zeros((height, width * 3 + 20, 3), numpy.uint8)
    sheet[:, :width], sheet[:, width + 10:2 * width + 10] = cpu, gpu
    shown = (cpu // 4).astype(numpy.uint8)
    shown[edge_differ] = (96, 96, 96)
    shown[edge_bad] = (255, 220, 0)
    shown[specks] = (150, 0, 0)
    shown[interior_bad] = (255, 0, 0)
    sheet[:, 2 * width + 20:] = shown
    Image.fromarray(sheet).save(path)


def list_words(data):
    return numpy.frombuffer(data, dtype=numpy.uint32, count=20)


def cpu_picture(path):
    """The CPU's frame in a list file drawn with nothing taken, as R, G, B, A."""
    data = path.read_bytes()
    words = list_words(data)
    width, height, at = int(words[9]), int(words[10]), int(words[7])
    return numpy.frombuffer(data, dtype=numpy.uint8, count=width * height * 4, offset=at).reshape(height, width, 4)[:, :, [2, 1, 0, 3]]


class Case:
    """One document at one size and moment. `arguments`: render_harness's own, a finger or a state. `every`: compare every such frame too."""

    def __init__(self, name, document, size, ticks, arguments=(), every=0, environment=None):   # namecheck: ok a case's own fields
        self.name, self.document, self.size, self.ticks = name, Path(document), size, ticks
        self.arguments, self.every, self.environment = list(arguments), every, environment or {}


def harness_run(program, case, out, take):
    """The case's list files in `out`; the run's @@FRAMELIST counts, or why it did not draw."""
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*.list"):
        old.unlink()
    resolved = out.parent / f"{case.name}.lumi.json"
    if take:
        resolved.write_text(libdoc.resolved_text(case.document))
    name = str(case.document).removesuffix(".lumi.json")
    state = next((path for path in (Path(f"{stem}.state.json") for stem in (name, name.removesuffix("-de"))) if path.exists()), None)
    command = [str(program), "--doc", str(resolved), "--size", case.size, "--tick", str(case.ticks), "--out", str(out / "picture.png")]
    command += ["--state", str(state)] if state and "--state" not in case.arguments else []
    environment = {**os.environ, "FRAME_LIST_OUT": str(out), "FRAME_LIST_TAKE": "15" if take else "0", "FRAME_LIST_EVERY": str(case.every), **case.environment}
    ran = subprocess.run(command + case.arguments, capture_output=True, text=True, errors="replace", env=environment, timeout=300)
    counts = re.search(r"^@@FRAMELIST (.*)$", ran.stdout, re.M)
    if ran.returncode or not counts or not (out / "last.list").exists():
        return {"failed": f"render_harness exit {ran.returncode}: {ran.stderr[-300:]}"}
    return json.loads(counts.group(1))


def recorded(program, cases, out, jobs):
    """Both runs of every case: {case name: (counts, [(picture name, list path, CPU list path)])}."""
    def both(case):
        listed, alone = out / case.name / "list", out / case.name / "cpu"
        counts, plain = harness_run(program, case, listed, True), harness_run(program, case, alone, False)
        if "failed" in counts or "failed" in plain:
            return case.name, (counts if "failed" in counts else plain, [])
        frames = [path.stem for path in sorted(listed.glob("*.list")) if (alone / path.name).exists()]
        return case.name, (counts, [(f"{case.name}@{frame}", listed / f"{frame}.list", alone / f"{frame}.list") for frame in frames])
    with ThreadPoolExecutor(jobs) as pool:
        return dict(pool.map(both, cases))


class Pictures:
    """The pictures WebGL2 in headless Chrome draws of list files: a page (page.js) fetches the jobs and sends each picture back."""

    def __init__(self, jobs):
        self.lists = {job["name"]: job.pop("path") for job in jobs}
        self.jobs, self.pictures, self.done, self.renderer = jobs, {}, threading.Event(), {}

    def serve(self):
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *arguments):
                pass

            def do_GET(self):   # noqa: N802
                parts = self.path.split("?")[0].strip("/").split("/")
                if parts == ["jobs"]:
                    body, kind = json.dumps(outer.jobs).encode(), "application/json"
                elif parts[0] == "list":
                    body, kind = Path(outer.lists[parts[1]]).read_bytes(), "application/octet-stream"
                else:
                    path = HERE / (parts[0] or "page.html") if len(parts) == 1 else FRAME_LIST.joinpath(*parts)
                    if not path.is_file():
                        self.send_error(404)
                        return
                    body, kind = path.read_bytes(), {".js": "text/javascript", ".html": "text/html"}.get(path.suffix, "text/plain")
                self.send_response(200)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_POST(self):   # noqa: N802
                body = self.rfile.read(int(self.headers["Content-Length"]))
                parts = self.path.strip("/").split("/")
                if parts[0] == "done":
                    outer.renderer = json.loads(body)
                    outer.done.set()
                else:
                    outer.pictures[parts[1], parts[2]] = body
                self.send_response(204)
                self.end_headers()
        return ThreadingHTTPServer(("127.0.0.1", 0), Handler)

    def draw(self, seconds=900):
        browser = os.environ.get("CHROME")
        if not browser:
            sys.exit("frame_list_compare: $CHROME names no headless Chrome")
        server = self.serve()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        with tempfile.TemporaryDirectory(prefix="frame-list-chrome-", ignore_cleanup_errors=True) as profile:
            process = subprocess.Popen([browser, "--headless", *BROWSER_FLAGS, f"--user-data-dir={profile}", "--remote-debugging-port=0", f"http://127.0.0.1:{server.server_port}/"],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                waited = 0
                while not self.done.wait(1):
                    waited += 1
                    if process.poll() is not None or waited > seconds:
                        sys.exit(f"frame_list_compare: the browser ended (exit {process.poll()}) after {waited} s with {len(self.pictures)} pictures")
            finally:
                process.kill()
                process.wait()
                server.shutdown()
        if "failed" in self.renderer:
            sys.exit(f"frame_list_compare: {self.renderer['failed']}")
        return self.pictures


class MesaPictures:
    """The pictures the OpenGL ES host (opengl/frame_list_opengl.c, off screen) draws of list files on this machine's Mesa."""

    def __init__(self, jobs):
        self.jobs, self.renderer = jobs, {}

    @staticmethod
    def program(out):
        """frame_list_draw, built with the shaders both hosts share."""
        out.mkdir(parents=True, exist_ok=True)
        shaders = {"FRAME_LIST_VERTEX_SHADER": "frame_list.vert.glsl", "FRAME_LIST_FRAGMENT_SHADER": "frame_list.frag.glsl"}
        (out / "frame_list_shaders.h").write_text("".join(f"static const char {name}[] =\n" + "".join(f"    {json.dumps(row + chr(10))}\n" for row in (FRAME_LIST / "shaders" / file).read_text().splitlines()) + ";\n"
                                                          for name, file in shaders.items()))
        made = out / "frame_list_draw"
        built = subprocess.run(["cc", "-O2", "-std=gnu17", "-Wall", "-Wextra", "-Werror", f"-I{out}", f"-I{ROOT / 'lumilang' / 'include'}", str(HERE / "frame_list_draw.c"),
                                str(FRAME_LIST / "opengl" / "frame_list_opengl.c"), "-lEGL", "-lGLESv2", "-lm", "-o", str(made)], capture_output=True, text=True)
        if built.returncode:
            sys.exit(f"frame_list_compare: the OpenGL ES host did not build (libegl-dev, libgles-dev, libegl-mesa0): {built.stderr[-2000:]}")
        return made

    def draw(self):
        pictures = {}
        with tempfile.TemporaryDirectory(prefix="frame-list-mesa-") as scratch:
            scratch, sizes = Path(scratch), {}
            made = self.program(scratch / "build")
            for job in self.jobs:
                sizes.setdefault(tuple(int(word) for word in list_words(Path(job["path"]).read_bytes())[9:11]), []).append(job)
            for jobs in sizes.values():
                environment = {**os.environ, "EGL_PLATFORM": "surfaceless", "FRAME_LIST_OUT": str(scratch / "drawn"), "FRAME_LIST_ITEMS": "1"}
                ran = subprocess.run([str(made)] + [job["path"] for job in jobs], env=environment, capture_output=True, text=True, timeout=900)
                if ran.returncode or ran.stdout.count("error 0x0") != len(jobs):
                    sys.exit(f"frame_list_compare: the OpenGL ES host failed (exit {ran.returncode}): {(ran.stderr or ran.stdout)[-1000:]}")
                self.renderer = {"renderer": re.search(r"^@@GL (.*)$", ran.stdout, re.M).group(1)}
                for number, job in enumerate(jobs, 1):
                    for kind, file in (("gpu", f"drawn-gl-{number}.rgba"), ("items", f"drawn-items-{number}.rgba"), ("pieces", f"drawn-pieces-{number}.raw")):
                        pictures[job["name"], kind] = (scratch / file).read_bytes()
        return pictures


HOSTS = {"webgl": Pictures, "opengl": MesaPictures}


BATCH = 24   # cases a browser start: a frame's two list files are some 4 MB, and a passing case's are deleted once judged


def compared(program, cases, out, fault=None, jobs=4, host="webgl"):
    """batch_compared() over the cases, a batch at a time."""
    table, renderer = {}, {}
    for first in range(0, len(cases), BATCH):
        rows, renderer = batch_compared(program, cases[first:first + BATCH], out, fault, jobs, host)
        table.update(rows)
        for case in cases[first:first + BATCH]:
            if all(row.get("passes") for name, row in rows.items() if name.split("@")[0] == case.name):
                shutil.rmtree(out / case.name, ignore_errors=True)
    return table, renderer


def batch_compared(program, cases, out, fault, jobs, host):
    """{picture name: judged()'s counts and the run's} for every frame of every case, a case that did not draw with `failed`; and what the page
    said of its context."""
    runs = recorded(program, cases, out, jobs)
    frames = [frame for _, listed in runs.values() for frame in listed]
    table = {name: counts for name, (counts, listed) in runs.items() if not listed}
    if not frames:
        return table, {}
    drawing = HOSTS[host]([{"name": name, "path": str(path), "scale": 1, "fault": fault} for name, path, _ in frames])
    pictures = drawing.draw()

    def judge(entry):
        name, _, alone = entry
        cpu = cpu_picture(alone)
        height, width = cpu.shape[:2]
        read = lambda kind, depth: numpy.frombuffer(pictures[name, kind], dtype=numpy.uint8).reshape((height, width, depth) if depth > 1 else (height, width))
        return name, {**judged(cpu, read("gpu", 4), read("items", 4), read("pieces", 1), out / f"{name}.diff.png"), "run": runs[name.rsplit("@", 1)[0]][0]}
    with ThreadPoolExecutor(jobs) as pool:
        table.update(pool.map(judge, frames))
    return table, drawing.renderer


def line(name, row):
    if "failed" in row:
        return f"{name}: did not draw: {row['failed'][:200]}"
    return (f"{name}: {'ok' if row['passes'] else 'FAIL'}; of {row['pixels']:,} pixels {row['equal']:,} equal, {row['edge_differ']:,} edge and {row['interior_differ']:,} interior differ; "
            f"largest step edge {row['edge_largest']}, interior {row['interior_largest']}; 2 x 2 blocks over the limits: interior {row['interior_over']:,}, edge {row['edge_over']:,}; "
            f"texture {row['texture_cpu']} -> {row['texture_gpu']}; the CPU drew {row['piece_pixels']:,} px in {row['run']['pieces']} pieces")


def native_size(document):
    """What the renders.conf beside a document names first, else 480x480."""
    conf = Path(document).parent / "renders.conf"
    named = re.search(r"\b(\d+x\d+)", conf.read_text()) if conf.exists() else None
    return named.group(1) if named else "480x480"


def corpus(shard):
    """Every document of lumilang/examples that is a screen, or one share of them."""
    paths = sorted(path for path in (ROOT / "lumilang" / "examples").glob("*/*.lumi.json"))
    index, count = (int(part) for part in shard.split("/")) if shard else (1, 1)
    return paths[index - 1::count]


def main():
    split = sys.argv.index("--") if "--" in sys.argv else len(sys.argv)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("documents", nargs="*", type=Path)
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--shard")
    parser.add_argument("--size", default="410x502", help="WxH, or `native`: the one its renders.conf names")
    parser.add_argument("--ticks", default="1000")
    parser.add_argument("--every", type=int, default=0, help="compare every such frame too")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--host", choices=sorted(HOSTS), default="webgl")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args(sys.argv[1:split])
    program = HARNESS / "render_harness_android-list"
    documents = corpus(args.shard) if args.all else args.documents
    cases = []
    for path in documents:
        size = native_size(path) if args.size == "native" else args.size
        cases += [Case(f"{path.name[:-len('.lumi.json')]}-{size}-{ticks}", path, size, int(ticks), sys.argv[split + 1:], args.every) for ticks in args.ticks.split(",")]
    out = args.out or Path(tempfile.mkdtemp(prefix="frame-list-"))
    table, _ = compared(program, cases, out, jobs=args.jobs, host=args.host)
    for name, row in sorted(table.items()):
        print(line(name, row))
    (out / "table.json").write_text(json.dumps(table, indent=1) + "\n")
    drawn = [row for row in table.values() if "failed" not in row]
    print(f"{sum(row['passes'] for row in drawn)} of {len(drawn)} pictures pass; {len(table) - len(drawn)} documents did not draw; pictures in {out}")
    return 0 if all(row["passes"] for row in drawn) else 1


if __name__ == "__main__":
    sys.exit(main())
