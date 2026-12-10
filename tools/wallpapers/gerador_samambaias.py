import math, random
from PIL import Image, ImageDraw
S=3; W,H=480*S,800*S
R=math.radians
def leaflet(d,x,y,ang,L,Wd,col,lobes=0):
    pts=[];n=16
    for i in range(n+1):
        t=i/n; r=math.sin(math.pi*t**0.85)**0.9*Wd/2
        if lobes: r*=0.8+0.3*abs(math.sin(t*math.pi*lobes))
        pts.append((t*L,r))
    pts+=[(px,-py) for px,py in reversed(pts)]
    c,s=math.cos(ang),math.sin(ang)
    d.polygon([(x+px*c-py*s,y+px*s+py*c) for px,py in pts],fill=col)
def curve(x,y,a,L,curl,n):
    pts=[(x,y,a)];st=L/n
    for i in range(n):
        a+=curl/n; x+=math.cos(a)*st; y+=math.sin(a)*st; pts.append((x,y,a))
    return pts
def pinna(d,x,y,a,L,col,curl,lace,rnd):
    phi=R(50); wf=0.42 if lace else 0.36
    m=max(3,int(L/(9*S)))
    pts=curve(x,y,a,L,curl,m); st=L/m
    wpin=st*0.72
    for i,(px,py,pa) in enumerate(pts[:-1]):
        t=i/m; prof=(1-t)**0.6
        pl=min(wpin/wf, L*0.5)*prof*rnd.uniform(.9,1.05)
        if pl<2*S: continue
        for side in (-1,1):
            leaflet(d,px,py,pa+side*phi,pl,pl*wf,col,lobes=3 if lace else 0)
    d.line([(p[0],p[1]) for p in pts],fill=col,width=max(1,int(S*0.8)))
    ex,ey,ea=pts[-1]; leaflet(d,ex,ey,ea,st*0.9,st*0.35,col)
def frond(d,x,y,a,L,col,curl,seed,lace=True,n=24,width=0.30,theta=62):
    rnd=random.Random(seed)
    pts=curve(x,y,a,L,curl,n); st=L/n
    for i,(px,py,pa) in enumerate(pts[:-1]):
        t=i/n
        if t<0.08: continue
        prof=((1-t)**0.8)*min(1,0.2+t*3)
        pl=L*width*prof
        if pl<4*S: continue
        th=R(theta-18*t)
        for side in (-1,1):
            # pinna perpendicular room: st*sin(th); scale pinnule density
            pinna(d,px,py,pa+side*(th+rnd.uniform(-.04,.04)),pl,col,-side*0.25,lace,rnd)
    for i in range(len(pts)-1):
        w=max(1,int(S*(2.2*(1-i/len(pts))+0.6)))
        d.line([pts[i][:2],pts[i+1][:2]],fill=col,width=w)
    ex,ey,ea=pts[-1]; leaflet(d,ex,ey,ea,st*0.8,st*0.3,col)
BG,FAR,MID,FRONT=0,85,170,255
pal=Image.new('P',(1,1)); pal.putpalette([0,0,0,85,85,85,170,170,170,255,255,255]+[0]*756)
def save(im,name):
    im=im.resize((480,800),Image.LANCZOS); im.save(name+'.png')
    im.convert('RGB').quantize(palette=pal,dither=Image.FLOYDSTEINBERG).convert('L').save(name+'_4tons.png')
def new(): im=Image.new('L',(W,H),BG); return im,ImageDraw.Draw(im)
# 1 diagonal
im,d=new()
frond(d,W*1.08,H*0.95,R(-140),H*0.62,FAR,-0.55,11,n=20,width=0.26)
frond(d,-W*0.08,H*1.03,R(-58),H*0.98,MID,0.62,12,n=26)
frond(d,W*0.2,H*1.04,R(-72),H*0.66,FRONT,0.75,13,n=22)
save(im,'1-samambaia-diagonal')
# 2 renda portuguesa: tufo
im,d=new()
for i,(a,L,c,cu) in enumerate([(-158,0.5,FAR,0.95),(-22,0.5,FAR,-0.95),(-128,0.66,MID,0.75),(-52,0.68,MID,-0.75),(-98,0.8,FRONT,0.32),(-74,0.6,FRONT,-0.5)]):
    frond(d,W*0.5,H*1.03,R(a),H*L,c,cu,20+i,n=22,width=0.24)
save(im,'2-renda-portuguesa')
# 3 fronde unica
im,d=new()
frond(d,W*0.40,H*1.03,R(-84),H*0.9,FRONT,0.32,31,n=28,width=0.34)
save(im,'3-fronde-vertical')
# 4 cascata
im,d=new()
for i,(x,a,L,c,cu) in enumerate([(0.82,118,0.62,FAR,-1.05),(0.12,62,0.86,MID,1.0),(0.62,96,0.98,FRONT,0.75)]):
    frond(d,W*x,-H*0.03,R(a),H*L,c,cu,50+i,n=26,width=0.23)
save(im,'4-cascata')
m=Image.new('L',(4*490,800),128)
for i,f in enumerate(['1-samambaia-diagonal','2-renda-portuguesa','3-fronde-vertical','4-cascata']): m.paste(Image.open(f+'_4tons.png'),(i*490,0))
m.save('montage.png')
