from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

R = Path(__file__).resolve().parent
V = ('front', 'side', 'back')
for d in ('cutouts', 'sheets', 'qa'):
    (R / d).mkdir(exist_ok=True)

def font(n):
    p = Path('C:/Windows/Fonts/constanb.ttf')
    return ImageFont.truetype(str(p), n) if p.exists() else ImageFont.load_default(n)

def trim(im):
    b = im.getchannel('A').getbbox()
    if not b: raise ValueError('empty silhouette')
    return im.crop(b)

def keyed(im):
    im = im.convert('RGB')
    mask = Image.new('L', im.size)
    mask.putdata([255 if min(r, b) - g < 35 else 0 for r, g, b in im.getdata()])
    # Remove contaminated source edge, then extend clean interior colours into it.
    core = mask.filter(ImageFilter.MinFilter(5))
    rgb = im.copy()
    for _ in range(4):
        for dx, dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(-1,-1),(1,-1),(-1,1)):
            shifted = ImageChops.offset(core, dx, dy)
            use = ImageChops.subtract(shifted, core)
            rgb.paste(ImageChops.offset(rgb, dx, dy), (0, 0), use)
            core = ImageChops.lighter(core, shifted)
    # Retain an antialiased edge inside the removed contamination band.
    alpha = mask.filter(ImageFilter.MinFilter(3)).filter(ImageFilter.GaussianBlur(0.55))
    alpha = alpha.point(lambda a: 0 if a < 20 else a)
    rgb.putalpha(alpha)
    return trim(rgb)

def resize_h(im, h):
    return im.resize ( (round(im.width*h/im.height), h), Image.Resampling.LANCZOS)

def clean(im):
    a = im.getchannel('A').point(lambda x: 0 if x < 20 else x)
    im.putalpha(a)
    return trim(im)

layout = {'heights': {}, 'bounding_boxes': {}}
allcuts = {}
for obj in ('girl_nohat', 'bearded_nohat'):
    raw = Image.open(R/'source'/f'{obj}_raw.png').convert('RGB')
    cuts = (0, raw.width//3, 2*raw.width//3, raw.width)
    parts = [keyed(raw.crop((cuts[i], 0, cuts[i+1], raw.height))) for i in range(3)]
    layout['heights'][obj] = 760
    for view, part in zip(V, parts):
        part = clean(resize_h(part, 760))
        # Align the visible silhouette rather than the faint antialias fringe.
        b = part.getchannel('A').point(lambda a: 255 if a >= 128 else 0).getbbox()
        if b[3]-b[1] != 760:
            part = clean(resize_h(part, round(part.height * 760 / (b[3]-b[1]))))
            b = part.getchannel('A').point(lambda a: 255 if a >= 128 else 0).getbbox()
        canvas = Image.new('RGBA', (1024,1024))
        x = round(512-(b[0]+b[2])/2); y = 960-b[3]
        canvas.alpha_composite(part, (x,y))
        canvas.save(R/'cutouts'/f'{obj}_{view}.png')
        layout['bounding_boxes'][f'{obj}_{view}'] = canvas.getchannel('A').point(lambda a: 255 if a >= 128 else 0).getbbox()
        allcuts[obj,view] = canvas
    sheet = Image.new('RGB',(1792,1024),'#EEEAE0'); d = ImageDraw.Draw(sheet)
    d.text((896,30), ('GIRL FARMER' if obj.startswith('girl') else 'BEARDED FARMER')+' | NO HAT', font=font(36), fill='#3E2B1B', anchor='mt')
    d.line((0,930,1792,930), fill='#D2AF86', width=2)
    for i,view in enumerate(V):
        p = trim(allcuts[obj,view]); f = min(540/p.width,800/p.height)
        p = p.resize((round(p.width*f),round(p.height*f)),Image.Resampling.LANCZOS)
        x = round((i+.5)*1792/3-p.width/2); y = 930-p.height
        sheet.paste(p,(x,y),p)
        d.text((round((i+.5)*1792/3),950),view.upper(),font=font(25),fill='#3E2B1B',anchor='mt')
    sheet.save(R/'sheets'/f'{obj}.png')
(R/'layout.json').write_text(json.dumps(layout,indent=2)+'\n',encoding='utf-8')
qa=Image.new('RGB',(1800,1500),'#202830')
for i,(obj,view) in enumerate((o,v) for o in ('girl_nohat','bearded_nohat') for v in V):
    p=allcuts[obj,view].resize((450,450),Image.Resampling.LANCZOS); qa.paste(p,((i%3)*600+75,(i//3)*470),p)
d=ImageDraw.Draw(qa); d.text((20,950),'4x details: hair and outer hands',fill='white',font=font(24))
for i,(obj,view) in enumerate((o,v) for o in ('girl_nohat','bearded_nohat') for v in V):
    p=allcuts[obj,view]; b=layout['bounding_boxes'][f'{obj}_{view}']; cx=(b[0]+b[2])//2
    for j,(xx,yy) in enumerate(((cx,b[1]+35),(b[0]+35,b[1]+int((b[3]-b[1])*.63)))):
        crop=p.crop((xx-32,yy-32,xx+32,yy+32)).resize((256,256),Image.Resampling.NEAREST)
        qa.paste(crop,((i%3)*600+j*265+25,990+(i//3)*255),crop)
qa.save(R/'qa/edges.png')
compare=Image.new('RGB',(1800,1800),'#EEEAE0'); d=ImageDraw.Draw(compare)
for row,obj in enumerate(('girl_nohat','bearded_nohat')):
    for i,v in enumerate(V):
        ref=trim(Image.open(R.parent/'T-004'/'cutouts'/f'{obj.removesuffix("_nohat")}_{v}.png').convert('RGBA'))
        new=trim(allcuts[obj,v])
        for j,p in enumerate((ref,new)):
            p=resize_h(p,700); p=p.resize((round(p.width*.48),round(p.height*.48)),Image.Resampling.LANCZOS)
            x=i*600+j*280+(280-p.width)//2; y=row*850+740-p.height
            compare.paste(p,(x,y),p)
        d.text((i*600+300,row*850+760),obj+' '+v+'  reference / new',font=font(20),fill='#3E2B1B',anchor='mt')
    d.line((0,row*850+740,1800,row*850+740),fill='#D2AF86',width=2)
compare.save(R/'qa/compare.png')
