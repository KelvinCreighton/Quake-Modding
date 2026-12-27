"""A plan of where a player fits on a ship, with everything that lies there. For tests.
Run a server with "devmap broadside", then "shipwalk 0 252" (ship, height of the floor: 36, 252, 396, 456), and
    walk.py <its output> src/ioq3/build/maps/broadside.bsp plan.png"""
import sys,re
from PIL import Image,ImageDraw
import importlib.util
log,bsp,out=sys.argv[1:4]
rows={}
for l in open(log,errors='replace'):
    m=re.search(r'WALK (\d) (-?\d+) (-?\d+) (\S+)',l)
    if m: rows.setdefault((int(m[1]),int(m[2])),{})[int(m[3])]=m[4]
import struct
d=open(bsp,'rb').read(); o,n=struct.unpack('<ii',d[8:16]); ents=[dict(re.findall(r'"([^"]*)" "([^"]*)"',e)) for e in d[o:o+n].decode('latin1').split('}')]
K=10
def col(c):
    if c=='#': return (60,60,70)
    if c=='z' or c=='y': return (20,60,140)
    v=ord(c)-97
    return (225,225,215) if v==0 else ((190,215,170) if v<=3 else (215,170-min(v,12)*6,90))
ims=[]
for (s,z),r in sorted(rows.items()):
    ys=sorted(r); im=Image.new('RGB',(len(ys)*K,49*K+16)); dr=ImageDraw.Draw(im)
    for i,y in enumerate(ys):
        for x,c in enumerate(r[y]): dr.rectangle((i*K,x*K+16,i*K+K-2,x*K+K+14),fill=col(c))
    for e in ents:
        if 'origin' not in e: continue
        ex,ey,ez=map(float,e['origin'].split())
        lx=ex+(500 if s==0 else -500)
        if abs(lx)>300 or not (-10<ez-z<60) or abs(ey)>1100 : continue
        c=e['classname']; px=(ey-ys[0])/12*K+K/2; py=16+(lx/12+24)*K+K/2
        k={'info_player_deathmatch':('S',(0,120,255)),'info_treasure':('X',(255,0,0)),'misc_breakable':('B',(150,80,0)),'misc_shipgun':('G',(120,0,0))}.get(c)
        if k is None:
            if not c.startswith(('item','weapon','ammo')): continue
            k=(c.split('_',1)[1][:7],(170,0,170))
        dr.ellipse((px-3,py-3,px+3,py+3),fill=k[1]); dr.text((px+4,py-6),k[0],fill=k[1])
    dr.text((4,2),'ship %d floor %d   left = stern, right = bow, down = +x'%(s,z),fill=(255,255,0)); ims.append(im)
W=max(i.width for i in ims); H=sum(i.height for i in ims); o=Image.new('RGB',(W,H)); y=0
for i in ims: o.paste(i,(0,y)); y+=i.height
o.save(out)
