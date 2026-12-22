#!/usr/bin/env python3
"""Draw bin_day's pictures and words once and write them to bin_day.parts.json, which generate.py reads.

    BIN_DAY_FONTS=<folder with Brico.ttf> python3 parts.py

Bricolage Grotesque (SIL Open Font License 1.1) is set at the size each word is drawn, hinted to whole pixels, and kept
as outlines: a 1-bit panel's large faces hold digits only, so every large word is a path. Needs shapely, fontTools and
matplotlib, which generate.py and CI do not.
"""
import json
from pathlib import Path

from shapely.geometry import Polygon

import bins
from drawing import Scene, word, fit, R, P, C, U, line, quad_lines, lines

HERE = Path(__file__).resolve().parent
HEAVY = ('Brico', (('opsz', 96), ('wght', 800), ('wdth', 100)))
MID = ('Brico', (('opsz', 48), ('wght', 650), ('wdth', 100)))

WORDS = {
    'en': dict(kinds=['Rubbish', 'Paper', 'Organic', 'Packaging', 'Glass'],
               days=['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'],
               short=['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'],
               tonight='Put out tonight', done='It is outside', due='Collected today', nothing='Nothing tonight. Next:',
               today='Today', late='A day later: holiday'),
    'de': dict(kinds=['Restmüll', 'Papier', 'Bio', 'Gelber Sack', 'Glas'],
               days=['Montag', 'Dienstag', 'Mittwoch', 'Donnerstag', 'Freitag', 'Samstag', 'Sonntag'],
               short=['Mo', 'Di', 'Mi', 'Do', 'Fr', 'Sa', 'So'],
               tonight='Heute Abend raus', done='Steht draußen', due='Heute abgeholt', nothing='Heute nichts. Dann:',
               today='Heute', late='Einen Tag später: Feiertag'),
}
KERB = 'night || due'          # the bins stand at the kerb the evening before and on the morning itself
TILE_X, TILE_W, TILE_GAP, TILE_TOP, TILE_H = 16, 104, 6, 328, 146


def write(sc, s, size, x, y, font, ink='ink', hidden=None, align='start'):
    g, width = word(s, size, font=font[0], axes=font[1], x=x, y=y, align=align)
    sc.add(g.simplify(0.6), ink, hidden)
    return width


def move_x(nodes, expr):
    for n in nodes:
        x0 = str(n['at'][0]).strip('{}')
        n['at'][0] = '{' + f'{x0} + ({expr}) / 8' + '}'


def street():
    """the right half of the upper part: a lamp-lit kerb at night, a fence by day; the bins placed by state"""
    sc = Scene()
    night, day = '{!night}', '{night}'
    lamp = (640, 52)
    sc.add(U(R(420, 262, 380, 2), R(420, 298, 380, 4)), 'paper', night)
    sc.add(U(*[line([(x0, 263), (x0 - 30, 298)], 1.5) for x0 in range(470, 800, 50)]), 'ink', night)
    sc.layers([('node', quad_lines([(420, 304), (800, 304), (800, 318), (420, 318)], 3, 1, 'paper'))], night)
    sc.add(U(R(752, 30, 3, 272), R(764, 30, 3, 272), R(lamp[0] - 4, 30, 124, 3), R(lamp[0] - 4, 40, 112, 3)), 'paper', night)
    head = P((lamp[0] - 24, lamp[1] + 4), (lamp[0] + 24, lamp[1] + 4), (lamp[0] + 12, 34), (lamp[0] - 12, 34))
    sc.add(head.buffer(2), 'paper', night)
    sc.add(head, 'ink', night)
    sc.add(R(lamp[0] - 14, lamp[1] + 2, 28, 5), 'paper', night)
    # a bin that stays in, by the dark hedge: a rim of light only
    f = bins.faces(470, 262, 120)
    sil = U(*[Polygon(v) for v in f.values()], C(518, 253, 9))
    sc.add(sil.buffer(1).difference(sil.buffer(-1)), 'paper', night)
    # by day: a board fence, the pavement in plain light
    for k in range(13):
        bx = 424 + k * 30
        board = P((bx, 150 + (k % 2) * 6), (bx + 13, 142 + (k % 2) * 6), (bx + 26, 150 + (k % 2) * 6), (bx + 26, 262), (bx, 262))
        sc.add(board.buffer(1, join_style=2).difference(board.buffer(-1, join_style=2)), 'ink', day)
        sc.layers([('node', lines((bx + 18, 160), (bx + 18, 260), (bx + 25, 160), (bx + 25, 260), 25, 1))], day)
    sc.add(U(R(420, 190, 380, 6), R(420, 236, 380, 6)), 'ink', day)
    sc.add(U(*[line([(x0, 263), (x0 - 30, 298)], 1.5) for x0 in range(470, 800, 50)], R(420, 262, 380, 2), R(420, 298, 380, 4)), 'ink', day)
    sc.layers([('node', quad_lines([(420, 304), (800, 304), (800, 318), (420, 318)], 4, 1))], day)
    # one drawing per kind; p<k>: 0 hidden, 1 left of two, 2 alone, 3 right of two
    for k, kind in enumerate(bins.KINDS, 1):
        start = len(sc.children)
        sc.layers(bins.engraved(kind, 600, 300, 196))
        nodes = sc.take(start)
        first, second = f'({KERB} ? out : nxt)', f'({KERB} ? out2 : nxt2)'
        sc.binding[f'p{k}'] = '{' + f'{first} == {k} ? ({second} ? 1 : 2) : ({second} == {k} ? 3 : 0)' + '}'
        for n in nodes:
            for c in (n['children'] if n['type'] == 'repeat' else [n]):
                c['hidden'] = '{' + f'!p{k}' + '}'
                x0, y0 = (str(v).strip('{}') for v in c['at'])
                c['at'] = ['{' + f'{x0} + (p{k} - 2) * 10.5' + '}', '{' + f'{y0} + dy' + '}']
        sc.children += nodes
    sc.binding['dy'] = '{' + f'{KERB} ? 0 : -5' + '}'
    return sc


def words(lang):
    t = WORDS[lang]
    sc = Scene()
    ink = "{night ? 'paper' : 'ink'}"
    write(sc, t['tonight'], 28, 32, 62, MID, ink, '{!night || done}')
    write(sc, t['done'], 28, 32, 62, MID, ink, '{!night || !done}')
    write(sc, t['due'], 28, 32, 62, MID, ink, '{night || !due}')
    write(sc, t['nothing'], 28, 32, 62, MID, ink, '{night || due}')
    for k, name in enumerate(t['kinds'], 1):
        size = fit(name, 104, 372, font=HEAVY[0], axes=HEAVY[1])
        write(sc, name, size, 28, 158, HEAVY, ink, '{' + f'({KERB} ? out : nxt) != {k}' + '}')
        write(sc, '+ ' + name, 40, 32, 208, MID, ink, '{' + f'({KERB} ? out2 : nxt2) != {k}' + '}')
    for d, name in enumerate(t['days']):
        write(sc, name, 44, 32, 254, MID, ink, '{' + f'wd != {d}' + '}')
    # why the day moved: as a line of its own, large enough to read from the hallway
    write(sc, t['late'], fit(t['late'], 26, 372, font=MID[0], axes=MID[1]), 32, 306, MID, ink, '{!late}')
    return sc


def week(lang):
    """seven tiles from today: today framed heavy under a black tab, each day's collections as signs"""
    t = WORDS[lang]
    sc = Scene()
    x0, tw, gap, top, th = TILE_X, TILE_W, TILE_GAP, TILE_TOP, TILE_H
    sc.add(U(*[R(x0 + i * (tw + gap), top, tw, th).difference(R(x0 + i * (tw + gap) + 2, top + 2, tw - 4, th - 4)) for i in range(1, 7)]), 'ink')
    sc.add(R(x0, top, tw, th).difference(R(x0 + 5, top + 5, tw - 10, th - 10)), 'ink')
    sc.add(R(x0, top, tw, 34), 'ink')
    write(sc, t['today'], 21, x0 + 9, top + 25, MID, 'paper')
    for d, name in enumerate(t['short']):
        start = len(sc.children)
        write(sc, name, 24, x0 + 10, top + 28, MID, 'ink', '{' + f'day0 == {d}' + '}')
        move_x(sc.children[start:], f'(({d} - day0 + 7) % 7) * {tw + gap}')
    start = len(sc.children)
    for k, kind in enumerate(bins.KINDS, 1):
        sc.layers(bins.icon(kind, x0 + tw / 2, top + th - 10, 58), '{' + f'a != {k} || b != 0' + '}')
        sc.layers(bins.icon(kind, x0 + 30, top + th - 10, 50), '{' + f'a != {k} || b == 0' + '}')
        sc.layers(bins.icon(kind, x0 + tw - 28, top + th - 10, 50), '{' + f'b != {k}' + '}')
    sc.repeat(sc.take(start), 7, dx=tw + gap, binding={'a': 'a', 'b': 'b'})
    return sc


if __name__ == '__main__':
    st = street()
    out = {'street': {'binding': st.binding, 'children': st.children}}
    for lang in WORDS:
        w, k = words(lang), week(lang)
        out[lang] = {'words': w.children, 'week': k.children}
    (HERE / 'bin_day.parts.json').write_text(json.dumps(out, ensure_ascii=False, separators=(',', ':')) + '\n')
    print('wrote bin_day.parts.json')
