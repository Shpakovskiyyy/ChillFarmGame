"""Deterministic UI asset drafts. All dimensions in pixels."""
from PIL import Image, ImageDraw, ImageFont, ImageOps
from pathlib import Path
import math, json, argparse
R=Path(__file__).resolve().parent
states=['normal','hover','pressed','disabled']
colors={'normal':('#74563A','#61422E'),'hover':('#94704D','#74563A'),'pressed':('#61422E','#3E2B1B'),'disabled':('#6E665C','#57504A')}
for d in ['ui','wheel','wheel/segments','wheel/previews','concepts']: (R/d).mkdir(parents=True,exist_ok=True)
def font(n):
    try: return ImageFont.truetype('C:/Windows/Fonts/constanb.ttf',n)
    except OSError: return ImageFont.load_default()
def save(im,p): im.save(R/p)
def chamfer(size,cut):
    w,h=size; m=Image.new('L',size); ImageDraw.Draw(m).polygon([(cut,1),(w-cut,1),(w-2,cut),(w-2,h-cut),(w-cut,h-2),(cut,h-2),(1,h-cut),(1,cut)],fill=255); return m
def panel(size, face, edge, cut):
    mask=chamfer(size,cut); im=Image.new('RGBA',size); d=ImageDraw.Draw(im); w,h=size
    d.polygon([(cut,1),(w-cut,1),(w-2,cut),(w-2,h-cut),(w-cut,h-2),(cut,h-2),(1,h-cut),(1,cut)],fill=face,outline='#2E2016',width=4)
    d.line([(cut+7,9),(w-cut-7,9)],fill=edge,width=4)
    for y in range(30,h-15,25): d.line([(20,y),(w-20,y+3)],fill=edge,width=1)
    im.putalpha(mask); return im
for s in states: save(panel((768,224),*colors[s],35),f'ui/button_{s}.png')
save(panel((512,512),'#493426','#61422E',34),'ui/panel_9slice.png')
(R/'ui/nine_slice.json').write_text(json.dumps({'button':{'size':[768,224],'margins':[96,48,96,48]},'panel':{'size':[512,512],'margins':[96,96,96,96]}},indent=2))
# Horizontal wood texture wraps through a mirrored source; rim shading depends only on radius.
grain=Image.open(R/'source/wood_grain.png').convert('L').resize((1024,320))
stripbase=Image.new('L',(2048,320)); stripbase.paste(grain,(0,0)); stripbase.paste(ImageOps.mirror(grain),(1024,0))
for s in states:
    strip=ImageOps.colorize(stripbase,black=colors[s][1],white=colors[s][0]).convert('RGB'); d=ImageDraw.Draw(strip)
    d.rectangle((0,0,2047,3),fill='#2E2016'); d.rectangle((0,316,2047,319),fill='#2E2016')
    d.line((0,7,2047,7),fill=('#D2AF86' if s=='hover' else colors[s][0]),width=2)
    save(strip,f'wheel/strip_{s}.png')
# Warp each source strip once, then cut all segment counts from this common ring.
# Identical alpha masks across non-hover states. Coordinate mapping wraps around 12 o'clock.
S=1024; C=512
rings={}
for s in states:
    outer=488 if s=='hover' else 460
    strip=Image.open(R/f'wheel/strip_{s}.png').convert('RGB'); sp=strip.load()
    ring=Image.new('RGBA',(S,S)); px=ring.load()
    for y in range(C-outer,C+outer+1):
        dy=y-C
        for x in range(C-outer,C+outer+1):
            dx=x-C; r=math.hypot(dx,dy)
            if 190<=r<=outer:
                u=int((math.atan2(dx,-dy)%(2*math.pi))*2048/(2*math.pi))%2048
                v=min(319,int((outer-r)*319/(outer-190)))
                px[x,y]=(*sp[u,v],255)
    rings[s]=ring
parser=argparse.ArgumentParser(); parser.add_argument('--n',type=int); args=parser.parse_args()
counts=[args.n] if args.n else range(1,13)
for n in counts:
    if n<1: raise ValueError('N must be positive')
    for s in states:
        outer=488 if s=='hover' else 460
        mask=Image.new('L',(S,S)); d=ImageDraw.Draw(mask)
        if n==1: d.ellipse((C-outer,C-outer,C+outer,C+outer),fill=255)
        else:
            # Pie sector, with parallel side edges offset five pixels from each radial boundary.
            b=math.pi/n; pts=[]
            for k in range(181):
                a=-b+2*b*k/180; pts.append((C+outer*math.sin(a),C-outer*math.cos(a)))
            d.polygon([(C,C)]+pts,fill=255)
            for a in [-b,b]:
                ex=C+outer*math.sin(a); ey=C-outer*math.cos(a)
                d.line((C,C,ex,ey),fill=0,width=10)
        d.ellipse((C-190,C-190,C+190,C+190),fill=0)
        im=rings[s].copy(); im.putalpha(mask); save(im,f'wheel/segments/N{n:02d}_{s}.png')
for name,face in [('rivet','#A29761'),('rivet_disabled','#777369')]:
    im=Image.new('RGBA',(64,64)); d=ImageDraw.Draw(im); d.ellipse((8,8,56,56),fill=face,outline='#2E2016',width=3); d.arc((14,14,50,50),180,290,fill='#D2AF86',width=3); save(im,f'wheel/{name}.png')
im=Image.new('RGBA',(384,384)); d=ImageDraw.Draw(im); d.ellipse((8,8,376,376),fill='#493426',outline='#2E2016',width=4); d.ellipse((17,17,367,367),outline='#74563A',width=4); save(im,'wheel/hub_normal.png')
(R/'wheel/wheel_spec.json').write_text(json.dumps({'canvas':1024,'center':[512,512],'inner_radius':190,'outer_radius':460,'hover_outer_radius':488,'gap_px':10,'px_per_slate_unit':2,'n_range':[1,12],'states':states,'strip_size':[2048,320],'rivets':{'radius':420,'side_inset_px':18,'min_arc_for_two':90,'min_arc_for_one':38}},indent=2))
# Reference sheets.
canvas=Image.new('RGB',(1536,1024),'#a6a392'); d=ImageDraw.Draw(canvas)
for i,s in enumerate(states):
    x=50+(i%2)*740; y=50+(i//2)*460; canvas.paste(Image.open(R/f'ui/button_{s}.png').resize((650,190)),(x,y+65),Image.open(R/f'ui/button_{s}.png').resize((650,190))); d.text((x,y),s.title(),font=font(42),fill='#2E2016')
save(canvas,'concepts/Button_States_v2.png')
canvas=Image.new('RGB',(1536,1024),'#a6a392'); panelim=Image.open(R/'ui/panel_9slice.png'); canvas.paste(panelim,(30,30),panelim); d=ImageDraw.Draw(canvas)
for x in [126,446]: d.line((x,30,x,542),fill='#D2AF86',width=2)
for y in [126,446]: d.line((30,y,542,y),fill='#D2AF86',width=2)
# Preserve corners and edge strips during stretch.
def nine(im, size):
    w,h=size; result=Image.new('RGBA',size); xs=[0,96,416,512]; ys=xs; xd=[0,96,w-96,w]; yd=[0,96,h-96,h]
    for j in range(3):
        for i in range(3):
            tile=im.crop((xs[i],ys[j],xs[i+1],ys[j+1])).resize((xd[i+1]-xd[i],yd[j+1]-yd[j])); result.paste(tile,(xd[i],yd[j]))
    return result
for xy,sz in [((590,40),(900,400)),((600,450),(400,560))]:
    p=nine(panelim,sz); canvas.paste(p,xy,p)
save(canvas,'concepts/Panel_9Slice_v2.png')
canvas=Image.new('RGB',(1536,1024),'#a6a392'); d=ImageDraw.Draw(canvas)
for i,s in enumerate(states):
    p=Image.open(R/f'wheel/segments/N06_{s}.png').resize((600,600)); x=20+(i%2)*760; y=-25+(i//2)*500; canvas.paste(p,(x,y),p); d.text((x+180,y+390),s.title(),font=font(36),fill='#2E2016')
save(canvas,'concepts/Wheel_States_v2.png')
# Previews use only exported wheel parts and panel asset.
scene=R/'concepts/backdrops/scene_farming.png'
if scene.exists():
    labels=['Water','Plant','Harvest','Till','Wheat','Tomato','Carrot','Hoe','Seeds','Corn','Potato','Turnip']
    for n in [3,6,8,12]:
        bg=Image.open(scene).convert('RGBA'); bg=Image.alpha_composite(bg,Image.new('RGBA',bg.size,(0,0,0,89)))
        for k in range(n):
            s='hover' if k==0 else ('disabled' if k==1 else 'normal'); seg=Image.open(R/f'wheel/segments/N{n:02d}_{s}.png').rotate(-k*360/n,resample=Image.Resampling.BICUBIC).resize((512,512)); bg.alpha_composite(seg,(512,284))
        hub=Image.open(R/'wheel/hub_normal.png').resize((192,192)); bg.alpha_composite(hub,(672,444)); d=ImageDraw.Draw(bg)
        d.text((768,520),'Water',font=font(24),fill='#F0E8D0',anchor='mm'); d.text((768,551),'Selected tool',font=font(14),fill='#F0E8D0',anchor='mm')
        for k in range(n):
            a=k*2*math.pi/n; x=768+165*math.sin(a); y=540-165*math.cos(a); d.text((x,y),labels[k],font=font(14 if n>=8 else 20),fill='#F0E8D0',anchor='mm',stroke_width=1,stroke_fill='#2E2016')
        for y,txt in [(130,'Choose a tool'),(750,'Select an action')]:
            p=nine(panelim,(400,200)); bg.alpha_composite(p,(568,y)); d=ImageDraw.Draw(bg); d.text((768,y+100),txt,font=font(22),fill='#F0E8D0',anchor='mm')
        save(bg.convert('RGB'),f'wheel/previews/Wheel_N{n:02d}.png')

