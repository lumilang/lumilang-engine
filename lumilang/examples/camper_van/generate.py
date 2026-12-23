#!/usr/bin/env python3
"""A camper van by a lake: its water, power and gas, and the wedge that levels it. Writes the document in English and German."""
import json
import math
import random
import re
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402

LETTERS = json.loads((HERE / "lettering.json").read_text())   # outlines of Hanken Grotesk (OFL), in thousandths of the em


class kit:   # lettering in outlines, for what turns or is larger than the panel's own faces
    PREC = 1

    @staticmethod
    def scaled(d, k, dx=0, dy=0, digits=1):
        def pair(match):
            values = [float(v) * k for v in re.findall(r"-?[\d.]+", match[2])]
            return match[1] + kit.tight(f"{round(v + (dy if index % 2 else dx), digits):g}" for index, v in enumerate(values))
        return re.sub(r"([MLCZ])([^MLCZ]*)", pair, d)

    @staticmethod
    def tight(numbers):
        out = ""
        for text in numbers:
            out += ("" if not out or text[0] == "-" else " ") + text
        return out

    @staticmethod
    def glyphs(text, w="Medium", k=.1):
        face, x, out, before = LETTERS[w], 0, [], ""
        for letter in text:
            x += face["kern"].get(before + letter, 0)
            out.append((kit.scaled(face["glyphs"][letter][1], k, x * k, 0, kit.PREC), 0, x * k))
            x += face["glyphs"][letter][0]
            before = letter
        return out, x * k

    @staticmethod
    def shift_d(d, dx, dy):
        return kit.scaled(d, 1, dx, dy)

    @staticmethod
    def num(v, d=2):
        if isinstance(v, str):
            return v
        text = f"{v:.{d}f}"
        text = text.rstrip("0").rstrip(".") if "." in text else text
        return "0" if text in ("-0", "") else text


def num_component(rolls=True):
    tw, WIDE_N, CELL = 56, 192, 100   # a digit, the number and a digit's cell, in hundredths of the em
    dot=kit.glyphs('.','SemiBold')[1]
    T_=f"(now / pow(10, i))"
    # a wheel turns only while the ones below it pass nine
    at=f"(floor({T_}) + max(0, ({T_} % 1 - 1) * pow(10, i) + 1)) % 10"
    return {'params':{'v':None,'ink':None,'dot':0,'least':0,'ms':1},'root':{'type':'shapes','binding':{'now':{'expr':'max(0,v)','ease':{'duration':420,'timing-function':'ease-out'}} if rolls else '{max(0,v)}','strip':'{h * 11}'},'children':[
        {'type':'repeat','count':3,'children':[{'type':'path','class':{'param':'ink'},'view':[0,0,56,CELL*11],'d':'','width':f'{100*tw/WIDE_N:.2f}%','height':'{strip}','rotate':0,'anchor':[50,45.4545],
          'hidden':'{i > least && now + 0.5 < pow(10, i)}',
          'at':[f'{{(168 + {dot:g} * dot - 28 - i * 56 - (i >= dot) * dot * {dot:g}) / {WIDE_N/100}}}',f'{{100 * (5 - {at})}}']}]},
        {'type':'path','class':{'param':'ink'},'hidden':'{dot == 0}','view':[0,0,round(dot,1),CELL],'d':kit.shift_d(kit.glyphs('.','SemiBold')[0][0][0],0,86),'width':f'{100*dot/WIDE_N:.2f}%','height':'100%','at':[round((112+dot/2)*100/WIDE_N,2),50]}]}}
BIG = 0   # a state: draws the picture at twice the size, with finer curves and all lettering in outlines
PX,PY,HX=262,346,378                     # the rear axle turns the van; the front axle is HX further on
R=38; CM=3.2; TAN=.36; TH=math.atan(TAN); DEG=math.degrees(math.atan(CM/HX))
VX,VY,VW,VH=PX-490,PY-300,980,600        # the van's own box, its middle on the rear axle
f=lambda v,d=1:kit.num(v,d)
C={'sky':0,'hill':'#5fa9a4','hill2':'#2f7f80','pine':'#175a55','pine2':'#0f4542','glint':'#fff0cf','lake2':'#12868f','lake3':'#8fe3d2',
 'mead':'#a9bd45','mead2':'#6c9b3f','deep':'#0f3d36','deep2':'#17504a','shade':('#0c3c3a',62),'shaden':('#0a2433',50),
 'yel':'#f9b52e','yel2':'#de9320','red':'#e4502f','red2':'#b93a26','cut':'#fff0d2','ink':'#2b1a24','tyre':'#241c26','hub':'#ffe3ae','glass':('#bfeee6',55),
 'wall':'#ffd79b','wall2':'#f3a45c','floor':'#8c4430','wood':'#c26a3c','wood2':'#9a4c30','petrol':'#15606a','petrol2':'#0e4852','linen':'#fff2dc','linen2':'#efcfa6','quilt':'#1f8a86','quilt2':'#176d70',
 'water':'#156fa0','water2':'#7fd0e8','grey':'#4c5c63','tank':'#1a2f3a','bat':'#33213a','gas':'#dfe3d8','gasl':'#a5bdb6','flame':'#e4502f','pv':'#1d2f63','pv2':'#ffcf4f','coffee':'#4a2415','cream':'#fff3dc','cloud':'#cfe4dd','cloud2':'#ffd9ae','hill3':'#4c9495','pinel':'#3c7f63','lakep':('#1b6a66',70),'star':'#fff3dc','yel3':'#ffd377','wall3':'#f6c27f','charge':'#5a3c66','gleam':('#cfe6ff',34),'seat':'#7c3328','locker':'#7a3b2c','bulb':'#fff6cf','amber':'#ffc23f','amber_text':'#ffcf67','lamp':'#c9362a','lamp2':'#8f2320','beam':('#fff0b0',38),'wedge':'#ffc53a','wedge2':'#a8431f','curt':'#d9b98a','metal':'#d9e2df','line':'#fffbe8','hub2':'#f0c98a','pipe':'#3b5a68','awn':'#c9a982','red3':'#f06a43'}
class G:
    def __init__(s): s.o=[]
    def a(s,n,hide=None,**m):
        if hide: n['hidden']='{%s}'%hide
        n.update(m); s.o.append(n); return n
    def path(s,c,d,hide=None,poly=1,**m):
        if poly:
            for p in contours(d): s.poly(c,[(min(max(x,0),800),y) for x,y in p],hide)
            return
        x0,y0,x1,y1=tight(d); x0=max(x0,0)//2*2; y0=y0//12*12; return s.a({'type':'path','class':c,'view':[x0,y0,x1-x0,y1-y0],'d':d,'anchor':[0,0],'width':'{%s*1%%}'%f((x1-x0)/8,3),'height':'{%s*1%%}'%f((y1-y0)/4.8,3),'at':[round(x0/8,2),round(y0/4.8,2)]},hide,**m)
    def box(s,c,x,y,w,h,hide=None,**m): return s.a({'type':'box','class':c,'width':W(w),'height':T(h),'at':[round((x+w/2)/8,2),round((y+h/2)/4.8,2)]},hide,**m)
    def poly(s,c,p,hide=None,**m): return s.a({'type':'polygon','class':c,'points':[[px(x),py(y)] for x,y in p]},hide,**m)
    # on the van: the same box for all, so nothing shifts against another when it turns
    def van(s,c,d,hide=None,holes=None,**m):
        """every contour a polygon: cut to its own rows, and edges are cheap while a finger turns the van"""
        cs=contours(d)
        if holes: cs=[keyhole(cs,contours(holes))]
        for p in cs: s.vpoly(c,p,hide,**m)
    def vpoly(s,c,p,hide=None,**m): return s.a({'type':'polygon','class':c,'points':[[vx(x),vy(y)] for x,y in p],**ON},hide,**m)
def contours(d):
    out=[]
    for op,a in re.findall(r'([MLCZ])([^MLCZ]*)',d):
        v=[float(q) for q in re.findall(r'-?[\d.]+',a)]
        if op=='M': cur=[(v[0],v[1])]; out.append(cur)
        elif op=='L': cur+=list(zip(v[::2],v[1::2]))
        elif op=='C':
            for k in range(0,len(v),6):
                p=[cur[-1],(v[k],v[k+1]),(v[k+2],v[k+3]),(v[k+4],v[k+5])]; bend=max(math.hypot(p[0][0]-2*p[1][0]+p[2][0],p[0][1]-2*p[1][1]+p[2][1]),math.hypot(p[1][0]-2*p[2][0]+p[3][0],p[1][1]-2*p[2][1]+p[3][1])); n=max(1,math.ceil(math.sqrt(.75*bend/(.1 if BIG else .55))))
                for i in range(1,n+1): t=i/n; u=1-t; cur.append(tuple(u**3*p[0][q]+3*u*u*t*p[1][q]+3*u*t*t*p[2][q]+t**3*p[3][q] for q in(0,1)))
    r=[]
    for c in out:
        c=[(round(x,1),round(y,1)) for x,y in c]; r.append([q for i,q in enumerate(c) if q!=c[i-1]])
    return r
def area(p): return sum(a[0]*b[1]-b[0]*a[1] for a,b in zip(p,p[1:]+p[:1]))
def keyhole(outer,holes):
    p=outer[0]; p=p if area(p)>0 else p[::-1]
    for h in holes:
        h=h if area(h)<0 else h[::-1]; i,j=min(((i,j) for i in range(len(p)) for j in range(len(h))),key=lambda q:math.dist(p[q[0]],h[q[1]])); p=p[:i+1]+h[j:]+h[:j+1]+p[i:]
    return p
def grown(p,by=.7):
    """the outline a little larger, so no light edge is left round what it darkens"""
    p=p if area(p)>0 else p[::-1]; out=[]
    for a,b,c in zip(p[-1:]+p[:-1],p,p[1:]+p[:1]):
        u,v=((b[0]-a[0],b[1]-a[1]),(c[0]-b[0],c[1]-b[1])); u,v=[(q[1]/math.hypot(*q),-q[0]/math.hypot(*q)) for q in(u,v)]; k=by/max(.4,1+u[0]*v[0]+u[1]*v[1])
        out.append((round(b[0]+(u[0]+v[0])*k,1),round(b[1]+(u[1]+v[1])*k,1)))
    return out
def tight(d,pad=1):
    v=[float(q) for q in re.findall(r'-?[\d.]+',d)]; x,y=v[::2],v[1::2]; return math.floor(min(x))-pad,math.floor(min(y))-pad,math.ceil(max(x))+pad,math.ceil(max(y))+pad
W=lambda v:f(v/8,2)+'%'
T=lambda v:f(v/4.8,2)+'%'
ON={'width':'{122.5*1%}','height':'{125*1%}','at':[PX/8,'{(%d+down)/4.8}'%PY],'rotate':'{a}'}
px=lambda x:'{(%s)/8}'%x if isinstance(x,str) and not x.isdigit() else round(float(x)/8,2)
py=lambda x:'{(%s)/4.8}'%x if isinstance(x,str) and not x.isdigit() else round(float(x)/4.8,2)
vx=lambda x:'{(%s-%d)/9.8}'%(x,VX) if isinstance(x,str) and not x.isdigit() else round((float(x)-VX)/9.8,2)
vy=lambda x:'{(%s-%d)/6}'%(x,VY) if isinstance(x,str) and not x.isdigit() else round((float(x)-VY)/6,2)
def P(*p,d=1): return 'M'+'L'.join(f'{f(x,d)} {f(y,d)}' for x,y in p)+'Z'
def RR(x,y,w,h,r=3,br=None):
    q=r*.55; b=r if br is None else br; k=b*.55
    return (f'M{f(x+r)} {f(y)}L{f(x+w-r)} {f(y)}C{f(x+w-r+q)} {f(y)} {f(x+w)} {f(y+r-q)} {f(x+w)} {f(y+r)}L{f(x+w)} {f(y+h-b)}C{f(x+w)} {f(y+h-b+k)} {f(x+w-b+k)} {f(y+h)} {f(x+w-b)} {f(y+h)}'
            f'L{f(x+b)} {f(y+h)}C{f(x+b-k)} {f(y+h)} {f(x)} {f(y+h-b+k)} {f(x)} {f(y+h-b)}L{f(x)} {f(y+r)}C{f(x)} {f(y+r-q)} {f(x+r-q)} {f(y)} {f(x+r)} {f(y)}Z')
def O(x,y,r,ry=None):
    q=ry or r; k=.5523
    return f'M{f(x+r)} {f(y)}C{f(x+r)} {f(y+q*k)} {f(x+r*k)} {f(y+q)} {f(x)} {f(y+q)}C{f(x-r*k)} {f(y+q)} {f(x-r)} {f(y+q*k)} {f(x-r)} {f(y)}C{f(x-r)} {f(y-q*k)} {f(x-r*k)} {f(y-q)} {f(x)} {f(y-q)}C{f(x+r*k)} {f(y-q)} {f(x+r)} {f(y-q*k)} {f(x+r)} {f(y)}Z'
def pines(seed,x0,x1,base,lo,hi,step,half=0):
    r=random.Random(seed); d=''; x=x0
    while x<x1:
        h=r.uniform(lo,hi); w=h*.27; d+=P((x-w,base),(x,base-h),(x-w*.1,base),d=0) if half else P((x-w,base),(x,base-h),(x+w,base),d=0); x+=r.uniform(step*.5,step*1.5)
    return d
H=190
def land(g):
    g.path('cloud','M470 78C486 62 512 66 520 72C534 54 566 54 578 70C592 64 612 68 618 78C640 78 652 84 660 90L440 90C446 82 456 78 470 78Z'+'M96 116C108 104 128 106 136 112C150 100 172 104 178 114C190 114 198 118 204 122L70 122C78 118 86 116 96 116Z')
    g.path('cloud2','M440 90L660 90C640 96 600 95 580 94C540 98 480 97 440 90Z'+'M70 122L204 122C180 127 110 127 70 122Z')
    g.path('hill',f'M0 168L0 140C60 118 110 96 170 104C230 112 260 150 320 146C380 142 420 88 500 84C570 80 610 128 670 134C720 138 760 116 800 104L800 {H}L0 {H}Z')
    g.path('hill2',f'M0 {H}L0 160C50 150 90 158 150 166C230 176 300 158 360 164C430 170 500 146 570 142C640 138 700 164 800 150L800 {H}Z')
    for q in((3,-6,250,H,16,38,11),(5,250,520,H,9,20,10),(8,520,810,H,18,44,11)): g.path('pine',pines(*q),poly=0); q[4]>9 and g.path('pinel',pines(*q,half=1),poly=0)
    g.o+=[{'type':'box','class':'lake','width':'100%','height':T(124),'at':[50,round((H+62)/4.8,2)]}]
    g.path('lakep',P((0,H),(800,H),(800,H+9),(700,H+13),(610,H+8),(540,H+12),(470,H+6),(330,H+9),(240,H+6),(150,H+13),(80,H+8),(0,H+12)))
    d=''
    for x,y,w,h in((0,210,150,2.5),(60,217,80,2),(700,205,100,2.5),(735,214,65,2),(0,229,120,3.5),(720,236,80,3.5),(30,252,90,4.5),(0,274,70,5),(730,266,70,5)): d+=P((x,y),(x+w,y),(x+w*.86,y+h),(x+w*.14,y+h))
    g.path('lake3',d)
    g.box('glint',0,H-1,800,2)
    g.path('mead2','M0 292C60 284 170 300 260 306C420 316 620 300 800 284L800 330L0 336Z')
    g.poly('mead',[(0,330),(262,322),(560,326),(800,318),(800,'384+max(low,0)*4.6'),(640,'384+max(low,0)*3.2'),(262,'384-min(low,0)*3.2'),(0,'384-min(low,0)*4')])
    # reeds at the water, lit from the left
    d=''
    for x,h,l in((6,46,3),(13,62,5),(21,54,2),(28,40,6),(36,50,4),(44,34,5),(768,44,3),(776,58,5),(785,50,2),(793,64,4)): d+=P((x-1.3,300),(x+l,300-h),(x+1.3,300))
    g.path('pine',d,poly=0)

def ground(g):
    gy=lambda x:f'384+max(low,0)*{max(0,(x-262))/118.125:.2f}'
    g.poly('shade',[(196,'376-min(low,0)*3.2'),(640,'374+max(low,0)*3.2'),(800,'366+max(low,0)*4.6'),(800,'386+max(low,0)*4.6'),(640,'386+max(low,0)*3.2'),(230,'386-min(low,0)*3.2')])
    # table and chair on the grass, their light from the left
    g.path('shade',P((62,373),(150,366),(152,370),(70,378))+P((96,376),(188,370),(188,374),(110,380)))
    g.path('ink','M60 376L84 340L87 340L63 376Z'+'M84 376L62 340L65 338L88 376Z')
    g.path('seat',P((56,344),(90,344),(92,338),(58,338))+P((50,300),(55,299),(64,338),(58,341)))
    g.path('ink',P((112,374),(128,346),(131,346),(115,374))+P((131,374),(115,346),(118,346),(134,374))); g.path('cream',RR(104,342,38,5,2))
    g.poly('deep',[(0,'384-min(low,0)*4'),(262,'384-min(low,0)*3.2'),(640,'384+max(low,0)*3.2'),(800,'384+max(low,0)*4.6'),(800,480),(0,480)])
    d=''
    r=random.Random(4)
    for x in list(range(4,250,14)):
        for k in(-3,0,3): x1=x+k+r.uniform(-2,2); d+=P((x1-1.5,388),(x1+k*.9+2,384-r.uniform(5,13)),(x1+1.5,388))
        if len(d)>2600: break
    g.a({'type':'path','class':'deep','view':[0,0,800,480],'d':d,'at':[50,'{50-min(low,0)*0.72}']})
WINB=(192,130,100,42); WINK=(334,130,92,66)      # the windows over the bed and the kitchen
WINC=P((568,126),(608,126),(644,181),(568,181))
INS=P((164,112),(546,112),(546,284),(164,284))
EO={'fill-rule':'even-odd'}
hole=lambda w,cut=0: RR(*w[:3],w[3]-cut,6,None if w==WINB else 0)
def van(g):
    upper=f'M156 {H}L156 118C156 107 163 100 176 100L596 100C612 100 620 104 628 116L668 176C672 183 680 187 690 189L694 {H}Z'
    lower=f'M156 {H}L694 {H}C716 194 734 204 737 226L742 306C743 320 738 328 726 328L166 328C160 328 156 324 156 318Z'
    g.van('ink',RR(200,316,500,20,4))
    g.van('yel',upper,holes=WINC+P((164,112),(546,112),(546,H),(164,H))); g.van('red',lower,holes=P((165,H),(545,H),(545,283),(165,283)))
    g.van('yel3',P((166,100),(600,100),(616,104),(160,104))); g.van('yel2',P((548,181),(672,181),(680,187),(548,187)))
    g.van('red2','M150 298L742 298L742 306C743 320 738 328 726 328L166 328C160 328 156 324 156 318Z'+'M700 191C716 195 734 204 737 226L741 298L728 298L724 226C722 208 712 198 700 191Z')
    g.van('ink',''.join('M%d 330L%d 330C%d 290 %d 290 %d 330Z'%(x-44,x-44,x-40,x+40,x+44) for x in(PX,PX+HX)))
    g.van('cut',P((548,H-3),(690,H-3),(702,H+3),(548,H+3)))
    g.van('red3','M556 193L692 193C712 194 726 202 730 212C716 202 700 199 684 199L556 199Z')
    # the cab: a seat with its headrest, the wheel
    g.van('seat','M574 181L579 158C580 152 593 152 594 158L598 181Z'+RR(579,141,14,9,3)); g.van('ink',P((624,181),(631,164),(634,165),(628,181)))
    g.van('glass',P((622,107),(626,105),(672,177),(665,179)))
    g.van('red2',RR(572,206,22,5,2))
    g.van('cream',RR(725,232,13,26,6)); g.van('ink',RR(658,158,12,20,4)+RR(722,302,24,14,4))
    # the living part
    g.van('wall',P((164,112),(546,112),(546,H),(164,H)),holes=hole(WINB)+hole(WINK,6))
    g.van('wall3',P((164,112),(546,112),(546,119),(164,119)))
    g.van('wall2',P((164,H),(334,H),(334,196),(426,196),(426,H),(546,H),(546,284),(164,284)))
    g.van('floor',P((164,280),(546,280),(546,286),(164,286)))
    # the bed over the locker
    g.van('locker',P((164,226),(318,226),(318,280),(164,280)))
    g.van('linen','M164 226L164 212C176 206 300 206 318 210L318 226Z'+'M166 208C164 196 172 193 184 194C200 193 212 196 210 206C209 212 170 213 166 208Z'); g.van('linen2','M170 210C180 214 206 212 210 204C212 214 204 217 190 217C178 217 172 214 170 210Z')
    g.van('quilt','M206 222C206 206 216 202 232 201C262 199 292 199 308 203C318 206 319 212 319 229L212 229C208 229 206 226 206 222Z'); g.van('quilt2','M208 224L319 220L319 229L212 229C210 229 208 227 208 224Z'+P((232,201),(238,201),(236,229),(228,229)))
    # kitchen: the heater behind the front, basin and tap, a kettle
    g.van('petrol',P((326,222),(446,222),(446,280),(326,280))); g.van('petrol2',P((326,222),(446,222),(446,226),(326,226)))
    g.van('red','M338 215C336 203 341 198 350 198C359 198 364 203 362 215Z'+'M361 203L369 199L370 202L362 209Z'); g.van('ink',O(350,196.5,2.2)+'M340 200C336 186 364 186 360 200L357.6 199C360 189.5 340 189.5 342.4 199Z')
    g.van('cream',RR(322,215,128,7,2)); g.van('metal',TAP)
    # bench, table
    g.van('quilt',RR(522,194,22,50,6)); g.van('quilt2',RR(506,240,40,10,4)); g.van('wood',P((512,250),(546,250),(546,280),(512,280)))
    g.van('wood2',P((482,222),(488,222),(488,280),(482,280))); g.van('wood',RR(456,217,62,6,2))
    # the cut edge, over everything it frames
    g.van('cut',RR(156,104,398,188,9),holes=INS)
TAP='M428 216L428 200C428 188 408 188 408 200L411.5 200C411.5 192.5 424.5 192.5 424.5 200L424.5 216Z'
def rot(x,y):
    """a place on the van, for things that keep upright: small angles"""
    k=math.radians(DEG); dx,dy=x-PX,y-PY
    return ['{(%s-rem*%s)/8}'%(f(x),f(dy*k,3)),'{(%s+rem*%s+down)/4.8}'%(f(y),f(dx*k,3))]
def flow(g):
    # the pump at work: its wheel, the water in the pipe, the jet
    g.van('water2',P((453.5,224),(455.5,224),(455.5,300),(453.5,300))+P((408.5,201),(411,201),(411.4,216),(408,216)))
    m=dict(width=W(26),height=T(26),at=rot(455,311),rotate='{g.uptime*0.36}')
    for k in range(3): g.a({'type':'polygon','class':'ink','points':[{'radius':0,'angle':0},{'radius':34,'angle':k*120-22},{'radius':34,'angle':k*120+12}],**m})
    for k in range(3):
        t=f'wrap(g.uptime/420+{k}/3,1)'; g.vpoly('cut',[(452.6,f'300-{t}*70'),(456.4,f'300-{t}*70'),(456.4,f'294-{t}*70'),(452.6,f'294-{t}*70')])
def line(g):
    g.poly('line',[('400-go*400',f'{H}-3*sin(go*180)'),('400+go*400',f'{H}-3*sin(go*180)'),('400+go*400',f'{H}+3*sin(go*180)'),('400-go*400',f'{H}+3*sin(go*180)')],'go<0.01||go>0.99')
def level(g,c,x0,x1,top,bot,frac,k=1): w=(x1-x0)/2*k; g.vpoly(c,[(x0,f'{bot}-{bot-top}*{frac}+{w:g}*(s+(stand-slow)*0.03)'),(x1,f'{bot}-{bot-top}*{frac}-{w:g}*(s+(stand-slow)*0.03)'),(x1,bot),(x0,bot)])
def stores(g):
    g.van('tank',RR(312,292,122,42,5)+RR(478,292,104,42,5)+P((430,308),(456,308),(456,313),(430,313)))
    g.van('pipe',P((452,222),(457,222),(457,300),(452,300))+P((436,222),(452,222),(452,227),(436,227)))
    g.van('ink',O(455,311,13)); g.van('pipe',O(455,311,10)); g.van('ink',''.join(P(*((455+rr*math.cos(math.radians(t+k*120)),311+rr*math.sin(math.radians(t+k*120))) for rr,t in((0,0),(9,-24),(9,10)))) for k in range(3)),'pump>0')
    level(g,'water',316,430,296,330,'fresh/100'); level(g,'grey',482,578,296,330,'waste/70')
    # the battery: two poles, a flash; the gas: a steel bottle with its collar, a flame
    g.van('red',RR(177,230,13,8,2)); g.van('water',RR(217,230,13,8,2)); g.van('bat',RR(166,236,75,42,4)); level(g,'charge',169,238,239,275,'battery/100')
    g.van('amber',P((180,243),(171,259),(177,259),(174,271),(184,254),(178,254),(183,243)))
    g.van('gas',RR(245,242,73,37,13,6)+RR(266,230,28,16,4)); g.van('locker',RR(271,234,18,5,2)); level(g,'gasl',247.5,315.5,250,276.5,'gas/11')
    g.van('bat',RR(263,252.5,50,18,4)); g.van('flame','M254 248C262 253 263 259 261 263C259 268 250 268 248 263C246 258 253 256 254 248Z'); g.van('amber','M254.6 258C258 261 258.4 264 256.6 265.6C255 267 252.6 266.4 252 264.4C251.6 262 254.4 261.4 254.6 258Z')
    g.van('cream','M464 194L492 194L490 212C490 216 488 217 486 217L470 217C468 217 466 216 466 212Z'+'M491 198C502 197 502 211 490 209.6L490.4 206.8C497 208 497 200 491 200.6Z')
    level(g,'coffee',466.6,489.4,197,214,'0.76',1.7)

def wheels(g):
    for x in(PX,PX+HX):
        for c,r in(('tyre',R),('hub',21),('yel2',7)): g.van(c,O(x,PY,r))
def wedge(g):
    for front in(1,0):
        x0=(PX+HX if front else PX)+(1 if front else -1)*(R*math.tan(TH/2)+59); m=lambda x:x if front else 118-x
        e='{(%s-wedge*%s%spush*5)/8}'%(f(x0,2),f(CM/TAN,3),'-' if front else '+'); y='{(384-21.5+%s*3.2)/4.8}'%('low' if front else '(0-low)')
        for c,q in [('wedge',((0,43),(118,0),(118,43))),('cream',((0,43),(118,0),(118,5),(14,43)))]+[('wedge2',((x,30),(x+7,24),(x+10,24),(x+3,30),(x+10,36),(x+7,36))) for x in(66,80,94)]:
            g.a({'type':'polygon','class':c,'points':[[round(m(a)/1.18,2),round(b/.43,2)] for a,b in q],'width':W(118),'height':T(43),'at':[e,y]},'low<=0' if front else 'low>0')
def nudge(g):
    """light runs along the wedge's arrows, the way it wants to go"""
    m=lambda x:x if front else 118-x
    for front in(1,0):
        x0=(PX+HX if front else PX)+(1 if front else -1)*(R*math.tan(TH/2)+59)
        for i,x in enumerate((94,80,66)):
            e='{(%s-wedge*%s)/8}'%(f(x0,2),f(CM/TAN,3)); y='{(384-21.5+%s*3.2)/4.8}'%('low' if front else '(0-low)')
            g.a({'type':'polygon','class':"{'s{clamp(round(26*sin(wrap(g.uptime*0.2-%d,360))),1,20)}'}"%(i*50),'points':[[round(m(a)/1.18,2),round(b/.43,2)] for a,b in((x,30),(x+7,24),(x+10,24),(x+3,30),(x+10,36),(x+7,36))],'width':W(118),'height':T(43),'at':[e,y]},'low<=0' if front else 'low>0')
def lamp(g):
    m=dict(width=W(80),height=T(120),at=rot(500,112),rotate='{(slow-stand)*3}')
    for c,d in(('ink',P((39.2,60),(40.8,60),(40.8,82),(39.2,82))),('lamp','M37 80L43 80C44 88 58 92 60 104L20 104C22 92 36 88 37 80Z'),('lamp2','M41 80L43 80C44 88 58 92 60 104L48 104C48 92 42 88 41 80Z'),("{lamp>0?'bulb':'lamp2'}",'M29 104L51 104C50 109 30 109 29 104Z')):
        g.a({'type':'polygon','class':c,'points':[[round(x/.8,2),round(y/1.2,2)] for x,y in contours(d)[0]],**m})
def roof(g):
    g.van('ink',P((196,96),(384,96),(384,100),(196,100)))
    g.van('cut',P((192,95),(368,95),(390,56),(214,56)))
    d=''; q=lambda u,v:(197+u*171+v*20,92.5-v*34)
    g.van('pv',P(q(.006,.03),q(.994,.03),q(.994,.97),q(.006,.97)))
    for i in range(1,6): d+=P(q(i/6-.006,.03),q(i/6+.006,.03),q(i/6+.006,.97),q(i/6-.006,.97))
    d+=P(q(.006,.47),q(.994,.47),q(.994,.53),q(.006,.53))
    g.vpoly('gleam',[(199,91.5),('199+min(sun,400)*0.42',91.5),('217.8+min(sun,400)*0.42',59.5),(217.8,59.5)],'sun<5')
    g.van('cut',d)

def hatch(g):
    g.a({'type':'polygon','class':'cut','points':[[round(x/1.6,2),round(y/.6,2)] for x,y in contours('M80 32L8 32C8 26 14 24 22 24L74 24C78 24 80 26 80 32Z')[0]],'width':W(160),'height':T(60),'at':rot(496,98),'rotate':'{a+hatch*0.55}'})
N=6
def awning(g):
    g.poly('shaden',[('158-awning*1.42',367),(240,367),(240,384),('150-awning*1.42',384)],'awning<4')   # on the grass
    L='awning*1.4'; w=140/N
    g.vpoly('ink',[(f'160-{L}',f'112+{L}*0.16'),(f'162-{L}',f'112+{L}*0.16'),(f'164-{L}*1.02',378),(f'162-{L}*1.02',378)],'awning<12')
    for k in range(N):
        a,b=f'max({L}-{w*k:g},0)',f'max({L}-{w*(k+1):g},0)'
        g.vpoly('red' if k%2 else 'cream',[(f'158-{a}',f'110+{a}*0.16'),(f'158-{b}',f'110+{b}*0.16'),(f'158-{b}',f'127+{b}*0.16'),(f'158-{a}',f'127+{a}*0.16')],f'{L}<{w*k:g}' if k else None)
    g.vpoly('awn',[('158',105),(158,111),(f'158-{L}',f'111+{L}*0.16'),(f'158-{L}',f'108+{L}*0.16')])
    g.van('cut',RR(148,103,12,17,5))
def shaft(g):
    w='hatch*0.5'
    g.vpoly("{'l{max(round(30-n*30),1)}'}",[(444,112),('444+'+w,112),(546,'112+(102-'+w+')*1.33'),(546,248)],'hatch<4||n>0.95')
def shut(g):
    h='off<0.01'; c=lambda y:y if y<=104 else f'min({y},104+off*232)'
    q=lambda k,*p:g.vpoly(k,[(x,c(y)) for x,y in p],h)
    r=lambda k,x0,y0,x1,y1:q(k,(x0,y0),(x1,y0),(x1,y1),(x0,y1))
    r('ink',306,328,590,336); r('red2',306,298,590,328); r('red',555,290,590,299); r('yel',155,103,555,188); r('red',155,192,555,299); r('red3',155,193,555,199); r('cut',155,187,555,193)
    r('red2',338,193,340,298); r('red2',540,193,542,298); r('red2',350,206,372,211)
    for a in(186,362):
        q('petrol2',(a+5,122),(a+145,122),(a+150,127),(a+150,171),(a+145,176),(a+5,176),(a,171),(a,127)); r('cream',a+5,127,a+145,171)
        for x in(26,52,88,114): r('curt',a+x,127,a+x+5,171)
        r('petrol2',a+73,127,a+77,171)
def night(g):
    """the dark over the van alone, its open room left out; the land has its own"""
    k,h="{'o{max(round(n*70),1)}'}",'n<0.01'; v=lambda p,hide=h:g.vpoly(k,p,hide)
    body=contours(f'M156 118C156 107 163 100 176 100L596 100C612 100 616 101 628 104L662 158L670 158L670 178C676 184 682 188 690 189C716 194 734 204 737 226L742 302L746 302L746 316L741 318C740 324 736 328 726 328L700 328L700 336L200 336L200 328L166 328C160 328 156 324 156 318L150 298L156 298Z')
    v(keyhole([grown(body[0])],contours(INS)))
    for x in(PX,PX+HX): v([(a,max(b,336.7)) for a,b in contours(O(x,PY,R+.7))[0] if b>328])
    v(grown([(192,95),(214,56),(390,56),(368,95),(384,96),(384,99.3),(196,99.3)])); L='awning*1.4'
    v([(147.4,102.4),(156,102.4),(156,120.6),(147.4,120.6)]); v([(147.4,105.4),(f'158-{L}',f'107.6+{L}*0.16'),(f'158-{L}',f'127.4+{L}*0.16'),(147.4,129),(156,127.6),(156,120.6),(147.4,120.6)],h+'||awning<8')
    v([(f'160-{L}',f'127+{L}*0.16'),(f'162-{L}',f'127+{L}*0.16'),(f'164-{L}*1.02',378),(f'162-{L}*1.02',378)],h+'||awning<12')
    for w in [w for w in g.o if w.get('class') in('wedge',) or w.get('rotate')=='{a+hatch*0.55}']: w={**w,'class':k,'hidden':'{%s}'%(h+'||'+w['hidden'][1:-1] if 'hidden' in w else h)}; g.o.append(w); 'low' in str(w['hidden']) and w.update(width=W(121),height=T(45))
    g.van(k,INS,h+'||off<0.5')
    g.van("{'o{max(round(n*76*pow(1-lamp/100,1.6)),1)}'}",INS,'n<0.01||lamp>99||off>=0.5',holes=hole(WINB)+hole(WINK,10))
def stars(g):
    g.poly("{'o{max(round(n*70),1)}'}",[(0,0),(800,0),(800,480),(0,480)],'n<0.01')
    r=random.Random(11)
    for k in range(3):
        d=''; m=0
        while m<16:
            x,y,q=r.uniform(8,792),r.uniform(6,150),r.choice((.8,1,1.4))
            if y>50 and 150<x<690 or y<66 and(x<150 or x>680 or 270<x<350) or 595<x<660 and y<70: continue
            m+=1; d+=P((x-q,y),(x,y-q),(x+q,y),(x,y+q))
        g.path("{'s{clamp(round((n-0.45)*40),1,20)}'}",d,'n<0.46',poly=0)
    g.path("{'s{clamp(round((n-0.45)*40),1,20)}'}",'M622 27C612 32 610 47 619 54C628 61 641 57 645 47C636 52 626 48 623 41C621 36 621 31 622 27Z','n<0.46')
def glow(g):
    # the lamp's light: over the whole room at night, then two cones from under the shade
    q="{'l{max(round(lamp*%s),1)}'}"
    g.van(q%'n*0.16',P((164,112),(546,112),(546,215),(164,215)),'lamp*n<4',holes=hole(WINB)+hole(WINK,10))
    g.vpoly(q%'(0.2+n*0.14)',[(484,157),(516,157),(546,197),(546,284),(450,284),(450,217),(424,217)],'lamp<4')
    # and what of it falls out on the grass
    g.poly(q%'n*0.24',[(170,387),(552,'387+max(low,0)*2.3'),(600,'404+max(low,0)*2.6'),(120,404)],'lamp*n<4')
# ---- lettering
f4=lambda v:round(v,1)
def word(g,c,t,x,y,size,align='start',hide=None,w='Medium',at=None):
    U=50 if size<30 else 100; kit.PREC=0 if size<30 else 1; gl,adv=kit.glyphs(t,w,k=U/1000); kit.PREC=1; e=size/U; W0=adv*e; live=isinstance(x,str); x,given=(0,x) if live else (x,0); x0=x-(0 if align=='start' else W0 if align=='end' else W0/2)
    cx,cy=x0+W0/2,y-.35*size
    g.a({'type':'path','class':c,'view':[f4(-.04*U),f4(-.9*U),f4(adv+.08*U),f4(1.1*U)],'d':''.join(q[0] for q in gl),'width':W((adv+.08*U)*e),'height':T(1.1*size),'at':at(cx,cy) if at else ['{(%s+%s)/8}'%(given,f(cx)) if live else round(cx/8,2),round(cy/4.8,2)]},hide); return W0
def wheel_parts(rolls=True):
    c=num_component(rolls=rolls); r=c['root']; rep=r['children'][0]; p=rep['children'][0]; parts=[]
    for lo,hi in((0,5),(5,11)):
        d=''.join(kit.shift_d(q,0,n*100+86) for n in range(lo,hi) for q,_,_ in kit.glyphs(str(n%10),'SemiBold')[0]); parts.append({**p,'d':d})
    rep['children']=parts; return c
def number(out,c,v,x,y,size,digits=3,dec=0,align='start',hide=None,at=None,ident=None):
    """one wheel a digit; x,y: the baseline's start or end, for `digits` figures"""
    e=size/100; end=168+(kit.glyphs('.','SemiBold')[1] if dec else 0); wid=digits*56+(end-168); right=x+wid*e if align=='start' else x
    cx,cy=right+(96-end)*e,y-36*e
    m={'type':'num' if v in('sun','fresh','waste','hours','gasdays','inside*10') else 'still','id':f'd{len(out)}','v':'{%s}'%v,'ink':c,'width':W(192*e),'height':T(100*e),'at':at(cx,cy) if at else [round(cx/8,2),round(cy/4.8,2)]}
    if dec: m.update(dot=1,least=1)
    if hide: m['hidden']='{%s}'%hide
    out.append(m); return right
FACE={17:'body',22:'title',14:'label'}
def words(g,c,t,x,y,size,align='start',hide=None,at=None):
    """a line in the panel's own face; `BIG` draws it in outlines, for the picture at twice the size. Returns its end"""
    wid=lambda q:kit.glyphs(q,'SemiBold' if size==22 else 'Medium')[1]*size/100; tot=wid(t); x=x-(0 if align=='start' else tot) if not isinstance(x,str) else x
    if not BIG:
        X_=x if align=='start' else x+tot; Y_=y-size*.35
        g.a({'type':'label','class':c[0]+str(size),'text':t,'anchor':[0,50] if align=='start' else [100,50],'at':at(X_,Y_) if at else [px(X_),round(Y_/4.8,2)]},hide); return None if isinstance(x,str) else x+tot
    for q in t.split(): word(g,c,q,x,y,size,hide=hide,at=at,w='SemiBold' if size==22 else 'Medium'); x=f'{x}+{wid(q)+wid(" "):.1f}' if isinstance(x,str) else x+wid(q)+wid(' ')
EN=dict(out='outside',days=('day','days'),nights=('night here','nights here'),first=('then the water runs out','then the battery is empty','then the gas is empty','then the waste tank is full'),level='level',even='from front to back',front='too low at the front',back='too low at the back',look=(('days','of fresh water at your pace'),('L','more fit in the waste tank'),('W','in use now'),('kg','of gas in the bottle'),('kWh','from the sun today')),held=(('%','lamp'),('°','wanted inside'),('%','roof hatch'),('m','of shade')),lost='no word from the van',later='its numbers come back with the signal')
DE=dict(out='draußen',days=('Tag','Tage'),nights=('Nacht hier','Nächte hier'),first=('dann ist das Wasser alle','dann ist die Batterie leer','dann ist das Gas leer','dann ist der Abwassertank voll'),level='gerade',even='von vorn bis hinten',front='vorn zu tief',back='hinten zu tief',look=(('Tage','reicht das Wasser bei euch'),('L','passen noch ins Abwasser'),('W','werden gerade gebraucht'),('kg','Gas in der Flasche'),('kWh','Sonne heute')),held=(('%','Lampe'),('°','soll es drinnen werden'),('%','Dachluke'),('m','Schatten')),lost='der Wagen antwortet nicht',later='die Zahlen kommen mit dem Signal zurück')
def text(g,out,L):
    van=lambda x,y:[a.replace('rem','(low-wedge)').replace('+down','+max(wedge-low,0)*3.2') for a in rot(x,y)]
    number(out,'cream','hour',28,60,44,2,at=None); word(g,'cream',':',28+112*.44+1,57,44); number(out,'cream','minute',28+112*.44+13,60,44,2)
    r=number(out,'cream','outside',772-kit.glyphs('°')[1]*.44,60,44,2,align='end'); word(g,'cream','°',r+1,60,44); words(g,'cream',L['out'],772,82,17,'end')
    H_='online<1'
    r=number(out,'cream','sun',318,44,22,3,align='end',hide=H_); words(g,'cream','W',r+4,44,17,hide=H_)
    def live(c,t,x,y,size,hide=H_):
        if BIG:
            t=re.sub(r"\{round\(gasdays\)==1.*\}",L['days'][BIG['gasdays']!=1],t); t=re.sub(r'\{(\w+)\((\w+)[^}]*\}',lambda q:('%.1f' if q[1]=='fixed' else '%.0f')%BIG[q[2]],t); w='SemiBold' if size==22 else 'Medium'
            return words(g,re.sub(r"\b([ac])#",lambda q:{'a':'amber','c':'cream'}[q[1]],c),t,x-kit.glyphs(t,w)[1]*size/200,y,size,at=rot,hide=hide)
        g.a({'type':'label','class':c.replace('#',str(size)),'text':t,'at':rot(x,y-size*.35)},hide)
    live("{fresh<15?'a#':'c#'}",'{round(fresh)} L',373,321,22); live("{waste>60?'a#':'c#'}",'{round(waste)} L',530,321,22)
    live("{hours<6?'a#':'c#'}",'{round(hours)} h',211,265,22); live("{gasdays<2?'a#':'c#'}","{round(gasdays)} {round(gasdays)==1?'%s':'%s'}"%L['days'],288,267,14)
    r=number(out,'cream','inside*10',404,254,30,2,1,align='end',at=van,hide=H_); word(g,'cream','°',r+1,254,30,at=rot,hide=H_)
    live('a#','{fixed(wish,1)}°',386,275,17,H_+'||wish<=inside')
    cw=kit.glyphs('cm','SemiBold')[1]*.22; r=number(out,'amber','abs(low-wedge)',767-cw,447,44,2,align='end',hide='abs(low-wedge)<0.5||online<1'); words(g,'amber','cm',772,447,22,'end',hide='abs(rem)<0.5||online<1')
    words(g,'cream',L['level'],772,447,22,'end',hide='abs(rem)>=0.5||online<1')
    for k,q in(('even','abs(rem)>=0.5'),('front','rem<0.5'),('back','rem>-0.5')): words(g,'cream',L[k],772,470,17,'end',hide=q+'||online<1')
    # the line that answers: one number for what was touched, one for what a finger holds
    any_='(hl||hh||ho||ha)'; X,Y,e=28,447,.44
    def figure(v,dot,hide):
        n=f'max(1+(({v})>9.5)+(({v})>99.5),1+({dot}))'
        number(out,'cream',v,0,Y,44,3,hide=hide); m=out[-1]; m['at']=['{(%s+(%s)*%s)/8}'%(f(X-72*e,2),n,f(56*e,2)),m['at'][1]]; m.update(dot='{%s}'%dot,least='{%s}'%dot)
        return '%s+(%s)*%s+(%s)*%s'%(f(X+7,2),n,f(56*e,2),dot,f(27*e,2))
    end=figure('look?n:nights','look>3',any_+'||online<1'); held=figure('hl?lamp:hh?wish*10:ho?hatch:awning*0.22','hh||ha','!'+any_)
    def answer(unit,line,hide,at_):
        unit and words(g,'cream',unit,at_,Y,22,hide=hide)
        for i,l in enumerate(line if isinstance(line,tuple) else (line,)): words(g,'cream',l,X,Y+23,17,hide=hide+(f'||first!={i}' if isinstance(line,tuple) else ''))
    for k in(0,1): words(g,'cream',L['nights'][k],end,Y,22,hide=f'look||{any_}||online<1||nights{"==" if k else "!="}1')
    answer('',L['first'],f'look||{any_}||online<1',end)
    for i in range(5): BIG and BIG['look']!=i+1 or answer(*L['look'][i],f'look!={i+1}||{any_}||online<1',end)
    for i,h in enumerate(('hl','hh','ho','ha')): BIG and not BIG[h] or answer(*L['held'][i],f'{h}<1',held)
    words(g,'cream',L['later'],X,Y+23,17,hide='online>0')
    words(g,'cream',L['lost'],X,Y,22,hide='online>0')

N_={1:'waterdays',2:'70-waste',3:'use',4:'gas*10',5:'today*10'}
def control(i,x,y,w,h,**m):
    m['hidden']='{online<1%s}'%('||'+m['hidden'][1:-1] if 'hidden' in m else '')
    return {'type':'box','id':i,'width':W(w),'height':T(h),'at':[round((x+w/2)/8,2),round((y+h/2)/4.8,2)],**m}
def controls():
    def drag(i,x,y,w,h,axis,key,lo,hi,step,travel,to,held,verb,hide=None,kids=None):
        m={'drag':{axis:{'set':key,'min':lo,'max':hi,'step':step,'direction':to,'travel':f'{travel/134*25.4:.1f}mm','ease':{'duration':160}},'mode':'relative','slop':'1mm','pressed':held},'on':{'drag':verb,'drag-end':verb}}
        if hide: m['hidden']='{%s}'%hide
        if kids: m['children']=kids
        return control(i,x,y,w,h,**m)
    tap=lambda i,x,y,w,h,n: control(i,x,y,w,h,**{'class':'touch'},on={'tap':{'set':{'look':'{look==%d?0:%d}'%(n,n),'n':'{%s}'%N_[n]},'emit':'van.look'}})
    t=CM/TAN*9
    return [tap('t_sun',190,24,200,72,5),tap('t_battery',160,228,84,58,3),tap('t_gas',246,228,72,58,4),tap('t_fresh',306,288,130,56,1),tap('t_waste',476,288,112,56,2),
      control('t_pump',396,150,54,64,**{'class':'touch'},on={'tap':{'set':{'pump':'{!pump}'},'emit':'pump.set'}}),
      drag('d_hatch',424,44,96,64,'y','hatch',0,100,5,90,'to-top','ho','hatch.set'),
      drag('d_awning',8,90,150,70,'x','awning',0,100,5,140,'to-left','ha','awning.set'),
      drag('d_lamp',454,112,96,102,'y','lamp',0,100,1,130,'to-top','hl','light.set',kids=[{'type':'box','id':'t_lamp','style':{'opacity':5,'while':[{'state':'pressed','background-color':C['cream']}]},'width':'100%','height':'100%','at':[50,50],'on':{'tap':{'set':{'lamp':'{lamp>0?0:60}'},'emit':'light.set'}}}]),
      drag('d_heat',322,216,128,66,'y','wish',5,30,.5,150,'to-top','hh','heater.set'),
      drag('d_front',600,300,200,176,'x','wedge',0,9,1,t,'to-left','hw','level.wedge','low<=0'),
      drag('d_rear',110,344,200,60,'x','wedge',-9,0,1,t,'to-left','hw','level.wedge','low>0')]
def document(L=EN):
    B={'type':'box'}; bg=[{'type':'box','class':'sky','width':'100%','height':T(H),'at':[50,round(H/9.6,2)]}]
    E=lambda e,ms,f:{'expr':e,'ease':{'duration':ms,'timing-function':f}}
    b={'rem':'{low-wedge}','slow':E('stand',1400,'overshoot'),'push':E('nod',420,'ease-in-out'),'lit':E('lamp*online',260,'ease-out'),'off':E('online?0:1',900,'ease-in-out'),'n':E('night',1800,'ease-in-out')}
    b2={'a':'{rem*%.4f}'%DEG,'down':'{max(0-rem,0)*3.2}','s':'{tan(rem*%.4f)}'%DEG}
    l=G(); land(l); ground(l); stars(l); v=G()
    for q in(awning,roof,hatch,van,stores,wheels,wedge,shaft,lamp,shut,night,glow): q(v)
    fl=G(); flow(fl); nu=G(); nudge(nu); ln=G(); line(ln); 
    t=G(); nums=[]; text(t,nums,L)
    cl={}
    for k,c in C.items():
        if c: cl[k]={'fill-color':c} if isinstance(c,str) else {'fill-color':c[0],'opacity':c[1]}
    for i in range(1,21): cl[f's{i}']={'fill-color':C['cream'],'opacity':i*5}
    for z,t_ in FACE.items():
        for q in('cream','amber'): cl[q[0]+str(z)]={'font':t_,'color':C.get(q+'_text',C[q])}   # amber text a shade lighter: 4.5:1 on the dark tanks
    cl['sky']={'background-color':'#125b78','gradient-to':'#ffe3b4','gradient-via':'#22768e','gradient-via-at':46,'gradient-direction':'to-bottom'}
    cl['touch']={'border-radius':'2mm','opacity':14,'while':[{'state':'pressed','background-color':C['cream']}]}
    cl['glint']={'background-color':C['glint']}
    cl['lake']={'background-color':'#6fd6cb','gradient-to':'#1f929a','gradient-direction':'to-bottom'}
    for i in range(1,79): cl[f'o{i}']={'fill-color':'#0a1238','opacity':i}
    for i in range(1,36): cl[f'l{i}']={'fill-color':'#ffca6e','opacity':i}
    grp=lambda i,g,b=None:{'type':'shapes','id':i,'width':'100%','height':'100%','at':[50,50],**({'binding':b} if b else {}),'children':g if isinstance(g,list) else g.o}
    van_=grp('van',v,{**b,**b2}); del van_['binding']['rem']; van_=json.loads(json.dumps(van_).replace('rem','(low-wedge)').replace('lamp*','lit*')
        .replace('lamp/','lit/').replace('lit*online','lamp*online'))
    return {'lumilang':1,'id':'camper_van','classes':cl,'components':{'num':wheel_parts(),'still':wheel_parts(False)},'root':{'type':'box','width':'fill','height':'fill','children':[{'type':'box','width':'100%','height':'100%','at':[50,50],'cache':True,'children':bg+[grp('land',l,{'n':b['n']})]},van_,{**grp('flow',json.loads(json.dumps(fl.o).replace('rem','(low-wedge)')),{k:b2[k].replace('rem','(low-wedge)') for k in('a','down')}),'hidden':'{!pump||online<1}'},{**grp('nudge',nu),'hidden':'{hw||online<1||abs(low-wedge)<0.5}'},grp('line',ln,{'go':E('abs(stand)<0.5',1500,'ease-in-out')}),grp('words',t,{'rem':b['rem'],'down':'{max(wedge-low,0)*3.2}'})]+nums+controls()}}
STATE=dict(low=7,wedge=0,stand=7,fresh=64,waste=22,hour=17,minute=30,outside=11,inside=19.5,wish=21.0,sun=240,today=1.3,hours=31,battery=78,use=38,gasdays=9,gas=4.2,waterdays=3,nights=3,first=0,lamp=30,night=0,hatch=40,awning=80,pump=0,look=0,online=1,nod=0,hl=0,hh=0,ho=0,ha=0,hw=0,n=0)

def tidied(words):
    return _common.tidy(document(words))


STATES = {
    "level": {**STATE, "wedge": 7, "stand": 0, "sun": 380, "hatch": 70},
    "night": {**STATE, "wedge": 7, "stand": 0, "sun": 0, "hatch": 0, "night": 1, "lamp": 70, "hour": 22, "minute": 40, "outside": 6},
    "low": {**STATE, "low": -5, "stand": -5, "fresh": 9, "waste": 66, "hours": 4, "gasdays": 1, "gas": 0.5, "waterdays": 1, "nights": 1, "battery": 14},
    "offline": {**STATE, "online": 0},
}

if __name__ == "__main__":
    sys.exit(_common.main(__file__, lambda: tidied(EN), STATE,
                          docs={"de": lambda: tidied(DE)},
                          extra={f"camper_van-{name}.state.json": state for name, state in STATES.items()}))
