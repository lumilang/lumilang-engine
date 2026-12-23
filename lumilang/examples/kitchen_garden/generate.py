#!/usr/bin/env python3
"""A kitchen garden at seven on an early summer morning. Four rows lie across the glass; water follows the finger along a
row, and the plants it has passed stand up. The plants themselves say how dry the ground is."""
import json
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import _common  # noqa: E402

DISC = "M0 50 C0 22.39 22.39 0 50 0 C77.61 0 100 22.39 100 50 C100 77.61 77.61 100 50 100 C22.39 100 0 77.61 0 50 Z"
# Hanken Grotesk SemiBold (SIL Open Font License): the ten figures under one another, a hundredth of the em a unit, and the degree sign
FIGURES = "M28.1 86.9C48.4 86.9 51.7 66.8 51.7 50.9C51.7 35.5 48.6 15.3 27.9 15.3C6.9 15.3 4.3 36.1 4.3 50.8C4.3 66.1 7.1 86.9 28.1 86.9ZM28.1 76.2C17.8 76.2 15.6 64.4 15.6 51.2C15.6 37.5 17.8 25.9 27.9 25.9C37.8 25.9 40.4 36.9 40.4 51.3C40.4 65 37.9 76.2 28.1 76.2ZM27.8 186L38.9 186L38.9 116.3L27.8 116.3L27.8 120.8C27.8 125.6 25.4 127.2 21 127.2L9.8 127.2L9.8 136.1L31.1 136.1L27.8 130.5ZM4.3 277.4L4.3 286L51.9 286L51.9 275.7L16.1 275.7L13.2 280C32.7 270.3 49.1 255.4 49.1 237.4C49.1 224.2 40.2 215.6 27.5 215.6C12.2 215.6 3.9 227.8 3.9 240.5L14.8 241.4C15.1 233.5 18.5 226.3 27.2 226.3C34.6 226.3 38.2 231.2 38.2 237.8C38.2 254.5 15.4 269.1 4.3 277.4ZM27.5 386.9C42.6 386.9 53 377.9 53 364.9C53 355.8 46.9 350.5 39.3 348.2C45 345.8 49.1 341.2 49.1 334.2C49.1 323.2 40.2 315.4 27.7 315.4C14.5 315.4 5 323.9 5 335.8L15.9 336.5C16 330.2 20.2 326 27.4 326C33.8 326 38 329.6 38 335.3C38 342.6 31.7 345.2 23.8 345.1L23.8 353.9C34.7 353.9 41.9 356.6 41.9 364.8C41.9 371.9 36.6 376.2 27.8 376.2C18.8 376.2 12.9 371.3 12.9 363.5L1.8 364.2C1.8 377.8 12.1 386.9 27.5 386.9ZM32.7 486L43.8 486L43.8 469.5L54.9 469.5L54.9 459.2L43.8 459.2L43.8 416.3L33.9 416.3L1.1 460.9L1.1 469.5L32.7 469.5ZM9.9 463.1L34.1 429L32.7 427.6L32.7 459.2L9.5 459.2ZM27.7 586.9C42.4 586.9 52.9 575.1 52.9 561.8C52.9 549.2 43.4 538.3 29.5 538.3C24.5 538.3 18.8 539.8 13.6 545.7L17 546.5L21.6 522L15.7 526.6L49.8 526.6L49.8 516.3L11.6 516.3L4.9 552.8L15.4 555.5C18.1 551.5 22.2 548.7 27.9 548.7C37 548.7 41.2 554.8 41.2 561.8C41.2 569.1 36.7 576.3 27.6 576.3C19.3 576.3 14.5 570.4 13.7 564.2L2.8 566.1C4.6 578 14.8 586.9 27.7 586.9ZM39.1 616.3L26.3 616.3L5.5 650C3.1 654 1.6 658.5 1.6 663C1.6 676.8 13 686.9 26.8 686.9C40.5 686.9 51.8 676.9 51.8 662.9C51.8 649.8 41.6 639.6 28.3 639.6C25.6 639.6 22.8 640.3 20.3 641.6L21.7 643.4ZM26.8 649.4C34.5 649.4 40.6 654.9 40.6 662.9C40.6 670.9 34.4 676.4 26.8 676.4C19.2 676.4 13 670.9 13 662.9C13 654.8 19.2 649.4 26.8 649.4ZM9.2 786L21.6 786L53 724.5L53 716.3L2.8 716.3L2.8 726.6L45.1 726.6L42 722.4ZM28 886.9C41.2 886.9 53.4 879.8 53.4 865.5C53.4 857.9 49.7 851.5 42.7 848.1C47.2 845.4 49.8 841 49.8 835C49.8 822.9 39.8 815.4 28.1 815.4C16.8 815.4 6.1 822.6 6.1 834.8C6.1 840.9 8.9 845.4 13.3 848.1C6.3 851.5 2.6 857.8 2.6 865.5C2.6 879.8 14.8 886.9 28 886.9ZM28 876.4C20.1 876.4 13.7 872.4 13.7 864.4C13.7 856.9 19.7 852.5 28 852.5C36.3 852.5 42.2 857 42.2 864.4C42.2 872.4 35.9 876.4 28 876.4ZM28.1 845C21.7 845 17.2 841.3 17.2 835.5C17.2 829.6 21.9 825.9 28.1 825.9C34.7 825.9 38.8 829.9 38.8 835.7C38.8 841.3 34.4 845 28.1 845ZM15.6 986L28.4 986L49.2 952.3C51.6 948.3 53.1 943.8 53.1 939.3C53.1 925.5 41.7 915.4 27.9 915.4C14.2 915.4 2.9 925.4 2.9 939.4C2.9 952.5 13.1 962.7 26.4 962.7C29.1 962.7 31.9 962 34.4 960.7L33 958.9ZM27.9 952.9C20.2 952.9 14.1 947.4 14.1 939.4C14.1 931.4 20.3 925.9 27.9 925.9C35.5 925.9 41.7 931.4 41.7 939.4C41.7 947.5 35.5 952.9 27.9 952.9Z"
DEGREE = "M21-41.9C28.9-41.9 35.4-48.3 35.4-56.3C35.4-64.2 28.9-70.6 21-70.6C13.1-70.6 6.6-64.2 6.6-56.3C6.6-48.3 13.1-41.9 21-41.9ZM21-49.4C17.2-49.4 14.1-52.4 14.1-56.3C14.1-60.1 17.2-63.1 21-63.1C24.9-63.1 28-60.1 28-56.3C28-52.4 24.9-49.4 21-49.4Z"


def num(v, d=2):
    """A number as short as it can be written."""
    t = f"{v:.{d}f}"
    t = t.rstrip("0").rstrip(".") if "." in t else t
    return "0" if t in ("-0", "") else t


class Pen:
    """Writes shapes measured in screen pixels as percent of a group W x H whose corner lies at (-ox, -oy)."""
    def __init__(s, W=800, H=480, ox=0, oy=0, out=None): s.W, s.H, s.ox, s.oy, s.out = W, H, ox, oy, [] if out is None else out
    def X(s, x): return "{(%s+%s)/%s}" % (num(s.ox), x, num(s.W / 100)) if isinstance(x, str) else round((s.ox + x) * 100 / s.W, 2)
    def Y(s, y): return "{(%s+%s)/%s}" % (num(s.oy), y, num(s.H / 100)) if isinstance(y, str) else round((s.oy + y) * 100 / s.H, 2)
    def w(s, v): return "{(%s)*%s%%}" % (v, num(100 / s.W, 5)) if isinstance(v, str) else num(v * 100 / s.W) + "%"
    def h(s, v): return "{(%s)*%s%%}" % (v, num(100 / s.H, 5)) if isinstance(v, str) else num(v * 100 / s.H) + "%"
    def add(s, n, hide=None):
        if hide: n["hidden"] = "{%s}" % hide
        s.out.append(n)
    def box(s, c, x, y, w, h, hide=None, kind=None):
        cx = f"({x})+({w})/2" if isinstance(w, str) or isinstance(x, str) else x + w / 2
        cy = f"({y})+({h})/2" if isinstance(h, str) or isinstance(y, str) else y + h / 2
        s.add({**(kind or {"type": "box"}), "class": c, "width": s.w(w), "height": s.h(h), "at": [s.X(cx), s.Y(cy)]}, hide)
    def poly(s, c, pts, hide=None): s.add({"type": "polygon", "class": c, "points": [[s.X(x), s.Y(y)] for x, y in pts]}, hide)
    def path(s, c, d, view, x, y, w, h, hide=None): s.box(c, x, y, w, h, hide, {"type": "path", "d": d, "view": view})
    def shape(s, c, d, x, y, w, h, vw=100, vh=100, hide=None): s.path(c, d, [0, 0, vw, vh], x, y, w, h, hide)
    def disc(s, c, x, y, r, hide=None, ry=None):
        s.add({"type": "path", "class": c, "d": DISC, "width": s.w(2 * r), "height": s.h(2 * (ry or r)), "at": [s.X(x), s.Y(y)]}, hide)
    def dot(s, c, x, y, r, hide=None): s.add({"type": "box", "class": ["o", c], "width": s.w(2 * r), "height": s.h(2 * r), "at": [s.X(x), s.Y(y)]}, hide)
    def group(s, x, y, **binding):
        n = {"type": "shapes", "width": s.w(s.W), "height": s.h(s.H), "at": [round((x + s.W / 2) / 8, 2), round((y + s.H / 2) / 4.8, 2)], "children": s.out}
        n["width"], n["height"] = f"{num(s.W / 8)}%", f"{num(s.H / 4.8)}%"
        return {**n, **({"binding": binding} if binding else {})}


def rr(w, h, r, tl=None, tr=None, br=None, bl=None):
    """A rectangle with round corners as an outline."""
    a, b, c, d = [r if q is None else q for q in (tl, tr, br, bl)]
    q, f = .4477, lambda *v: " ".join(num(x) for x in v)
    return (f"M{f(a, 0)} L{f(w - b, 0)} C{f(w - b * q, 0, w, b * q, w, b)} L{f(w, h - c)} C{f(w, h - c * q, w - c * q, h, w - c, h)} L{f(d, h)} "
            f"C{f(d * q, h, 0, h - d * q, 0, h - d)} L{f(0, a)} C{f(0, a * q, a * q, 0, a, 0)} Z")


def ease(e, ms, f="ease-in-out"): return {"expr": e, "ease": {"timing-function": f, "duration": ms}}


def classes(c):
    """Every ink as a class; the pair is an ink and how much of it."""
    return {n: {"fill-color": v if isinstance(v, str) else v[0], "background-color": v if isinstance(v, str) else v[0], **({} if isinstance(v, str) else {"opacity": v[1]})} for n, v in c.items()}


FOOT=[50,50]                                             # where the plant stands: one pair of values for all its parts
def put(P,n,w,h,dx,up,cx=.5,cy=.5):
    """A part w x h whose point (cx, cy) is dx right of the foot and `up` above it."""
    n.update(width=P.w(w),height=P.h(h),at=list(FOOT)); a=[round(cx*100-dx*100/w,1),round(cy*100+up*100/h,1)]
    if a!=[50,50]: n['anchor']=a
    P.out.append(n)
def leaf(P,c,d,L,W,dx,up,a,k=1): put(P,{'type':'path','class':c,'view':[-L,-W,2*L,2*W],'d':d,'rotate':'{%s}'%a if isinstance(a,str) else round(a,1)},2*L*k,2*W*k,dx,up)
def bar(P,c,dx,up,w,h): put(P,{'type':'box','class':c},w,h,dx,up,.5,0)
def disc(P,c,dx,up,r): put(P,{'type':'box','class':['o',c]},2*r,2*r,dx,up)
def shape(P,c,d,dx,up,w,h,vw,vh): put(P,{'type':'path','class':c,'d':d,'view':[0,0,vw,vh]},w,h,dx,up,0,0)
# a leaf's lit half is the one that looks up and right
TOM='M0 0 C4 -3 6 -2 9 -3 C9 -9 14 -12 18 -10 C17 -7 17 -5 18 -4 C22 -10 28 -11 31 -8 C29 -5 28 -4 29 -2 C33 -5 38 -3 41 0 C38 3 33 5 29 2 C28 4 29 6 30 9 C26 11 21 10 18 4 C17 6 16 8 17 11 C12 12 8 9 9 3 C6 2 4 3 0 0Z'
TOM_UP='M0 0 C4 -3 6 -2 9 -3 C9 -9 14 -12 18 -10 C17 -7 17 -5 18 -4 C22 -10 28 -11 31 -8 C29 -5 28 -4 29 -2 C33 -5 38 -3 41 0Z'
HEART='M0 0 C2 -9 10 -12 16 -8 C20 -5 23 -2 26 0 C23 3 20 6 16 8 C10 11 2 8 0 0Z'
HEART_UP='M0 0 C2 -9 10 -12 16 -8 C20 -5 23 -2 26 0Z'
STRAW='M0 -.9 L20 -.9 C18 -9 24 -14 31 -13 C32 -9 30 -5 27 -3 C32 -8 40 -7 43 0 C40 7 32 8 27 3 C30 5 32 9 31 13 C24 14 18 9 20 .9 L0 .9Z'
STRAW_UP='M20 -.4 C18 -9 24 -14 31 -13 C32 -9 30 -5 27 -3 C32 -8 40 -7 43 0Z'
LET='M0 0 C6 -5 12 -8 17 -13 C20 -18 25 -17 27 -14 C31 -18 37 -15 38 -10 C43 -10 45 -5 43 0 C46 4 43 9 38 10 C37 15 31 17 27 14 C24 17 19 17 17 12 C12 8 6 5 0 0Z'
LET_UP='M0 0 C6 -5 12 -8 17 -13 C20 -18 25 -17 27 -14 C31 -18 37 -15 38 -10 C43 -10 45 -5 43 0Z'
def mix(a,b,t): f=lambda c:[int(c[i:i+2],16) for i in(1,3,5)]; return '#%02x%02x%02x'%tuple(round(x+(y-x)*t) for x,y in zip(f(a),f(b)))
def flip(d): return re.sub(r'(-?[\d.]+) (-?[\d.]+)',lambda m:f"{m[1]} {num(-float(m[2]))}",d)
def low(d,up):
    tip=re.findall(r'[-\d.]+ [-\d.]+(?=Z)',up)[0]; x=float(tip.split()[0]); return f'M0 -1 L{x-4:g} -1 L{tip} '+d[len(up)-1:].strip()
SHAPE={'tom':(low(TOM,TOM_UP),TOM_UP,42,14),'hrt':(low(HEART,HEART_UP),HEART_UP,27,13),'str':(STRAW,STRAW_UP,44,15),'let':(low(LET,LET_UP),LET_UP,46,19)}
def two(P,c,kind,x,y,s,wet,dry,k=1,late=0):
    """A leaf and its lit half. It stands at `wet`, hangs at `dry` (degrees, 0 to the right, down is plus); the right side has the sun."""
    d,up,L,W=SHAPE[kind]; left=abs(wet)>90; st=s(round(late*.6,2))
    a=f'{num(dry,0)}{wet-dry:+.0f}*{st}+sin(i*140+{y*3:.0f})*5' if isinstance(st,str) else dry+(wet-dry)*st
    leaf(P,c+('l' if left else 'r')+'d',flip(d) if left and kind!='str' else d,L,W,x,y,a,k); leaf(P,c+('l' if left else 'r'),flip(up) if left else up,L,W,x,y,a,k)
def pair(P,c,kind,x,y,s,wet,dry,k=1,late=0): two(P,c,kind,x,y,s,-180-wet,-180-dry,k,late); two(P,c,kind,x,y,s,wet,dry,k,late)
def tomato(P,s):
    bar(P,'stake',0,78,3.4,80)
    pair(P,'tom2','tom',0,25,s,-12,76,1.05,0); pair(P,'tom2','tom',0,47,s,-28,72,.98,.3)
    bar(P,'stem',1,68,2.6,68)
    for n,(dx,h,r,c) in enumerate(((-9,17,6.2,'red'),(-1,11,6.8,'red'),(9,19,5.6,'orange'),(-8,39,5.2,'red'),(8,42,4.4,'unripe'))): cc=[f"{{i%{2+n%2}=={n%2}?'orange{q}':'{c}{q}'}}" if n in(0,3) else c+q for q in('d','')]; n<3 and disc(P,cc[0],dx,h,r); disc(P,cc[1],dx+r*.2,h+r*.06,r*.8)
    pair(P,'tom','tom',0,36,s,6,82,.9,.2); pair(P,'tom','tom',0,57,s,-20,78,.84,.5)
    two(P,'tom','tom',0,66,s,-126,-242,.7,.7); two(P,'tom','tom',0,67,s,-56,64,.74,.7)
def bean(P,s):
    shape(P,'stake2','M0 100 L25 0 L28 0 L3.4 100Z',-22,98,28,96,28,100); shape(P,'stake','M28 100 L3 0 L0 0 L24.6 100Z',-6,98,28,96,28,100)
    L=((-17,10,-158,-262,.95),(15,14,-20,72,1),(-12,32,-160,-258,.95),(11,34,-24,74,1),(-9,52,-154,-256,.9),(7,54,-28,76,.92),(-6,70,-150,-250,.8),(5,72,-36,78,.8),(-2,86,-138,-244,.66),(3,88,-52,80,.66))
    for n,(dx,h,a,b,q) in enumerate(L): two(P,'bean2' if n in(0,3) else 'bean','hrt',dx,h,s,a,b,q,round(h/120,1))
    for dx,h in((-5,28),(6,34),(-1,50)): shape(P,'pod','M4 0 C7 8 7 20 3 30 C0 22 0 8 2 0Z',dx,h,6,26,8,30)
def strawberry(P,s):
    for a,b,q,l in((-160,-187,1,0),(-20,8,1,0),(-134,-181,.95,.1),(-46,2,.95,.1)): two(P,'str2','str',0,6,s,a,b,q,l)
    for a,b,q,l in((-110,-174,.9,.3),(-70,-6,.9,.4)): two(P,'str','str',0,5,s,a,b,q,l)
    disc(P,'white',-13,13,4.4); disc(P,'eye',-13,13,1.7)
    for dx,h in((-25,3),(20,2),(3,0)): shape(P,'red','M50 100 C20 80 0 50 6 26 C16 10 38 12 50 14 C62 12 84 10 94 26 C100 50 80 80 50 100Z',dx-6.5,h+8,13,15,100,100); shape(P,'str2ld','M10 40 L50 0 L90 40 L62 30 L50 60 L38 30Z',dx-5.5,h+10,11,7,100,100)
def lettuce(P,s):
    for a,b,q,l in((-166,-186,1,0),(-14,6,1,0),(-140,-183,1,.1),(-40,3,1,.1)): two(P,'let2','let',0,4,s,a,b,q,l)
    for a,b,q,l in((-116,-164,.95,.3),(-64,-18,.95,.3)): two(P,'let','let',0,3,s,a,b,q,l)
    two(P,'let3','let',0,2,s,-86,-58,.8,.5)
    for dx,h in((17,20),(-22,14)): disc(P,'dew',dx,h,1.4)
COL={'stake':'#d2a878','stake2':'#94704f','stem':'#5d8750','red':'#d8452f','redd':'#a83228','orange':'#ee9440','oranged':'#c66f30','unripe':'#b5c266','unripd':'#8a9c50','pod':'#cdd68c','gloss':('#fff6e0',85),'white':'#fffaf0','eye':'#f0b93a'}
COL['unriped']=COL['unripd']
for n,lit,dark in(('tom','#a3bd69','#6c9552'),('tom2','#6f9858','#3d6b4c'),('bean','#b1c471','#789c5a'),('bean2','#76995a','#4b7a53'),('str','#93b866','#5c8c57'),('str2','#5e8e5a','#35664c'),('let','#cfd88f','#9fb970'),('let2','#97b56a','#639058'),('let3','#e6e9b0','#bfce87')):
    COL.update({n+'r':lit,n+'rd':dark,n+'l':mix(lit,'#2f6660',.3),n+'ld':mix(dark,'#1f4f55',.34)})
S0={**{n+'_held':0 for n in('beans','tomatoes','berries','lettuce')},'air':14,'soil':11,'night':4,'frost':0,'online':1,'barrel':140,'starts':730,'rain':15,'wait':0,'roof':20,'inside':19,'when':0,
 'beans':58,'beans_to':0,'beans_wet':0,'beans_run':0,'beans_last':'yesterday 20:10','beans_next':'today 7:30',
 'tomatoes':24,'tomatoes_to':0,'tomatoes_wet':0,'tomatoes_run':0,'tomatoes_last':'Saturday 7:30','tomatoes_next':'today 7:30',
 'berries':47,'berries_to':0,'berries_wet':0,'berries_run':0,'berries_last':'yesterday 7:30','berries_next':'today 7:35',
 'lettuce':66,'lettuce_to':0,'lettuce_wet':0,'lettuce_run':0,'lettuce_last':'yesterday 20:15','lettuce_next':'tomorrow 7:30'}
BEDS=(('beans',bean,212,9),('tomatoes',tomato,296,9),('berries',strawberry,370,8),('lettuce',lettuce,440,8))   # name, plant, where its feet stand, litres to the end of the row
EN=dict(beans='Beans',tomatoes='Tomatoes',berries='Strawberries',lettuce='Lettuce',soil='Soil',night='Tonight',frost='Frost',rain='Rain at',round='Watering at {floor(starts/100)}:{pad(starts%100,2)}',wait='The watering waits',litres='L',off='No connection',last='Last',next='Next')
DE=dict(beans='Bohnen',tomatoes='Tomaten',berries='Erdbeeren',lettuce='Salat',soil='Boden',night='Nachts',frost='Frost',rain='Regen um',round='Gießen um {floor(starts/100)}:{pad(starts%100,2)}',wait='Das Gießen wartet',litres='L',off='Keine Verbindung',last='Zuletzt',next='Wieder')
T=EN
DRY,WET=('#d9b083','#bf8c64'),('#6b4634','#523126')      # a bed from above, and its cut front
LEVELS=16
C={**COL,'ink':'#17383a','far':'#c3dad4','far2':'#a9c8b6','hedge':'#86ad83','hedged':'#5b8a70','hedgel':'#a9c48c','tree':'#6f9c7c','treel':'#9bbb84',
 'grass':'#c3d1a4','grassl':'#dfe4b6','rim':('#fff1c9',26),'clod':('#2a1510',30),'pebble':('#ffe9c4',30),'grassd':'#a3b98d','wetf':WET[1],'groove':('#2c1c1a',34),'water':'#9fd3e2','waterl':'#f0fbfa','waterd':'#6fb2c8',
 'sign':'#fffaea','signd':'#cdbd97','board':'#efe4c6','late':'#b23a1e','roof':'#d1704b','roofd':'#a24c36','wall':'#9dbdbb','walld':'#7a9fa2','wallw':'#4b7079',
 'tub':'#c5dcdd','tubd':'#a3c0c4','tubw':'#4f93ac','tubwd':'#39788f','hoop':'#4d6670','moon':'#ffffff','cloud':'#ffffff','cloudd':'#c9dde1','cloudw':'#a9c0cb',
 'glass':'#dcefe6','glassd':'#a9cfc6','glassl':'#fffbe6','frame':'#ffffff','framed':'#9dbab3','inside':'#4f8a72','insided':'#396c5c','shade':('#24405e',32),'shadeg':('#3f7a72',30),'dew':'#ffffff','brass':'#d9a441','brassd':'#a8742c','ice':'#1f5c94','puddle':('#cfe9ee',75)}
SHADES={f'{n}{l}':{'fill-color':mix(a,b,l/LEVELS)} for l in range(LEVELS+1) for n,(a,b) in zip(('top','face'),zip(DRY,WET))}
SHADE="{m<0?'%s':'%s{%s}'}"                              # one of the shades from dry to wet
def say(P,t,x,y,size=17,c='ink',align='start',hide=None,op=None):
    n={'type':'label','text':t,'class':[c if c[0]=='{' else c+'t','t%d'%size],'at':[P.X(x),P.Y(y-size*.36)],'anchor':[{'start':0,'middle':50,'end':100}[align],50]}
    if hide: n['hidden']='{%s}'%hide
    if op: n['opacity']='{%s}'%op
    P.out.append(n)
hill=lambda x:((x-430)/100)**2
def strip(P,c,y0,y1):
    """A band along a row, in six pieces: only what moves is painted again."""
    Y=lambda y,i:'{(%s+pow(k*1.3333%+g,2))/%g}'%(num(y),i*1.3333-4.3,P.H/100)
    P.out.append({'type':'repeat','count':6,'as':'k','children':[{'type':'polygon','class':c,'points':[['{k*16.67}',Y(y0,0)],['{k*16.67+16.67}',Y(y0,1)],['{k*16.67+16.67}',Y(y1,1)],['{k*16.67}',Y(y1,0)]]}]})
X0,DX,N=214,127,5
def far():
    P=Pen(800,128,0,-96); G={}
    P.shape('far','M0 60 C120 10 260 20 380 44 C520 0 700 6 800 40 L800 120 L0 120Z',0,100,800,120,800,120)
    P.shape('far2','M0 40 C160 70 260 10 420 30 C560 50 680 14 800 30 L800 90 L0 90Z',0,132,800,90,800,90)
    for x,y,w,h in((255,118,42,90),(392,130,32,74),(512,112,44,94)):
        P.shape('tree','M50 0 C80 20 100 48 96 70 C92 92 70 100 50 100 C30 100 8 92 4 70 C0 48 20 20 50 0Z',x,y,w,h); P.shape('treel','M56 4 C84 24 100 48 96 70 C92 90 74 98 60 98 C80 74 78 36 56 4Z',x,y,w,h)
    for i in range(24): q=17+5*abs(math.sin(i*2.1)); x=i*34; P.dot('hedged',x,190,q+5); P.dot('hedge',x+5,189,q+1)
    return P.group(0,96,**G)
def shed():
    P=Pen(146,184,0,-30); G={}; G['l']=ease('clamp(barrel/2,0,100)',900)
    P.box('wall',0,72,54,140); P.box('walld',0,72,20,140); P.box('wallw',26,100,18,34); P.box('sign',25,99,20,2); P.box('sign',25,133,20,2)
    P.poly('roof',[(0,34),(40,34),(66,76),(0,76)]); P.poly('roofd',[(0,73),(64,73),(67,79),(0,79)]); P.box('hoop',62,78,4,26); P.box('hoop',62,100,16,4)
    # the barrel is its own gauge
    X,Y,W,H=70,104,70,106; f=f'({Y}+{H}-({H}-6)*l/100)'
    P.shape('tubd','M6 0 L94 0 C100 30 100 70 94 100 L6 100 C0 70 0 30 6 0Z',X,Y,W,H); P.shape('tub','M30 0 L94 0 C100 30 100 70 94 100 L30 100Z',X,Y,W,H)
    P.box('tubwd',X+2,f,20,f'{Y+H}-{f}',hide='l<=0'); P.box('tubw',X+21,f,W-23,f'{Y+H}-{f}',hide='l<=0'); P.box('waterl',X+2,f,W-4,2,hide='l<=0')
    for y in(12,86): P.box('hoop',X-1,Y+y,W+2,3)
    P.box('hoop',X-3,Y-4,W+6,5)
    P.shape('sign',rr(70,28,3),X,Y+22,70,28,70,28); say(P,"{online?'{round(barrel)}':'–'} L",X+35,Y+44,22,'ink','middle')
    return P.group(0,30,**G)
def greenhouse():
    P=Pen(200,212,12,30); G={}; G['o']=ease('roof/100',500)
    P.poly('glassd',[(0,46),(30,0),(60,46),(60,176),(0,176)]); P.box('glass',60,46,122,130)
    for i,(h,w) in enumerate(((40,34),(52,40),(34,30))): P.shape('inside','M50 100 C40 70 10 66 0 40 C24 40 40 50 48 66 C44 36 34 20 40 0 C60 14 62 40 56 64 C64 46 80 34 100 34 C94 62 70 72 56 100Z',66+i*38,150-h,w,h)
    P.box('insided',60,150,122,5)
    P.poly('insided',[(30,0),(148,0),(182,46),(60,46)])                                                        # what is seen through the open roof
    # three sashes hang from the ridge
    for i in range(3):
        a,b=30+i*39.3,30+(i+1)*39.3; lx=lambda q:f'{q}+30*(1-o)+{8}*o'; ly='46*(1-o)-24*o'
        P.poly('glassl' if i!=1 else 'glass',[(a+1.5,0),(b-1.5,0),(lx(b-1.5),ly),(lx(a+1.5),ly)])
        P.poly('frame',[(lx(a+1.5),ly),(lx(b-1.5),ly),(lx(b-1.5),ly+'+3.4'),(lx(a+1.5),ly+'+3.4')]); m=lx((a+b)/2); P.poly('brass',[(m+'-5',ly+'-0.4'),(m+'+5',ly+'-0.4'),(m+'+5',ly+'+4'),(m+'-5',ly+'+4')])
    P.box('framed',28,-3,122,4); P.box('frame',58,44,126,4)
    for i in range(4): P.box('frame',58+i*40.6,46,4,130)
    P.poly('framed',[(-2,46),(28,-2),(32,-2),(2,46)]); P.box('framed',0,46,3,130)
    P.shape('sign',rr(54,30,4),94,56,54,30,54,30)
    say(P,"{online?'{round(inside)}':'–'}°",122,79,22,align='middle')
    return P.group(600,0,**G)
def run(P,c,y0,y1,end,hide=None,a=136,start=None):
    """A band along a row from its tap to `end`, in six pieces."""
    st=(800-a)/6; x0=f'max({a}+k*{st:g},{start})' if start else f'{a}+k*{st:g}'; x1=f'min({a+st:g}+k*{st:g},{end})'
    X=lambda x:'{(%s)/8}'%x; Y=lambda y,x:'{(%s+pow((%s-430)/100,2))/%g}'%(num(y),x,P.H/100)
    P.out.append({'type':'repeat','count':6,'as':'k','children':[{'type':'polygon','class':c,'points':[[X(x0),Y(y0,x0)],[X(x1),Y(y0,x1)],[X(x1),Y(y1,x1)],[X(x0),Y(y1,x0)]],'hidden':'{%s<=%s}'%(x1,x0)+('' if not hide else '')}]})
    if hide: P.out[-1]['children'][0]['hidden']='{%s||%s<=%s}'%(hide,x1,x0)
def bed(k,name,plant,y,litres):
    top=y-112; y=112; P=Pen(800,168); G={}; # f: how many plants the water has passed, in steps of 1.4; m: how wet the whole bed is, 0 to 1
    G.update(m=ease(f'clamp(({name}-20)/40,0,1)',1500),f=ease(f'max({name}_to,{name}_wet)/13.3-0.42',1200,'ease-out')); FX='(f+0.42)*89.1'
    lv=f'round(m*{LEVELS})'
    strip(P,'grassd',y+26,y+34); strip(P,f"{{'top'+{lv}}}" if 0 else SHADE%('top','top',lv),y-15,y+8); strip(P,SHADE%('face','face',lv),y+8,y+28)
    end='(100+7*f)' ; A=136
    # what was watered today is dark as far as it went
    wet=lambda c,y0,y1,skew: run(P,c,y0,y1,f'{A}+{FX}{skew:+g}','f<-0.41',a=126)
    wet(f'top{LEVELS}',y-15,y+8,6); wet(f'face{LEVELS}',y+8,y+28,-3)
    for c,yy,ry,dx in((f'top{LEVELS}',y-3.5,11.5,6),(f'face{LEVELS}',y+18,10,-3)): fx=f'({A+dx}+{FX})'; P.disc(c,fx,f'{yy}+pow(({fx}-430)/100,2)',9,hide='f<-0.41||f>7',ry=ry)
    for px,w in((276,34),(410,24),(530,38),(668,26)): P.disc('puddle',px,y+2+hill(px),w/2,hide=f'{name}<82',ry=2.6)
    d=''
    for q in range(9): px=20+(q*211+k*57)%620; py=2+(q*5)%11; d+=f'M{px} {py}l'.replace('l','L')+f'{px+4} {py-.6:g}L{px+6} {py+.6:g}L{px+2} {py+1.6:g}Z'
    P.path('pebble',d,[0,0,640,16],150,y+12,640,16); strip(P,'rim',y-15,y-13.4); strip(P,'groove',y+7,y+13)
    tall={'beans':116,'tomatoes':112,'berries':84,'lettuce':88}[name]
    P.out.append({'type':'repeat','count':N,'children':[]}); R=Pen(800,168,out=P.out[-1]['children'])
    x=f'{X0}+i*{DX}'
    FOOT[:]=[f'{{{X0/8:g}+i*{DX/8:g}+sin(i*200)}}',f'{{{y/1.68:.2f}+pow(i*{DX/100}-{(430-X0)/100:g},2)/1.68}}']
    put(R,{'type':'path','class':'shade','view':[0,0,100,100],'d':'M100 34 L66 10 L6 22 L0 60 L64 100 L100 80Z'},tall+12,15,-tall,8,0,0)
    s=lambda late:f'min(1,max(f-i*1.4{-late:+g},m*1.6))' if late else 'min(1,max(f-i*1.4,m*1.6))'
    plant(R,s)
    return P.group(0,top,**G)
def ribbon(name,y):
    """The water in the furrow ends in the finger. A dry row's tap lets a little out at rest."""
    top=y-24; y=24; P=Pen(800,64); G={}; A=136; H=lambda x:f'pow(({x}-430)/100,2)'; end=f'({A}+e*6.64)'; h=f'{name}_to<=0&&{name}_run==0'
    G.update(e=f'{{{name}_to}}',g=ease(f'{name}_run==2?1:0',900,'ease-in-out'),t='{g.uptime%1200/12}')
    tail=f'({A}+e*g*6.64)'; off='e<=0||g>0.99'
    run(P,'waterd',y+6.5,y+15.5,end,off,start=tail); P.disc('waterd',end,f'{y+11}+{H(end)}',9,hide=off,ry=4.5)
    run(P,'water',y+6.5,y+13,end,off,start=tail); P.disc('water',end+'+1',f'{y+9.9}+{H(end)}',7.5,hide=off,ry=3.4)
    P.disc('waterd',tail,f'{y+11}+{H(tail)}',6,hide='g<=0||'+off,ry=4.5); P.disc('water',tail+'+1',f'{y+9.8}+{H(tail)}',6,hide='g<=0||'+off,ry=3.3)
    P.out.append({'type':'repeat','count':9,'children':[]}); R=Pen(800,64,out=P.out[-1]['children']); x=f'({A}+i*74.67+t*0.7467)'
    R.add({'type':'path','class':'waterl','d':DISC,'width':P.w(26),'height':P.h(1.9),'at':[f'{{{x}/8}}',f'{{({y+8.6}+i%3*1.6+{H(x)})/0.64}}']},f'{x}>{end}-13||{x}<{tail}+13||{name}_held&&{x}<{end}-150')
    for k in range(4): P.disc('waterl',f'{end}+({(k-1.5)*7})*((t*{1+k%2})%100)/100+({(k-1.5)*3})',f'{y+8}+{H(end)}-pow({3.4+k%2},2)+pow(((t*{1+k%2})%100)/{12+k%2*2}-{3.4+k%2},2)',1.5,hide=f'{name}_held==0')
    n=P.group(0,top,**G); n['hidden']='{'+h+'}'; return n
def taps():
    P=Pen(60,290,-120,-190); G={}; G['t']='{online?max(0,sin(g.uptime%4200*3/35)):0}'
    for name,_,y,_2 in BEDS:
        y=y+hill(136); c=f'{name}>=30||{name}_to>0||{name}_wet>0'
        P.box('water',136,y+7.5,'t*26',6,hide=c); P.disc('water','136+t*26',y+10.5,3,hide=c+'||t<=0')
        P.box('brass',133,y+1,16,4.6); P.box('brass',143,y+2,6,8); P.box('brassd',138.4,y-4,2.4,5); P.shape('late',rr(13,3.4,1.7),133,y-6.5,13,3.4,13,3.4)
    return P.group(120,190,**G)
def signs():
    P=Pen(136,310,0,-190); G={}
    for name,_,y,litres in BEDS:
        yy=y+hill(70)-22
        P.poly('signd',[(60,yy+44),(72,yy+44),(72,yy+52),(66,yy+58),(60,yy+52)]); P.shape('signd',rr(134,46,3,tl=0,bl=0),-4,yy+2,134,46,134,46); P.shape('sign',rr(134,46,3,tl=0,bl=0),-2,yy,134,46,134,46)
        say(P,T[name],16,yy+18); w=f'{name}_to>0'
        say(P,'{round(%s)} %%'%name,16,yy+39,22,"{%s<30?'latet':'inkt'}"%name,hide=w+'||online==0'); say(P,'{fixed(%s_to*%g,1)} L'%(name,litres/100),16,yy+39,22,hide=f'{name}_to<=0||online==0')
        P.box('signd',16,yy+30,22,3,hide='online')
    return P.group(0,190,**G)
def drawers():
    """When each row had water and when it gets some: four boards that come out from behind the signs."""
    P=Pen(320,290,0,-190); G={}; G['out']=ease('when*177',420)
    for name,_,y,_2 in BEDS:
        yy=y+hill(70)-20
        P.box('board','out-46',yy,182,43); P.box('signd','out-46',yy+43,182,2)
        say(P,T['last']+' {%s_last}'%name,'out-36',yy+17,hide='out<1'); say(P,T['next']+' {%s_next}'%name,'out-36',yy+36,hide='out<1')
    return P.group(0,190,**G)
COLD=" {night<0?'–':''}{abs(round(night))}°"
def heaven():
    P=Pen(480,84,-136,-8); G={}
    P.path('ink',DEGREE,[-4,-80,50,100],'157+41.44*(1+(abs(air)>=10))',24.8,37,74); P.box('ink','144+(abs(air)<10)*8',58,14,7,hide='air>-0.5')
    P.shape("{frost?'ice':'moon'}",'M50 0 C77.6 0 100 22.4 100 50 C100 77.6 77.6 100 50 100 C34 86 26 68 26 50 C26 32 34 14 50 0Z',285,25,22,22)
    say(P,T['night']+COLD,314,42,22,hide='frost'); say(P,T['frost']+COLD,314,42,22,'ice',hide='frost==0'); say(P,T['soil']+' {round(soil)}°',314,68)
    say(P,T['rain']+' {rain}:00',436,78,22)
    return P.group(136,8,**G)
def cloud():
    P=Pen(240,64,-400,0); G={}; G['c']=ease('wait',360); G['t']='{online&&wait==0?max(0,sin(g.uptime%8400*3/70))*6:0}'
    k='(1+0.3*c)'; cx='(548-48*c-t)'; w=f'(116*{k})'; ht=f'(52*{k})'
    cl=lambda c,d: P.path(c,d,[0,0,128,60],f'{cx}-{w}/2',f'54-{ht}',w,ht)
    cl('cloud','M0 60 C0 40 20 34 34 38 C42 10 84 8 94 34 C112 26 130 40 128 60Z')
    cl('cloudd','M0 60 C0 46 8 42 20 42 C40 58 90 46 128 50 L128 60Z')
    return P.group(400,0,**G)
def fog():
    band=lambda x,y,w,h,o:{'type':'box','width':w,'height':h,'at':[round(x/8,2),round(y/4.8,2)],'style':{'background-color':'#f3f6f0','background-opacity':o,'border-radius':h//2}}
    return {'type':'box','id':'fog','width':'100%','height':'100%','at':[50,50],'children':[band(372,54,452,92,84),band(520,240,700,52,82),band(420,318,620,44,74),band(560,392,560,50,78),{'type':'label','text':T['off'],'at':[59,50],'style':{'font':'title','color':C['ink']}}],
      'style':{'opacity':0,'while':[{'state':'{online==0}','opacity':100,'duration':[900,600]}]}}
MM=134/25.4
def zones():
    Z=[]
    for name,_,y,_2 in BEDS:
        top=y-48 if name!='beans' else y-60; b=y+34
        Z.append({'type':'box','id':name,'width':664,'height':b-top,'at':[round((136+332)/8,2),round((top+b)/9.6,2)],'hidden':'{online==0}','drag':{'x':{'set':name+'_to','min':0,'max':100,'step':1},'start':'press','pressed':name+'_held','slop':'1mm'},'on':{'drag':'bed.water','drag-end':'bed.water'}})
    Z.append({'type':'box','id':'when','width':132,'height':272,'at':[8.25,71.6],'on':{'tap':{'set':{'when':'{when?0:1}'}}},'style':{'background-color':'#ffffff','background-opacity':0,'while':[{'state':'pressed','background-opacity':0,'duration':0}]}})
    Z.append({'type':'box','id':'cloud','width':190,'height':108,'at':[65,11.25],'hidden':'{online==0}','drag':{'x':{'set':'wait','min':0,'max':1,'step':1,'direction':'to-left','travel':f'{48/MM:.1f}mm','ease':{'duration':260}},'mode':'relative','slop':'1mm'},'on':{'drag-end':'round.wait'}})
    Z.append({'type':'box','id':'greenhouse','width':188,'height':128,'at':[88.2,14],'hidden':'{online==0}','drag':{'y':{'set':'roof','min':0,'max':100,'step':5,'direction':'to-top','travel':f'{62/MM:.1f}mm'},'mode':'relative','slop':'1mm'},'on':{'drag':'roof.set','drag-end':'roof.set'}})
    return Z
def document(t=EN):
    global T; T=t
    sky={'type':'box','id':'sky','width':'100%','height':'43.75%','at':[50,21.88],'style':{'background-color':'#c4e0ea','gradient-to':'#ffe9b8','gradient-direction':'to-bottom','fill-dither':True}}
    G0=Pen(); strip(G0,'grass',196,520); strip(G0,'grassl',196,199)
    for x0,x1,y,h in((330,800,263,8),(150,520,268,3),(420,800,341,6),(500,800,409,5)):          # the low sun lies on the grass
        G0.poly('grassl',[(x0,y+hill(x0)),((x0+x1)/2,y-h*.4+hill((x0+x1)/2)),(x1,y-h+hill(x1)),(x1,y+h*.5+hill(x1)),((x0+x1)/2,y+h*.35+hill((x0+x1)/2))])
    fig={'type':'figure','width':'5.18%','height':'15.42%'}; tens='abs(round(air))'
    kids=[sky,far(),greenhouse(),heaven(),{**fig,'id':'tens','d':'{floor(%s/10)}'%tens,'at':[22.59,11.95],'hidden':'{%s<10}'%tens},{**fig,'id':'ones','d':'{%s%%10}'%('('+tens+')'),'at':['{(180.72+41.44*(%s>=10))/8}'%tens,11.95]},{'type':'label','id':'round','text':"{wait?'%s':'%s'}"%(T['wait'],T['round']),'width':170,'at':[65.13,19.2],'style':{'color':C['ink'],'font':'body'}},cloud(),shed(),{'type':'shapes','id':'lawn','width':'100%','height':'100%','at':[50,50],'children':G0.out}]
    for k,b in enumerate(BEDS): kids+=[bed(k,*b),ribbon(b[0],b[2])]
    kids+=[taps(),drawers(),signs(),fog(),*zones()]
    d=_common.tidy({'lumilang':1,'id':'kitchen_garden','classes':{**classes(C),'o':{'border-radius':60},**{c+'t':{'color':C[c]} for c in('ink','ice','late')},'t17':{'font':'body'},'t22':{'font':'title'}},'components':{'figure':{'params':{'d':None},'root':{'type':'shapes','binding':{'tall':'{h * 10}'},'children':[{'type':'path','class':'ink','view':[0,0,56,1000],'d':FIGURES,'width':'100%','height':'{tall}','at':[50,'{(5 - d) * 100}'],'anchor':[50,50]}]}}},'root':{'type':'box','id':'garden','width':'100%','height':'100%','children':kids}})
    d['classes'].update({**SHADES,'top':SHADES['top0'],'face':SHADES['face0']}); return d
DAYS={'yesterday':'gestern','today':'heute','tomorrow':'morgen','Saturday':'Samstag'}
def german(state): return {k:re.sub('|'.join(DAYS),lambda m:DAYS[m[0]],v) if isinstance(v,str) else v for k,v in state.items()}
if __name__ == "__main__":
    sys.exit(_common.main(__file__, document, S0, docs={"de": lambda: document(DE)}, extra={"kitchen_garden-de.state.json": german(S0)}))
