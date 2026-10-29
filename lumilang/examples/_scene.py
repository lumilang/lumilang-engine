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


BUTTON = {"background_color": "surface_2", "color": "fg", "border_radius": "2mm", "font": "body",
          "while": [{"state": "pressed", "background_color": "surface_3", "border_color": "fg"},
                    {"state": "disabled", "background_opacity": 40, "color": "muted"}]}
BUTTON_PRIMARY = {"background_color": "accent", "color": "on_accent", "border_radius": "2mm", "font": "body",
                  "while": [{"state": "pressed", "background_color": "accent_container", "color": "on_accent_container"},
                            {"state": "disabled", "background_color": "surface_2", "color": "muted"}]}
