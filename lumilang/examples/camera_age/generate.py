#!/usr/bin/env python3
"""Generate camera_age.lumi.json - an image's `age` and `pause`: a camera that goes away when its picture is old.

The panel writes `cam_age` itself: the seconds since the camera's link last answered, -1 before the first answer.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

LIMIT = 30   # seconds without an answer after which the picture is old


def build_doc():
    return {
        "lumilang": 1,
        "id": "camera_age",
        "root": {
            "type": "box", "width": "fill", "height": "fill",
            "children": [
                # under the picture: what shows once it hides
                {"type": "col", "width": "fill", "height": "fill", "align": "center", "justify": "center", "children": [
                    {"type": "label", "id": "lost", "font": "label", "color": "muted", "reserve": "No picture for 9999 s",
                     "text-align": "center", "text": "No picture for {cam_age} s",
                     "hidden": f"{{cam_age <= {LIMIT}}}"}]},
                {"type": "image", "id": "cam", "src": "{cam}", "alt": "Front door", "width": "fill", "height": "fill",
                 "fit": "cover", "object-position": "50% 20%",   # a wide screen cuts more of the ground than of the faces
                 "age": "cam_age", "hidden": f"{{cam_age > {LIMIT}}}",
                 "pause": "{away == 1}"},   # nobody is there to look
            ],
        },
    }


STATE = {"cam": "https://ha.local:8443/camera/front-door", "away": 0}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
