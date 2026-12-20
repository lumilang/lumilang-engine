#!/usr/bin/env python3
"""Every face kerns by classes or not at all: LVGL patch 0040 (LUMILANG_LV_NO_KERN_PAIRS) compiles no pair search. @req CAP-16

    python3 lumilang/test_faces.py [--selftest]

Reads each lv_font_conv face of lumilang/engine/theme and each built-in face of the LVGL the host harness takes
(host/patches/lvgl/0040-dead-paths.patch). A face with a kern table must state `kern_classes = 1`.
"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent / "host"))

KERN_TABLE = re.compile(r"\.kern_dsc\s*=\s*&")
KERN_CLASSES = re.compile(r"\.kern_classes\s*=\s*(\d+)")


def face_faults(name, text):
    """What of `text`, a face's source, patch 0040 no longer draws."""
    classes = KERN_CLASSES.search(text)
    if KERN_TABLE.search(text) and (not classes or classes.group(1) != "1"):
        return [f"{name}: kerns by pairs, which LUMILANG_LV_NO_KERN_PAIRS leaves out; write it with kern classes"]
    return []


def faces():
    import harness   # the LVGL every host tier builds against
    own = sorted((HERE / "engine" / "theme").glob("*.c"))
    builtin = sorted((Path(harness.LVGL) / "src" / "font").glob("lv_font_*.c"))
    if not builtin:
        raise SystemExit(f"test_faces: no built-in face under {harness.LVGL}: the check cannot run")
    return [path for path in own + builtin if "lv_font_fmt_txt_dsc_t" in path.read_text(errors="replace")]


def selftest():
    pairs = ".kern_dsc = &kern_pairs,\n.kern_classes = 0,"
    unkerned = ".kern_dsc = NULL,\n.kern_classes = 0,"
    classes = ".kern_dsc = &kern_classes,\n.kern_classes = 1,"
    return len(face_faults("pairs", pairs)) == 1 and not face_faults("unkerned", unkerned) and not face_faults("classes", classes)


def main():
    if not selftest():
        print("test_faces: the check does not refuse what it is meant to", file=sys.stderr)
        return 1
    if "--selftest" in sys.argv:
        print("test_faces selftest: ok")
        return 0
    found = faces()
    faults = [fault for path in found for fault in face_faults(path.name, path.read_text(errors="replace"))]
    for fault in faults:
        print("test_faces:", fault, file=sys.stderr)
    print(f"test_faces: {len(found)} faces, {len(faults)} that patch 0040 would draw wrongly")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
