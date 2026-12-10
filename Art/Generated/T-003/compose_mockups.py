"""Compose deterministic presentation images from the processed painted sprites."""
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont
def key(im):
    out=Image.new('RGBA',im.size); data=[]
    for r,g,b in im.convert('RGB').getdata():
        a=max(0,min(255,255-int(max(0,min(r,b)-g)*1.6)))
        if a<24: data.append((0,0,0,0)); continue
        if a<255:
            ratio=a/255
            r=max(0,min(255,round((r-255*(1-ratio))/ratio)))
            b=max(0,min(255,round((b-255*(1-ratio))/ratio)))
        data.append((r,g,b,255 if a>=235 else a))
    out.putdata(data); return out

R = Path(__file__).resolve().parent
S = (1536,1024)
def font(size):
    try: return ImageFont.truetype('C:/Windows/Fonts/COOPBL.TTF',size)
    except OSError: return ImageFont.truetype('C:/Windows/Fonts/constanb.ttf',size)
def text(draw, xy, label, size):
    edge, drop = max(2, round(size * .12)), max(1, round(size * .09))
    ink = '#431C08'
    draw.text((xy[0], xy[1] + drop), label, font=font(size), anchor='mm', fill=ink, stroke_width=edge, stroke_fill=ink)
    draw.text(xy, label, font=font(size), anchor='mm', fill='#FCE8B8', stroke_width=edge, stroke_fill=ink)
def nine(im, size, margin=96):
    w,h=size; out=Image.new('RGBA',size); sw,sh=im.size
    xs=[0,margin,sw-margin,sw]; ys=[0,margin,sh-margin,sh]
    xd=[0,margin,w-margin,w]; yd=[0,margin,h-margin,h]
    for j in range(3):
        for i in range(3):
            part=im.crop((xs[i],ys[j],xs[i+1],ys[j+1])).resize((xd[i+1]-xd[i],yd[j+1]-yd[j]),Image.Resampling.LANCZOS)
            out.alpha_composite(part,(xd[i],yd[j]))
    return out
overlay=Image.new('RGBA',S)
for e in json.loads((R/'ui/menu/menu_layout.json').read_text())['elements']:
    x0,y0,x1,y1=e['rect']; im=Image.open(R/e['sprite']).convert('RGBA').resize((x1-x0,y1-y0),Image.Resampling.LANCZOS)
    overlay.alpha_composite(im,(x0,y0))
    if 'label' in e: text(ImageDraw.Draw(overlay),((x0+x1)//2,(y0+y1)//2-3),e['label'],48)
overlay.save(R/'ui/menu_overlay.png')
scrim=Image.new('RGBA',S); scrim.putdata([(0,0,0,round(89*max(0,1-x/768))) for y in range(1024) for x in range(1536)])
scrim.save(R/'ui/menu_scrim.png')
for scene in ('Fishing','Farming','Resting','Evening'):
    bg=Image.open(R/f'../T-002/concepts/backdrops/scene_{scene.lower()}.png').convert('RGBA')
    Image.alpha_composite(Image.alpha_composite(bg,scrim),overlay).convert('RGB').save(R/f'concepts/Menu_{scene}_v3.png')
sheet=Image.new('RGB',S,'#746a5d'); d=ImageDraw.Draw(sheet)
for i,s in enumerate(('normal','hover','pressed','disabled')):
    x=130+(i%2)*700; y=160+(i//2)*400
    im=Image.open(R/f'ui/button_{s}.png').resize((600,175),Image.Resampling.LANCZOS)
    sheet.paste(im,(x,y),im); text(d,(x+300,y+87),s.title(),48)
sheet.save(R/'concepts/Button_States_v3.png')
panel=Image.open(R/'ui/panel_9slice.png').convert('RGBA')
sheet=Image.new('RGB',S,'#746a5d'); sheet.paste(nine(panel,(900,400)),(40,100),nine(panel,(900,400))); sheet.paste(nine(panel,(400,600)),(1050,100),nine(panel,(400,600)))
guide=panel.copy(); d=ImageDraw.Draw(guide)
for q in (96,416): d.line((q,0,q,512),fill='cyan',width=3); d.line((0,q,512,q),fill='cyan',width=3)
guide=guide.resize((400,400)); sheet.paste(guide,(300,570),guide); sheet.save(R/'concepts/Panel_9Slice_v3.png')
raw=key(Image.open(R/'source/hud_raw.png')).resize(S,Image.Resampling.LANCZOS)
hud=Image.new('RGBA',S)
for box,dest,sz in [((1060,0,1536,280),(1050,30),(450,265)),((0,820,400,1024),(35,785),(360,190)),((400,755,1250,1024),(475,770),(700,205))]:
    hud.alpha_composite(raw.crop(box).resize(sz,Image.Resampling.LANCZOS),dest)
hud.save(R/'ui/hud_overlay.png')
farm=Image.open(R/'../T-002/concepts/backdrops/scene_farming.png').convert('RGBA')
Image.alpha_composite(farm,hud).convert('RGB').save(R/'concepts/HUD_v3.png')

if (R/'source/wheel_v3_raw.png').exists():
    Image.open(R/'source/wheel_v3_raw.png').convert('RGB').resize(S,Image.Resampling.LANCZOS).save(R/'concepts/Wheel_v3.png')

# ---------- wheel previews built only from the exported PNGs ----------
import math
(R / 'wheel/previews').mkdir(parents=True, exist_ok=True)
spec = json.loads((R / 'wheel/wheel_spec.json').read_text())
sheet_icons = key(Image.open(R / 'source/icons_raw.png'))
iw, ih = sheet_icons.width // 2, sheet_icons.height // 3
icons = []
for k in range(6):
    cell = sheet_icons.crop(((k % 2) * iw, (k // 2) * ih, (k % 2 + 1) * iw, (k // 2 + 1) * ih))
    icons.append(cell.crop(cell.getchannel('A').getbbox()))
CAN, HOE, SEEDS, BASKET, WHEAT, TOMATO = range(6)
ENTRIES = [('Water', CAN), ('Till', HOE), ('Plant', SEEDS), ('Harvest', BASKET), ('Wheat', WHEAT), ('Tomato', TOMATO)]

def icon(index, box):
    out = icons[index].copy()
    out.thumbnail((box, box), Image.Resampling.LANCZOS)
    return out

def stamp(base, sprite, center):
    base.alpha_composite(sprite, (round(center[0] - sprite.width / 2), round(center[1] - sprite.height / 2)))

farm = Image.open(R / '../T-002/concepts/backdrops/scene_farming.png').convert('RGBA')
dim = Image.alpha_composite(farm, Image.new('RGBA', S, (0, 0, 0, 89)))
panel = Image.open(R / 'ui/panel_9slice.png').convert('RGBA').resize((256, 256), Image.Resampling.LANCZOS)
CX, CY = 768, 520
TITLE, DESC = [538, 140, 998, 252], [538, 788, 998, 900]
layout = {}
for n in (3, 6, 8, 12):
    page = dim.copy()
    wheel_states = ['hover' if k == 0 else 'disabled' if k == 1 else 'normal' for k in range(n)]
    for k, state in enumerate(wheel_states):
        seg = Image.open(R / f'wheel/segments/N{n:02d}_{state}.png')
        seg = seg.rotate(-k * 360 / n, resample=Image.Resampling.BICUBIC).resize((512, 512), Image.Resampling.LANCZOS)
        page.alpha_composite(seg, (CX - 256, CY - 256))
    stamp(page, Image.open(R / 'wheel/hub_normal.png').convert('RGBA').resize((192, 192), Image.Resampling.LANCZOS), (CX, CY))
    rv = spec['rivets']
    for k, state in enumerate(wheel_states):
        mid = k * math.tau / n
        radius = rv['hover_radius'] if state == 'hover' else rv['radius']
        arc = radius * math.tau / n - spec['gap_px']
        if arc >= rv['min_arc_for_two']:
            off = math.pi / n - math.asin((spec['gap_px'] / 2 + rv['side_inset_px'] + 8) / radius)
            angles = (mid - off, mid + off)
        else:
            angles = (mid,) if arc >= rv['min_arc_for_one'] else ()
        # A single rivet would sit where the icon is on crowded wheels, so push it to the rim.
        peg = Image.open(R / ('wheel/rivet_disabled.png' if state == 'disabled' else 'wheel/rivet.png')).convert('RGBA')
        peg = peg.resize((22, 22), Image.Resampling.LANCZOS)
        for a in angles:
            stamp(page, peg, (CX + math.sin(a) * radius / 2, CY - math.cos(a) * radius / 2))
        label, which = ENTRIES[k % 6]
        small = n >= 12
        at = (CX + math.sin(mid) * (164 if small else 160), CY - math.cos(mid) * (164 if small else 160))
        picture = icon(which, 30 if small else 56 if n <= 6 else 44)
        if state == 'disabled':
            alpha = picture.getchannel('A')
            picture = picture.convert('L').convert('RGBA')
            picture.putalpha(alpha)
        size = 17 if small else 28 if n <= 6 else 23
        stamp(page, picture, (at[0], at[1] - size * .8))
        text(ImageDraw.Draw(page), (round(at[0]), round(at[1] + picture.height / 2 - size * .1)), label, size)
    d = ImageDraw.Draw(page)
    stamp(page, icon(CAN, 34), (CX, CY - 44))
    text(d, (CX, CY + 8), 'Water', 32)
    text(d, (CX, CY + 45), '2 energy', 20)
    for box, label in ((TITLE, 'Farmland, dry soil'), (DESC, 'Water this tile')):
        page.alpha_composite(nine(panel, (box[2] - box[0], box[3] - box[1]), 48), (box[0], box[1]))
        text(ImageDraw.Draw(page), ((box[0] + box[2]) // 2, (box[1] + box[3]) // 2), label, 28)
    page.convert('RGB').save(R / f'wheel/previews/Wheel_N{n:02d}.png')
    layout[f'N{n:02d}'] = {'center': [CX, CY], 'title_panel': TITLE, 'description_panel': DESC}
(R / 'wheel/previews/layout.json').write_text(json.dumps(layout, indent=2))
