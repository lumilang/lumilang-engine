# @req UI-137
"""One generated case judged: the invariants lumilang/test_shadow_torture.py lists, each a method that records what failed as (invariant, message)."""
import json
import subprocess
import time

import generate
import overlap
from runner import differing, node_box


def shadow_keys(doc):
    """The one class's shadow keys when the document has exactly one that states any, else {}: the reach is judged on that."""
    owners = []

    def walk(value):
        if isinstance(value, dict):
            if any(str(key).startswith("shadow_") for key in value):
                owners.append(value)
            for item in value.values():
                walk(item)
        elif isinstance(value, list):
            for item in value:
                walk(item)
    walk(doc)
    return {key: value for key, value in owners[0].items() if key.startswith("shadow_")} if len(owners) == 1 else {}


def node_type(doc):
    """The type of the node of id `s`."""
    stack = [doc["root"]]
    while stack:
        node = stack.pop()
        if isinstance(node, dict):
            if node.get("id") == "s":
                return node.get("type")
            stack.extend(node.get("children", []))
    return None


def held(keys, key):
    """A key's whole number held to its range, as the engine holds it; 0 when it is no number."""
    value = keys.get(key, 0)
    low, high = generate.RANGES[key]
    return max(low, min(high, int(value))) if isinstance(value, (int, float)) and not isinstance(value, bool) else 0


def declared_reach(keys):
    """How far past its node a shadow may paint: the engine's own ask (shadow_reach), keys held to their ranges."""
    blur = keys.get("shadow_blur", 0)
    blur = max(0, min(64, int(blur))) if isinstance(blur, (int, float)) else 64   # millimetres: held to 64 at most
    return max(abs(held(keys, "shadow_x")), abs(held(keys, "shadow_y"))) + max(held(keys, "shadow_spread"), 0) + blur + 1


def allowed_box(found, grow, kind):
    """The rectangle a shadow may change: the node grown by its reach and held to its parent; a line's or polygon's points may lie past the box by its own size."""
    left, top, right, bottom, parent, _ = found
    margin_x, margin_y = (right - left, bottom - top) if kind in ("line", "polygon", "shapes") else (0, 0)
    return (max(parent[0], left - grow - margin_x), max(parent[1], top - grow - margin_y), min(parent[2], right + grow + margin_x), min(parent[3], bottom + grow + margin_y))


class Judge:
    def __init__(self, case, session, scratch):
        self.case, self.session, self.scratch = case, session, scratch
        self.width, self.height = (int(value) for value in generate.BOARDS[case.board][0].split("x"))
        self.fails = []
        self.report = {"name": case.name, "axis": case.axis, "board": case.board, "failures": self.fails, "seconds": 0.0}
        self.source = scratch / f"{case.name}.lumi.json"
        self.source.write_text(json.dumps(case.doc))
        self.twin = scratch / f"{case.name}.plain.lumi.json"
        self.twin.write_text(json.dumps(case.unshadowed or generate.plain(case.doc)))
        self.states = None
        if case.states:
            self.states = scratch / f"{case.name}.states.json"
            self.states.write_text(json.dumps(case.states))

    def fail(self, invariant, message):
        self.fails.append((invariant, message))

    def render(self, name, *arguments, document=None, state="own", dump=False):
        """One render of the case's document (or `document`) under its own state steps unless another is named."""
        return self.session.render(document or self.source, self.case.board, f"{self.case.name}.{name}", *arguments, *self.case.harness,
                                   state=self.states if state == "own" else state, pool=self.case.pool, dump=dump)

    def judge(self):
        started = time.monotonic()
        check = self.session.lumilangcheck(self.source, self.case.board)
        self.report["lumilangcheck"] = "accepted" if check["accepted"] else "refused"
        if check.get("hang"):
            self.fail("RUN", "lumilangcheck gave no answer (hang or a dead server): its verdict below is not one")
        if not check["accepted"]:
            self.report["lumilangcheck_says"] = [message for _, message in check.get("findings", [])][:3]
        self.table(check)
        whole = self.render("whole", dump=True)
        self.report["engine"] = whole.kind
        self.report["engine_said"] = [line for line in whole.text.splitlines() if line.startswith(("W (", "E ("))][:3]
        if whole.crash:
            self.crashed(whole)
        elif whole.rgb is None:
            self.refused(check, whole)
        else:
            self.verdicts(check, whole)
            self.bands(whole)
            bare = self.unshadowed(whole)
            self.reach(whole, bare)
            self.steps()
            self.ticks()
            self.symmetry(whole)
            self.mono(whole)
            self.blend(whole)
        self.report["seconds"] = round(time.monotonic() - started, 2)
        return self.report

    def table(self, check):
        """TABLE: lumilangcheck's key table refuses none of a judged document's own node keys, so what it refuses is the shadow's keys alone; a case that states a key its kind never reads fails here, named."""
        found = [message for rule, message in check.get("findings", []) if rule in ("kind-key", "patch-key")]
        if self.case.check and found:
            self.fail("TABLE", f"the case states a key its kind never reads (kind-keys.json): {'; '.join(found[:3])}")

    def crashed(self, whole):
        same = self.render("plain", document=self.twin).crash
        self.report["crash_without_shadow"] = bool(same)
        self.fail("RUN", f"{whole.crash}{' (the same without the shadow keys)' if same else ''}: {whole.text.strip()[-300:] or whole.code}")

    def refused(self, check, whole):
        self.report["result"] = (whole.verdict or {}).get("result", f"exit {whole.code}")
        if check["accepted"] and self.case.check:
            self.fail("DRIFT", f"lumilangcheck accepts it and the engine refuses it: {self.report['result']}")

    def verdicts(self, check, whole):
        """DRIFT: what lumilangcheck accepts draws whole and holds nothing. RANGE: it accepts what the ranges and forms allow. SILENT: what it refuses, the engine takes with a word."""
        if not self.case.check:
            return
        accepted = check["accepted"]
        if accepted and whole.kind == "hold":
            self.fail("DRIFT", f"lumilangcheck accepts it and the engine holds or drops part of it: {self.report['engine_said']}")
        if accepted != self.case.accept:
            self.fail("RANGE", f"lumilangcheck {'accepts' if accepted else 'refuses'} a document that should be {'accepted' if self.case.accept else 'refused'} {self.report.get('lumilangcheck_says', [])}")
        if not accepted and whole.kind == "draw" and not self.report["engine_said"] and not self.case.quiet:
            self.fail("SILENT", "lumilangcheck refuses it and the engine draws it without a word")

    def bands(self, whole):
        """BANDS: the same bytes in every draw buffer, unless the document without its shadow already differs."""
        for lines in self.case.bands:
            banded = self.render(f"band{lines}", "--band", str(lines))
            if banded.crash:
                self.fail("RUN", f"band {lines}: {banded.crash}: {banded.text.strip()[-200:]}")
            elif banded.rgb != whole.rgb:
                self.band_differs(whole, banded, lines)

    def band_differs(self, whole, banded, lines):
        count, box = differing(banded.rgb, whole.rgb, self.width, self.height) if banded.rgb else (-1, None)
        bare, bare_banded = self.render("bare", document=self.twin), self.render(f"bare{lines}", "--band", str(lines), document=self.twin)
        if bare.rgb is not None and bare.rgb != bare_banded.rgb:
            self.report.setdefault("bands_without_shadow", []).append(lines)
        else:
            self.fail("BANDS", f"a draw buffer of {lines} lines differs from the whole draw in {count} px, within {box}")

    def unshadowed(self, whole):
        """PLAIN and UB: the picture against the document without its shadow, and what undefined behaviour only the shadow's keys reach."""
        bare = self.render("plain", document=self.twin)
        if bare.crash:
            self.report["plain_crash"] = bare.crash
        ours = [site for site in whole.undefined if site not in bare.undefined]
        self.report["undefined"], self.report["undefined_without_shadow"] = ours, bare.undefined
        for site in ours:
            self.fail("UB", f"undefined behaviour the shadow's keys add: {site}")
        if bare.rgb is not None:
            count, box = differing(bare.rgb, whole.rgb, self.width, self.height)
            self.report["pixels_changed"], self.report["changed_within"] = count, box
            self.plain(count, box)
        return bare

    def plain(self, count, box):
        if self.case.unshadowed is not None and count:
            self.fail("PLAIN", f"the picture differs from its unshadowed twin in {count} px, within {box}")
        if self.case.visible is True and not count:
            self.fail("PLAIN", "the shadow draws nothing where it should show")
        if self.case.visible is False and count:
            self.fail("PLAIN", f"the shadow draws where it should not: {count} px within {box}")

    def reach(self, whole, bare):
        """REACH: no pixel changes past the declared reach and the parent's box. KNOCK: a translucent node shows the page, not its own shadow."""
        dump = self.scratch / f"{self.case.name}.whole.dump.json"
        found = node_box(dump, "s") if dump.exists() else None
        keys = shadow_keys(self.case.doc)
        box = self.report.get("changed_within")
        if not (self.case.reach and found and keys and box and not self.case.states):
            return
        allowed = allowed_box(found, declared_reach(keys), node_type(self.case.doc))
        if box[0] < allowed[0] or box[1] < allowed[1] or box[2] > allowed[2] or box[3] > allowed[3]:
            self.fail("REACH", f"the picture changes within {box}, past the reach {allowed} (node {found[:4]}, parent {found[4]})")
        if self.case.translucent and bare.rgb is not None:
            self.knock(found, whole, bare)

    def knock(self, found, whole, bare):
        left, top, right, bottom = found[:4]
        radius = min(int(self.case.doc["classes"]["f"].get("border_radius", 0) or 0), (right - left + 1) // 2, (bottom - top + 1) // 2)
        inside = 0
        for y in range(max(top + 3, 0), min(bottom - 3, self.height - 1) + 1):
            for x in range(max(left + 3, 0), min(right - 3, self.width - 1) + 1):
                if top + radius <= y <= bottom - radius or left + radius <= x <= right - radius:   # the cross the rounded corners leave
                    at = (y * self.width + x) * 3
                    inside += bare.rgb[at:at + 3] != whole.rgb[at:at + 3]
        if inside:
            self.fail("KNOCK", f"{inside} px under a translucent node's own box show its shadow")

    def steps(self):
        """STEPS: a patched sequence is the frame built fresh, at every step asked, and a removed shadow leaves nothing."""
        states = self.case.states
        if not states:
            return
        walked = fresh = None
        for last in (range(1, len(states) + 1) if self.case.steps_each else [len(states)]):
            sequence, fresh = self.scratch / f"{self.case.name}.seq{last}.json", self.scratch / f"{self.case.name}.fresh{last}.json"
            sequence.write_text(json.dumps(states[:last]))
            fresh.write_text(json.dumps(states[last - 1]))
            walked, built = self.render(f"walk{last}", state=sequence), self.render(f"built{last}", state=fresh)
            for result in (walked, built):
                if result.crash:
                    self.fail("RUN", f"step {last}: {result.crash}: {result.text.strip()[-200:]}")
            if walked.rgb is not None and built.rgb is not None and walked.rgb != built.rgb:
                count, box = differing(walked.rgb, built.rgb, self.width, self.height)
                self.fail("STEPS", f"{last} steps in is not the frame built fresh: {count} px within {box}")
        if self.case.unshadowed is not None and walked.rgb is not None:
            self.removed(walked, fresh)

    def blend(self, whole):
        """BLEND: the picture equals the one composited from the kernel's alpha planes and the draw order, within the case's tolerance (overlap.py)."""
        if not self.case.scene:
            return
        dump = self.scratch / f"{self.case.name}.whole.dump.json"
        if not dump.exists():
            self.fail("BLEND", "the render wrote no tree, so the scene is not judged")
            return
        try:
            self.blend_against(whole, dump)
        except (RuntimeError, ValueError, KeyError, OSError, subprocess.TimeoutExpired) as error:
            self.fail("BLEND", f"the reference could not be built: {error}")

    def blend_against(self, whole, dump):
        boxes = overlap.boxes_of(self.case.scene, dump)
        if any(entry["id"] not in boxes for entry in self.case.scene):
            self.fail("BLEND", "a node of the scene is not in the render's tree")
            return
        reference, unsure = overlap.composite(self.case.scene, boxes, self.width, self.height, self.scratch)
        largest, differing_px, compared = overlap.compare(whole.rgb, reference, unsure, self.width, self.height)
        self.report["blend"] = {"max": largest, "px": differing_px, "compared": compared, "unsure": len(unsure)}
        if largest > self.case.blend_tolerance:
            self.fail("BLEND", f"the picture differs from the composited reference by up to {largest} levels in {differing_px} of {compared} px (tolerance {self.case.blend_tolerance})")
        if self.case.order_matters:
            backwards, _ = overlap.composite(self.case.scene[::-1], boxes, self.width, self.height, self.scratch)
            if backwards == reference:
                self.fail("BLEND", "the reference composed in the reverse draw order is the same picture: it cannot tell the order")
            self.report["blend"]["reverse_max"] = overlap.compare(whole.rgb, backwards, unsure, self.width, self.height)[0]

    def removed(self, walked, fresh):
        bare = self.render("plainlast", document=self.twin, state=fresh)
        if bare.rgb is not None and bare.rgb != walked.rgb:
            count, box = differing(bare.rgb, walked.rgb, self.width, self.height)
            self.fail("PLAIN", f"the last step leaves {count} px of a removed shadow, within {box}")

    def ticks(self):
        """TICKS: the clock moving it, drawn whole and in draw buffers."""
        for tick in self.case.ticks:
            first = self.render(f"t{tick}", "--tick", str(tick))
            if first.crash:
                self.fail("RUN", f"tick {tick}: {first.crash}: {first.text.strip()[-200:]}")
            for lines in self.case.bands:
                second = self.render(f"t{tick}b{lines}", "--tick", str(tick), "--band", str(lines))
                if second.rgb is not None and first.rgb is not None and second.rgb != first.rgb:
                    self.fail("TICKS", f"at tick {tick} a draw buffer of {lines} lines differs from the whole draw")

    def symmetry(self, whole):
        """SYMMETRY: a centred shape with no offset is its own mirror image across and down, and a square its own transpose."""
        if self.case.axis != "symmetry":
            return
        width, height = self.width, self.height
        rows = [whole.rgb[row * width * 3:(row + 1) * width * 3] for row in range(height)]
        if rows != [b"".join(row[at:at + 3] for at in range(width * 3 - 3, -1, -3)) for row in rows]:
            self.fail("SYMMETRY", "the picture is not its own mirror image across")
        if rows != rows[::-1]:
            self.fail("SYMMETRY", "the picture is not its own mirror image down")
        node = self.case.doc["root"]["children"][0]
        if width == height and node["width"] == node["height"]:
            if rows != [b"".join(rows[row][column * 3:column * 3 + 3] for row in range(height)) for column in range(width)]:
                self.fail("SYMMETRY", "a square shadow on a square board is not its own transpose")

    def mono(self, whole):
        """MONO: a 1-bit render holds two inks."""
        if self.case.board == "mono":
            inks = {whole.rgb[at:at + 3] for at in range(0, len(whole.rgb), 3)}
            self.report["inks"] = len(inks)
            if len(inks) > 2:
                self.fail("MONO", f"a 1-bit render holds {len(inks)} colours")
