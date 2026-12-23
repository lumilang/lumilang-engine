"""Drawing helpers for the 1-bit e-paper screens (epaper-*/): every shape is placed in panel pixels and lands on whole
pixels, every fill is ink (fg) or paper (bg), and tone is a pattern drawn as one path, never a grey."""
import json
import math
import re
from pathlib import Path

NUMERALS = json.loads((Path(__file__).absolute().parent / "door-today" / "numerals.json").read_text())   # Hanken Grotesk 650, baked (OFL)
CLASSES = {
    "ink": {"fill-color": "fg"}, "paper": {"fill-color": "bg"},
    "inkbox": {"background-color": "fg"}, "paperbox": {"background-color": "bg"},
    "page": {"background-color": "bg"},
    "frame": {"background-color": "bg", "border-color": "fg", "border-width": 2},
    "display": {"font": "display", "color": "fg"}, "numeral": {"font": "numeral", "color": "fg"},
    "title": {"font": "title", "color": "fg"}, "body": {"font": "body", "color": "fg"},
    "label": {"font": "label", "color": "fg"}, "caption": {"font": "caption", "color": "fg"},
    "title_on": {"font": "title", "color": "bg"}, "body_on": {"font": "body", "color": "bg"},
    "label_on": {"font": "label", "color": "bg"}, "numeral_on": {"font": "numeral", "color": "bg"},
}


def num(value):
    text = f"{value:.2f}".rstrip("0").rstrip(".")
    return "0" if text == "-0" else text


class Sheet:
    """One screen of `width` x `height` panel pixels: shapes drawn in one `shapes` node, labels and keys over it."""

    def __init__(self, width, height):
        self.width, self.height = width, height
        self.shapes, self.labels, self.keys, self.groups = [], [], [], []

    def x(self, value):
        return round(value * 100 / self.width, 2)

    def y(self, value):
        return round(value * 100 / self.height, 2)

    def at(self, cx, cy):
        return [self.x(cx), self.y(cy)]

    def box(self, x, y, w, h, cls="inkbox", hidden=None, **more):
        node = {"type": "box", "class": cls, "width": w, "height": h, "at": self.at(x + w / 2, y + h / 2), **more}
        if hidden:
            node["hidden"] = hidden
        self.shapes.append(node)
        return node

    def frame(self, x, y, w, h, weight=2, hidden=None):
        """A rectangle outline as four boxes: whole pixels, no border rounding."""
        for part in ((x, y, w, weight), (x, y + h - weight, w, weight), (x, y, weight, h), (x + w - weight, y, weight, h)):
            self.box(*part, hidden=hidden)

    def path(self, contours, cls="ink", hidden=None):
        """`contours`: lists of (command, points); filled paths of at most 240 commands each (the panel takes 255), each
        placed by its points' whole-pixel bounds. Returns the first."""
        runs, run, count = [], [], 0
        for contour in contours:
            size = sum(len(points) if command == "M" else len(points) // 3 for command, points in contour) + 1
            if run and count + size > 240:
                runs.append(run)
                run, count = [], 0
            run.append(contour)
            count += size
        if run:
            runs.append(run)
        nodes = [self._path(part, cls, hidden) for part in runs]
        return nodes[0] if nodes else None

    def _path(self, contours, cls, hidden):
        xs, ys, parts = [], [], []
        for contour in contours:
            for command, points in contour:
                parts.append(command + " ".join(f"{num(px)} {num(py)}" for px, py in points))
                xs += [px for px, _ in points]
                ys += [py for _, py in points]
            parts.append("Z")
        if not xs:
            return None
        x0, y0, x1, y1 = math.floor(min(xs)), math.floor(min(ys)), math.ceil(max(xs)), math.ceil(max(ys))
        node = {"type": "path", "class": cls, "d": "".join(parts), "view": [x0, y0, x1 - x0, y1 - y0],
                "width": x1 - x0, "height": y1 - y0, "at": self.at((x0 + x1) / 2, (y0 + y1) / 2)}
        if hidden:
            node["hidden"] = hidden
        self.shapes.append(node)
        return node

    def label(self, text, x, y, width, cls="body", align="start", hidden=None):
        """`y` is the line's centre."""
        node = {"type": "label", "text": text, "width": width, "text-align": align, "at": self.at(x + width / 2, y), "class": cls}
        if hidden:
            node["hidden"] = hidden
        self.labels.append(node)
        return node

    def numeral(self, key, right, baseline, height, hidden=None, paper=False, pad=False):
        """`key` (0 to 99) in large figures drawn from baked outlines, right-aligned at `right`, `height` px cap
        height: each place is ten paths, nine hidden. Leading zeros are left out unless `pad`. `paper` is True for paper figures
        on ink, or a class expression."""
        scale = height / 105   # the outlines' cap height
        advance = NUMERALS["advance"] * scale
        for place in range(2):
            left = right - (place + 1) * advance
            unit = 10 ** place
            for digit in range(10):
                shown = f"floor({key}/{unit})%10!={digit}" if place == 0 or pad else f"{key}<{unit}||floor({key}/{unit})%10!={digit}"
                self._glyph(str(digit), left, baseline, scale, "{" + (f"({hidden[1:-1]})||" if hidden else "") + f"({shown})" + "}", paper)

    def _glyph(self, char, left, baseline, scale, hidden, paper=False):
        d = NUMERALS["glyphs"][char][1]
        values = [float(v) for v in re.findall(r"-?\d+(?:\.\d+)?", d)]
        points = list(zip(values[0::2], values[1::2]))
        scaled = re.sub(r"-?\d+(?:\.\d+)?", lambda m: num(float(m.group()) * scale), d)
        xs, ys = [p[0] * scale for p in points], [p[1] * scale for p in points]
        x0, y0, x1, y1 = math.floor(min(xs)), math.floor(min(ys)), math.ceil(max(xs)), math.ceil(max(ys))
        node = {"type": "path", "class": paper if isinstance(paper, str) else "paper" if paper else "ink", "d": scaled, "view": [x0, y0, x1 - x0, y1 - y0], "width": x1 - x0, "height": y1 - y0,
                "at": self.at(left + (x0 + x1) / 2, baseline + (y0 + y1) / 2)}
        if hidden:
            node["hidden"] = hidden
        self.shapes.append(node)

    def key(self, node_id, x, y, w, h, on, hidden=None):
        """A key over what it acts on: a press shows an ink outline and leaves the content readable."""
        node = {"type": "box", "id": node_id, "width": w, "height": h, "at": self.at(x + w / 2, y + h / 2), "on": {"tap": on},
                "border-width": 3, "border-color": "fg", "opacity": 0,
                "while": [{"state": "pressed", "opacity": 100, "duration": 0}]}   # opacity 0 or 100 only: no grey on 1-bit glass
        if hidden:
            node["hidden"] = hidden
        self.keys.append(node)

    def document(self, doc_id, classes=None):
        return {"lumilang": 1, "id": doc_id, "classes": {**CLASSES, **(classes or {})},
                "root": {"type": "box", "class": "page", "width": "fill", "height": "fill", "children": [
                    {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": self.shapes},
                    *self.groups, *self.labels, *self.keys]}}


def rect(x, y, w, h):
    return [("M", [(x, y), (x + w, y), (x + w, y + h), (x, y + h)])]


def poly(points):
    return [("M", points)]


def circle(x, y, radius):
    handle = 0.5523 * radius   # a quarter circle as one cubic
    return [("M", [(x + radius, y)]),
            ("C", [(x + radius, y + handle), (x + handle, y + radius), (x, y + radius)]),
            ("C", [(x - handle, y + radius), (x - radius, y + handle), (x - radius, y)]),
            ("C", [(x - radius, y - handle), (x - handle, y - radius), (x, y - radius)]),
            ("C", [(x + handle, y - radius), (x + radius, y - handle), (x + radius, y)])]


def hatch(x, y, w, h, pitch=4, weight=1, slope=1):
    """Diagonal rules across a rectangle, clipped to it: a mid tone made of ink, as an engraver cuts it."""
    contours = []
    offset = -h * slope
    while offset < w:
        a, b = offset, offset + h * slope
        quad = [(a, 0), (a + weight, 0), (b + weight, h), (b, h)]
        clipped = _clip(quad, 0, 0, w, h)
        if len(clipped) >= 3:
            contours.append(poly([(x + px, y + py) for px, py in clipped]))
        offset += pitch
    return contours


def _clip(points, x0, y0, x1, y1):
    """Sutherland-Hodgman against an axis-aligned rectangle."""
    def cut(points, inside, meet):
        out = []
        for index, point in enumerate(points):
            previous = points[index - 1]
            if inside(point):
                if not inside(previous):
                    out.append(meet(previous, point))
                out.append(point)
            elif inside(previous):
                out.append(meet(previous, point))
        return out

    def at_x(edge):
        return lambda p, q: (edge, p[1] + (q[1] - p[1]) * (edge - p[0]) / (q[0] - p[0]))

    def at_y(edge):
        return lambda p, q: (p[0] + (q[0] - p[0]) * (edge - p[1]) / (q[1] - p[1]), edge)

    for inside, meet in ((lambda p: p[0] >= x0, at_x(x0)), (lambda p: p[0] <= x1, at_x(x1)),
                         (lambda p: p[1] >= y0, at_y(y0)), (lambda p: p[1] <= y1, at_y(y1))):
        points = cut(points, inside, meet)
        if not points:
            return []
    return [(round(px, 2), round(py, 2)) for px, py in points]

