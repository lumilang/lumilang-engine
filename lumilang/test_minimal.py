#!/usr/bin/env python3
"""The engine with every optional part out draws its document as the full engine does. @req UI-208 @req MEA-22

    python3 lumilang/test_minimal.py [--pictures DIR]

Builds the host render harness twice, with every part (lumilang/render_harness/build.py) and with none (--minimal:
LUMILANG_MINIMAL, lumilang/engine/lumilang_parts.h), and fails unless both draw lumilang/minimal/minimal.lumi.json byte for byte the
same at rest, with a button pressed and after a tap, the tap changes pixels, and the build without the parts refuses a
document of each part by name (part:<x> or kind:<x>), and a theme other than its baked default, while the full one
draws them, then draws the next document, draws a look's scale unscaled (LUMILANG_LOOK_SCALE), and refuses a direct
display with two buffers (LUMILANG_DIRECT_DISPLAY), on which the full engine draws a tap as on one buffer. The minimal engine refuses keys as part:focus.
A third build keeps the bar, the arc and a drag without a slider, a toggle or a drag's own parts (--minimal-controls): it
draws a bar, an arc and an `x` drag as the full engine does, and refuses a slider and a toggle by kind and a bound arc, an
`angle` part, a fling, a spring, a threshold and a part's ease by name (part:drag-polar, part:drag-fling, ...).
A fourth build keeps text input, fills, shadows and the faces without their own parts (--minimal-inputs-paint): it draws a text and a pin field
and the keyboard a tap opens as the full engine does, and refuses a document of each part it leaves out by name, also where the
part is first met after the build, at a later state: a record shown, a class picked. It keeps ease, timed and math, so only the
parts it leaves out refuse there.
A fifth build keeps `image` and the grid without the image's own parts (--minimal-icons): it draws an icon at its own size and one placed by a fit of
none as the full engine does, and refuses a link, an icon scaled to its box, one a grid stretches over its cell and one a look turns by name (part:pictures,
part:image-transform).
A sixth build keeps one face (LUMILANG_FACE_TITLE_22): its role and the larger ones draw it, every smaller role hearth_caption_12
as the minimal engine, and the tree dump names the face drawn; the engine's face objects name LVGL's Montserrat 14 only where
display or numeral keeps it, e-paper included, and a face switch that cannot hold does not compile.
A seventh build keeps shapes without its own parts (--minimal-shapes): it draws a group and a line as the full engine does, and
refuses a route, a flow, a path and a group's label by name (part:routes, part:flows, part:paths, part:shape-text). An
eighth keeps shapes as groups of boxes alone (--minimal-boxes): it draws boxes and their repeat as the full engine does, and
refuses a line or polygon in a group or a repeat (part:lines), also when shown after the build, and alone (kind:line,
kind:polygon); it has ramps without the fill keys, draws a `gradient-to` ramp across and down, rounded and on a group's box, as the
full engine does, and refuses a fill key (part:fill-keys) and a shapes light (part:fill-glow). The minimal engine keeping GROUP_BOXES
draws a group of boxes and their repeat as boxes (no shapes part), as the full engine draws the group, and refuses a group holding a
line or stating a `binding` or a border, or a box the box layout reads otherwise, as kind:shapes. --pictures
holds each PNG of DIR (the screen the minimal program printed under QEMU after its tap, as the measuring tool saves it)
to the full engine's render of that state. The full engine with every part of a 3D scene out (--scene-out) refuses a
scene's lying label, shadow, lead, press on its items and turn by name (part:scene-<x>), and draws a fixed scene as the
full engine does.
"""
import argparse
import base64
import importlib.util
import re
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).absolute().parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import pngread  # noqa: E402

DOCUMENT = ROOT / "lumilang" / "minimal" / "minimal.lumi.json"
STATE = ROOT / "lumilang" / "minimal" / "minimal.state.json"
WIDTH = HEIGHT = 480


class Refused(Exception):
    pass


SUBPARTS = {   # one document per part of text input, fills and shadows the minimal engine with them leaves out, refused as part:<x>
    "input-select": '{"type":"input","id":"pick","kind":"select","options":["a","b"]}',
    "input-multiselect": '{"type":"input","id":"picks","kind":"multiselect","options":["a","b"]}',
    "input-segmented": '{"type":"input","id":"side","kind":"segmented","options":["a","b"]}',
    "input-number": '{"type":"input","id":"amount","kind":"number"}',
    "input-patterns": '{"type":"input","id":"mail","pattern":"email"}',
    "fill-radial": '{"type":"box","id":"sun","class":"radial","width":"20mm","height":"20mm"}',
    "fill-grain": '{"type":"box","id":"sand","class":"grain","width":"20mm","height":"20mm"}',
    "fill-glow": '{"type":"box","id":"lamp","class":"glow","width":"20mm","height":"20mm"}',
}
SUBPART_CLASSES = ('{"radial":{"background-color":"accent","gradient-to":"surface","gradient-shape":"radial"},'
                   '"grain":{"background-color":"accent","gradient-to":"surface","fill-grain":8},'
                   '"glow":{"background-color":"accent","fill-glow":60},'
                   '"dusk":{"radius":"2mm","background-color":"accent","gradient-via":"surface-2","gradient-to":"surface","fill-dither":true,'
                   '"shadow-y":4,"shadow-blur":8}}')
LATE = {   # a part first met after the build, at a state the sequence moves to: a record shown, a class picked
    "fill-radial": '{"type":"box","id":"late","class":"{count > 1 ? \'radial\' : \'dusk\'}","width":"20mm","height":"20mm"}',
    "fill-grain": '{"type":"box","id":"late","class":"grain","hidden":"{count < 1}","width":"20mm","height":"20mm"}',
    "fill-glow": '{"type":"box","id":"late","class":"{count > 1 ? \'glow\' : \'dusk\'}","width":"20mm","height":"20mm"}',
    "input-select": '{"type":"input","id":"late","kind":"select","options":["a","b"],"hidden":"{count < 1}"}',
}
SUBPARTS_KEPT = ('{"type":"input","id":"name","placeholder":"Name","value":"Ada"},'
                 '{"type":"input","id":"code","kind":"pin","placeholder":"PIN"},'
                 '{"type":"box","id":"dusk","class":"dusk","width":"fill","height":"12mm"}')


def harness(variant="", keep=()):
    """The host render harness, built: the full engine's, the minimal one's ("minimal", keeping the parts `keep` names) or the minimal one with controls ("minimal-controls"), icons ("minimal-icons") or shapes ("minimal-shapes", "minimal-boxes")."""
    command = [sys.executable, str(ROOT / "lumilang" / "render_harness" / "build.py")] + ([f"--{variant}"] if variant else []) + (["--keep", *keep] if keep else [])
    if subprocess.run(command, stdout=subprocess.DEVNULL).returncode:
        raise Refused("the render harness did not build: " + " ".join(command))
    name = "render_harness-" + variant + "".join("-" + part.lower() for part in keep) if variant else "render_harness"
    return ROOT / "lumilang" / "render_harness" / "build" / name


def render(binary, document, state, out, *extra):
    command = [str(binary), "--doc", str(document), "--size", f"{WIDTH}x{HEIGHT}", "--dpi", "150", "--out", str(out), *extra]
    command += ["--state", str(state)] if state else []
    shown = subprocess.run(command, capture_output=True, text=True)
    return shown.returncode, shown.stderr


REFUSED = {   # one document per part the minimal engine leaves out and refuses by name
    "shapes": '{"type":"shapes","id":"group","width":"20mm","height":"20mm","children":[{"type":"line","points":[[0,0],[10,10]]}]}',
    "line": '{"type":"line","id":"stroke","points":[[0,0],[10,10]]}',
    "polygon": '{"type":"polygon","id":"wedge","points":[[0,0],[100,0],[50,100]]}',
    "slider": '{"type":"slider","id":"level","value":{"$":"count","min":0,"max":10}}',
    "bar": '{"type":"bar","id":"meter","value":{"$":"count","min":0,"max":10}}',
    "arc": '{"type":"arc","id":"ring","value":{"$":"count","min":0,"max":10}}',
    "toggle": '{"type":"toggle","id":"switch"}',
    "input": '{"type":"input","id":"field"}',
    "image": '{"type":"image","id":"picture","src":"mdi:home"}',
    "drag": '{"type":"box","id":"handle","width":"10mm","height":"10mm","drag":{"x":{"set":"count","min":0,"max":10}}}',
    "scroll": '{"type":"col","id":"pane","height":"10mm","scroll":"y","children":[{"type":"label","text":"a"},{"type":"label","text":"b"}]}',
    "lists": '{"type":"col","id":"rows","each":{"$":"rows"},"children":[{"type":"label","text":"row"}]}',
    "timed": '{"type":"box","id":"pulse","width":"10mm","height":"10mm","while":[{"state":"{count > 1}","repeat":-1,"duration":500,"background-opacity":24}]}',
    "ease": '{"type":"box","id":"grow","height":"10mm","width":{"$":"count","ease":"follow"}}',
    "grid": '{"type":"row","id":"cells","columns":2,"children":[{"type":"label","text":"a"},{"type":"label","text":"b"}]}',
    "math": '{"type":"label","id":"root","text":"{sqrt(count)}"}',
    "color-values": '{"type":"box","id":"root","width":"10mm","height":"10mm","style":{"background-color":"{mix(#081021, #6fb4e8, count / 10)}"}}',
}
REFUSED_BESIDE_ROOT = {   # a part a document states beside its root: the members after "lumilang" and "id"
    "components": '"components":{"chip":{"root":{"type":"label","text":"chip"}}},"root":{"type":"col","children":[{"type":"chip","id":"one"}]}',
    "layers": '"layers":[{"id":"sheet","anchor":"bottom","dismiss":"tap-outside","root":{"type":"col","children":[{"type":"label","text":"sheet"}]}}],"root":{"type":"col","children":[]}',
    "globals": '"globals":{"g.time.hour":12},"root":{"type":"col","children":[{"type":"label","id":"hour","text":"{g.time.hour}"}]}',
}

SCENE_CAMERA = '"camera":{"angle":30,"pitch":30,"scale":[3,4],"at":[50,60],"light":[-0.3,0.55,0.78],"levels":[0.3,0.6],"shadow":0.5}'
SCENE_BLOCK = '"type":"cuboid","id":"block","class":"wall","position":[0,0,0],"size":[8,6,4]'


def scene(children, camera=SCENE_CAMERA):
    """A 3D scene of `children`."""
    return '{"type":"shapes","id":"scene","width":"40mm","height":"40mm",' + camera + ',"children":[' + children + "]}"


SCENE_REFUSED = {   # one document per part of a 3D scene, which a build without it refuses by name
    "scene-text": scene("{" + SCENE_BLOCK + ',"children":[{"type":"label","text":"A","lie":true,"on-face":1}]}'),
    "scene-shadows": scene("{" + SCENE_BLOCK + ',"cast":true}'),
    "scene-leads": scene('{"type":"polyline","id":"pin","points":[[0,0,0],[0,0,6]],"lead":[[10,20],[90,20]]}'),
    "scene-press": '{"type":"box","id":"tap","width":"40mm","height":"40mm","hit-items":"block","on":{"tap":{"set":{"count":"{count + 1}"}}},'
                   '"children":[' + scene("{" + SCENE_BLOCK + "}") + "]}",
    "scene-turn": scene("{" + SCENE_BLOCK + "}", SCENE_CAMERA.replace('"angle":30', '"angle":"{count * 10}"')),
}
SCENE_FIXED = scene("{" + SCENE_BLOCK + '},{"type":"face","id":"tri","points":[[0,0,4],[4,0,4],[0,4,4]]},'
                    '{"type":"box","id":"chip","position":[0,0,6],"width":20,"height":10}')


SHAPE_PARTS = {   # one document per part of shapes the minimal engine with shapes leaves out, refused as part:<x>
    "routes": '{"type":"box","id":"from","width":"5mm","height":"5mm"},{"type":"box","id":"to","width":"5mm","height":"5mm"},'
              '{"type":"line","id":"wire","route":{"from":"from","to":"to"}}',
    "flows": '{"type":"line","id":"stream","points":[[0,0],[200,0]],"motion":{"kind":"flow","count":3}}',
    "paths": '{"type":"shapes","id":"icon","width":"20mm","height":"20mm","children":[{"type":"path","width":"10mm","height":"10mm",'
             '"view":[0,0,24,24],"d":"M2 2L22 2 22 22Z"}]}',
    "shape-text": '{"type":"shapes","id":"dial","width":"20mm","height":"20mm","children":[{"type":"label","text":"4","at":[10,10]}]}',
}
SHAPES_KEPT = ('{"type":"shapes","id":"group","width":"40mm","height":"20mm","children":[{"type":"box","at":[0,0],"width":30,"height":20},'
               '{"type":"line","points":[[0,0],[120,60]]},{"type":"polygon","points":[[60,0],[100,0],[80,40]]}]},'
               '{"type":"line","id":"stroke","points":[[0,0],[200,30]]}')

LINES_REFUSED = {   # what the minimal engine with groups of boxes alone refuses, and the name it gives
    "group line": ('{"type":"shapes","id":"group","width":"20mm","height":"20mm","children":[{"type":"line","points":[[0,0],[10,10]]}]}', "part:lines"),
    "repeat polygon": ('{"type":"shapes","id":"group","width":"40mm","height":"20mm","children":[{"type":"repeat","count":3,"children":'
                       '[{"type":"polygon","points":[["{i * 20}",0],["{i * 20 + 10}",0],["{i * 20}",10]]}]}]}', "part:lines"),
    "shown later": ('{"type":"button","id":"plus","text":"Plus","on":{"tap":{"set":{"count":"{count + 10}"}}}},{"type":"shapes","id":"later",'
                    '"hidden":"{count < 10}","width":"20mm","height":"20mm","children":[{"type":"polygon","points":[[0,0],[10,0],[0,10]]}]}', "part:lines"),
    "line": ('{"type":"line","id":"stroke","points":[[0,0],[10,10]]}', "kind:line"),
    "polygon": ('{"type":"polygon","id":"wedge","points":[[0,0],[100,0],[50,100]]}', "kind:polygon"),
    "fill key": ('{"type":"box","id":"dusk","class":"via","width":"20mm","height":"8mm"}', "part:fill-keys"),
    "shapes light": ('{"type":"shapes","id":"lamp","width":"20mm","height":"20mm","children":[{"type":"box","class":"lamp","at":[0,0],"width":60,"height":60}]}',
                     "part:fill-glow"),
}
BOXES_KEPT = ('{"type":"shapes","id":"bars","width":"40mm","height":"20mm","children":[{"type":"box","at":[0,0],"width":30,"height":20,'
              '"class":"dusk"},{"type":"box","at":[40,0],"width":60,"height":20,"class":"ramp"},'
              '{"type":"repeat","count":4,"children":[{"type":"box","at":["{i * 24}",30],"width":20,"height":"{10 + i * 6}"}]}]},'
              '{"type":"box","id":"warm","class":"ramp","width":"fill","height":"8mm"},{"type":"box","id":"fall","class":"down","width":"20mm","height":"12mm"}')
BOX_CLASSES = ('{"dusk":{"background-color":"#406080"},"ramp":{"background-color":"#ffa757","gradient-to":"#dbe8ff","border-radius":"1mm"},'
               '"down":{"background-color":"accent","gradient-to":"surface","gradient-direction":"to-bottom","border-radius":"2mm","background-opacity":70},'
               '"via":{"background-color":"accent","gradient-via":"surface-2","gradient-to":"surface"},"lamp":{"background-color":"accent","fill-glow":60}}')


def box_part_failures(full, boxes, scratch):
    """The minimal engine with groups of boxes alone and ramps without the fill keys: boxes, their repeat and `gradient-to` ramps drawn
    as the full engine draws them, and a line or polygon refused by name, in a group or a repeat, shown after the build, and alone, a fill
    key and a shapes light by their part, which the full engine draws."""
    failures = []
    for part, (nodes, reason) in dict(LINES_REFUSED, kept=(BOXES_KEPT, None)).items():
        document = scratch / f"box-{part.replace(' ', '-')}.lumi.json"
        document.write_text('{"lumilang":1,"id":"boxes","classes":' + BOX_CLASSES + ',"root":{"type":"col","children":[' + nodes + ']}}')
        tap = ("--tap", "plus@100", "--tick", "300") if "later" in part else ()
        drawn = {label: render(binary, document, STATE, scratch / f"box-{label}.png", *tap) for label, binary in (("full", full), ("boxes", boxes))}
        if drawn["full"][0]:
            failures.append(f"boxes: the full engine refused the {part} document: {drawn['full'][1].strip()[-200:]}")
        elif reason is None:
            if drawn["boxes"][0] or (scratch / "box-full.png").read_bytes() != (scratch / "box-boxes.png").read_bytes():
                failures.append(f"boxes: the minimal engine with groups of boxes draws boxes and their repeat other than the full engine: {drawn['boxes'][1].strip()[-200:]}")
        elif reason not in drawn["boxes"][1]:   # shown later: the log line names it, as the records' reasons do at a build
            failures.append(f"boxes: the minimal engine with groups of boxes does not name {reason} for the {part} document: {drawn['boxes'][1].strip()[-200:]}")
    return failures


GROUP_BOXES = ('{"type":"box","id":"plus","width":"10mm","height":"10mm","on":{"tap":{"set":{"count":"{count + 1}"}}}},{"type":"shapes","id":"dots",'
               '"width":"40mm","height":"20mm","children":[{"type":"box","width":"10%","class":"dusk"},{"type":"repeat","count":4,"children":'
               '[{"type":"box","class":["dusk","{i < count ? \'lit\' : \'\'}"],"width":"8%","height":"{(i + count - 2) * 15 * 1%}","at":{"x":"{i * 20 + 30}","y":50}}]}]}')
GROUPS_REFUSED = {   # a group the minimal engine does not draw as boxes: a line, a `binding`, a border, a box key or side the box layout reads its own way
    "line": '{"type":"shapes","id":"group","width":"20mm","height":"20mm","children":[{"type":"box","width":"50%"},{"type":"line","points":[[0,0],[10,10]]}]}',
    "binding": '{"type":"shapes","id":"group","width":"20mm","height":"20mm","binding":{"x":{"$":"count"}},"children":[{"type":"box","width":"50%","at":["{x}",50]}]}',
    "border": '{"type":"shapes","id":"group","width":"20mm","height":"20mm","style":{"border-width":3},"children":[{"type":"box","width":"50%","at":[0,0]}]}',
    "min-height": '{"type":"shapes","id":"group","width":"20mm","height":"20mm","children":[{"type":"box","width":"10%","height":"10%","min-height":"60%"}]}',
    "side past 100 %": '{"type":"shapes","id":"group","width":"20mm","height":"20mm","children":[{"type":"box","width":"30%","height":"140%"}]}',
}


def group_box_failures(full, plain, minimal, scratch):
    """The minimal engine keeping GROUP_BOXES (no shapes part) draws a group of boxes and their repeat as the full engine does, sized and
    placed as the group places them, at rest and after a tap that picks a class and grows a box; it refuses a group
    holding a line, stating a `binding` or a border, or a box stating a min- side or a percent past 100, as kind:shapes, and the plain minimal engine refuses every group so."""
    failures = []
    document = scratch / "group-boxes.lumi.json"
    document.write_text('{"lumilang":1,"id":"dots","classes":{"dusk":{"background-color":"#406080"},"lit":{"background-color":"#e0a020",'
                        '"border-radius":"1mm"}},"root":{"type":"col","children":[' + GROUP_BOXES + ']}}')
    for label, extra in (("rest", ()), ("tapped", ("--tap", "plus@100", "--tick", "300"))):
        drawn = [render(binary, document, STATE, scratch / f"group-{label}-{name}.png", *extra) for name, binary in (("full", full), ("minimal", minimal))]
        if drawn[0][0] or drawn[1][0] or (scratch / f"group-{label}-full.png").read_bytes() != (scratch / f"group-{label}-minimal.png").read_bytes():
            failures.append(f"groups: the minimal engine draws a group of boxes {label} other than the full engine: {drawn[1][1].strip()[-200:]}")
    refused = render(plain, document, STATE, scratch / "group-plain.png")
    if not refused[0] or '"kind:shapes"' not in refused[1]:
        failures.append(f"groups: the minimal engine without GROUP_BOXES does not refuse a group of boxes as kind:shapes: {refused[1].strip()[-200:]}")
    for part, nodes in GROUPS_REFUSED.items():
        document = scratch / f"group-{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"group","root":{"type":"col","children":[' + nodes + ']}}')
        drawn = [render(binary, document, STATE, scratch / f"group-{part}.png") for binary in (full, minimal)]
        if drawn[0][0] or not drawn[1][0] or '"kind:shapes"' not in drawn[1][1]:
            failures.append(f"groups: a group with a {part} is not drawn by the full engine and refused as kind:shapes by the minimal one: {drawn[1][1].strip()[-200:]}")
    return failures


def shape_part_failures(full, shapes, scratch):
    """The minimal engine with shapes: a group of a box, a line and a polygon and a lone line drawn as the full engine
    draws them, and a document of each part of shapes it leaves out refused by name, which the full engine draws."""
    failures = []
    for part, nodes in dict(SHAPE_PARTS, kept=SHAPES_KEPT).items():
        document = scratch / f"shape-{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"shape","root":{"type":"col","children":[' + nodes + ']}}')
        drawn = {label: render(binary, document, STATE, scratch / f"shape-{part}-{label}.png") for label, binary in (("full", full), ("shapes", shapes))}
        if drawn["full"][0]:
            failures.append(f"{part}: the full engine refuses the check's own document: {drawn['full'][1].strip()[-200:]}")
        elif part == "kept":
            if drawn["shapes"][0] or (scratch / "shape-kept-full.png").read_bytes() != (scratch / "shape-kept-shapes.png").read_bytes():
                failures.append(f"shapes: the minimal engine with shapes draws a group of a box, a line and a polygon other than the full engine: {drawn['shapes'][1].strip()[-200:]}")
        elif not drawn["shapes"][0]:
            failures.append(f"{part}: the minimal engine with shapes drew a document that needs a part it leaves out")
        elif f'"part:{part}"' not in drawn["shapes"][1]:
            failures.append(f"{part}: the minimal engine with shapes does not name part:{part}: {drawn['shapes'][1].strip()[-200:]}")
    return failures


CONTROL_PARTS = (   # one document per control or part of a drag the minimal engine with controls leaves out, and the name it is refused by
    ("kind:slider", '{"type":"slider","id":"level","value":{"$":"count","min":0,"max":10}}'),
    ("kind:toggle", '{"type":"toggle","id":"switch"}'),
    ("part:drag-polar", '{"type":"box","id":"knob","width":"20mm","height":"20mm","drag":{"angle":{"set":"count","min":0,"max":10}}}'),
    ("part:drag-polar", '{"type":"arc","id":"ring","width":"18mm","height":"18mm","bind":{"$":"count","min":0,"max":10}}'),
    ("part:drag-fling", '{"type":"box","id":"wheel","width":"20mm","height":"10mm","drag":{"x":{"set":"count","min":0,"max":10},"release":"fling"}}'),
    ("part:drag-spring", '{"type":"box","id":"fader","width":"20mm","height":"10mm","drag":{"x":{"set":"count","min":0,"max":10,"rest":0},"release":"spring"}}'),
    ("part:drag-threshold", '{"type":"box","id":"unlock","width":"20mm","height":"10mm","drag":{"x":{"set":"count","min":0,"max":10,"threshold":9}}}'),
    ("part:drag-ease", '{"type":"box","id":"eased","width":"20mm","height":"10mm","drag":{"x":{"set":"count","min":0,"max":10,"step":1,"ease":{"duration":200}}}}'),
)
CONTROLS_KEPT = ('{"type":"bar","id":"meter","value":{"$":"count","min":0,"max":10}},{"type":"arc","id":"gauge","width":"18mm","height":"18mm",'
                 '"value":{"$":"count","min":0,"max":10}},{"type":"box","id":"handle","width":"20mm","height":"10mm","drag":{"x":{"set":"count","min":0,"max":10},'
                 '"mode":"relative","pressed":"held","release":"restore"}}')


def control_part_failures(full, controls, scratch):
    """The minimal engine with controls: a bar, an arc gauge and a linear drag drawn as the full engine draws them, and a
    document of each control and each part of a drag it leaves out refused by name, which the full engine draws."""
    failures = []
    for index, (name, nodes) in enumerate(CONTROL_PARTS + (("kept", CONTROLS_KEPT),)):
        document = scratch / f"control-{index}.lumi.json"
        document.write_text('{"lumilang":1,"id":"control","root":{"type":"col","children":[' + nodes + ']}}')
        drawn = {label: render(binary, document, STATE, scratch / f"control-{index}-{label}.png") for label, binary in (("full", full), ("controls", controls))}
        if drawn["full"][0]:
            failures.append(f"{name}: the full engine refuses the check's own document: {drawn['full'][1].strip()[-200:]}")
        elif name == "kept":
            if drawn["controls"][0] or (scratch / f"control-{index}-full.png").read_bytes() != (scratch / f"control-{index}-controls.png").read_bytes():
                failures.append(f"controls: the minimal engine with controls draws a bar, an arc and a drag other than the full engine: {drawn['controls'][1].strip()[-200:]}")
        elif not drawn["controls"][0]:
            failures.append(f"{name}: the minimal engine with controls drew a document that needs a part it leaves out")
        elif f'"{name}"' not in drawn["controls"][1]:
            failures.append(f"{name}: the minimal engine with controls does not name {name}: {drawn['controls'][1].strip()[-200:]}")
    return failures


IMAGE_PARTS = {   # one document per part of `image` the minimal engine with icons leaves out, refused as part:<x>
    "pictures": '{"type":"image","id":"cover","src":"https://example.com/cover.png"}',
    "image-transform": '{"type":"image","id":"big","src":"mdi:home","width":"20mm","height":"20mm"}',
    "turned": '{"type":"image","id":"spin","src":"mdi:home","while":[{"state":"{count > 1}","rotate":90}]}',
    "stretched": '{"type":"row","id":"cells","width":"40mm","height":"20mm","columns":2,"children":[{"type":"image","id":"cell","src":"mdi:home"}]}',
}
IMAGES_KEPT = ('{"type":"image","id":"icon","src":"mdi:home","tint":"accent"},'
               '{"type":"image","id":"placed","src":"mdi:lightbulb","width":"20mm","height":"8mm","fit":"none"},'
               '{"type":"row","id":"cells","width":"40mm","columns":2,"children":[{"type":"image","id":"cell","src":"mdi:home","fit":"none"}]}')


def image_part_failures(full, icons, scratch):
    """The minimal engine with icons: an icon at its own size and one a fit of none places drawn as the full engine draws
    them, and a document of each part of `image` it leaves out refused by name, which the full engine draws."""
    failures = []
    for part, nodes in dict(IMAGE_PARTS, kept=IMAGES_KEPT).items():
        document = scratch / f"image-{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"image","root":{"type":"col","children":[' + nodes + ']}}')
        drawn = {label: render(binary, document, STATE, scratch / f"image-{part}-{label}.png") for label, binary in (("full", full), ("icons", icons))}
        named = "image-transform" if part in ("turned", "stretched") else part
        if drawn["full"][0]:
            failures.append(f"{part}: the full engine refuses the check's own document: {drawn['full'][1].strip()[-200:]}")
        elif part == "kept":
            if drawn["icons"][0] or (scratch / "image-kept-full.png").read_bytes() != (scratch / "image-kept-icons.png").read_bytes():
                failures.append(f"images: the minimal engine with icons draws an icon other than the full engine: {drawn['icons'][1].strip()[-200:]}")
        elif not drawn["icons"][0]:
            failures.append(f"{part}: the minimal engine with icons drew a document that needs a part it leaves out")
        elif f'"part:{named}"' not in drawn["icons"][1]:
            failures.append(f"{part}: the minimal engine with icons does not name part:{named}: {drawn['icons'][1].strip()[-200:]}")
    return failures


FORMAT_CODES = {"RGB565": 0x12, "RGB565A8": 0x14, "I4": 0x09}   # LVGL's colour formats


def picture_data(cf, *planes):
    """A 16 x 16 LVGL binary image in format `cf`, its left half one value and its right half another, as inline data."""
    stride = 8 if cf == FORMAT_CODES["I4"] else 32
    head = struct.pack("<BBHHHHH", 0x19, cf, 0, 16, 16, stride, 0)
    return '{"data":"' + base64.b64encode(head + b"".join(planes)).decode() + '"}'


RGB565_HALVES = (struct.pack("<H", 0xF800) * 8 + struct.pack("<H", 0x001F) * 8) * 16
PICTURE_FORMATS = {   # inline pictures by format: RGB565 is what a server sends, the rest needs LUMILANG_IMAGE_FORMATS
    "RGB565": picture_data(FORMAT_CODES["RGB565"], RGB565_HALVES),
    "RGB565A8": picture_data(FORMAT_CODES["RGB565A8"], RGB565_HALVES, bytes([0] * 8 + [255] * 8) * 16),
    "I4": picture_data(FORMAT_CODES["I4"], bytes((0, 0, 255, 255, 255, 0, 0, 255)) + bytes(56), bytes([0x00] * 4 + [0x11] * 4) * 16),
}


def picture_format_failures(full, pictured, scratch):
    """The minimal engine with pictures and no LUMILANG_IMAGE_FORMATS: an RGB565 picture drawn as the full engine draws it,
    one in RGB565A8 or I4 refused and logged, its placeholder drawn, which the full engine draws. @req UI-208"""
    failures = []
    for name, data in PICTURE_FORMATS.items():
        refused = f"format {FORMAT_CODES[name]}: refused"   # image_decode()'s log line
        document = scratch / f"format-{name}.lumi.json"
        document.write_text('{"lumilang":1,"id":"formats","root":{"type":"col","children":[{"type":"image","id":"picture","alt":"Halves","fit":"none","src":' + data + '}]}}')
        drawn = {label: render(binary, document, STATE, scratch / f"format-{name}-{label}.png") for label, binary in (("full", full), ("pictured", pictured))}
        same = not drawn["full"][0] and not drawn["pictured"][0] and \
            (scratch / f"format-{name}-full.png").read_bytes() == (scratch / f"format-{name}-pictured.png").read_bytes()
        if drawn["full"][0] or refused in drawn["full"][1]:
            failures.append(f"formats: the full engine does not draw the {name} picture: {drawn['full'][1].strip()[-200:]}")
        elif name == "RGB565" and not same:
            failures.append(f"formats: the minimal engine with pictures draws an RGB565 picture other than the full engine: {drawn['pictured'][1].strip()[-200:]}")
        elif name != "RGB565" and (same or refused not in drawn["pictured"][1]):
            failures.append(f"formats: the minimal engine with pictures draws or does not log the {name} picture it leaves out")
    return failures


def rgb565_rows(path):
    """A PNG's pixels as RGB565, row by row."""
    _, _, rows = pngread.decode_png(Path(path).read_bytes())
    return [[(row[at] >> 3) << 11 | (row[at + 1] >> 2) << 5 | row[at + 2] >> 3 for at in range(0, len(row), 3)] for row in rows]


def picture_failures(full, picture, scratch):
    """What a picture QEMU drew (the document after one tap of `plus`, at rest) differs in from the full engine's on the host."""
    state = scratch / "tapped.state.json"
    state.write_text('{"count": 5}')   # the program patches count to 4, then taps plus
    code, errors = render(full, DOCUMENT, state, scratch / "host-tapped.png")
    if code:
        return [f"the full engine's render for {picture.name} failed: {errors.strip()[-200:]}"]
    host, chip = rgb565_rows(scratch / "host-tapped.png"), rgb565_rows(picture)
    differing = sum(ours != theirs for host_row, chip_row in zip(host, chip) for ours, theirs in zip(host_row, chip_row))
    if len(host) != len(chip) or differing:
        return [f"{picture.name}: {differing} pixel(s) differ from the full engine's host render ({len(chip)} rows against {len(host)})"]
    print(f"test_minimal: {picture.name} equals the full engine's host render, {len(chip)} rows")
    return []


def picture_set_failures(full, minimal, scratch):
    """Each picture of the document the two engines draw differently, at rest, tapped and pressed."""
    failures = []
    for name, extra in (("rest", []), ("tapped", ["--tap", "plus@100", "--tick", "300"]), ("pressed", ["--press", "minus", "--tick", "100"])):
        drawn = [render(binary, DOCUMENT, STATE, scratch / f"{label}-{name}.png", *extra) for label, binary in (("full", full), ("minimal", minimal))]
        failures += [f"{label} engine, {name}: the render failed: {errors.strip()[-200:]}"
                     for label, (code, errors) in zip(("full", "minimal"), drawn) if code]
        if not any(code for code, _ in drawn) and (scratch / f"full-{name}.png").read_bytes() != (scratch / f"minimal-{name}.png").read_bytes():
            failures.append(f"{name}: the minimal engine's picture differs from the full engine's")
    if not failures and (scratch / "full-rest.png").read_bytes() == (scratch / "full-tapped.png").read_bytes():
        failures.append("the tap changed no pixel: the check would pass on an engine that ignores it")
    return failures


def subpart_failures(full, kept, scratch):
    """The minimal engine with text input, fills and shadows: a text and a pin field, at rest and with the keyboard a tap
    opened, drawn as the full engine draws them, and a document of each part it leaves out refused by name."""
    failures = []
    for part, nodes in dict(SUBPARTS, kept=SUBPARTS_KEPT).items():
        document = scratch / f"subpart-{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"subpart","classes":' + SUBPART_CLASSES + ',"root":{"type":"col","children":[' + nodes + ']}}')
        for name, extra in (("rest", []), ("tapped", ["--tap", "name@100", "--tick", "300"])) if part == "kept" else (("rest", []),):
            drawn = {label: render(binary, document, STATE, scratch / f"subpart-{part}-{name}-{label}.png", *extra)
                     for label, binary in (("full", full), ("kept", kept))}
            if drawn["full"][0]:
                failures.append(f"{part}: the full engine refuses the check's own document: {drawn['full'][1].strip()[-200:]}")
            elif part == "kept":
                pictures = [(scratch / f"subpart-kept-{name}-{label}.png").read_bytes() if not drawn[label][0] else b"" for label in ("full", "kept")]
                if drawn["kept"][0] or pictures[0] != pictures[1]:
                    failures.append(f"kept, {name}: the minimal engine with text input, fills and shadows draws other than the full engine: {drawn['kept'][1].strip()[-200:]}")
            elif not drawn["kept"][0]:
                failures.append(f"{part}: the minimal engine with text input, fills and shadows drew a document that needs a part it leaves out")
            elif f'"part:{part}"' not in drawn["kept"][1]:
                failures.append(f"{part}: the minimal engine with text input, fills and shadows does not name part:{part}: {drawn['kept'][1].strip()[-200:]}")
    sequence = scratch / "late.state.json"
    sequence.write_text('[{"count": 0}, {"count": 3}]')
    for part, nodes in LATE.items():   # met after the build: refused by name at that state, never drawn without the part
        document = scratch / f"late-{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"late","classes":' + SUBPART_CLASSES + ',"root":{"type":"col","children":[' + nodes + ']}}')
        drawn = {label: render(binary, document, sequence, scratch / f"late-{part}-{label}.png") for label, binary in (("full", full), ("kept", kept))}
        if drawn["full"][0]:
            failures.append(f"late {part}: the full engine refuses the check's own document: {drawn['full'][1].strip()[-200:]}")
        elif not drawn["kept"][0] or not re.search(rf"\bpart:{part}\b", drawn["kept"][1]):   # a rebuild's refusal is a log line
            failures.append(f"late {part}: the minimal engine with text input, fills and shadows does not refuse a part met after the build as part:{part}")
    if not failures and all((scratch / f"subpart-kept-{name}-full.png").exists() for name in ("rest", "tapped")) and \
            (scratch / "subpart-kept-rest-full.png").read_bytes() == (scratch / "subpart-kept-tapped-full.png").read_bytes():
        failures.append("the tap on the text field changed no pixel: the check would see no keyboard")
    return failures


def refusal_failures(full, minimal, scratch):
    """Each part's document the minimal engine draws, or the full engine does not."""
    failures = []
    members = {part: '"root":{"type":"col","children":[' + node + ']}' for part, node in REFUSED.items()}
    for part, member in dict(members, **REFUSED_BESIDE_ROOT).items():
        document = scratch / f"{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"refused",' + member + '}')
        code_full, errors_full = render(full, document, STATE, scratch / "refused-full.png")
        code_minimal, errors_minimal = render(minimal, document, STATE, scratch / "refused-minimal.png")
        if code_full:
            failures.append(f"{part}: the full engine refuses the check's own document: {errors_full.strip()[-200:]}")
        if not code_minimal:
            failures.append(f"{part}: the minimal engine drew a document that needs a part it leaves out")
        elif f'"kind:{part}"' not in errors_minimal and f'"part:{part}"' not in errors_minimal:
            failures.append(f"{part}: the minimal engine's refusal does not name kind:{part} or part:{part}: {errors_minimal.strip()[-200:]}")
    return failures


def after_refusal_failures(minimal, scratch):
    """A part met in a document refused for another reason stays filed for no later document: the next one draws."""
    refused = scratch / "two-reasons.lumi.json"
    refused.write_text('{"lumilang":1,"id":"refused","root":{"type":"col","children":[' + REFUSED["ease"] + "," + REFUSED["image"] + "]}}")
    script = scratch / "after-refusal.script"
    script.write_text(f"load {refused} {{}}\nload {DOCUMENT} {STATE.read_text().strip()}\n")
    shown = subprocess.run([str(minimal), "--cycle", "1", "--script", str(script), "--size", f"{WIDTH}x{HEIGHT}"], capture_output=True, text=True)
    stages = [line.split()[2] for line in (shown.stdout + shown.stderr).splitlines() if line.startswith("@@MEM cycle=1 ")]
    if shown.returncode or stages != ["stage=s0.load-ESP_ERR_NOT_SUPPORTED", "stage=s1.load"]:
        return [f"after a refused document the next one did not draw: {stages or shown.stderr.strip()[-200:]}"]
    return []


def theme_failures(full, minimal, scratch):
    """The minimal engine draws its baked theme when asked for it by name, and refuses any other (part:theme)."""
    failures = []
    code, errors = render(minimal, DOCUMENT, STATE, scratch / "minimal-default.png", "--theme", "hearth-dark")
    if code:
        failures.append(f"theme: the minimal engine refused its own default theme: {errors.strip()[-200:]}")
    elif (scratch / "minimal-default.png").read_bytes() != (scratch / "full-rest.png").read_bytes():
        failures.append("theme: the minimal engine's hearth-dark differs from the full engine's default")
    drawn = [render(binary, DOCUMENT, STATE, scratch / "other-theme.png", "--theme", "lumen-light") for binary in (full, minimal)]
    if drawn[0][0]:
        failures.append(f"theme: the full engine refuses lumen-light: {drawn[0][1].strip()[-200:]}")
    if not drawn[1][0] or "part:theme" not in drawn[1][1]:
        failures.append("theme: the minimal engine did not refuse lumen-light as part:theme")
    return failures


def unscaled_failures(full, minimal, scratch):
    """The minimal engine's press of a key whose look scales it, drawn as the full engine draws the key without the scale."""
    document = json.loads(DOCUMENT.read_text())
    document["classes"]["key"]["width"] = "20mm"   # a layer as wide as the glass does not fit the pool, and is drawn unscaled
    plain = scratch / "plain.lumi.json"
    plain.write_text(json.dumps(document))
    document["classes"]["key"]["while"][0]["scale"] = 120
    scaled = scratch / "scaled.lumi.json"
    scaled.write_text(json.dumps(document))
    press = ["--press", "minus", "--tick", "100"]
    drawn = {name: render(binary, source, STATE, scratch / f"{name}.png", *press)
             for name, binary, source in (("full-scaled", full, scaled), ("full-plain", full, plain), ("minimal-scaled", minimal, scaled))}
    failures = [f"{name}: the render failed: {errors.strip()[-200:]}" for name, (code, errors) in drawn.items() if code]
    if failures:
        return failures
    picture = {name: (scratch / f"{name}.png").read_bytes() for name in drawn}
    if picture["full-scaled"] == picture["full-plain"]:
        failures.append("the full engine drew the pressed key's scale as no scale: the check would pass on an engine that ignores it")
    if picture["minimal-scaled"] != picture["full-plain"]:
        failures.append("the minimal engine drew a look's scale other than unscaled")
    return failures


def direct_failures(full, minimal, scratch):
    """The full engine's tap on a direct display with two buffers, drawn as on one; the minimal engine refusing that display."""
    tap = ["--tap", "plus@100", "--tick", "300"]
    code, errors = render(full, DOCUMENT, STATE, scratch / "full-direct.png", "--direct", *tap)
    if code:
        return [f"full engine, direct display: the render failed: {errors.strip()[-200:]}"]
    failures = [] if (scratch / "full-direct.png").read_bytes() == (scratch / "full-tapped.png").read_bytes() else [
        "the full engine drew the tap on a direct display with two buffers other than on one"]
    if not render(minimal, DOCUMENT, STATE, scratch / "minimal-direct.png", "--direct", *tap)[0]:
        failures.append("the minimal engine drew on a direct display with two buffers, which it does not keep in step")
    return failures


def sheet_failures(full, minimal, scratch):
    """The host's layer: the full engine builds a document in it, the minimal one refuses it as part:sheets."""
    script = scratch / "sheet.script"
    script.write_text(f"overlay {DOCUMENT}\n")
    failures = []
    for label, binary, refused in (("full", full, False), ("minimal", minimal, True)):
        shown = subprocess.run([str(binary), "--cycle", "1", "--script", str(script), "--size", f"{WIDTH}x{HEIGHT}"],
                               capture_output=True, text=True)
        stage = re.search(r"stage=s0\.(\S+)", shown.stdout)
        if shown.returncode or not stage:
            failures.append(f"sheets: the {label} engine's overlay script did not run: {shown.stderr.strip()[-200:]}")
        elif (stage.group(1) != "overlay") != refused or (refused and "part:sheets" not in shown.stderr):
            failures.append(f"sheets: the {label} engine's overlay ended {stage.group(1)}: {shown.stderr.strip()[-200:]}")
    return failures


def shown_later_failures(full, minimal, scratch):
    """A math call in a part a tap shows: the minimal engine refuses it as part:math, the full one draws it."""
    document = scratch / "shown-later.lumi.json"
    document.write_text('{"lumilang":1,"id":"later","root":{"type":"col","children":[{"type":"button","id":"plus","text":"Plus",'
                        '"on":{"tap":{"set":{"count":"{count + 10}"}}}},{"type":"label","id":"root2","hidden":"{count < 10}","text":"{sqrt(count)}"}]}}')
    said = [render(binary, document, STATE, scratch / "later.png", "--tap", "plus@100", "--tick", "300")[1] for binary in (full, minimal)]
    failures = [] if "part:math" in said[1] else ["math: the minimal engine drew a math call a tap showed without refusing part:math"]
    return failures + (["math: the full engine refused a math call a tap showed"] if "part:math" in said[0] else [])


def scene_failures(full, scene_out, scratch):
    """A scene part's document the build without the scene's parts draws or refuses by another name, the full engine
    refuses, or a fixed scene the two draw differently."""
    failures = []
    later = '{"type":"button","id":"plus","text":"Plus","on":{"tap":{"set":{"count":"{count + 10}"}}}},{"type":"col","hidden":"{count < 10}","children":[' + SCENE_REFUSED["scene-shadows"] + "]}"
    for part, node in dict(SCENE_REFUSED, fixed=SCENE_FIXED, **{"scene-shadows shown later": later}).items():
        document = scratch / f"{part}.lumi.json"
        document.write_text('{"lumilang":1,"id":"scene","classes":{"wall0":{"fill-color":"#404040"},"wall1":{"fill-color":"#808080"}},'
                            '"root":{"type":"col","children":[' + node + "]}}")
        tap = "plus@100" if "later" in part else "240:240@100"
        shown = {label: render(binary, document, STATE, scratch / f"scene-{label}.png", "--tap", tap, "--tick", "300")
                 for label, binary in (("full", full), ("out", scene_out))}
        if shown["full"][0]:
            failures.append(f"{part}: the full engine refuses the check's own document: {shown['full'][1].strip()[-200:]}")
        elif part == "fixed":
            if shown["out"][0] or (scratch / "scene-full.png").read_bytes() != (scratch / "scene-out.png").read_bytes():
                failures.append(f"scene: the engine without the scene's parts draws a fixed scene otherwise: {shown['out'][1].strip()[-200:]}")
        elif ("later" not in part and not shown["out"][0]) or f"part:{part.split()[0]}" not in shown["out"][1]:   # shown later: filed, the screen kept
            failures.append(f"{part}: the engine without the scene's parts did not refuse it as part:{part.split()[0]}: {shown['out'][1].strip()[-200:]}")
    return failures


def focus_failures(full, minimal, scratch):
    """Keys the minimal engine takes, or does not refuse as part:focus; or the full engine refuses."""
    said = {label: render(binary, DOCUMENT, STATE, scratch / f"keys-{label}.png", "--key", "next@100", "--tick", "200")[1]
            for label, binary in (("full", full), ("minimal", minimal))}
    failures = [] if "part:focus" in said["minimal"] else ["focus: the minimal engine took keys without refusing them as part:focus"]
    return failures + (["focus: the full engine refused keys as part:focus"] if "part:focus" in said["full"] else [])


def face_fonts(dump):
    """Each named node's font role in a --dump file."""
    return {node["name"]: node.get("font") for node in json.loads(Path(dump).read_text())["nodes"] if node.get("name")}


def face_failures(full, minimal, titled, scratch):
    """The build that keeps the title face draws a title as the full engine does, a numeral in the title face and a body in
    hearth_caption_12 as the minimal engine does: the next smaller face there is. Every dump names the face it drew. @req UI-208"""
    failures = []
    for role, drawn in (("title", "title"), ("numeral", "title"), ("body", "caption")):
        document = scratch / f"face-{role}.lumi.json"
        document.write_text(json.dumps({"lumilang": 1, "id": "faces", "root": {"type": "col", "children": [
            {"type": "label", "id": "words", "style": {"font": role}, "text": "Kitchen 21"}]}}))
        pictures, fonts = {}, {}
        for label, binary in (("full", full), ("minimal", minimal), ("titled", titled)):
            out, dump = scratch / f"face-{role}-{label}.png", scratch / f"face-{role}-{label}.json"
            code, errors = render(binary, document, None, out, "--dump", str(dump))
            if code:
                failures.append(f"faces: the {label} engine did not draw a {role}: {errors.strip()[-200:]}")
                continue
            pictures[label], fonts[label] = out.read_bytes(), face_fonts(dump).get("words")
        if len(pictures) < 3:
            continue
        if pictures["full"] == pictures["minimal"]:
            failures.append(f"faces: the full and the minimal engine draw a {role} alike: the check would pass on an engine without the switch")
        if role != "numeral" and pictures["titled"] != pictures["full" if role == drawn else "minimal"]:
            failures.append(f"faces: the build keeping the title face drew a {role} other than {'the full' if role == drawn else 'the minimal'} engine")
        wanted = {"full": role, "minimal": "caption", "titled": drawn}
        failures += [f"faces: the {label} engine's dump names a {role} drawn in {fonts[label]!r}, not {wanted[label]!r}"
                     for label in wanted if fonts[label] != wanted[label]]
    return failures


def face_object(source, defines, scratch, syntax_only=False):
    """The undefined symbols of `source` compiled for the host with `defines` (none when `syntax_only`), or None where it does not compile."""
    # the engine's own host build, also when the firmware runs this through its lumilang link
    spec = importlib.util.spec_from_file_location("host_harness", Path(__file__).resolve().parent.parent / "host" / "harness.py")
    host = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(host)
    target = scratch / (source.stem + ".o")
    command = ["cc", "-fsyntax-only" if syntax_only else "-c", host.OPT, "-std=gnu17", *(f"-I{path}" for path in host.ENGINE_INCS),
               *host.lv_flags(None), *(f"-D{define}" for define in defines), str(source)] + ([] if syntax_only else ["-o", str(target)])
    if subprocess.run(command, capture_output=True).returncode:
        return None
    if syntax_only:
        return set()
    return set(subprocess.run(["nm", "-u", str(target)], capture_output=True, text=True, check=True).stdout.split())


def face_object_failures(scratch):
    """LVGL's Montserrat 14 named by the minimal engine's chain only where display or numeral keeps it, on e-paper too, where
    lumilang/minimal's LVGL builds it; and the switches that cannot hold refused at compile time. @req UI-208"""
    fonts, label, numeral = (ROOT / "lumilang" / "engine" / "theme" / name for name in ("lumilang_fonts.c", "hearth_label_14.c", "hearth_numeral_44.c"))
    minimal, montserrat, absent = ["LUMILANG_MINIMAL=1", "LUMILANG_EPAPER=1"], "lv_font_montserrat_14", "LV_FONT_MONTSERRAT_14=0"
    cases = [   # (what, source, defines, compiles, names Montserrat)
        ("the one-face e-paper engine with no Montserrat in LVGL", fonts, minimal + [absent], True, False),
        ("the label face's chain", fonts, minimal + ["LUMILANG_FACE_LABEL_14=1"], True, False),
        ("the label face", label, minimal + ["LUMILANG_FACE_LABEL_14=1"], True, False),
        ("the numeral face's chain", fonts, minimal + ["LUMILANG_FACE_NUMERAL_44=1"], True, True),
        ("the numeral face", numeral, minimal + ["LUMILANG_FACE_NUMERAL_44=1"], True, False),
        ("the numeral face with no Montserrat in LVGL", fonts, minimal + ["LUMILANG_FACE_NUMERAL_44=1", absent], False, False),
        ("an icon face without the body face", fonts, minimal + ["LUMILANG_FACE_ICON_24=1"], True, False),
    ]
    failures = []
    for what, source, defines, compiles, named in cases:
        symbols = face_object(source, defines, scratch)
        if (symbols is not None) != compiles:
            failures.append(f"faces: {what} {'did not compile' if compiles else 'compiled'}")
        elif symbols is not None and (montserrat in symbols) != named:
            failures.append(f"faces: {what} {'does not name' if named else 'names'} {montserrat}")
    return failures


def argb_object_failures(scratch):
    """An LVGL without (premultiplied) ARGB8888, as lumilang/minimal builds it for a picture in RGB565 or A8 alone, compiles
    with the engine only where no part draws an indexed picture or a layer with alpha. @req UI-208"""
    engine = ROOT / "lumilang" / "engine" / "lumilang.c"
    lean = ["LUMILANG_MINIMAL=1", "LUMILANG_IMAGES=1", "LV_DRAW_SW_SUPPORT_ARGB8888=0", "LV_DRAW_SW_SUPPORT_ARGB8888_PREMULTIPLIED=0"]
    cases = [("pictures in RGB565 and A8", lean, True), ("every picture format", lean + ["LUMILANG_IMAGE_FORMATS=1"], False),
             ("a look's scale", lean + ["LUMILANG_LOOK_SCALE=1"], False), ("a bar", lean + ["LUMILANG_CONTROLS=1", "LUMILANG_BAR=1"], False)]
    return [f"formats: the engine with {what} and an LVGL without ARGB8888 {'did not compile' if compiles else 'compiled'}"
            for what, defines, compiles in cases if (face_object(engine, defines, scratch, syntax_only=True) is not None) != compiles]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--pictures", help="a directory of PNGs the minimal program printed under QEMU")
    arguments = parser.parse_args()
    try:
        full, minimal, controls, inputs_paint, icons, scene_out = (harness(), harness("minimal"), harness("minimal-controls"), harness("minimal-inputs-paint"),
                                                       harness("minimal-icons"), harness("scene-out"))
        shapes, boxes = harness("minimal-shapes"), harness("minimal-boxes")
        titled, pictured, group_boxes = harness("minimal", ["FACE_TITLE_22"]), harness("minimal", ["IMAGES"]), harness("minimal", ["GROUP_BOXES"])
    except Refused as refusal:
        print(f"test_minimal: {refusal}", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        failures = picture_set_failures(full, minimal, scratch) + refusal_failures(full, minimal, scratch) + after_refusal_failures(minimal, scratch)
        failures += focus_failures(full, minimal, scratch)
        failures += shown_later_failures(full, minimal, scratch)
        failures += theme_failures(full, minimal, scratch) if not failures else []
        failures += unscaled_failures(full, minimal, scratch)
        failures += direct_failures(full, minimal, scratch)
        failures += sheet_failures(full, minimal, scratch)
        failures += control_part_failures(full, controls, scratch)
        failures += image_part_failures(full, icons, scratch) + picture_format_failures(full, pictured, scratch)
        failures += subpart_failures(full, inputs_paint, scratch)
        failures += shape_part_failures(full, shapes, scratch) + box_part_failures(full, boxes, scratch)
        failures += group_box_failures(full, minimal, group_boxes, scratch)
        failures += scene_failures(full, scene_out, scratch)
        failures += face_failures(full, minimal, titled, scratch) + face_object_failures(scratch) + argb_object_failures(scratch)
        for picture in sorted(Path(arguments.pictures).glob("*.png")) if arguments.pictures else []:
            failures += picture_failures(full, picture, scratch)
    for failure in failures:
        print(f"test_minimal: {failure}")
    print(f"test_minimal: {len(failures)} failure(s)" if failures else f"test_minimal: ok: 3 pictures equal, {len(REFUSED) + len(REFUSED_BESIDE_ROOT)} parts, a host's layer and a theme refused, a scale drawn unscaled, a direct display refused, keys refused, {len(CONTROL_PARTS)} controls and parts of a drag refused, {len(SUBPARTS)} parts of text input, fills and shadows refused, {len(LATE)} also when met after the build, and the rest drawn, {len(IMAGE_PARTS)} documents of the parts of `image` refused and icons drawn, {len(PICTURE_FORMATS) - 1} picture formats refused, {len(SCENE_REFUSED)} scene parts refused, {len(SHAPE_PARTS)} parts of shapes refused, {len(LINES_REFUSED)} lines refused beside boxes, a group of boxes drawn without shapes and {len(GROUPS_REFUSED)} groups refused, one face kept")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
