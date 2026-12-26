#!/usr/bin/env python3
"""epaper-shopping: the household's shopping list on a 4.2-inch 1-bit e-paper by the kitchen door, 400x300: up to ten
things in two columns with a box each, crossed off with a ruler stroke once bought, a paper bag drawn by the title,
and every line a stop the keys walk: act ticks it off.

    python3 generate.py [--check]
"""
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
from _epaper import Sheet, circle, hatch, poly, rect  # noqa: E402

W, H = 400, 262                  # the keyed board's nav bar takes the bottom 38 px of 300
ITEMS = 10
TOP, PITCH, COLUMN = 84, 30, 188


def bag(sheet, x, y):
    """A paper grocery bag, wider than tall, with an apple and a baguette standing out of it."""
    loaf = [(x + 34, y + 10), (x + 50, y - 30), (x + 58, y - 34), (x + 62, y - 28), (x + 46, y + 12)]
    sheet.path([poly(loaf)])
    sheet.path([poly([(x + 49 + 4 * k, y - 22 + 9 * k), (x + 55 + 4 * k, y - 25 + 9 * k), (x + 54 + 4 * k, y - 22 + 9 * k), (x + 48 + 4 * k, y - 19 + 9 * k)])
                for k in range(-1, 2)], "paper")                                                     # the loaf's cuts
    sheet.path([circle(x + 20, y + 2, 11), rect(x + 19, y - 15, 3, 7)])                               # apple and stalk
    sheet.path([poly([(x + 22, y - 12), (x + 32, y - 18), (x + 30, y - 10)])])                        # its leaf
    sheet.path([circle(x + 16, y - 1, 3)], "paper")                                                   # its shine
    sheet.path([poly([(x, y + 6), (x + 64, y + 6), (x + 60, y + 50), (x + 4, y + 50)])])
    sheet.path([poly([(x + 3, y + 13), (x + 61, y + 13), (x + 57, y + 47), (x + 7, y + 47)])], "paper")
    sheet.path(hatch(x + 42, y + 14, 16, 33, 4, 1))   # the bag's side in shade
    sheet.path([rect(x + 40, y + 13, 2, 34)])           # its fold


def document():
    sheet = Sheet(W, H)
    sheet.label("Shopping", 16, 20, 200, "title")
    sheet.label("{left} to get, {shop}", 16, 42, 280, "label")
    bag(sheet, 318, 36)   # the loaf rises 34 px above y
    sheet.box(16, 56, 290, 2)
    for item in range(1, ITEMS + 1):
        column, row = (item - 1) // 5, (item - 1) % 5
        x, y = 16 + column * COLUMN, TOP + 8 + row * PITCH
        hidden = f"{{count<{item}}}"
        sheet.frame(x, y, 16, 16, 2, hidden=hidden)
        sheet.box(x + 4, y + 4, 8, 8, hidden=f"{{count<{item}||done{item}!=1}}")
        sheet.label(f"{{item{item}}}", x + 24, y + 8, COLUMN - 32, "body", hidden=hidden)
        # crossed off with a ruler, as long as the name: the body face is monospaced, 10 px a character; 1 px thick, so the name under it still reads
        sheet.shapes.append({"type": "box", "class": "inkbox", "width": f"{{min({COLUMN - 32}, len{item}*10+4)}}", "height": 1,
                             "hidden": f"{{count<{item}||done{item}!=1}}",
                             "at": [f"{{({x + 22}+min({COLUMN - 32}, len{item}*10+4)/2)*100/{W}}}", sheet.y(y + 9)]})
        sheet.key(f"line{item}", x - 4, y - 7, COLUMN - 6, PITCH - 4,
                  {"set": {f"done{item}": f"{{1-done{item}}}"}, "emit": f"shop.tick{item}"}, hidden=hidden)
    sheet.box(16, TOP + 5 * PITCH + 4, 368, 1)
    sheet.label("Updated {stamp}", 16, 250, 160, "caption")
    sheet.label("Step: next line. Act: tick off", 170, 250, 214, "caption", "end")
    return sheet.document("epaper_shopping")


ITEMS_TODAY = [("Milk, 2 l", 0), ("Bread", 1), ("Eggs, 10", 0), ("Apples", 0), ("Coffee beans", 1),
               ("Rice", 0), ("Tomatoes", 0), ("Dish soap", 0), ("Butter", 1), ("Candles", 0)]


def list_state(items, stamp):
    values = dict(count=len(items), left=sum(1 for _, done in items if not done), shop="market on Saturday", stamp=stamp)
    for index in range(ITEMS):
        name, done = items[index] if index < len(items) else ("", 0)
        values[f"item{index + 1}"] = name
        values[f"done{index + 1}"] = done
        values[f"len{index + 1}"] = len(name)   # characters in the name, for the stroke's length
    return values


def main():
    short = list_state([("Oat milk", 0), ("Batteries, AA", 0), ("Plasters", 1)], "18:04")
    return _common.main(__file__, lambda: _common.tidy(document()), list_state(ITEMS_TODAY, "08:12"),
                        extra={"epaper-shopping-short.state.json": short})


if __name__ == "__main__":
    sys.exit(main())
