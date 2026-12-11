#!/usr/bin/env python3
# @req UI-137 @req MEA-3
"""What a move, a resize, a property change and a tick cost to repaint when shadows overlap, measured on the esp32c3 and the esp32s3 under QEMU (not part of the CI test).

    python3 lumilang/shadow_torture/repaint_cost.py [--tiers c3,s3] [--quick] [--json FILE]     measure (about 25 minutes for both chips, a full lab)
    python3 lumilang/shadow_torture/repaint_cost.py --tables FILE.json                           the tables and fits of a measurement

Each scene is the same picture drawn three ways: `none` (no shadow), `native` (shadow keys) and `stacked` (three boxes of falling opacity under each card, as
benchmarks/shadow.yml). A pile of N cards that all overlap and a pair slid apart are driven by the same thirteen events of one card (the top one): a move by 1 and 8 px
across and down, a resize, a blur, an opacity and a colour change through a state-picked class (each undone after), and a clock tick elsewhere. lumilangcompare reports per
event the retired instructions, the refreshes, the bands flushed, the pixels flushed, and on the host the pixels invalidated, the pixels that changed and any left stale.
The wasted flush is the pixels flushed over the pixels that changed. Frames are instructions over 2.5 M, an assumption (MEASURING.md).
"""
import argparse
import json
from functools import partial
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
from generate import CARD, INK, PAGE  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parents[2] / "tools"))
from lumilangvalues import calc, pick, read, template  # noqa: E402

COMPARE = "lumilangcompare"   # the repo tool that runs a document under QEMU; named without its suffix so CI, which never runs this file, does not count it a read
FRAME = 2_500_000   # instructions in a frame at 30 fps (an assumption: MEASURING.md)
BOARD, SIZE = "240-round", 240
CARD_SIZE = 56
BASE = {"blur": 10, "y": 5, "opacity": 40, "color": INK}   # the card of benchmarks/shadow.yml
COLOURS = (CARD, "#7b8ca8", "#e8c4a0", "#a8d0b4")
# name: the state patch (cumulative); the mover's class is picked by `mode`
EVENTS = (("mvh1", {"x": 1}), ("mvh8", {"x": 9}), ("mvd1", {"x": 10, "y": 1}), ("mvd8", {"x": 18, "y": 9}), ("grow", {"w": 8}), ("shrink", {"w": 0}),
          ("blur", {"mode": 1}), ("blur_back", {"mode": 0}), ("opac", {"mode": 2}), ("opac_back", {"mode": 0}), ("col", {"mode": 3}), ("col_back", {"mode": 0}), ("tick", {"t": 1}))
STATE = {"x": 0, "y": 0, "w": 0, "mode": 0, "t": 0}
LAYERS = ((3, 12), (7, 8), (11, 5))   # a stacked shadow's boxes: grown by, opacity percent


def at_share(left, width, whole):
    """`at` for a node whose left edge is `left` and size `width` (both px expressions in strings): its centre as a share of `whole`."""
    return calc(f"(({left}) + ({width}) / 2) * 100 / {whole}")


def card_node(name, left, top, mover, size=CARD_SIZE, grown=0, layer=None):
    """A box: where it stands (px, expressions when it is the mover, which follows x and y), its size (which follows w), its class."""
    moving_x, moving_y, growing = (" + x", " + y", " + w") if mover else ("", "", "")
    width = f"{size}{growing}"
    node = {"type": "box", "id": name, "class": name, "width": calc(f"{width} + {2 * grown}") if mover else size + 2 * grown,
            "height": calc(f"{width} + {2 * grown}") if mover else size + 2 * grown,
            "at": [at_share(f"{left - grown}{moving_x}", f"{width} + {2 * grown}", SIZE), at_share(f"{top - grown + (BASE['y'] if layer else 0)}{moving_y}", f"{width} + {2 * grown}", SIZE)]}
    return node


def classes_for(kind, name, colour, mover, radius=14, blur=10):
    """The class of one card: with its shadow keys (native) or without; the mover's variants through `mode` (blur, opacity, colour)."""
    body = {"background-color": colour, "border-radius": radius}
    native = {f"shadow-{key}": value for key, value in {**BASE, "blur": blur}.items()} if kind == "native" else {}
    out = {name: {**body, **native}}
    if mover:
        out[f"{name}_blur"] = {**body, **{key: (blur * 2 if key == "shadow-blur" else value) for key, value in native.items()}}
        out[f"{name}_opac"] = {**body, **{key: (90 if key == "shadow-opacity" else value) for key, value in native.items()}}
        out[f"{name}_col"] = {**body, **{key: ("#7a1c1c" if key == "shadow-color" else value) for key, value in native.items()}}
    return out


def picker(name):
    """The class list of the mover: its own, or a variant by `mode` 1 (blur), 2 (opacity), 3 (colour)."""
    return pick(read("mode", eq=1), f"{name}_blur", template(pick(read("mode", eq=2), f"{name}_opac", template(pick(read("mode", eq=3), f"{name}_col", name)))))


def document(kind, cards, mover, blur=10):
    """The page of `cards` ((left, top, colour) each, in draw order) in the three constructions; the card at index `mover` follows the events."""
    classes, kids = {}, []
    for index, (left, top, colour) in enumerate(cards):
        name = f"c{index}"
        moves = index == mover
        if kind == "stacked":   # three boxes of falling opacity under the card, each a class of its own, drawn first
            for number, (grown, level) in enumerate(LAYERS):
                layer = f"{name}_s{number}"
                classes[layer] = {"background-color": INK, "background-opacity": level, "border-radius": 14 + grown}
                kids.append({**card_node(layer, left, top, moves, grown=grown, layer=True), "class": layer})
        classes.update(classes_for(kind, name, colour, moves, blur=blur))
        kids.append({**card_node(name, left, top, moves), "class": picker(name) if moves and kind != "stacked" else name})
    classes["clock"] = {"color": "#e8ecf4"}
    kids.append({"type": "label", "id": "clk", "text": read("t"), "reserve": "00", "class": "clock", "at": [50, 6]})
    return {"lumilang": 1, "id": f"repaint_{kind}", "classes": classes, "root": {"type": "box", "id": "p", "width": "fill", "height": "fill", "style": {"background-color": PAGE}, "children": kids}}


def pile_cards(count, step=7):
    return [(34 + step * index, 34 + step * index, COLOURS[index % 4]) for index in range(count)]


def slide_cards(offset):
    """Two cards: the first fixed, the second `offset` px to the right of it and a little lower."""
    return [(50, 70, CARD), (50 + offset, 84, COLOURS[1])]


def variants(quick):
    """[(label, document, group, parameter)] for every scene in the three constructions."""
    out = []
    for count in ((1, 2, 5) if quick else (1, 2, 3, 5, 10, 20)):
        for kind in ("none", "native", "stacked"):
            out.append((f"pile{count}_{kind}", document(kind, pile_cards(count), count - 1), "pile", count))
    for offset in ((0, 32, 80) if quick else (0, 16, 32, 48, 64, 96)):
        for kind in ("none", "native"):
            out.append((f"slide{offset}_{kind}", document(kind, slide_cards(offset), 1), "slide", offset))
    for blur in (0, 32):
        for kind in ("none", "native"):
            out.append((f"single_b{blur}_{kind}", document(kind, pile_cards(1), 0, blur=blur), "single", blur))
    return out


# ---------------------------------------------------------------- geometry --

def shadow_box(left, top, size, blur=10, offset_y=5):
    """The room a card's shadow takes: its box moved by the offset and grown by the blur and an edge pixel."""
    grow = blur + 1
    return (left - grow, top + offset_y - grow, left + size - 1 + grow, top + offset_y + size - 1 + grow)


def union(first, second):
    return (min(first[0], second[0]), min(first[1], second[1]), max(first[2], second[2]), max(first[3], second[3]))


def area(box):
    return max(box[2] - box[0] + 1, 0) * max(box[3] - box[1] + 1, 0)


def cross(first, second):
    return area((max(first[0], second[0]), max(first[1], second[1]), min(first[2], second[2]), min(first[3], second[3])))


MOVES = {"mvh1": ((0, 0), (1, 0)), "mvh8": ((1, 0), (9, 0)), "mvd1": ((9, 0), (10, 1)), "mvd8": ((10, 1), (18, 9))}   # the mover's offset before and after the event


def dirty_box(card, event):
    """The rectangle a move leaves to repaint: the shadow room of the card where it was and where it went."""
    left, top, _ = card
    (before_x, before_y), (after_x, after_y) = MOVES[event]
    return union(shadow_box(left + before_x, top + before_y, CARD_SIZE), shadow_box(left + after_x, top + after_y, CARD_SIZE))


def overlap_of(cards, event):
    """(cards whose shadow room meets the dirty box, the pixels of overlap, counted once a card) when the last card of the pile moves."""
    dirty = dirty_box(cards[-1], event)
    meets = [cross(dirty, shadow_box(left, top, CARD_SIZE)) for left, top, _ in cards[:-1]]
    return sum(1 for pixels in meets if pixels), sum(meets)


# ------------------------------------------------------------------- the run --

def run(documents, tier, work, timeout):
    """lumilangcompare's JSON for these (label, document) variants on one QEMU tier."""
    paths = []
    for label, doc, *_ in documents:
        path = work / f"{label}.lumi.json"
        path.write_text(json.dumps(doc))
        paths.append(f"{label}={path}")
    out = work / f"result-{tier}.json"
    command = [sys.executable, str(HERE.parent.parent / "tools" / f"{COMPARE}.py"), "run", *paths, "--state", json.dumps(STATE), "--board", BOARD, "--tiers", tier,
               "--timeout", str(timeout), "--json", str(out)]
    for name, patch in EVENTS:
        command += ["--event", f"{name}:" + ",".join(f"{key}={value}" for key, value in patch.items())]
    done = subprocess.run(command, capture_output=True, text=True, timeout=timeout + 600)
    if not out.exists():
        sys.exit(f"lumilangcompare gave nothing (exit {done.returncode}):\n{done.stdout[-1500:]}\n{done.stderr[-1500:]}")
    return json.loads(out.read_text())


def rows_of(result, tier, documents):
    """One row per variant and event: instructions, frames, bands, flushed px, and the host's invalidated, changed and stale px."""
    rows = []
    meta = {label: (group, parameter) for label, _, group, parameter in documents}
    for variant, host in zip(result["tiers"][tier]["variants"], result["variants"]):
        label = variant["open"]["variant"]
        frames = host["host"]["frames"]["events"]
        for number, event in enumerate(variant["events"]):
            seen = frames[number]
            rows.append({"label": label, "group": meta[label][0], "parameter": meta[label][1], "tier": tier, "event": event["event"], "instr": event["instr"],
                         "frames": round(event["instr"] / FRAME, 3) if event["instr"] is not None else None, "refreshes": event["refreshes"],
                         "bands": event.get("flushes"), "flushed_px": event["flushed_px"], "invalidated_px": seen["invalidated_px"], "changed_px": seen.get("net_changed_px"),
                         "stale_px": seen["stale_px"], "worst_frame": max(event.get("per_frame") or [0])})
        rows.append({"label": label, "group": meta[label][0], "parameter": meta[label][1], "tier": tier, "event": "open", "build": variant["open"]["build"], "first": variant["open"]["first"],
                     "pool": variant["open"]["pool_built"], "heap": variant["open"]["heap_built"], "err": variant["open"]["err"]})
    return rows


def fit(points):
    """Least squares y = a + b x and y = a + b x + c x^2 over [(x, y)]: the coefficients and R^2 of each."""
    def solve(columns):
        size, count = len(columns), len(points)
        matrix = [[sum(left[row] * right[row] for row in range(count)) for right in columns] for left in columns]
        vector = [sum(column[row] * points[row][1] for row in range(count)) for column in columns]
        for pivot in range(size):
            lead = max(range(pivot, size), key=lambda line: abs(matrix[line][pivot]))
            matrix[pivot], matrix[lead], vector[pivot], vector[lead] = matrix[lead], matrix[pivot], vector[lead], vector[pivot]
            if abs(matrix[pivot][pivot]) < 1e-12:
                return None
            for row in range(pivot + 1, size):
                factor = matrix[row][pivot] / matrix[pivot][pivot]
                matrix[row] = [upper - factor * lower for upper, lower in zip(matrix[row], matrix[pivot])]
                vector[row] -= factor * vector[pivot]
        solution = [0.0] * size
        for row in range(size - 1, -1, -1):
            solution[row] = (vector[row] - sum(matrix[row][later] * solution[later] for later in range(row + 1, size))) / matrix[row][row]
        return solution
    if len(points) < 4:
        return None
    mean = sum(y for _, y in points) / len(points)
    total = sum((y - mean) ** 2 for _, y in points) or 1.0
    out = {}
    for name, columns in (("linear", [[1.0] * len(points), [float(x) for x, _ in points]]),
                          ("quadratic", [[1.0] * len(points), [float(x) for x, _ in points], [float(x) ** 2 for x, _ in points]])):
        solution = solve(columns)
        if solution:
            fitted = [sum(weight * column[row] for weight, column in zip(solution, columns)) for row in range(len(points))]
            out[name] = {"coefficients": [round(weight, 1) for weight in solution], "r2": round(1 - sum((points[row][1] - fitted[row]) ** 2 for row in range(len(points))) / total, 4)}
    return out


# ----------------------------------------------------------------- tables --

def indexed(rows, tier):
    return {(row["label"], row["event"]): row for row in rows if row["tier"] == tier}


def extra(by, label, event, key="instr"):
    """What the construction costs over the none control in `key`, for the scene `label` (without its construction suffix)."""
    name, kind = label.rsplit("_", 1)
    mine, control = by.get((label, event)), by.get((f"{name}_none", event))
    return None if not (mine and control) or mine.get(key) is None or control.get(key) is None else mine[key] - control[key]


def counts_of(by):
    """The pile sizes a measurement holds."""
    return sorted({int(label[4:].split("_")[0]) for label, event in by if label.startswith("pile") and event == "open"})


def points_of(by, counts, event, key="instr", x_of=lambda count: count):
    """[(x, cost over none)] of the piles that measured: `x_of(count)` for each."""
    pairs = [(x_of(count), extra(by, f"pile{count}_native", event, key)) for count in counts]
    return [(x, cost) for x, cost in pairs if cost is not None]


def growth_table(by, tier):
    """The shadow's cost over none, in frames, of each event on a pile of N overlapping cards, native and stacked."""
    counts = counts_of(by)
    lines = [f"| {tier}: frames over none | " + " | ".join(f"{count} card{'s' if count > 1 else ''}" for count in counts) + " |", "|---|" + "---:|" * len(counts)]
    for event in ("first", "mvh1", "mvh8", "mvd8", "grow", "blur", "opac", "col", "tick"):
        for kind in ("native", "stacked"):
            if kind == "stacked" and event in ("blur", "opac", "col"):
                continue
            key, name = ("first", "open") if event == "first" else ("instr", event)
            cells = [extra(by, f"pile{count}_{kind}", name, key) for count in counts]
            lines.append(f"| {event} {kind} | " + " | ".join("-" if cell is None else f"{cell / FRAME:.2f}" for cell in cells) + " |")
    return "\n".join(lines)


def overlap_part(count, event, part):
    """The cards met (part 0) or the pixels overlapped (part 1) when the last of `count` cards moves."""
    return overlap_of(pile_cards(count), event)[part]


def fits_text(by, tier):
    """How the cost grows: the first draw with the card count, a move with the cards its dirty box meets and the pixels it overlaps."""
    counts = counts_of(by)
    out = []
    first = fit(points_of(by, counts, "open", "first"))
    if first:
        out.append(f"{tier} first draw of N overlapping cards: native {first['linear']['coefficients'][1] / FRAME:.3f} frame a card, linear R2 {first['linear']['r2']}, quadratic R2 {first['quadratic']['r2']}")
    for event in MOVES:
        per_card = fit(points_of(by, counts, event, x_of=partial(overlap_part, event=event, part=0)))
        per_pixel = fit(points_of(by, counts, event, x_of=partial(overlap_part, event=event, part=1)))
        if per_card and per_pixel:
            out.append(f"{tier} {event}: {per_pixel['linear']['coefficients'][0]:.0f} + {per_pixel['linear']['coefficients'][1]:.0f} instr per overlapped px (R2 {per_pixel['linear']['r2']}); "
                       f"{per_card['linear']['coefficients'][0]:.0f} + {per_card['linear']['coefficients'][1]:.0f} per card met (R2 {per_card['linear']['r2']})")
    return "\n".join(out)


def slide_text(by, tier):
    """A second card slid away from the first: the move's cost over none and the pixels flushed, by the overlap of the shadow rooms; and one card's blur change."""
    offsets = sorted({int(label[5:].split("_")[0]) for label, event in by if label.startswith("slide") and event == "open"})
    out = []
    for event in ("mvh1", "mvd8"):
        cells = []
        for offset in offsets:
            cards = slide_cards(offset)
            pixels = cross(dirty_box(cards[1], event), shadow_box(cards[0][0], cards[0][1], CARD_SIZE))
            cost = extra(by, f"slide{offset}_native", event)
            cells.append(f"{offset} px apart: {pixels:,} px overlap, {'-' if cost is None else f'{cost / FRAME:.3f}'} frame")
        out.append(f"{tier} {event} over none, second card slid: " + "; ".join(cells))
    cost = extra(by, "single_b32_native", "blur")
    if cost is not None:
        out.append(f"{tier} one card of blur 32 going to 64: {cost / FRAME:.3f} frame over none")
    return "\n".join(out)


def flush_table(by, tier):
    """Pixels flushed, invalidated and changed per event on one card (the wasted flush is flushed over changed), and the flushes the draw buffer made."""
    lines = [f"| {tier}: one card | " + " | ".join(f"{kind} flushed / changed (x), flushes" for kind in ("none", "native", "stacked")) + " |", "|---|---:|---:|---:|"]
    for event in ("mvh1", "mvh8", "mvd1", "mvd8", "grow", "blur", "opac", "col", "tick"):
        cells = []
        for kind in ("none", "native", "stacked"):
            row = by[(f"pile1_{kind}", event)]
            cells.append("-" if not row["flushed_px"] or not row["changed_px"] else f"{row['flushed_px']:,} / {row['changed_px']:,} ({row['flushed_px'] / row['changed_px']:.1f}x), {row['bands']}")
        lines.append(f"| {event} | " + " | ".join(cells) + " |")
    return "\n".join(lines)


def box_text(by, tier):
    """For a move of one card: the pixels flushed against the card's own area and the bounding box of the shadow room it left and the one it went to."""
    out = []
    for event in MOVES:
        if ("pile1_native", event) not in by:
            continue
        flushed = by[("pile1_native", event)]["flushed_px"]
        box = area(dirty_box(pile_cards(1)[0], event))
        out.append(f"{tier} {event}: flushed {flushed:,} px = {flushed / CARD_SIZE ** 2:.1f}x the card's own {CARD_SIZE ** 2:,}, {flushed / box:.2f}x the {box:,} of the old and new shadow room's box")
    return "\n".join(out)


def worst_text(rows, tier):
    """The events over a frame, and the dearest of each construction."""
    timed = [row for row in rows if row["tier"] == tier and row.get("frames") is not None]
    over = sorted(((row["frames"], row["label"], row["event"]) for row in timed if row["frames"] > 1), reverse=True)
    out = [f"{tier} events over one frame: " + (", ".join(f"{label} {event} {frames:.2f}" for frames, label, event in over) or "none")]
    for kind in ("native", "stacked", "none"):
        top = max(((row["frames"], row["label"], row["event"]) for row in timed if row["label"].endswith(kind)), default=None)
        if top:
            out.append(f"{tier} dearest {kind}: {top[1]} {top[2]} {top[0]:.2f} frames")
    out.append(f"{tier} stale pixels after any event: {max((row.get('stale_px') or 0 for row in timed), default=0)}")
    return "\n".join(out)


def print_tables(rows):
    for tier in sorted({row["tier"] for row in rows}):
        by = indexed(rows, tier)
        print(f"\n#### {tier}\n\n{growth_table(by, tier)}\n\n{flush_table(by, tier)}\n\n{fits_text(by, tier)}\n\n{slide_text(by, tier)}\n\n{box_text(by, tier)}\n\n{worst_text(rows, tier)}")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--tiers", default="c3,s3")
    parser.add_argument("--quick", action="store_true")
    parser.add_argument("--json")
    parser.add_argument("--timeout", type=int, default=3600)
    parser.add_argument("--tables", help="print the tables and fits of this measurement (a --json file) instead of measuring")
    args = parser.parse_args()
    if args.tables:
        return print_tables(json.loads(Path(args.tables).read_text())["rows"])
    documents = variants(args.quick)
    rows, bands = [], {}
    with tempfile.TemporaryDirectory() as folder:
        for tier in args.tiers.split(","):
            result = run(documents, tier, Path(folder), args.timeout)
            rows += rows_of(result, tier, documents)
            bands[tier] = result["tiers"][tier]["band"]
    if args.json:
        Path(args.json).write_text(json.dumps({"rows": rows, "bands": bands}, indent=1))
    for row in rows:
        print(json.dumps(row))


if __name__ == "__main__":
    sys.exit(main())
