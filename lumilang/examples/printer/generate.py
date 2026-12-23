#!/usr/bin/env python3
"""Generate printer.lumi.json and printer-de.lumi.json - a 3D printer's own panel, 480 x 480.

The bed fills the screen. The part on it is a solid cut at the layer that lies now; what is still to come is a fine line.
Every number stands at the thing it belongs to, and touching that thing opens what can be done with it.
"""
import json
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main, tidy  # noqa: E402

CL={}
class S:                      # the size of the group being drawn
    w=480;h=480
def cls(col,op=100,**k):
    n=re.sub(r'[^a-z0-9_]','','c'+col.strip('#').lower()+('' if op==100 else f'_{op}')+''.join('_'+a[0]+str(v) for a,v in k.items()))
    CL[n]={"fill-color":col,**({"opacity":op} if op!=100 else {}),**k}; return n
def b_(c):
    if not (isinstance(c,str) and c.startswith('#')): return c
    n='b'+c.strip('#').lower(); CL[n]={"background-color":c}; return n
def c_(c): return cls(c) if isinstance(c,str) and c.startswith('#') else c
def lcls(col,w,op=100):
    n=f"l{col.strip('#').lower()}_{str(w).replace('.','_')}"+('' if op==100 else f'_{op}')
    CL[n]={"stroke-color":col,"stroke-width":w,**({"opacity":op} if op!=100 else {})}; return n
def g(v): return f"{v:.2f}".rstrip('0').rstrip('.') if abs(v)>1e-9 else '0'
def pc(v,s): return "{(%s)/%g}"%(v,s/100) if isinstance(v,str) else round(v*100/s,2)
def P(p): return [pc(p[0],S.w),pc(p[1],S.h)]
def siz(v,s): return "{(%s)/%g*1%%}"%(v,s/100) if isinstance(v,str) else f"{round(v*100/s,2):g}%"
FULL={"width":"100%","height":"100%"}
def poly(c,*p,**k): return {"type":"polygon","class":c_(c),**FULL,"points":[P(q) for q in p],**k}
def line(c,*p,**k): return {"type":"line","class":c,**FULL,"points":[P(q) for q in p],**k}
def add(a,b): return a+b if not isinstance(a,str) and not isinstance(b,str) else f"{a if isinstance(a,str) else g(a)}+{b if isinstance(b,str) else g(b)}"
def half(a): return a/2 if not isinstance(a,str) else f"({a})/2"
def box(c,x,y,w,h,**k): return {"type":"box","class":b_(c),"width":siz(w,S.w),"height":siz(h,S.h),"at":{"x":pc(add(x,half(w)),S.w),"y":pc(add(y,half(h)),S.h)},**k}
def path(c,d,x=0,y=0,s=1,**k):
    v=[float(a) for a in re.findall(r'-?\d+\.?\d*',d)]; xs,ys=v[0::2],v[1::2]
    x0,x1,y0,y1=math.floor(min(xs)),math.ceil(max(xs)),math.floor(min(ys)),math.ceil(max(ys))
    return {"type":"path","class":c_(c),"d":d,"view":[x0,y0,x1-x0,y1-y0],"width":siz((x1-x0)*s,S.w),"height":siz((y1-y0)*s,S.h),"at":{"x":pc(add(x,(x0+x1)/2*s),S.w),"y":pc(add(y,(y0+y1)/2*s),S.h)},**k}
DISC="M0 50 C0 22 22 0 50 0 C78 0 100 22 100 50 C100 78 78 100 50 100 C22 100 0 78 0 50 Z"
def disc(c,x,y,r,ry=None,**k):
    ry=r if ry is None else ry; two=lambda v:v*2 if not isinstance(v,str) else f"({v})*2"
    return {"type":"path","class":c_(c),"d":DISC,"width":siz(two(r),S.w),"height":siz(two(ry),S.h),"at":{"x":pc(x,S.w),"y":pc(y,S.h)},**k}
FIGURES = {   # Hanken Grotesk Medium (SIL OFL 1.1), 200 units an em
    '0': "M56 2C95 2 102 -37 102 -70C102 -102 95 -141 56 -141C15 -141 10 -101 10 -70C10 -39 16 2 56 2ZM56 -17C35 -17 30 -42 30 -70C30 -98 35 -123 56 -123C76 -123 83 -100 83 -69C83 -40 76 -17 56 -17Z",
    '1': "M57 0L77 0L77 -139L57 -139L57 -130C57 -121 52 -117 44 -117L21 -117L21 -102L63 -102L57 -112Z",
    '2': "M9 -16L9 0L103 0L103 -18L30 -18L25 -11C62 -31 98 -61 98 -98C98 -124 80 -141 55 -141C25 -141 9 -117 9 -92L28 -90C28 -108 36 -122 54 -122C70 -122 78 -112 78 -97C78 -63 32 -33 9 -16Z",
    '3': "M55 2C85 2 105 -16 105 -42C105 -61 92 -71 76 -75C88 -80 98 -89 98 -104C98 -126 80 -141 55 -141C29 -141 11 -125 11 -101L30 -100C30 -113 39 -122 55 -122C69 -122 78 -114 78 -102C78 -86 64 -81 47 -81L47 -65C69 -65 86 -60 86 -42C86 -27 74 -17 56 -17C36 -17 24 -28 24 -44L4 -43C4 -16 25 2 55 2Z",
    '4': "M67 0L87 0L87 -33L109 -33L109 -51L87 -51L87 -139L69 -139L3 -48L3 -33L67 -33ZM19 -44L70 -116L67 -119L67 -51L18 -51Z",
    '5': "M56 2C84 2 105 -22 105 -48C105 -73 86 -95 59 -95C48 -95 37 -91 26 -79L32 -78L41 -129L31 -121L99 -121L99 -139L24 -139L11 -67L30 -62C36 -71 45 -76 56 -76C75 -76 85 -64 85 -48C85 -32 74 -17 55 -17C38 -17 28 -29 26 -43L6 -39C10 -16 30 2 56 2Z",
    '6': "M75 -139L53 -139L11 -71C6 -63 3 -55 3 -45C3 -18 26 2 53 2C80 2 102 -18 102 -46C102 -72 82 -92 55 -92C49 -92 43 -90 38 -87L40 -84ZM53 -75C69 -75 82 -63 82 -46C82 -29 69 -17 53 -17C37 -17 23 -29 23 -46C23 -63 37 -75 53 -75Z",
    '7': "M20 0L41 0L106 -125L106 -139L6 -139L6 -121L92 -121L86 -128Z",
    '8': "M56 2C82 2 106 -12 106 -41C106 -56 98 -69 83 -76C92 -81 98 -90 98 -103C98 -126 79 -141 56 -141C34 -141 14 -127 14 -103C14 -90 20 -81 29 -76C14 -69 6 -57 6 -41C6 -12 30 2 56 2ZM56 -17C40 -17 26 -25 26 -42C26 -58 38 -68 56 -68C74 -68 86 -58 86 -42C86 -25 72 -17 56 -17ZM56 -81C43 -81 33 -89 33 -102C33 -115 43 -123 56 -123C70 -123 79 -114 79 -101C79 -89 69 -81 56 -81Z",
    '9': "M33 0L56 0L98 -68C102 -76 105 -85 105 -94C105 -121 83 -141 56 -141C29 -141 7 -121 7 -94C7 -68 27 -47 53 -47C59 -47 65 -49 71 -53L69 -56ZM56 -65C39 -65 26 -77 26 -94C26 -111 40 -123 56 -123C72 -123 85 -111 85 -94C85 -77 72 -65 56 -65Z",
    ':': "M13 -70L35 -70L35 -94L13 -94ZM13 0L35 0L35 -24L13 -24Z",
}
def glyph(c,ch,x,y,s,**k): return path(c,FIGURES[ch],x,y,s/200,**k)
def digit(c,e,x,y,s,**k):
    """one live figure: ten outlines, the one of `e` shows"""
    return [glyph(c,str(n),x,y,s,hidden="{%s != %d}"%(e,n),**k) for n in range(10)]
def group(ch,id=None,b=None,**k): return {"type":"shapes",**({"id":id} if id else {}),**FULL,**k,**({"binding":b} if b else {}),"children":[c for c in flat(ch)]}
def flat(ch):
    for c in ch:
        if isinstance(c,(list,tuple)): yield from flat(c)
        elif c: yield c
def ease(e,ms,curve="ease-out"): return {"expr":e,"ease":{"timing-function":curve,"duration":ms}}
def mix(a,b,t):
    A=[int(a[i:i+2],16) for i in (1,3,5)];B=[int(b[i:i+2],16) for i in (1,3,5)]
    return '#'+''.join(f'{round(p+(q-p)*t):02X}' for p,q in zip(A,B))
def doc(children,id='printer'): return {"lumilang":1,"id":id,"classes":dict(CL),"root":{"type":"box","id":"root","width":"fill","height":"fill","children":list(flat(children))}}
def label(t,x,y,col,role='body',w=None,align='start',**k):
    """a live text of the panel's own face; x is its left, middle or right end"""
    w=w or 160; cx={'start':x+w/2,'center':x,'end':x-w/2}[align]
    return {"type":"label","text":t,"width":w,"text-align":align,"at":{"x":pc(cx,S.w),"y":pc(y,S.h)},"style":{"font":role,"color":col},**k}
C0=dict(wall='#D9E7E8',bed='#0E5A50',edge='#093B36',grid='#1B675C',gridm='#3C897B',shadow='#0A463E',part=['#9C2D10','#EF5829','#FF9B68'],inside=['#5A190B','#86280F','#AE3A1A'],rim='#FFC7A3',layer='#7A2410',wire='#EAF1E2',
 rod='#7E9296',rodl='#F4FAFA',head='#263A3C',headd='#172729',headf='#53696B',blk='#C5D0D0',blkd='#8FA0A1',neck='#9DAEAF',brass='#E4B548',brassd='#A97A20',flange='#A9BFC2',flanged='#8EA7AB',ink='#0A2A2C',cream='#F3F6EA',dim='#A9CDBF',thread='#F0592A',
 sheet='#F2F4EA',rule='#D5DBCF',ruled='#A9B5AA',soft='#51686A',key='#F5FAF9',keyd='#A7BDBF',warn='#FFD23F',red='#C4231C',cold='#1F6F8B')
# The bed, the parts on it and the head, drawn from one projection: straight from the front, 30 degrees above the bed.
PX=21.0; SIN,COS=.5,math.cos(math.radians(30)); CX,CY=240,291          # px a cm; where the bed's middle stands
TOP=CY-11*PX*SIN
def pr(x,y,z=0): return (CX+PX*x, CY-PX*y*SIN-PX*z*COS)
LIGHT=(-.55,-.55,.63); SX,SY=.5,.3                                      # toward the light; the shadow's run on the bed a cm of height
def norm(a,b,c):
    u=[q-p for p,q in zip(a,b)]; v=[q-p for p,q in zip(a,c)]; n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]); l=math.hypot(*n) or 1; return tuple(q/l for q in n)
def shade(n): return max(0,sum(a*b for a,b in zip(n,LIGHT)))
def ramp(p,t): return mix(p[0],p[1],t/.5) if t<.5 else mix(p[1],p[2],min(1,(t-.5)/.5))
def sg(a,b,n): return g(a) if abs(b)<.005 else f"{g(a)}{'+' if b>=0 else '-'}{n}*{g(abs(b))}"
def pair(p,q,n): return tuple(sg(p[i],q[i]-p[i],n) for i in (0,1))
# ---- the planter: two rings of facets. A facet is cut at the layer that lies now
Z=[0,3.0,6.42]; R=[3.2,4.7,4.1]; N=8; TURN=9
def V(r,i,k=1): a=math.radians(TURN+360/N*(i+(.5 if r==1 else 0))); return (k*R[r]*math.cos(a),k*R[r]*math.sin(a),Z[r])
def edges(r): return [e for i in range(N) for e in (((V(0,i),V(1,i)),(V(0,i+1),V(1,i))) if r==0 else ((V(1,i),V(2,i)),(V(1,i),V(2,i+1))))]
def ring(k,start,count,sx=0,sy=0,step=1):
    """the outline of the layer that lies now, `count` of its corners from `start` on; its corners walk from one ring's to the next's"""
    n=f"({start}{'+' if step>0 else '-'}i)"
    A,B=f"{TURN}+45*ceil({n}/2)",f"{TURN+22.5:g}+45*floor({n}/2)"
    fill=lambda t:t.replace("U0",U0).replace("U1",U1)
    return {"repeat":{"count":count,"x":fill("{(%s+%s*(U0*cos(%s)+U1*cos(%s)))/4.8}"%(f"{CX}+{sx:g}*z" if sx else CX,g(PX*k),A,B)),"y":fill("{(%s-%s*(U0*sin(%s)+U1*sin(%s)))/4.8}"%(f"{CY}-{sy:g}*z" if sy else YZ,g(PX*SIN*k),A,B))}}
def shape(c,*p,**k): return {"type":"polygon","class":c_(c),**FULL,"points":[q if isinstance(q,dict) else P(q) for q in p],**k}
U0,U1,YZ=f"({R[0]}*(1-t0)+{R[2]}*t1)",f"{R[1]}*t0*(1-t1)",f"{CY}-{PX*COS/10:.4f}*z"
def planter(c):
    sh=lambda v:pr(v[0]+SX*v[2],v[1]+SY*v[2]); out=[]; front,back,wire=[],[],{}
    out.append(poly(c['shadow'],*[pr(*V(0,i)) for i in range(N)],hidden="{z<=0}"))
    far=ring(1,13,9,PX*SX/10,PX*SIN*SY/10)
    out+=[shape(c['shadow'],*[pr(*V(0,i)) for i in (3,4,5,6)],far,hidden="{z<=0 || z>30}"),poly(c['shadow'],*[pr(*V(0,i)) for i in (3,4,5,6)],*[sh(V(1,i)) for i in (6,7,8,9,10)],hidden="{z<=30}"),
      shape(c['shadow'],*[sh(V(1,i)) for i in (2,3,4,5,6)],far,hidden="{z<=30}")]
    out.append(shape(c['rim'],ring(1,0,16),hidden="{z<=0}"))
    for r in (0,1):
        n=f't{r}'; hid="{z<=%s}"%g(Z[r]*10)
        for i in range(N):
            a,b,u,w=(V(0,i),V(0,i+1),V(1,i),V(1,i-1)) if r==0 else (V(1,i-1),V(1,i),V(2,i),V(2,i-1))
            for tri,up in (((a,b,u),1),((a,u,w),0)):
                nn=norm(*tri); mid=[sum(v[k] for v in tri) for k in (0,1)]
                if nn[0]*mid[0]+nn[1]*mid[1]<0: nn=tuple(-v for v in nn)
                see=-nn[1]*COS+nn[2]*SIN>0; k=1 if see else .945; A,B,D=[(v[0]*k,v[1]*k,v[2]) for v in tri]; p=lambda a,b:pair(pr(*a),pr(*b),n)
                pts=[pr(*A),pr(*B),p(B,D),p(A,D)] if up else [pr(*A),p(A,B),p(A,D)]
                (front if see else back).append(poly(ramp(c['part'],shade(nn)) if see else ramp(c['inside'],shade(tuple(-v for v in nn))),*pts,hidden=hid))
                if see:
                    for q in ([(B,D),(A,D)] if up else [(A,B),(A,D)]): wire[tuple(round(x,3) for v in q for x in v)]=(q,r)
    out.append(poly("f{min(12,round(z*0.6))}",*[pr(*V(0,i,.95)) for i in range(N)],hidden="{z<=0}")); out+=[*back,*front]
    for i in range(1,13):
        z=i*.5; r=0 if z<Z[1] else 1; t=(z-Z[r])/(Z[r+1]-Z[r]); pts=sorted((p for p in ([a[k]+(b[k]-a[k])*t for k in range(3)] for a,b in edges(r)) if p[1]<.3),key=lambda p:p[0])
        out.append(line(lcls(c['layer'],1,45),*[pr(*p) for p in pts],hidden="{z<%s}"%g(z*10)))
    out.append(shape(c['rim'],ring(1,7,10),ring(.945,16,10,step=-1),hidden="{z<=0}"))
    wc,wd=lcls(c['wire'],1),lcls(c['soft'],1); base=[pr(*V(0,i)) for i in range(N)]; out.append(line(wc,*base,base[0],hidden="{z>0}"))
    for (a,b),r in wire.values():                       # cream over the bed, dark over the wall
        p,q=pr(*a),pr(*b); n=f't{r}'; done="{z>=%s}"%g(Z[r+1]*10)
        if q[1]>=TOP: out.append(line(wc,pair(p,q,n),q,hidden=done)); continue
        k=max(0,(TOP-p[1])/(q[1]-p[1])); m=(p[0]+(q[0]-p[0])*k,TOP)
        if k>0: out.append(line(wc,pair(p,q,n),m,hidden="{%s>=%s}"%(n,g(k))))
        out.append(line(wd,tuple(f"{g(p[x])}+max({n},{g(k)})*({g(q[x]-p[x])})" for x in (0,1)),q,hidden=done))
    out+=[line(wc,pr(*V(1,i)),pr(*V(1,i+1)),hidden="{z>=30}") for i in range(3,7)]
    top=[pr(*V(2,i)) for i in range(N)]
    for p,q in zip(top,top[1:]+top[:1]):
        k=(TOP-p[1])/(q[1]-p[1]) if (p[1]-TOP)*(q[1]-TOP)<0 else None; m=(p[0]+(q[0]-p[0])*k,TOP) if k else None
        for u,v in ([(p,m),(m,q)] if k else [(p,q)]): out.append(line(wc if (u[1]+v[1])/2>TOP else wd,u,v,hidden="{z>=64}"))
    return out
# ---- a part with one outline all the way up
def prism(c,rings,cap,z,h,zmax,ox=0,oy=0,hide='0',dead=None):
    """rings: outlines in cm, the outer counter-clockwise, holes clockwise; cap: convex pieces of the top; z: its height's name in mm, h: full height in mm"""
    tone=(lambda k:"{%s?'%s':'%s'}"%(dead,cls(mix(k,c['bed'],.62)),cls(k))) if dead else (lambda k:k)
    H=f"min({z},{h})"; up=lambda p,k=1:(pr(p[0]+ox,p[1]+oy)[0],f"{g(pr(p[0]+ox,p[1]+oy)[1])}-{H}*{g(PX*COS/10*k)}"); fl=lambda p:pr(p[0]+ox,p[1]+oy)
    sh=lambda p:(sg(fl(p)[0],PX*SX/10,H),f"{g(fl(p)[1])}-{H}*{g(PX*SY*SIN/10)}"); hid="{%s<=0 || %s}"%(z,hide); out=[]; side=[]
    for ring in rings:
        for a,b in zip(ring,ring[1:]+ring[:1]):
            n=(b[1]-a[1],a[0]-b[0]); l=math.hypot(*n); n=(n[0]/l,n[1]/l,0)
            if n[0]*SX+n[1]*SY>0: out.append(poly(c['shadow'],fl(a),fl(b),sh(b),sh(a),hidden=hid))
            if n[1]<-.02: side.append((max(a[1],b[1]),poly(tone(ramp(c['part'],shade(n)+.08)),fl(a),fl(b),up(b),up(a),hidden=hid)))
    out+=[poly(c['shadow'],*[sh(p) for p in q],hidden=hid) for q in cap]
    out+=[s for _,s in sorted(side,key=lambda s:-s[0])]
    out+=[poly(tone(c['rim']),*[up(p) for p in q],hidden=hid) for q in cap]
    wc=lcls(c['wire'],1); top=lambda p:(fl(p)[0],fl(p)[1]-h*PX*COS/10)
    for ring in rings:
        out.append(line(wc,*[top(p) for p in ring+ring[:1]],hidden="{%s>=%s || %s}"%(z,h,dead or hide)))
        out+=[line(wc,(fl(p)[0],up(p)[1]),top(p),hidden="{%s>=%s || %s}"%(z,h,dead or hide)) for p in ring if p[1]<max(q[1] for q in ring)-.01]
        out.append(line(wc,*[fl(p) for p in ring+ring[:1]],hidden="{%s>0 || %s}"%(z,hide)))
    return out
CLIP=[(-1.7,-1.3),(1.7,-1.3),(1.7,1.3),(1.0,1.3),(1.0,-.6),(-1.0,-.6),(-1.0,1.3),(-1.7,1.3)]
CLIPCAP=[[(-1.7,-1.3),(1.7,-1.3),(1.7,-.6),(-1.7,-.6)],[(-1.7,-.6),(-1,-.6),(-1,1.3),(-1.7,1.3)],[(1,-.6),(1.7,-.6),(1.7,1.3),(1,1.3)]]
SPOTS=[(-4.6,3.4),(4.6,3.4),(-4.6,-2.6),(4.6,-2.6)]
BR=[(-6,-4),(6,-4),(6,-2.8),(-3.4,4.6),(-6,4.6)]; BH=[(-4.8,-2.8),(-4.8,3.4),(-4.2,3.4),(3.4,-2.8)]
BRCAP=[[(-6,-4),(6,-4),(6,-2.8),(-6,-2.8)],[(-6,-2.8),(-4.8,-2.8),(-4.8,3.4),(-6,3.4)],[(-6,3.4),(-4.2,3.4),(-3.4,4.6),(-6,4.6)],[(-4.2,3.4),(3.4,-2.8),(6,-2.8),(-3.4,4.6)]]
def bed(c):
    x0,y0=pr(-11,11); x1,y1=pr(11,-11); out=[box(c['bed'],x0,y0,x1-x0,y1-y0),box(c['edge'],x0,y1,x1-x0,6)]
    for m in (0,1):
        k=c['gridm'] if m else c['grid']
        for i in range(1,22):
            if ((i-11)%5==0)==bool(m): x=round(x0+i*PX); y=round(y0+i*PX*SIN); out+=[box(k,x,y0,1,y1-y0),box(k,x0,y,x1-x0,1)]
    return out
def head(c):
    X=lambda v:f"nx{'+' if v>=0 else '-'}{g(abs(v))}"; Y=lambda v:f"ny{'+' if v>=0 else '-'}{g(abs(v))}"
    b=lambda k,x,y,w,h,**o:box(k,X(x),Y(y),w,h,**o); p=lambda k,*q:poly(k,*[(X(x),Y(y)) for x,y in q])
    T="(i/15*cut)"
    pts={"repeat":{"count":16,"x":"{(nx+60*%s*(1-%s)+%s*%s*(404-0.55*ro-nx))/4.8}"%(T,T,T,T),"y":"{(ny-74-84*%s*(1-%s)+%s*%s*(148+0.83*ro-ny))/4.8}"%(T,T,T,T)}}
    arm=lambda y,h,k:box(k,"nx",Y(y),"470-nx",h)
    return [arm(-60,5,c['rod']),arm(-60,1,c['rodl']),arm(-41,5,c['rod']),arm(-41,1,c['rodl']),
      box(c['headd'],459,Y(-66),12,37),box(c['headf'],459,Y(-66),12,1),{"type":"line","class":lcls(c['thread'],3),**FULL,"points":[pts]},
      b(c['blk'],-5,-78,10,8),b(c['head'],-23,-71,46,43),b(c['headd'],13,-71,10,43),
      disc(c['headf'],X(-4),Y(-50),15),disc(c['headd'],X(-4),Y(-50),12.5),disc(c['headf'],X(-4),Y(-50),4),
      *[p(c['headf'],*[(-4+r*math.cos(a+q*math.pi/2),-50+r*math.sin(a+q*math.pi/2)) for r,a in ((3,-.3),(11,-.1),(11,.5),(3,.5))]) for q in range(4)],
      b(c['neck'],-5,-28,10,4),b("h{round(clamp((nozzle-30)/12.5,0,12))}",-13,-24,26,12),b(c['blkd'],-13,-24,26,1),
      p(c['brass'],(-7,-12),(7,-12),(7,-8),(1.6,0),(-1.6,0),(-7,-8)),p(c['brassd'],(2,-12),(7,-12),(7,-8),(1.6,0),(.6,0))]
NX=f"{{{CX}+{PX/10:g}*(x-110)}}"; NY=f"{{{CY}-{g(PX*SIN/10)}*(y-110)-{g(PX*COS/10)}*zh}}"
VX,VY,VW,VH=9,172,462,236           # a view lies on the bed and nowhere else
COMMA=[False]
def dec(e,d):
    """a number with its decimals, with the comma where the language has one"""
    if not COMMA[0]: return "{fixed(%s,%d)}"%(e,d)
    k=10**d; return "{%s<%g?'-':''}{floor((round(abs(%s)*%d))/%d)},{pad(round(abs(%s)*%d)%%%d,%d)}"%(e,-.5/k,e,k,k,e,k,k,d)
GONE="(sel==0 && end0<900) || (sel==1 && end1<900) || (sel==2 && end2<900) || (sel==3 && end3<900)"
def icon(ch,w,h,id):
    return {**group(ch,id),"width":w,"height":h,"at":{"x":50,"y":50}}
def arrow(c,l):
    S.w,S.h=24,24; a={'u':(0,-1),'d':(0,1),'l':(-1,0),'r':(1,0),'zu':(0,-1),'zd':(0,1)}[l]; P2=lambda f,s:(12+a[0]*f-a[1]*s,12+a[1]*f+a[0]*s); k=lcls(c['ink'],3)
    o=[line(k,P2(-8,0),P2(8,0)),line(k,P2(2,-6),P2(8,0),P2(2,6))]
    if l[0]=='z': o=[line(k,P2(-7,0),P2(5,0)),line(k,P2(-1,-6),P2(5,0),P2(-1,6)),line(k,(4,2),(20,2)) if l=='zu' else line(k,(4,22),(20,22))]
    S.w,S.h=VW,VH; return icon(o,24,24,'arrow_'+l)
def view(c,n,ch,id,anim=320):
    S.w=S.h=480
    k='plate'; CL[k]={"background-color":c['sheet'],"border-radius":0}
    return {"type":"box","id":id,"class":k,"width":VW,"height":VH,"hidden":f"{{view!={n} && was!={n}}}","at":{"x":50,"y":{"expr":f"view=={n} ? {round((VY+VH/2)/9.6,2)} : 62.4","ease":{"timing-function":"ease-out","duration":anim}}},"children":list(flat(ch))}
def lab(t,x,y,col,role='body',w=120,al='start',**k): return label(t,x,y,col,role,w,al,**k)
def curve(c,arr,arr2,col,x0,x1,y,n=40):
    w=(x1-x0)/n
    return {"type":"repeat","count":n,"as":"k","binding":{"p":{"$":arr},"q":{"$":arr2}},"children":[{"type":"line","class":lcls(col,2),**FULL,"points":[["{(%g+k*%g)/%g}"%(x0,w,S.w/100),"{(%g-p*%g)/%g}"%(y(0),y(0)-y(1),S.h/100)],["{(%g+k*%g)/%g}"%(x0+w,w,S.w/100),"{(%g-q*%g)/%g}"%(y(0),y(0)-y(1),S.h/100)]]}]}
def temps(c,t,key,inner,close):
    S.w,S.h=VW,VH; y=lambda v:196-v*134/260; X0,X1=34,262; ch=[]
    art=[line(lcls(c['rule'],1),(X0,y(v)),(X1,y(v))) for v in (0,50,100,150,200,250)]+[line(lcls(c['rule'],1),(X0+(X1-X0)*i/4,y(0)),(X0+(X1-X0)*i/4,y(0)+4)) for i in range(5)]
    NC,BC=c['part'][1],c['edge']
    art+=[line(lcls(NC,1),(X0,f"{y(0):g}-nozzle_set*{134/260:.4f}"),(286,f"{y(0):g}-nozzle_set*{134/260:.4f}"),hidden="{nozzle_set==0}"),line(lcls(BC,1),(X0,f"{y(0):g}-bed_set*{134/260:.4f}"),(342,f"{y(0):g}-bed_set*{134/260:.4f}"),hidden="{bed_set==0}")]
    cols=((312,'nozzle_set',0,260,'nozzle',NC,'nozzle.set',t['nozzle']),(371,'bed_set',0,110,'bedt',BC,'bed.set',t['bed']),(430,'fan',0,100,'fan',c['cold'],'fan.set',t['fan']))
    tr=[];kn=[]
    for x,k,lo,hi,act,col,verb,name in cols:
        top=62 if k!='bed_set' else y(110); sc=(196-top)/(hi-lo)
        tr+=[box(c['rule'],x-4,top,8,196-top),box(col,x-4,f"196-min({act},{hi})*{sc:.4f}",8,f"min({act},{hi})*{sc:.4f}")]
        kn.append({"type":"box","id":"set_"+k,"width":56,"height":round(196-top),"at":{"x":pc(x,VW),"y":pc((196+top)/2,VH)},"drag":{"y":{"set":k,"min":lo,"max":hi,"step":5,"direction":"to-top"},"mode":"relative","zone":{"pad":17}},"on":{"drag-end":verb},"children":[]})
        CL['knobv']={"background-color":c['ink'],"border-radius":6}
        kn.append({"type":"box","class":"knobv","width":54,"height":32,"at":{"x":pc(x,VW),"y":"{(196-%s*%.4f)/%g}"%(k,sc,VH/100)},"children":[inner("{%s==0?'%s':'{%s}%s'}"%(k,t['off'],k,' %' if k=='fan' else '°'),'#FFFFFF')]})
        kn.append(lab(name,x,224,c['soft'],'label',64,'center'))
    ax=[lab(str(v),X0-6,y(v),c['soft'],'label',30,'end') for v in (0,100,200)]+[lab(t['min20'],X0+2,214,c['soft'],'label',60),lab(t['now2'],X1,214,c['soft'],'label',60,'end')]
    ch=[group(art,'chart'),group([curve(c,'bed_a','bed_b',BC,X0,X1,y)],'bedcurve'),group([curve(c,'noz_a','noz_b',NC,X0,X1,y)],'nozcurve'),group(tr,'tracks'),*kn,*ax,
        lab(t['flow']+" "+dec('flow*speed/100',1)+" mm³/s",X0-6,30,c['ink'],'body',220,hidden="{run==0}"),
        key(c,'preheat',X0-10,10,150,44,{"tap":{"set":{"nozzle_set":210,"bed_set":60},"emit":"preheat"}},[inner(t['preheat'],c['ink'])],hid="{run!=0 || nozzle_set>0}",face=c['part'][2]),
        key(c,'cool',X0-10,10,150,44,{"tap":{"set":{"nozzle_set":0,"bed_set":0},"emit":"cooldown"}},[inner(t['cool'],c['ink'])],hid="{run!=0 || nozzle_set==0}"),close]
    return view(c,1,ch,'temps')
def first_view(c,t,key,inner,close):
    S.w,S.h=480,240                     # the drawing runs past its window: 60 px on the left, 60 above
    M=150; YB=150+60; p=.45*M; xs=[-14+60+p*i for i in range(4)]; xn=xs[-1]; hh=f"bead*{M}"; w=f"(0.0814/bead+0.2146*bead)*{M}"
    CL['bead']={"background-color":c['part'][1],"border-radius":99}; CL['beadn']={"background-color":c['part'][2],"border-radius":99}
    art=[]
    for i,x in enumerate(xs): art.append({"type":"box","class":"beadn" if i==3 else "bead","width":siz(w,S.w),"height":siz(hh,S.h),"at":{"x":pc(x,S.w),"y":"{(%g-bead*%g)/%g}"%(YB,M/2,S.h/100)}})
    q="max(0,0.18-bead)"
    for x in xs[:-1]:
        art.append(poly(c['part'][0],(x+p/2-20,f"{YB}-bead*{M}+1"),(x+p/2-7,f"{YB}-bead*{M}-{q}*190"),(x+p/2+2,f"{YB}-bead*{M}-{q}*120"),(x+p/2+9,f"{YB}-bead*{M}-{q}*230"),(x+p/2+20,f"{YB}-bead*{M}+1"),hidden="{bead>=0.17}"))
    nz=lambda col,*q:poly(col,*[(xn+a,f"{YB}-bead*{M}-{b}") for a,b in q])
    art+=[nz(c['brass'],(-62,0),(62,0),(140,84),(140,176),(-140,176),(-140,84)),nz(c['brassd'],(34,0),(62,0),(140,84),(140,176),(90,176),(90,84)),nz(c['part'][1],(-15,0),(28,0),(28,40),(58,80),(58,176),(-43,176),(-43,82),(-15,42)),nz(c['part'][2],(-28,0),(-15,0),(-15,42),(-43,82),(-43,176),(-58,176),(-58,80),(-28,40)),box(c['bed'],0,YB,480,10)]
    win={"type":"box","id":"gap","width":330,"height":160,"at":{"x":pc(165,VW),"y":pc(80,VH)},"style":{"background-color":c['wall']},"drag":{"y":{"set":"height","min":-.3,"max":.3,"step":.01,"direction":"to-top","travel":190},"mode":"relative"},"on":{"drag-end":"height.set"},"children":[{**group(art,'beads',{"bead":"{clamp(0.2+seen*(seen<1)+height-hzero,0.08,0.33)}"}),"width":480,"height":240,"at":{"x":pc(180,330),"y":pc(60,160)}}]}
    S.w,S.h=VW,VH
    ch=[win]
    # what lies on the bed, seen from above
    for i,(se,gap) in enumerate(((.07,1),(0,0),(-.08,-1))):
        x=8+i*107; f=c['key']; n=f'see{i}'
        CL[n]={"background-color":c['edge'],"border-radius":5,"border-width":3,"border-color":c['edge'],"while":[{"state":"{seen==%g}"%se,"border-color":c['warn'],"duration":120},{"state":"pressed","border-color":c['part'][2],"duration":[0,120]}]}
        S.w,S.h=100,38; pic=[]
        for k in range(5):
            y=2+k*7; 
            if gap==1: pic.append(box(c['part'][1],5,y+1,90,4))
            elif gap==0: pic.append(box(c['part'][1],5,y-1,90,6))
            else: pic+=[box(c['part'][1],5,y-1,90,7.5),line(lcls(c['part'][0],2),*[(6+j*8,y+6+(1.4 if j%2 else -1.2)) for j in range(12)])]
        S.w,S.h=VW,VH
        ch.append({"type":"box","id":n,"class":n,"width":101,"height":44,"at":{"x":pc(x+50,VW),"y":pc(208,VH)},"on":{"tap":{"set":{"seen":se,"hzero":"{height}"}}},"children":[group(pic,n+'p')]})
    g_="0.2+seen+height-hzero"; ch.append(lab("{seen>1?'%s':%s>0.235?'%s':%s<0.165?'%s':'%s'}"%(t['see'],g_,t['high'],g_,t['low'],t['ok']),10,173,c['ink'],'body',326))
    ch+=[lab("{height>0.001?'+':''}"+dec('height',2),398,70,c['ink'],'title',110,'center'),lab('mm',398,90,c['soft'],'label',60,'center'),
      key(c,'up',342,104,112,40,{"tap":{"set":{"height":"{clamp(height+hstep,-0.3,0.3)}"},"emit":"height.set"}},[inner(t['further'],c['ink'])]),
      key(c,'down',342,150,112,40,{"tap":{"set":{"height":"{clamp(height-hstep,-0.3,0.3)}"},"emit":"height.set"}},[inner(t['closer'],c['ink'])]),
      *[key(c,f'step{i}',342+i*58,196,54,34,{"tap":{"set":{"hstep":v}}},[inner(f"{v}".replace(".","," if COMMA[0] else "."),c['ink'],'label')],face=c['sheet'],**{"checked":"{hstep==%g}"%v}) for i,v in enumerate((.01,.05))],close]
    for k in ch:
        if str(k.get('id','')).startswith('step'): k['class']='chip'
    CL['chip']={"background-color":c['rule'],"border-radius":7,"while":[{"state":"checked","background-color":c['part'][2]},{"state":"pressed","background-color":c['ruled'],"duration":[0,120]}]}
    return view(c,2,ch,'first')
def spool_view(c,t,key,inner,close):
    S.w,S.h=VW,VH
    sx,sy=62,64
    rad=lambda e:f"sqrt(400+1400*clamp({e},0,1000)/1000)"
    art=[disc(c['flange'],sx,sy,48),disc(c['flanged'],sx,sy,45),disc(c['part'][2],sx,sy,"ro"),disc(c['part'][1],sx,sy,"ri"),disc(c['flange'],sx,sy,20),disc(c['sheet'],sx,sy,6)]
    TH=lcls(c['thread'],4); pipe=lcls(c['rule'],10)
    art+=[line(pipe,(150,20),(352,20)),line(pipe,(352,20),(352,70))]
    art+=[line(TH,(sx,f"{sy}-ro"),("min(110,40+p*3)",20),("min(352,70+p*2.82)",20),hidden="{p<=12}"),line(TH,(352,20),(352,"20+max(0,p-100)*0.9"),hidden="{p<100}")]
    # sensor, gears, nozzle
    art+=[box(c['head'],186,6,26,28),disc("{p>50?'okc':'warnc'}",199,20,6),box(c['head'],262,2,34,36),disc(c['blk'],279,10,7),disc(c['blk'],279,31,7),
       box(c['neck'],347,60,10,20),box("h{round(clamp((nozzle-30)/12.5,0,12))}",334,78,36,16),poly(c['brass'],(343,94),(361,94),(361,99),(354,110),(350,110),(343,99))]
    CL['okc']={"fill-color":c['gridm']}; CL['warnc']={"fill-color":c['warn']}
    art.append(line(lcls(c['part'][2],3),(352,110),(352,"110+flush*24"),hidden="{flush<=0}"))
    g0="{step!=0}"
    fact=lambda x,v,m,n,**k:[lab(v,x,156,c['ink'],'title',110,**k),lab(m,x,180,c['soft'],'body',110,**k),lab(n,x,204,c['soft'],'label',118,**k)]
    ch=[group(art,'path',{"ro":"{%s}"%rad('grams'),"ri":"{%s}"%rad('grams-need'),"p":ease("thread",700,"ease-in-out"),"flush":ease("step==4?1:0",400)}),
      *fact(14,"{grams} g","{round(grams/2.983)} m",t['left_g'],hidden=g0),*fact(118,"{need} g","{round(need/2.983)} m",t['need'],hidden=g0),
      *fact(222,"{abs(grams-need)} g","{round(abs(grams-need)/2.983)} m","{grams>=need?'%s':'%s'}"%(t['rest'],t['short']),hidden=g0),
      key(c,'change',326,150,128,64,{"tap":{"set":{"step":1},"emit":"filament.change"}},[inner(t['change'],c['ink'],w='94%',**{"max-lines":2})],hid="{step!=0 || (run==2 && alarm!=1)}",face=c['part'][2]),
      lab(t['pausefirst'],390,182,c['soft'],'label',128,'center',**{"max-lines":3},hidden="{step!=0 || run!=2 || alarm==1}")]
    for i in range(1,6):
        h="{step!=%d}"%i
        ch+=[lab(t[f's{i}'],14,152,c['ink'],'title',300,hidden=h),lab(t['s'+'xyzwv'[i-1]],14,180,c['soft'],'body',308,hidden=h),
          key(c,f'go{i}',326,150,128,64,{"tap":"filament."+('heat','unload','load','purge','resume')[i-1]},[inner(t[f's{i}k'],c['ink'],w='94%',**{"max-lines":2})],hid=h,face=c['part'][2])]
    dots=[box("{step>=%d?'dot1':'dot0'}"%i,14+(i-1)*34,208,28,5) for i in range(1,6)]
    CL['dot0']={"background-color":c['rule']}; CL['dot1']={"background-color":c['part'][1]}
    ch+=[group(dots,'steps',hidden="{step==0}"),close]
    return view(c,3,ch,'spoolview')
def top_view(c,t,key,inner,close):
    S.w=S.h=220
    art=[box(c['bed'],0,0,220,220)]
    for m in (0,1):
        for i in range(1,22):
            if ((i-11)%5==0)==bool(m): art+=[box(c['gridm'] if m else c['grid'],i*10,0,1,220),box(c['gridm'] if m else c['grid'],0,i*10,220,1)]
    P2=lambda x,y:(110+10*x,110-10*y)
    outl=lcls(c['wire'],1)
    pot=[P2(*V(0,i,1.0)[:2]) for i in range(N)]
    a16=[P2(*V(1,i)[:2]) for i in range(N)]
    parts=[group([line(outl,*a16,a16[0]),line(outl,*pot,pot[0])],'top0',hidden="{job!=0}"),group([line(outl,*[P2(*q) for q in r+r[:1]]) for r in (BR,BH)],'top2',hidden="{job!=2}")]
    cl=[]
    for i,(ox,oy) in enumerate(SPOTS):
        for q in CLIPCAP: cl.append(poly("{end%d<900 && layer>0?'gone':layer>0?'live':'todo'}"%i,*[P2(x+ox,y+oy) for x,y in q]))
        cl.append(line(outl,*[P2(x+ox,y+oy) for x,y in CLIP+CLIP[:1]]))
        x,y=P2(ox,oy); s=lcls(c['warn'],3); cl+=[line(s,(x-26,y-22),(x+26,y-22),(x+26,y+22),(x-26,y+22),(x-26,y-22),hidden="{sel!=%d}"%i),line(lcls(c['cream'],2),(x-20,y-16),(x+20,y+16),hidden="{end%d>900}"%i)]
    CL['gone']={"fill-color":c['ruled'],"opacity":40}; CL['live']={"fill-color":c['part'][1]}; CL['todo']={"fill-color":c['gridm']}
    parts.append(group(cl,'top1',hidden="{job!=1}"))
    hot=[{"type":"box","id":f"part{i}","width":100,"height":80,"at":{"x":pc(P2(*s)[0],220),"y":pc(P2(*s)[1],220)},"hidden":"{job!=1 || run==0}","on":{"tap":{"set":{"sel":i}}},"style":{"background-color":c['cream'],"background-opacity":0,"while":[{"state":"pressed","background-opacity":16,"duration":[0,200]}]}} for i,s in enumerate(SPOTS)]
    cross=lcls(c['part'][2],1)
    hx,hy="x","220-y"
    at=[group([line(cross,(hx,0),(hx,220)),line(cross,(0,hy),(220,hy)),disc(c['part'][2],hx,hy,6),disc(c['bed'],hx,hy,3)],'cross')]
    S.w,S.h=VW,VH
    sq={"type":"box","id":"xy","width":220,"height":220,"at":{"x":pc(118,VW),"y":pc(118,VH)},"children":[group(art,'bedtop'),*parts,*at,{"type":"box","id":"jog","width":"100%","height":"100%","hidden":"{run!=0}","drag":{"x":{"set":"x","min":0,"max":220,"step":1},"y":{"set":"y","min":0,"max":220,"step":1,"direction":"to-top"}},"on":{"drag-end":"head.move"},"children":[]},*hot]}
    xc=244; ch=[sq]
    idle="{run!=0}"
    for i,(n,k) in enumerate((('X','x'),('Y','y'),('Z','zh'))): ch+=[lab(n,xc+i*58,24,c['soft'],'label',20),lab(dec(k,1),xc+i*58,44,c['ink'],'body',58)]
    jog=lambda id,x,y,l,k,s,hi:key(c,id,x,y,46,44,{"tap":{"set":{k:"{clamp(%s%sjstep,0,%d)}"%(k,s,hi)},"emit":"head.move"}},[arrow(c,l)],hid=idle)
    ch+=[jog('yp',xc+50,66,'u','y','+',220),jog('ym',xc+50,114,'d','y','-',220),jog('xm',xc,90,'l','x','-',220),jog('xp',xc+100,90,'r','x','+',220),jog('zp',xc+160,66,'zu','zh','+',250),jog('zm',xc+160,114,'zd','zh','-',250)]
    ch+=[key(c,f'jst{i}',xc+i*46,176,42,44,{"tap":{"set":{"jstep":v}}},[inner(f"{v}".replace(".","," if COMMA[0] else "."),c['ink'],'body')],hid=idle,**{"checked":"{jstep==%g}"%v}) for i,v in enumerate((10,1,.1))]
    for k in ch:
        if str(k.get('id','')).startswith('jst'): k['class']='chip'
    ch.append(key(c,'home',xc+142,176,66,44,{"tap":"head.zero"},[inner(t['home'],c['ink'],'label')],hid=idle))
    ch+=[lab("{sel>=0 ? '%s {sel+1}' : '%s'}"%(t['part'],t['tap']),xc,92,c['ink'],'title',200,hidden="{run==0 || job!=1}"),
      lab(t['skiphow'],xc,130,c['soft'],'label',206,**{"max-lines":3},hidden="{run==0 || job!=1 || %s}"%GONE),lab(t['skipped'],xc,120,c['soft'],'body',200,hidden="{run==0 || job!=1 || !(%s)}"%GONE),
      key(c,'skip',xc,164,206,56,{"hold":{"set":{"skip":"{sel}"},"emit":"object.skip"}},[inner(t['skip'],c['red'],y=36),inner(t['hold'],c['soft'],'label',y=74)],hid="{run==0 || job!=1 || sel<0 || %s}"%GONE,hold=True),
      lab(t['flow']+" "+dec('flow*speed/100',1)+" mm³/s",xc,92,c['ink'],'body',200,hidden="{run==0 || job==1}"),lab(t['onepart'],xc,130,c['soft'],'label',200,**{"max-lines":3},hidden="{run==0 || job==1}"),close]
    return view(c,4,ch,'top')
T={'en':dict(left='left, done',nozzle='Nozzle',bed='Bed',fan='Fan',height='Height',of='of',pause='Pause',stop='Stop',hold='hold',resume='Resume',after='After this layer',now='Now',
 planter='Planter',clips='4 cable clips',bracket='Shelf bracket',start='Start',move='Move',preheat='Preheat',cool='Cool down',pausing='Pausing after layer {layer}',heating='Heating',done='Finished',off='off',
 left_g='on the spool',need='this job',rest='left after it',short='short by',change='Change filament',enough='enough',
 low='Rough, with ridges: too low',ok='Flat and closed: right',high='Round, with gaps: too high',see='What do the lines on the bed look like?',closer='closer',further='further',
 skip='Skip this part',skipped='skipped',tap='Touch a part',home='Home',xy='Head',flow='Flow',set='set',min20='20 min',
 a1='Filament has run out',a1b='The part is safe. Touch here to load the next spool.',a2="First layer doesn't stick",a2b='Lines lie too high. Touch here, bring the nozzle closer.',
 a3='Nozzle heats too slowly',a3b='Only +1° in 20 s, so it is off. Check plug, fan, restart.',a4='A part has come loose',a4b='Touch here and skip it. The other three go on.',a5='No connection',a5b='The printer goes on by itself. Last heard from at',
 a6='Take the part off',now2='now',clear='The bed is empty',j0='Planter',j1='Clips',j2='Bracket',part='Part',**{'if':'to print, done'},size="{job==0?'96 × 96 × 64 mm, 65 g':job==1?'4 × 34 × 26 × 12 mm, 16 g':'120 × 86 × 18 mm, 52 g'}",onepart='One part on the bed. Pause or Stop below act on all of it.',skiphow='A loose part drags its thread over the others. Skipping leaves it as it is.',pausefirst='Pause the print, then change it here.',load='Load',needs='needs {need} of {grams} g',lacks='{need-grams} g short',fin='Finished',lostk='Touch waits for the connection.',a6b='The bed is still warm. Below 35° it comes off by itself.',
 s1='Heat the nozzle',s2='Pull the old one out',s3='Push the new one in',s4='Press until it runs clean',s5='Ready',s1k='Heat to 210°',s2k='Pull out',s3k='It is in',s4k='Press 30 mm',s5k='Go on printing',sx='Warm, so it lets go without breaking.',sy='The printer pulls. Lift it off the spool.',sz='Cut the tip slanted. Push until it grips.',sw='The old colour must be gone.',sv='Loaded. The seam will hardly show.'), 'de':dict(needs='braucht {need} von {grams} g',lacks='{need-grams} g fehlen',fin='Fertig',lostk='Bedienen geht erst mit Verbindung.',left='Rest, fertig',nozzle='Düse',bed='Bett',fan='Lüfter',height='Höhe',of='von',pause='Pause',stop='Stopp',hold='halten',resume='Weiter',after='Nach dieser Schicht',now='Sofort',
 start='Drucken',preheat='Vorheizen',cool='Abkühlen',pausing='Pause nach Schicht {layer}',heating='Heizt auf',off='aus',
 left_g='auf der Spule',need='dieser Druck',rest='bleiben übrig',short='fehlen',change='Filament wechseln',
 low='Rau, mit Graten: zu tief',ok='Flach und dicht: richtig',high='Rund, mit Lücken: zu hoch',see='Wie sehen die Linien auf dem Bett aus?',closer='tiefer',further='höher',
 skip='Dieses Teil auslassen',skipped='ausgelassen',tap='Teil antippen',home='Nullpunkt',flow='Durchfluss',min20='20 min',
 a1='Filament ist zu Ende',a1b='Das Teil ist sicher. Hier antippen, neue Spule laden.',a2='Erste Schicht haftet nicht',a2b='Linien liegen zu hoch. Antippen, Düse tiefer stellen.',
 a3='Düse heizt zu langsam',a3b='Nur +1° in 20 s, also aus. Stecker prüfen, neu starten.',a4='Ein Teil hat sich gelöst',a4b='Antippen und auslassen. Die anderen drei laufen weiter.',a5='Keine Verbindung',a5b='Der Drucker druckt weiter. Letzte Meldung um',
 a6='Teil abnehmen',a6b='Das Bett ist noch warm. Unter 35° löst es sich von selbst.',load='Laden',now2='jetzt',clear='Das Bett ist leer',j0='Topf',j1='Clips',j2='Winkel',part='Teil',
 onepart='Ein Teil auf dem Bett. Pause und Stopp unten gelten für alles.',skiphow='Ein loses Teil zieht Fäden über die anderen. Es bleibt liegen, wie es ist.',pausefirst='Erst pausieren, dann hier wechseln.',
 **{'if':'Druckzeit, fertig'},size="{job==0?'96 × 96 × 64 mm, 65 g':job==1?'4 × 34 × 26 × 12 mm, 16 g':'120 × 86 × 18 mm, 52 g'}",
 s1='Düse heizen',s2='Altes Filament heraus',s3='Neues hinein',s4='Drücken, bis es rein ist',s5='Bereit',s1k='Auf 210°',s2k='Herausziehen',s3k='Ist drin',s4k='30 mm drücken',s5k='Weiter drucken',sx='Warm löst es sich, ohne zu brechen.',sy='Der Drucker zieht. Spule abnehmen.',sz='Spitze schräg schneiden, schieben.',sw='Die alte Farbe muss heraus sein.',sv='Geladen. Die Naht sieht man kaum.'),
}
def key(c,id,x,y,w,h,on,ch,fill=None,face=None,hid=None,hold=False,**k):
    f=face or c['key']; n='key'+f.strip('#').lower(); CL[n]={"background-color":f,"border-radius":7,"border-width":0,"while":[{"state":"pressed","background-color":c['red'] if hold else mix(f,c['ink'],.16),"duration":[400,200] if hold else [0,120]}]}
    return {"type":"box","id":id,"class":n,"width":w,"height":h,"at":{"x":pc(x+w/2,S.w),"y":pc(y+h/2,S.h)},"on":on,"children":ch,**({"hidden":hid} if hid else {}),**k}
def inner(t,col,role='body',w='100%',y=50,**k): return {"type":"label","text":t,"width":w,"text-align":"center","at":{"x":50,"y":y},"style":{"font":role,"color":col},**k}
def cross(c):
    a,b=S.w,S.h; S.w=S.h=20; o=icon([line(lcls(c['ink'],2),(3,3),(17,17)),line(lcls(c['ink'],2),(17,3),(3,17))],20,20,'x%d'%len(CL)); S.w,S.h=a,b; return o
def go(v): return {"tap":{"set":{"was":"{view}","view":v}}}
def overview(c,t):
    z=ease("layer*lh",120)
    TB={"z":z,"t0":ease("clamp(layer*lh/30,0,1)",120),"t1":ease("clamp((layer*lh-30)/34.2,0,1)",120)}
    stage=[group(bed(c),'bed')]
    stage+=[group(planter(c),'planter',TB,hidden="{job!=0}")]
    clips=[]
    for i in (0,1,2,3): clips+=prism(c,[CLIP],CLIPCAP,f'z{i}',12,120,*SPOTS[i],dead=f'end{i}<900')
    scr=[]
    q=pr(*SPOTS[2],0); import random; r=random.Random(4); pts=[(q[0]+30*math.sin(a*1.7+r.random())*(.5+.5*r.random()),q[1]-16-13*math.cos(a*2.3)*(.4+.6*r.random())) for a in range(46)]
    scr=[line(lcls(c['part'][1],2),*pts[k:k+16],hidden="{mess==0 || end2<900}") for k in (0,15,30)]
    stage+=[group([clips,scr],'clips',{f'z{i}':f"{{min(layer,end{i})*lh}}" for i in range(4)},hidden="{job!=1}")]
    stage+=[group(prism(c,[BR,BH],BRCAP,'z',18,180),'bracket',{"z":z},hidden="{job!=2}")]
    hd=group(head(c),'head',{"nx":NX,"ny":NY,"ro":"{sqrt(900+2349*clamp(grams,0,1000)/1000)}","cut":ease("thread>=100?1:0.26",500)})
    # the spool: what this job takes is the light outer part of the winding, what stays is the dark one
    rad=lambda e:f"sqrt(900+2349*clamp({e},0,1000)/1000)"
    sx,sy=404,74
    sp=group([disc(c['flange'],sx,sy,63),disc(c['flanged'],sx,sy,59),disc(c['part'][2],sx,sy,"ro"),disc(c['part'][1],sx,sy,"ri"),disc(c['flange'],sx,sy,30)],'spool',{"ro":"{%s}"%rad('grams'),"ri":"{%s}"%rad('grams-need')})
    out=[]
    things=[sp,hd]
    # time
    L="floor(rem*100/speed+0.5)"
    nite=cls_night(c); big=[digit(nite,"hour",22,76,72),glyph(nite,':',63,72,72),digit(nite,"a",82,76,72),digit(nite,"b",125,76,72)]
    out+=[group(big,'time',{"hour":f"{{floor({L}/60)}}","a":f"{{floor(({L}%60)/10)}}","b":f"{{{L}%10}}","dark":ease("light==0?1:0",600)},hidden="{run==5}")]
    clock=f"{{pad(floor(((now+{L})%1440)/60),2)}}:{{pad((now+{L})%60,2)}}"
    out+=[lab(f"{t['left']} {clock}",25,99,c['ink'],'body',210,hidden="{run==0 || run==5}",**{"while":[{"state":"{light==0}","color":c['cream'],"duration":500}]}),lab(f"{t['if']} {clock}",25,99,c['ink'],'body',290,hidden="{run!=0}"),lab(t['size'],25,122,c['soft'],'body',300,hidden="{run!=0}"),
      lab(t['needs'],25,122,c['soft'],'body',250,hidden="{run==0 || run==5 || grams<need}",**{"while":[{"state":"{light==0}","color":c['cream'],"duration":500}]}),lab(t['lacks'],25,122,c['red'],'body',250,hidden="{run==0 || run==5 || grams>=need}",**{"while":[{"state":"{light==0}","color":c['warn'],"duration":500}]}),
      lab(t['fin'],25,52,c['ink'],'title',250,hidden="{run!=5}"),lab(clock,25,82,c['ink'],'title',200,hidden="{run!=5}")]
    # the light and its cord
    b_('#ffffff'); b_(c['headf'])
    out+=[group([box(c['headd'],226,0,72,6),box("{light?'b%s':'b%s'}"%('ffffff',c['headf'][1:].lower()),230,6,64,3),line(lcls(c['soft'],1),(262,9),(262,34)),disc(c['part'][1],262,38,5)],'lamp'),
      {"type":"box","id":"light","width":56,"height":56,"at":{"x":pc(262,480),"y":pc(30,480)},"on":{"tap":{"set":{"light":"{light==0?1:0}"},"emit":"light.set"}},"style":{"background-color":c['cream'],"background-opacity":0,"border-radius":7,"while":[{"state":"pressed","background-opacity":45,"duration":[0,200]}]}}]
    out+=[lab("{grams}",sx,sy-6,c['ink'],'title',66,'center',**{"while":[{"state":"{light==0}","color":c['cream'],"duration":500}]}),lab("g",sx,sy+12,c['ink'],'label',30,'center',**{"while":[{"state":"{light==0}","color":c['cream'],"duration":500}]})]
    # layer, as a dimension beside the part
    x=66; yb=CY; top=f"{g(yb)}-hh*{g(PX*COS/10)}"
    dim=[line(lcls(c['cream'],1),(x,yb),(x,top)),line(lcls(c['cream'],1),(x-6,yb),(x+90,yb)),line(lcls(c['cream'],1),(x-6,top),(x+6,top)),line(lcls(c['part'][2],3),(x,yb),(x,f"{g(yb)}-z*{g(PX*COS/10)}")),]
    dy="{(%s-clamp(layer*lh,4,54)*%s)/4.8}"%(g(yb),g(PX*COS/10))
    out+=[group(dim,'layer',{"z":z,"hh":"{layers*lh}"},hidden="{run==0}")]
    out+=[{"type":"label","text":"{layer}","width":44,"text-align":"end","at":{"x":pc(34,480),"y":dy},"style":{"font":"title","color":c['cream']},"hidden":"{run==0}"}]
    of=lab(t['of']+" {layers}",67,yb+13,c['dim'],'label',60,'end',hidden="{run==0}"); of["style"]["background-color"]=c['bed']   # the plate's grid stops under the words
    out+=[of]
    tap=lambda id,x,y,w,h,on,**k:{"type":"box","id":id,"width":w,"height":h,"at":{"x":pc(x+w/2,480),"y":pc(y+h/2,480)},"on":on,"style":{"background-color":c['cream'],"background-opacity":0,"border-radius":7,"while":[{"state":"pressed","background-opacity":14,"duration":[0,200]}]},**k}
    out+=[tap('spool_touch',338,8,134,134,go(3)),tap('part_touch',95,180,376,165,go(4)),tap('layer_touch',9,180,86,165,go(2))]
    return stage,things,out
def cells(c,t):
    out=[]; Y=349
    for i,(n,v,s,go_) in enumerate(((t['nozzle'],"{round(nozzle)}°","{nozzle_set>0?'/ {nozzle_set}':'/ %s'}"%t['off'],1),(t['bed'],"{round(bedt)}°","{bed_set>0?'/ {bed_set}':'/ %s'}"%t['off'],1),(t['fan'],"{fan} %","",1),(t['height'],dec('height',2),"mm",2))):
        x=9+i*115.5
        out.append({"type":"box","id":f"cell{i}","width":115,"height":58,"at":{"x":pc(x+57.5,480),"y":pc(Y+29,480)},"on":go(go_),"style":{"background-color":c['bed'],"while":[{"state":"pressed","background-color":c['edge'],"duration":[0,120]}]},"children":[
          {"type":"label","text":n,"at":{"x":50,"y":26},"width":95,"style":{"font":"label","color":c['dim']}},
          {"type":"row","width":95,"at":{"x":50,"y":64},"gap":5,"align":"end","children":[{"type":"label","text":v,"style":{"font":"title","color":c['cream']},**({"reserve":"210°"} if i<2 else {"reserve":"-0,00" if COMMA[0] else "-0.00"} if i==3 else {})},*([{"type":"label","text":s,"style":{"font":"label","color":c['dim']}}] if s else [])]}]})
    return out
def strip(c,t):
    Y=421; H=50; pr_="{run!=2 || ask==1}"
    out=[{"type":"box","style":{"background-color":c['wall'],"while":[{"state":"{light==0}","background-color":mix(c['wall'],NIGHT,.54),"duration":600}]},"width":480,"height":68,"at":{"x":50,"y":pc(446,480)}}]
    bars=lambda col:[box(col,0,0,6,20),box(col,11,0,6,20)]
    out.append(key(c,'pause',9,Y,104,H,{"tap":{"set":{"ask":1}}},[inner(t['pause'],c['ink'])],hid=pr_))
    out.append(key(c,'resume',9,Y,104,H,{"tap":"print.resume"},[inner(t['resume'],c['ink'])],hid="{run!=4 || alarm==1}",face=c['part'][2]))
    out.append(key(c,'reload',9,Y,104,H,go(3),[inner(t['load'],c['ink'])],hid="{run!=4 || alarm!=1}",face=c['part'][2]))
    out.append(lab(t['heating'],61,Y+25,c['ink'],'body',104,'center',hidden="{run!=1 || alarm==3}"))
    out.append(key(c,'after',9,Y,226,H,{"tap":{"set":{"ask":0},"emit":"print.pause_layer"}},[inner(t['after'],c['ink'])],hid="{ask==0 || run!=2}",face=c['part'][2]))
    out.append(key(c,'nowkey',243,Y,120,H,{"tap":{"set":{"ask":0},"emit":"print.pause"}},[inner(t['now'],c['ink'])],hid="{ask==0 || run!=2}",face=c['part'][2]))
    out.append(key(c,'askback',371,Y,100,H,{"tap":{"set":{"ask":0}}},[cross(c)],hid="{ask==0 || run!=2}"))
    out.append(key(c,'stop',367,Y,104,H,{"hold":"print.cancel"},[inner(t['stop'],c['red'],y=36),inner(t['hold'],c['soft'],'label',y=74)],hid="{run<1 || run==5 || ask==1}",hold=True))
    w3=(88,74,96)
    x=9
    for i,(k,w_) in enumerate(zip(('j0','j1','j2'),w3)):
        o=key(c,'job%d'%i,x,Y,w_,H,{"tap":{"set":{"pick":i},"emit":"job.pick"}},[inner(t[k],c['ink'])],hid="{run!=0}",**{"checked":"{job==%d}"%i}); CL['jobkey']={"background-color":c['key'],"border-radius":7,"while":[{"state":"checked","background-color":c['part'][2]},{"state":"pressed","background-color":c['ruled'],"duration":[0,120]}]}; o['class']='jobkey'; out.append(o); x+=w_+8
    out.append(key(c,'start',x+6,Y,471-x-6,H,{"hold":"print.start"},[inner(t['start'],'#FFFFFF',y=36),inner(t['hold'],c['dim'],'label',y=74)],hid="{run!=0}",face=c['bed']))
    out.append(key(c,'pausing',9,Y,226,H,{"tap":"print.pause_undo"},[inner(t['pausing'],c['ink'])],hid="{run!=3}",face=c['part'][2]))
    out.append(key(c,'finish',9,Y,462,H,{"tap":"print.clear"},[inner(t['clear'],c['ink'])],hid="{run!=5}",face=c['part'][2]))
    # speed: the knob is the reading
    x0,w=121,238; k0,k1=x0+38,x0+w-38
    ticks=[line(lcls(c['rod'],1 if i%5 else 2),(k0+(k1-k0)*i/20,Y+H/2-(8 if i%5 else 14)),(k0+(k1-k0)*i/20,Y+H/2+(8 if i%5 else 14))) for i in range(21)]
    out.append({"type":"box","id":"speed","width":w,"height":H,"at":{"x":pc(x0+w/2,480),"y":pc(Y+H/2,480)},"hidden":"{(run!=2 && run!=4) || ask==1}","drag":{"x":{"set":"speed","min":50,"max":150,"step":5,"travel":k1-k0},"mode":"relative"},"on":{"drag-end":"speed.set"},"children":[]})
    out.append(group(ticks,'ticks',hidden="{(run!=2 && run!=4) || ask==1}"))
    n='knob'; CL[n]={"background-color":c['ink'],"border-radius":7}
    out.append({"type":"box","class":n,"width":74,"height":42,"at":{"x":"{(%g+(speed-50)*%g)/4.8}"%(k0,(k1-k0)/100),"y":pc(Y+H/2,480)},"hidden":"{(run!=2 && run!=4) || ask==1}","children":[inner("{round(speed)} %",'#FFFFFF')]})
    return out
def views(c,t):
    S.w,S.h=VW,VH; close=lambda:key(c,'close',VW-50,4,46,40,{"tap":{"set":{"was":"{view}","view":0}}},[cross(c)],face=c['sheet'])
    o=[]
    for f in (temps,first_view,spool_view,top_view): S.w,S.h=VW,VH; k=close(); k['id']='close_'+f.__name__; o.append(f(c,t,key,inner,k))
    S.w=S.h=480
    return [{"type":"box","id":"views","width":480,"height":960,"at":{"x":50,"y":100},"children":o}]          # as tall again as the screen: a closed view rests below its edge
def lost(c,t):
    w=mix(c['wall'],c['soft'],.18)
    return [{"type":"box","id":"away","width":480,"height":348,"at":{"x":50,"y":pc(174,480)},"hidden":"{online!=0}","style":{"background-color":c['wall'],"background-opacity":28}},
      {"type":"box","id":"wait","width":480,"height":68,"at":{"x":50,"y":pc(446,480)},"hidden":"{online!=0}","style":{"background-color":c['wall']},"children":[inner(t['lostk'],c['soft'])]}]
def alarms(c,t):
    CL['note']={"background-color":c['cream'],"while":[{"state":"pressed","background-color":c['dim'],"duration":[0,120]}]}
    CL['band']={"background-color":c['warn'],"border-radius":0,"while":[{"state":"pressed","background-color":mix(c['warn'],c['ink'],.15),"duration":[0,120]}]}
    o=[]
    for i,v in enumerate((3,2,1,4,0,0),1):
        o.append({"type":"box","id":f"alarm{i}","class":"band" if i<6 else "note","width":462,"height":60,"at":{"x":50,"y":pc(378,480)},"hidden":"{alarm!=%d || view!=0}"%i,"on":go(v),"children":[
          {"type":"label","text":t[f'a{i}'],"width":438,"at":{"x":50,"y":30},"style":{"font":"title","color":c['ink']}},{"type":"label","text":t[f'a{i}b']+(" {seen_at}" if i==5 else ''),"width":438,"at":{"x":50,"y":71},"style":{"font":"body","color":c['ink']}}]})
    return o
NIGHT='#041A26'
def cls_night(c):
    for i in range(31): CL[f'd{i}']={"fill-color":mix(c['ink'],c['cream'],i/30)}
    return "d{round(dark*30)}"
def dims():
    o=[night('dim_strip',26),night('dim_view',26)]; o[0].update(width=480,height=68,at={"x":50,"y":pc(446,480)}); o[1].update(width=VW,height=VH,at={"x":50,"y":pc(VY+VH/2,480)})
    o[1]['style']['while'][0]['state']="{light==0 && view!=0}"; o[1]['style']['while'][0]['duration']=300; return o
def night(id,op): return {"type":"box","id":id,"width":"fill","height":"fill","style":{"background-color":NIGHT,"opacity":0,"while":[{"state":"{light==0}","opacity":op,"duration":600}]}}
def build(lang='en',c=C0):
    COMMA[0]=lang=='de'
    CL.clear(); t=T[lang]; S.w=S.h=480
    for i in range(13): CL[f'h{i}']={"background-color":mix(c['blk'],c['part'][1],i/12)}
    for i in range(13): CL[f'f{i}']={'fill-color':mix(c['part'][1],c['inside'][1],i/12)}
    stage,things,out=overview(c,t)
    ch=[{"type":"box","style":{"background-color":c['wall']},"width":"fill","height":"fill"},*stage,*things,night('night',66),lost(c,t)[0],*cells(c,t),*out,*views(c,t),*strip(c,t),*dims(),lost(c,t)[1],*alarms(c,t)]
    d=doc(ch); d['classes'].update({k:CL[k] for k in [f'h{i}' for i in range(13)]+[f'd{i}' for i in range(31)]+[f'f{i}' for i in range(13)]}); return tidy(d)
ST=dict(run=2,job=0,layer=87,layers=214,lh=.3,x=78,y=80,zh=26.1,nozzle=210,nozzle_set=210,bedt=60,bed_set=60,fan=100,height=-.04,speed=100,rem=88,now=892,grams=312,need=39,view=0,was=0,ask=0,mess=0,end0=999,end1=999,end2=999,end3=999,alarm=0,light=1,online=1,seen=9,hzero=-.04,hstep=.01,jstep=10,step=0,thread=200,sel=-1,skip=-1,pick=0,flow=8.1,seen_at='14:52')

def hist(st,cold=False):
    n=[];b=[]
    for i in range(41):
        m=max(0,(i-34)*.35); n.append(min(210,24+m*62)+(2.2*math.sin(m*2.1)*math.exp(-m/7) if m>3 else 0) if cold else 210+.7*math.sin(i*1.7)); b.append(min(60,22+m*9.5) if cold else 60+.3*math.sin(i*1.1))
    n=[round(v,1) for v in n]; b=[round(v,1) for v in b]; return dict(st,noz_a=n[:-1],noz_b=n[1:],bed_a=b[:-1],bed_b=b[1:])
ST=hist(ST)
if __name__ == "__main__":
    sys.exit(main(__file__, build, ST, docs={"de": lambda: build("de")}))
