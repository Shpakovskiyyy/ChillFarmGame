from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
R=Path(__file__).resolve().parent
V=('front','side','back')
for d in ('cutouts','sheets','qa'): (R/d).mkdir(exist_ok=True)
def font(n):
    p=Path('C:/Windows/Fonts/constanb.ttf')
    return ImageFont.truetype(str(p),n) if p.exists() else ImageFont.load_default(n)
def trim(im):
    b=im.getchannel('A').getbbox()
    if not b: raise ValueError('empty')
    return im.crop(b)
def keyed(im):
    im=im.convert('RGB')
    # Conservative matte: discard magenta contamination, erode one source pixel.
    a=Image.new('L',im.size); a.putdata([255 if min(r,b)-g < 35 else 0 for r,g,b in im.getdata()]); a=a.filter(ImageFilter.MinFilter(3))
    # Extend solid colours across the boundary before filtering.
    core=a.copy(); rgb=im.copy()
    for _ in range(5):
        grown=core.filter(ImageFilter.MaxFilter(3))
        for dx,dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(-1,-1),(1,-1),(-1,1)):
            shifted=ImageChops.offset(core,dx,dy); use=ImageChops.subtract(shifted,core)
            rgb.paste(ImageChops.offset(rgb,dx,dy),(0,0),use); core=ImageChops.lighter(core,shifted)
    rgb.putalpha(a)
    return trim(rgb)
def resize_h(im,h): return im.resize((round(im.width*h/im.height),h),Image.Resampling.LANCZOS)
def clean(im):
    # Lanczos is premultiplied by Pillow for RGBA. Eliminate faint ringing.
    data=[]
    for r,g,b,a in im.getdata():
        if a<32: data.append((0,0,0,0)); continue
        # All source materials are warm; clamp residual key colour.
        b=min(b,g+8); r=min(r,g+12) if min(r,b)-g>12 else r
        data.append((r,g,b,a))
    im.putdata(data); return trim(im)
layout={'boy_height':760,'hat_scale_factors':{},'bounding_boxes':{}}
allcuts={}
for obj in ('boy_nohat','hat'):
    raw=Image.open(R/'source'/f'{obj}_raw.png').convert('RGB')
    # Separating columns occur in the broad empty gaps, away from silhouettes.
    cuts=(0,raw.width//3,2*raw.width//3,raw.width)
    parts=[keyed(raw.crop((cuts[i],0,cuts[i+1],raw.height))) for i in range(3)]
    scale=800/parts[0].width if obj=='hat' else None
    for view,part in zip(V,parts):
        factor=scale if scale else 760/part.height
        part=clean(part.resize((round(part.width*factor),round(part.height*factor)),Image.Resampling.LANCZOS))
        if obj=='boy_nohat' and part.height!=760: part=clean(resize_h(part,760))
        canvas=Image.new('RGBA',(1024,1024)); x=(1024-part.width)//2; y=960-part.height if obj=='boy_nohat' else (1024-part.height)//2
        canvas.alpha_composite(part,(x,y)); canvas.save(R/'cutouts'/f'{obj}_{view}.png')
        b=canvas.getchannel('A').point(lambda a:255 if a>=128 else 0).getbbox()
        layout['bounding_boxes'][f'{obj}_{view}']=b
        if scale: layout['hat_scale_factors'][view]=factor
        allcuts[obj,view]=canvas
    sheet=Image.new('RGB',(1792,1024),'#EEEAE0'); d=ImageDraw.Draw(sheet)
    d.text((896,30),('YOUNG FARMER | NO HAT' if obj=='boy_nohat' else 'STRAW HAT'),font=font(36),fill='#3E2B1B',anchor='mt')
    if obj=='boy_nohat': d.line((0,930,1792,930),fill='#D2AF86',width=2)
    for i,view in enumerate(V):
        p=trim(allcuts[obj,view]); f=min(540/p.width,800/p.height) if obj=='boy_nohat' else min(530/p.width,580/p.height)
        p=p.resize((round(p.width*f),round(p.height*f)),Image.Resampling.LANCZOS)
        x=round((i+.5)*1792/3-p.width/2); y=930-p.height if obj=='boy_nohat' else 500-p.height//2
        sheet.paste(p,(x,y),p); d.text((round((i+.5)*1792/3),950),view.upper(),font=font(25),fill='#3E2B1B',anchor='mt')
    sheet.save(R/'sheets'/f'{obj}.png')
(R/'layout.json').write_text(json.dumps(layout,indent=2)+'\n',encoding='utf-8')
qa=Image.new('RGB',(1800,1450),'#202830')
for i,(obj,view) in enumerate((o,v) for o in ('boy_nohat','hat') for v in V):
    p=allcuts[obj,view].resize ( (480,480),Image.Resampling.LANCZOS); qa.paste(p,((i%3)*600+60,(i//3)*550),p)
d=ImageDraw.Draw(qa); d.text((20,1100),'4x edge details: hair, hands, brim',fill='white',font=font(24))
# Edge detail crops on dark background.
for i,(obj,view,box) in enumerate([('boy_nohat','front',(470,200,535,265)),('boy_nohat','front',(280,580,345,645)),('boy_nohat','back',(680,580,745,645)),('hat','front',(120,450,185,515))]):
    p=allcuts[obj,view].crop(box).resize((260,260),Image.Resampling.NEAREST); qa.paste(p,(i*430+20,1150),p)
qa.save(R/'qa/edges.png')
compare=Image.new('RGB',(1800,1024),'#EEEAE0'); d=ImageDraw.Draw(compare)
for i,v in enumerate(V):
    ref=Image.open(R.parent/'T-004'/'cutouts'/f'boy_{v}.png').convert('RGBA'); new=trim(allcuts['boy_nohat',v])
    for j,p in enumerate((ref,new)):
        p=resize_h(p,820 if j==0 else 760); p=p.resize((round(p.width*.48),round(p.height*.48)),Image.Resampling.LANCZOS)
        x=i*600+j*280+(280-p.width)//2; y=850-p.height; compare.paste(p,(x,y),p)
    d.text((i*600+300,880),v.upper()+'  reference / new',font=font(22),fill='#3E2B1B',anchor='mt')
d.line((0,850,1800,850),fill='#D2AF86',width=2); compare.save(R/'qa/compare.png')

