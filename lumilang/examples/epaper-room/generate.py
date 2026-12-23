#!/usr/bin/env python3
"""epaper-room: the sign on the study door on a 4.2-inch 1-bit e-paper, 400x300: whether the room is taken, until when in
figures that read across the hall, what is on now and next, and a key that books the room for half an hour.

    python3 generate.py [--check]
"""
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
from _epaper import Sheet, circle, poly, rect  # noqa: E402

W, H = 400, 262                  # the keyed board's nav bar takes the bottom 38 px of 300


def do_not_disturb(sheet, cx, cy, hidden):
    """The sign everyone knows: a paper disc on the ink band with a bar across it."""
    sheet.path([circle(cx, cy, 30)], "paper", hidden)
    sheet.path([rect(cx - 20, cy - 6, 40, 12)], "ink", hidden)


def cup(sheet, cx, cy, hidden):
    """A cup with steam: the room is free."""
    sheet.path([poly([(cx - 18, cy - 6), (cx + 14, cy - 6), (cx + 10, cy + 22), (cx - 14, cy + 22)]), rect(cx - 22, cy + 22, 40, 4)], "ink", hidden)
    sheet.path([circle(cx + 17, cy + 5, 8)], "ink", hidden)
    sheet.path([circle(cx + 17, cy + 5, 4)], "paper", hidden)
    sheet.path([poly([(cx - 14, cy - 2), (cx + 10, cy - 2), (cx + 7, cy + 18), (cx - 11, cy + 18)])], "paper", hidden)
    steam = []
    for offset in (-8, 0, 8):
        steam.append([("M", [(cx + offset - 1, cy - 12)]), ("C", [(cx + offset - 5, cy - 17), (cx + offset + 3, cy - 21), (cx + offset - 1, cy - 26)]),
                      ("L", [(cx + offset + 1, cy - 26)]), ("C", [(cx + offset + 5, cy - 21), (cx + offset - 3, cy - 17), (cx + offset + 1, cy - 12)])])
    sheet.path(steam, "ink", hidden)


def document():
    sheet = Sheet(W, H)
    sheet.label("{room}", 16, 18, 240, "title")
    sheet.label("{floor}", 252, 18, 132, "label", "end")
    sheet.box(16, 34, 368, 2)
    # the state band: ink when taken, an outline when free
    sheet.box(16, 44, 368, 98, "inkbox", hidden="{busy!=1}")
    sheet.frame(16, 44, 368, 98, 2, hidden="{busy==1}")
    sheet.label("{busy==1?'In a call until':'Free until'}", 28, 62, 200, "{busy==1?'title_on':'title'}")
    # until when, in drawn figures set close, as a clock face's are
    figure = "{busy==1?'paper':'ink'}"
    sheet.numeral("until_h", 144, 130, 50, paper=figure)
    sheet.path([rect(150, 98, 8, 8), rect(150, 120, 8, 8)], figure)
    sheet.numeral("until_m", 244, 130, 50, paper=figure, pad=True)
    do_not_disturb(sheet, 332, 93, "{busy!=1}")
    cup(sheet, 330, 96, "{busy==1}")
    sheet.label("Now", 16, 160, 60, "label")
    sheet.label("{now}", 76, 160, 308, "body")
    sheet.box(16, 174, 368, 1)
    sheet.label("{next1_at}", 16, 190, 60, "label")
    sheet.label("{next1}", 76, 190, 308, "body")
    sheet.label("{next2_at}", 16, 214, 60, "label")
    sheet.label("{next2}", 76, 214, 308, "body")
    sheet.box(16, 230, 368, 1)
    sheet.label("Updated {stamp}", 16, 246, 150, "label")
    sheet.label("{busy==1?'Act: end now':'Act: book 30 min'}", 150, 246, 234, "label", "end")
    sheet.key("book", 16, 44, 368, 98, {"emit": "room.book"})
    return sheet.document("epaper_room")


DATA = dict(room="Study", floor="First floor", busy=1, until_h=11, until_m=30, now="Call with the school, Anna",
            next1_at="13:00", next1="Tax papers, Ben", next2_at="15:30", next2="Piano lesson online", stamp="10:52")


def main():
    free = dict(DATA, busy=0, until_h=13, until_m=0, now="Nobody booked", next1_at="13:00", next1="Tax papers, Ben", stamp="11:31")
    return _common.main(__file__, lambda: _common.tidy(document()), DATA, extra={"epaper-room-free.state.json": free})


if __name__ == "__main__":
    sys.exit(main())
