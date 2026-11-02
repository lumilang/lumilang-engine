"""Small node builders `stargazer/`, `rain/` and `apiary/` all share: a scene's own
scaffolding, not a recipe (`_recipes.py`) or a material (`_surfaces.py`)."""


def label(text, at=None, font=None, color=None, cls=None, **more):
    node = {"type": "label", "text": text}
    if at is not None:
        node["at"] = at
    style = {key: value for key, value in (("font", font), ("color", color)) if value}
    if style:
        node["style"] = style
    if cls:
        node["class"] = cls
    node.update(more)
    return node


def wall(children, style):
    """One cached, opaque, whole-page box: the backdrop (BACKDROPS.md rule 5)."""
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            "style": style, "children": children}


BUTTON = {"background-color": "surface-2", "color": "fg", "border-radius": "2mm", "font": "body",
          "while": [{"state": "pressed", "background-color": "surface-3", "border-color": "fg"},
                    {"state": "disabled", "background-opacity": 40, "color": "muted"}]}
BUTTON_PRIMARY = {"background-color": "accent", "color": "on-accent", "border-radius": "2mm", "font": "body",
                  "while": [{"state": "pressed", "background-color": "accent-container", "color": "on-accent-container"},
                            {"state": "disabled", "background-color": "surface-2", "color": "muted"}]}
