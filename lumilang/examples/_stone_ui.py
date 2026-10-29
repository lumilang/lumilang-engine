"""Controls that belong to their stone: recesses cut into it, slabs and pebbles raised from it, lettering engraved in it. @req UI-131

A `Kit` holds one light, one stone's mode and the tones its controls are made of, and builds shapes whose every edge, shadow and lip
follows that light, so a recess is shaded on the edge that faces the light and lipped on the other and a raised key is lit where the
light reaches it and casts its shadow the opposite way. Each builder returns a node and registers the classes it names in `kit.classes`.

A recess (`well`, `basin`) has a floor a step darker than the stone, opaque unless `floor_opacity` lets a crack or a fleck show faintly through, so a label on it has next to no stone behind it. A raised key
(`slab`, `pebble`) is a tappable box of widgets, not shapes, because only a widget sees its ancestor's press: pressing a key takes its
shadow away and turns its bevel over, which is what a key pushed into the stone looks like. On e-paper there is no bevel: a recess is
paper in an ink edge and a key is paper in an ink outline with a hard shadow.
"""
from _stone import group, ladder, number, tones


ECHO = 0.25   # how far, in millimetres, the copy of lettering that is its cut wall lies from the letters


def millimetres(value):
    return f"{number(value)}mm"


def put(name, centre_x, centre_y, width, height, total, **more):
    """A shape box by its centre and size, in millimetres, inside a node `total` (width, height) millimetres across."""
    return {"type": "box", "class": name, "at": [round(centre_x / total[0] * 100, 2), round(centre_y / total[1] * 100, 2)],
            "width": width if isinstance(width, str) else millimetres(width), "height": height if isinstance(height, str) else millimetres(height), **more}


class Kit:
    """The shapes of one application: `light` (a `_stone.Light`), `mode` the stone's (`dark` or `light`), `ink` the e-paper twin.
    `floor` is the rank in the tonal ladder a recess floor is cut to and `face` the rank a raised key is made of; `radius` the corner,
    `depth` how deep a recess is and `lift` how far a key stands above the stone, both in millimetres and both small: a shadow is a
    contact shadow, a few pixels from the object it belongs to, with a fainter halo round it rather than a longer reach; a `floor_opacity` under 100 lays the floor as
    shade over the stone, which lets a crack or a fleck show faintly through."""

    def __init__(self, light, mode, ink, floor, face, radius=0.4, depth=0.6, lift=0.25, floor_opacity=100):
        self.ink = ink
        self.shade, self.lit = tones(mode)
        self.steps = ladder(mode)
        self.floor, self.face = self.steps[floor], self.steps[face]
        self.darker, self.lighter = self.steps[max(0, face - 2)], self.steps[min(len(self.steps) - 1, face + 2)]   # the bevel's two tones, and the pressed face
        self.radius, self.depth, self.lift = millimetres(radius), depth, lift
        self.toward = (round(light.toward_x, 3), round(light.toward_y, 3))
        self.top_lit = abs(self.toward[1]) >= abs(self.toward[0])   # the light is more above or below than beside
        self.near_first = (self.toward[1] < 0) if self.top_lit else (self.toward[0] < 0)   # the edge facing the light is the top or left one
        deep, bright = self.steps[max(0, floor - 1)], self.steps[min(len(self.steps) - 1, floor + 1)]
        self.floor_look = ({"background_color": deep if self.near_first else bright, "gradient_to": bright if self.near_first else deep,
                            "gradient_direction": "to_bottom" if self.top_lit else "to_right"}   # the floor is darkest under the edge the light is cut off by
                           if floor_opacity >= 100 else {"background_color": self.shade, "opacity": floor_opacity})
        self.cast = tuple(round(part, 2) for part in light.shadow(lift))   # where a raised key's shadow falls, in millimetres
        self.classes = {}
        self.dark_echo = mode == "light"   # a light stone shows a shadowed cut, a dark one a lit one

    # ---- recesses -----------------------------------------------------------------------------------------------------------

    def well(self, width, height, children=(), flow=None, fill=(), **more):
        """A rectangular recess `width` x `height` mm. The edges that face the light are in shadow, the others catch a lip of it. `flow`
        lays `children` out (a dict of col or row keys); without it they are placed by `at`. A side named in `fill` (`"width"`,
        `"height"`) takes what its parent leaves, and `width` or `height` is then only the size the shading is laid out for: its strips
        are as thick in millimetres as ever and run the whole side."""
        total = (width, height)
        depth = self.depth
        near = (depth / 2 if self.toward[0] < 0 else width - depth / 2, depth / 2 if self.toward[1] < 0 else height - depth / 2)
        self.classes["well_floor"] = {**self.floor_look, "border_radius": self.radius, "fill_grain": 4, "fill_seed": 3} if not self.ink else {
            "background_color": "surface_1", "border_radius": self.radius, "border_width": 1, "border_color": "fg"}
        shapes = [put("well_floor", width / 2, height / 2, "100%", "100%", total)]
        if self.ink:   # paper in an ink edge: the shadowed edges thicken
            self.classes["well_shade"] = {"background_color": "fg"}
            shapes += [put("well_shade", near[0], height / 2, depth, "100%", total), put("well_shade", width / 2, near[1], "100%", depth, total)]
        else:
            self.classes["well_shade"] = {"background_color": self.shade, "opacity": 55}
            self.classes["well_lip"] = {"background_color": self.lit, "opacity": 30}
            brim = depth * 0.6
            self.classes["well_haze"] = {"background_color": self.shade, "opacity": 16}
            haze = depth * 2.4   # the fainter, wider fall-off behind the core of the shadow: softer, not longer
            haze_at = (haze / 2 if self.toward[0] < 0 else width - haze / 2, haze / 2 if self.toward[1] < 0 else height - haze / 2)
            shapes += [put("well_haze", haze_at[0], height / 2, haze, "100%", total), put("well_haze", width / 2, haze_at[1], "100%", haze, total),
                       put("well_shade", near[0], height / 2, depth, "100%", total), put("well_shade", width / 2, near[1], "100%", depth, total),
                       put("well_lip", width - brim / 2 if self.toward[0] < 0 else brim / 2, height / 2, brim, "100%", total),
                       put("well_lip", width / 2, height - brim / 2 if self.toward[1] < 0 else brim / 2, "100%", brim, total)]
        inside = [{"at": [50, 50], "width": "100%", "height": "100%", "padding": 0, **flow, "children": list(children)}] if flow else list(children)
        size = {"width": "fill" if "width" in fill else millimetres(width), "height": "fill" if "height" in fill else millimetres(height)}
        return {"type": "box", **size, "padding": 0, "children": [group(shapes), *inside], **more}

    def basin(self, diameter, children=(), **more):
        """A round recess. Three discs make it: a lit lip on the far side, the shade over the whole disc and the floor over the shade,
        moved away from the light so the shade is left as a crescent on the edge that faces it."""
        total = (diameter, diameter)
        away = (-self.toward[0], -self.toward[1])
        depth = self.depth
        self.classes["basin_lip"] = {"background_color": self.lit, "opacity": 30, "border_radius": 256}
        self.classes["basin_shade"] = {"background_color": self.shade, "opacity": 55, "border_radius": 256}
        self.classes["basin_floor"] = {**({key: value for key, value in self.floor_look.items() if key != "opacity"}), "border_radius": 256, "fill_grain": 4, "fill_seed": 3} if not self.ink else {"background_color": "surface_1", "border_radius": 256}
        centre = diameter / 2
        shapes = [put("basin_shade", centre, centre, diameter, diameter, total),
                  put("basin_floor", centre + away[0] * depth / 2, centre + away[1] * depth / 2, diameter - depth, diameter - depth, total)]
        if not self.ink:
            shapes.insert(0, put("basin_lip", centre + away[0] * depth * 0.6, centre + away[1] * depth * 0.6, diameter, diameter, total))
        return {"type": "box", "width": millimetres(diameter), "height": millimetres(diameter), "padding": 0, "children": [group(shapes), *children], **more}

    # ---- raised keys --------------------------------------------------------------------------------------------------------

    def _key_classes(self, prefix, corner):
        pressed = lambda **look: {"while": [{"state": "pressed", **look}]}
        classes = self.classes
        if self.ink:
            classes[f"{prefix}_face"] = {"background_color": "surface_1", "border_width": 1, "border_color": "fg", "border_radius": corner, **pressed(background_color="fg")}
            classes[f"{prefix}_cast"] = {"background_color": "fg", "border_radius": corner, **pressed(opacity=0)}
            classes[f"{prefix}_face_in"] = {**classes[f"{prefix}_face"], "border_width": 5}   # pushed in: the frame thickens; pressed: the face goes to ink
            return
        rank = self.steps.index(self.face)
        sunk = self.steps[rank - 1]
        ramp = {"gradient_to": sunk if self.near_first else self.face, "background_color": self.face if self.near_first else sunk,   # lighter on the side the light comes from
                "gradient_direction": "to_bottom" if self.top_lit else "to_right"}
        classes[f"{prefix}_cast"] = {"background_color": self.shade, "opacity": 45, "border_radius": corner, **pressed(opacity=0)}
        classes[f"{prefix}_halo"] = {"background_color": self.shade, "opacity": 16, "border_radius": corner, **pressed(opacity=0)}
        classes[f"{prefix}_dark"] = {"background_color": self.darker, "border_radius": corner, **pressed(background_color=self.lighter)}
        classes[f"{prefix}_lit"] = {"background_color": self.lighter, "border_radius": corner, **pressed(background_color=self.darker)}
        classes[f"{prefix}_face"] = {**ramp, "border_radius": corner, **pressed(background_color=sunk)}
        classes[f"{prefix}_dark_in"] = {"background_color": self.lighter, "border_radius": corner}
        classes[f"{prefix}_lit_in"] = {"background_color": self.darker, "border_radius": corner}
        classes[f"{prefix}_face_in"] = {"background_color": sunk, "border_radius": corner, "fill_grain": 4, "fill_seed": 3}

    def slab(self, width, height, text, font="label", state=None, **more):
        """A raised key `width` x `height` mm, tappable: the box is the touch target and the key stands inside it, lit on the edges that
        face the light, in shade on the others, its shadow beside it, and it carries `text` engraved. `state` is an expression that is non-zero while the key is
        pushed in: its bevel turned over, its shadow gone and a brass bar under its letters."""
        return self._key("slab", width, height, text, font, state, self.radius, **more)

    def pebble(self, diameter, text, font="label", state=None, **more):
        """A round raised key."""
        return self._key("pebble", diameter, diameter, text, font, state, 256, **more)

    def _key(self, prefix, width, height, text, font, state, corner, **more):
        self._key_classes(prefix, corner)
        bevel, halo = 0.5, 0.45
        shadow_x, shadow_y = self.cast
        spread = lambda reach: (max(0, 0.6 * reach + halo, reach), min(0, 0.6 * reach - halo, reach))   # how far the halo and the shadow reach past the key, each way
        (right, left), (down, up_) = spread(shadow_x), spread(shadow_y)
        face_width, face_height = width - (right - left), height - (down - up_)   # the key itself: what is left of the box once its shadow has its room
        centre = (width / 2 - (right + left) / 2, height / 2 - (down + up_) / 2)
        total = (width, height)
        toward_x, toward_y = self.toward
        up = [put(f"{prefix}_cast", centre[0] + shadow_x, centre[1] + shadow_y, face_width, face_height, total)]
        if not self.ink:   # the halo: the same shadow, fainter and wider, round the whole key
            up.insert(0, put(f"{prefix}_halo", centre[0] + 0.6 * shadow_x, centre[1] + 0.6 * shadow_y, face_width + 2 * halo, face_height + 2 * halo, total))
        if self.ink:
            up.append(put(f"{prefix}_face", *centre, face_width, face_height, total))
        else:
            up += [put(f"{prefix}_dark", centre[0] - toward_x * bevel / 2, centre[1] - toward_y * bevel / 2, face_width, face_height, total),
                   put(f"{prefix}_lit", centre[0] + toward_x * (bevel / 2 + 0.15), centre[1] + toward_y * (bevel / 2 + 0.15), face_width - 0.3, face_height - 0.3, total),   # inside the face's far edge: no fringe
                   put(f"{prefix}_face", *centre, face_width - bevel, face_height - bevel, total)]
        shapes = up
        if state:   # pushed in: a second set of shapes shown while `state` holds and the raised one while it does not, one condition each
            down = [put(f"{prefix}_face_in", *centre, face_width, face_height, total)]
            if not self.ink:
                self.classes["inlay"] = {"background_color": "light", "border_radius": 256}
                down = [put(f"{prefix}_dark_in", centre[0] - toward_x * bevel / 2, centre[1] - toward_y * bevel / 2, face_width, face_height, total),
                        put(f"{prefix}_lit_in", centre[0] + toward_x * (bevel / 2 + 0.15), centre[1] + toward_y * (bevel / 2 + 0.15), face_width - 0.3, face_height - 0.3, total),
                        put(f"{prefix}_face_in", *centre, face_width - bevel, face_height - bevel, total),
                        put("inlay", centre[0], centre[1] + face_height / 2 - 1.5, face_width * 0.35, 0.5, total)]   # a brass bar under the letters
            whole = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0}
            shapes = [{**whole, "hidden": {"expr": f"({state}) != 0"}, "children": up}, {**whole, "hidden": {"expr": f"({state}) == 0"}, "children": down}]
        lettering = self.engraved(text, font, face_width - 1, 4 if font in ("label", "caption") else 6, tone="fg", pressed_tone="bg" if self.ink else None,
                                  at=[round(centre[0] / width * 100, 2), round(centre[1] / height * 100, 2)])
        return {"type": "box", "width": millimetres(width), "height": millimetres(height), "padding": 0,
                "children": [*shapes, lettering], **more}   # widgets, not shapes: a shape does not see its ancestor's press

    # ---- lettering ----------------------------------------------------------------------------------------------------------

    def engraved(self, text, font, width, height, tone="fg", at=None, pressed_tone=None, **more):
        """Lettering cut into the stone: the letters, and under them a copy 0.25 mm along the light's axis that is the cut's wall. On a
        light stone the wall is shadowed and a dark copy lies toward the light; on a dark one it catches the light and a pale copy lies
        away. `width` and `height` size the box that centres the text, wider than the longest value a bound text takes; `tone` is the
        letters' colour token and `pressed_tone` the one they take while the key they are on is pressed (on e-paper, paper on an inked face)."""
        name = f"cut_{font}_{tone}" + (f"_{pressed_tone}" if pressed_tone else "")
        self.classes[name] = {"font": font, "color": tone, **({"while": [{"state": "pressed", "color": pressed_tone}]} if pressed_tone else {})}
        nodes = []
        if not self.ink:
            sign = 1 if self.dark_echo else -1
            self.classes[f"echo_{font}"] = {"font": font, "color": self.shade if self.dark_echo else self.lit, "opacity": 55 if self.dark_echo else 28}
            nodes.append({"type": "label", "class": f"echo_{font}", "text": text,
                          "at": [round(50 + sign * self.toward[0] * ECHO / width * 100, 2), round(50 + sign * self.toward[1] * ECHO / height * 100, 2)]})
        nodes.append({"type": "label", "class": name, "text": text, "at": [50, 50]})
        return {"type": "box", "width": millimetres(width), "height": millimetres(height), "padding": 0, "children": nodes,
                **({"at": at} if at else {}), **more}
