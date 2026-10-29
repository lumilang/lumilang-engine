"""Generative recipes: seeded rand() patterns whose field IS the reading, not a chart drawn to report it.

Each function returns an expression or an `at`/`hidden`/`class` fragment, not a whole node: a recipe composes into
whatever node the caller is drawing (a `box`, a `line`, a `polygon`), the way `_surfaces.py`'s materials compose into
a `style`. `lumilang/RECIPES.md` names what each recipe is for, its parameters and its measured cost; the worked
examples (`stargazer/`, `rain/`, `apiary/`) are its demonstrations, not its only use.

Every rand() call below reads `lumilang_expr.inc`'s rand(seed): Chris Wellons' triple32 finalizer over the seed mod
2^32, divided by 2^32.
"""


def cell_hash(seed, salt_x, salt_y, i="i", row="row"):  # namecheck: ok i/row default LumiLang's own repeat index wire names
    """One hash for one field cell. `salt_x`/`salt_y` are this call's own salts: two gates sharing salts correlate
    into a visible lattice, so placement, size, class and visibility each need their own pair."""
    return f"{i} * {salt_x} + {row} * {salt_y} + {seed}"


def jittered_at(seed, spread=9, i="i", row="row"):  # namecheck: ok jittered is a whole word (past tense of jitter)
    """A grid cell's own centre, nudged off-lattice by its own hash in x and y - the placement a scattered field
    needs (stargazer's stars, rain's drops): without it, rand() only ever picks among lattice points, and a
    regular field reads as a grid, not weather or a sky."""
    x = f"({i} + 0.5) * 100 / total + (rand({cell_hash(seed, 97, 13, i, row)}) - 0.5) * {spread}"
    y = f"({row} + 0.5) * 100 / row_total + (rand({cell_hash(seed, 193, 251, i, row)}) - 0.5) * {spread}"
    return {"x": {"expr": x}, "y": {"expr": y}}


def hidden_below(seed, metric, scale, salt_x=31, salt_y=7, i="i", row="row"):  # namecheck: ok i/row default LumiLang's own repeat index wire names
    """Flagship: the rain-streak recipe. Hidden once this cell's own hash, scaled to `scale`, reaches `metric`, so a
    cell shows while its hash is under the reading and the count of cells left visible rises with it (a rain rate in
    mm/h against `scale` mm/h, a signal's bars against its own ceiling) and IS the reading, never a bar drawn beside it.
    Pair with `rotate_by` for a uniform lean and a size expr keyed by its own hash (never this one) for variety
    that does not correlate with which cells show."""
    return {"expr": f"rand({cell_hash(seed, salt_x, salt_y, i, row)}) * {scale} >= {metric}"}


def hidden_above(seed, metric, scale, salt_x=17, salt_y=89, i="i", row="row"):  # namecheck: ok i/row default LumiLang's own repeat index wire names
    """The star-field recipe: hidden once this cell's own hash, scaled to `scale`, clears `metric` - so the field
    thins as the reading rises (cloud cover hiding stars, interference dropping signal cells) rather than growing.
    The mirror image of `hidden_below`: same hash mechanism, opposite sense."""
    return {"expr": f"rand({cell_hash(seed, salt_x, salt_y, i, row)}) * {scale} < {metric}"}


def rotate_by(direction, speed, cap=45):
    """A field's uniform lean from one bound direction and a capped speed: every instance reads the same two keys,
    so a gust tilts the whole field as one gesture, never as per-instance noise (which would read as damage, not
    wind). Pass to a `line`'s or `polygon`'s `rotate`."""
    return {"expr": f"sin({direction}) * min({speed}, {cap})"}


def class_gate(seed, threshold_expression, when_under, when_over, salt_x=131, salt_y=17, i="i", row="row"):  # namecheck: ok i/row default LumiLang's own repeat index wire names
    """Flagship: the capped-fraction recipe. Every cell is drawn; which of two classes it gets is its own hash
    against `threshold_expression` (an expression over state and, optionally, the index - a honeycomb's stores arch
    reads heavier near the top via a row term), so the *fraction* of cells in `when_under` across the whole field
    IS the reading (a honeycomb's capped cells, a tally's filled squares), never a percentage drawn beside a
    picture of one. `hive`/`stores` style: `threshold_expression="stores / 100 * (1.4 - row * 0.05)"`."""
    return {"expr": f"rand({cell_hash(seed, salt_x, salt_y, i, row)}) < ({threshold_expression})",
            "then": when_under, "else": when_over}
