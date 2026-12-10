"""Process painted source art into menu sprites and reusable UI assets."""
from pathlib import Path
import json
from PIL import Image, ImageChops, ImageEnhance, ImageFilter, ImageOps

R = Path(__file__).resolve().parent
for d in ('ui/menu', 'wheel', 'concepts'):
    (R / d).mkdir(parents=True, exist_ok=True)

def key(im):
    out = Image.new('RGBA', im.size)
    data = []
    for r, g, b in im.convert('RGB').getdata():
        mag = max(0, min(r, b) - g)
        a = max(0, min(255, 255 - int(mag * 1.6)))
        if a < 24:
            data.append((0, 0, 0, 0)); continue
        if a < 255:
            ratio = a / 255
            r = max(0, min(255, round((r - 255 * (1-ratio)) / ratio)))
            b = max(0, min(255, round((b - 255 * (1-ratio)) / ratio)))
        data.append((r, g, b, 255 if a >= 235 else a))
    out.putdata(data)
    return out

def trimmed(im):
    return im.crop(im.getchannel('A').getbbox())

for name in ('post_beam', 'title_sign'):
    trimmed(key(Image.open(R / f'source/{name}_raw.png'))).save(R / f'ui/menu/{name}.png')
rope = key(Image.open(R / 'source/ropes_raw.png'))
for name, box in [('rope_hang',(0,0,600,rope.height)), ('rope_link',(600,0,rope.width,rope.height))]:
    trimmed(rope.crop(box)).save(R / f'ui/menu/{name}.png')

# Sprites are built at 3x their on-screen size from the painted rope's knots and twisted shaft.
RS = 3
painted = Image.open(R / 'ui/menu/rope_link.png').convert('RGBA')
pw, ph = painted.size
scale = 38 * RS / pw
painted = painted.resize((38 * RS, round(ph * scale)), Image.Resampling.LANCZOS)
H = painted.height
knot_top = painted.crop((0, 0, painted.width, round(H * .29)))
knot_bottom = painted.crop((0, round(H * .73), painted.width, H))
shaft = painted.crop((0, round(H * .36), painted.width, round(H * .66)))
shaft = shaft.crop((shaft.getchannel('A').getbbox()[0], 0, shaft.getchannel('A').getbbox()[2], shaft.height))

def run_of_shaft(canvas, cx, y0, y1):
    y = y0
    while y < y1:
        piece = shaft.crop((0, 0, shaft.width, min(shaft.height, y1 - y)))
        canvas.alpha_composite(piece, (cx - shaft.width // 2, y))
        y += shaft.height - 3 * RS

link = Image.new('RGBA', (38 * RS, 74 * RS))
run_of_shaft(link, 19 * RS, 14 * RS, 60 * RS)
link.alpha_composite(knot_top, (0, 0))
link.alpha_composite(knot_bottom, (0, link.height - knot_bottom.height))
link.save(R / 'ui/menu/rope_link.png')

# Hanger: two turns lying across the beam face from above its top edge, a knot under it, then the drop.
HANG_TOP, HANG_BOTTOM = 64, 192
hang = Image.new('RGBA', (52 * RS, (HANG_BOTTOM - HANG_TOP) * RS))
mid = hang.width // 2
run_of_shaft(hang, mid, 74 * RS, hang.height - 18 * RS)
for side, lean in ((-10, -7), (10, 7)):
    turn = Image.new('RGBA', (38 * RS, 82 * RS))
    run_of_shaft(turn, 19 * RS, 2 * RS, 80 * RS)
    round_ends = Image.new('L', turn.size)
    ImageDraw_ = __import__('PIL.ImageDraw', fromlist=['Draw'])
    ImageDraw_.Draw(round_ends).rounded_rectangle((0, 2 * RS, turn.width - 1, 80 * RS), radius=16 * RS, fill=255)
    turn.putalpha(__import__('PIL.ImageChops', fromlist=['darker']).darker(turn.getchannel('A'), round_ends))
    turn = turn.rotate(lean, resample=Image.Resampling.BICUBIC, expand=True)
    turn = turn.crop(turn.getchannel('A').getbbox())
    hang.alpha_composite(turn, (mid + side * RS - turn.width // 2, 0))
hang.alpha_composite(knot_top, (mid - knot_top.width // 2, 64 * RS))
hang.alpha_composite(knot_bottom, (mid - knot_bottom.width // 2, hang.height - knot_bottom.height))
hang.save(R / 'ui/menu/rope_hang.png')

master = trimmed(key(Image.open(R / 'source/button_master_raw.png')))
master = master.resize((round(master.width*224/master.height),224),Image.Resampling.LANCZOS)
# Preserve the caps and compress only the long middle.
button = Image.new('RGBA',(768,224))
button.paste(master.crop((0,0,96,224)),(0,0))
button.paste(master.crop((96,0,master.width-96,224)).resize((576,224),Image.Resampling.LANCZOS),(96,0))
button.paste(master.crop((master.width-96,0,master.width,224)),(672,0))
for state, factor, sat in [('normal',1,1),('hover',1.18,1),('pressed',0.66,1),('disabled',0.9,0.1)]:
    rgb = ImageEnhance.Brightness(ImageEnhance.Color(button.convert('RGB')).enhance(sat)).enhance(factor)
    alpha = button.getchannel('A')
    solid = alpha.point(lambda v: 255 if v > 200 else 0)
    # Pad before shrinking: the plate touches the canvas edge, where a filter would not shrink it.
    framed = ImageOps.expand(solid, 20, 0)
    outer, inner = (framed.filter(ImageFilter.MinFilter(k)).crop((20, 20, 20 + solid.width, 20 + solid.height)) for k in (19, 31))
    if state == 'hover':
        # Honey-gold timber and a pale inner rim; the dark outline keeps its colour.
        gold = Image.blend(rgb, Image.new('RGB', rgb.size, (244, 178, 72)), .42)
        rgb = Image.composite(gold, rgb, button.convert('L').point(lambda v: max(0, min(255, (v - 28) * 4))))
        rgb.paste((255, 229, 166), mask=ImageChops.subtract(outer, inner).filter(ImageFilter.GaussianBlur(.8)))
    if state == 'pressed':
        # Sunk into its frame: a shadow under the top edge.
        shadow = ImageChops.subtract(outer, ImageChops.offset(outer, 0, 18)).filter(ImageFilter.GaussianBlur(4))
        rgb.paste((38, 20, 10), mask=ImageChops.multiply(shadow.point(lambda v: v * 3 // 4), solid))
    rgb.putalpha(alpha)
    rgb.save(R / f'ui/button_{state}.png')
panel = trimmed(key(Image.open(R / 'source/panel_master_raw.png'))).resize((512,512),Image.Resampling.LANCZOS)
panel.save(R / 'ui/panel_9slice.png')
(R / 'ui/nine_slice.json').write_text(json.dumps({'button':{'size':[768,224],'margins':[96,48,96,48]},'panel':{'size':[512,512],'margins':[96,96,96,96]}},indent=2))

els = [dict(id='post_beam',sprite='ui/menu/post_beam.png',rect=[20,0,790,1024]),
       dict(id='title',sprite='ui/menu/title_sign.png',rect=[215,170,765,330],pivot=[490,170])]
for i,(name,label) in enumerate([('continue','Continue'),('new_farm','New Farm'),('settings','Settings'),('quit','Quit')]):
    y = 368 + i*144
    els.append(dict(id=name,sprite='ui/button_hover.png' if i==0 else 'ui/button_normal.png',rect=[295,y,685,y+114],pivot=[490,y],label=label))
chain=['post_beam','title','continue','new_farm','settings','quit']
for i,(up,down) in enumerate(zip(chain,chain[1:])):
    top,bottom = (90,190) if i==0 else ((310,388) if i==1 else (368+(i-2)*144+94,368+(i-1)*144+20))
    for j,x in enumerate((340,640)):
        half,y0,y1=(26,HANG_TOP,HANG_BOTTOM) if i==0 else (19,top,bottom)
        els.append(dict(id=f'rope_{i}_{j}',sprite='ui/menu/rope_hang.png' if i==0 else 'ui/menu/rope_link.png',rect=[x-half,y0,x+half,y1],**{'from':up,'to':down}))
(R/'ui/menu/menu_layout.json').write_text(json.dumps({'canvas':[1536,1024],'elements':els},indent=2))

# The strip wraps with a crossfade, not a reflected copy.
import math, argparse
from PIL import ImageDraw

wood=Image.open(R/'source/wheel_wood_raw.png').convert('RGB')
w,h=wood.size
band=wood.crop((0,h//2-w//13,w,h//2+w//13)).resize((2176,320),Image.Resampling.LANCZOS)
# Offset wrap: the 128 px past the end fade into the head, running in the same direction.
head=band.crop((0,0,128,320)); tail=band.crop((2048,0,2176,320))
ramp=Image.new('L',(128,1)); ramp.putdata([round(255*x/127) for x in range(128)])
band=band.crop((0,0,2048,320))
band.paste(Image.composite(head,tail,ramp.resize((128,320))),(0,0))
states=['normal','hover','pressed','disabled']
strips={}
for state,factor,sat in [('normal',1,1),('hover',1.25,0.9),('pressed',0.72,1),('disabled',0.9,0.12)]:
    st=ImageEnhance.Brightness(ImageEnhance.Color(band).enhance(sat)).enhance(factor)
    if state=='hover': st=Image.blend(st,Image.new('RGB',st.size,(255,184,70)),.26)
    d=ImageDraw.Draw(st); d.rectangle((0,0,2047,4),fill='#2E2016'); d.rectangle((0,315,2047,319),fill='#2E2016')
    d.line((0,8,2047,8),fill='#D2AF86' if state=='hover' else '#A47A50',width=3)
    st.save(R/f'wheel/strip_{state}.png'); strips[state]=st

hub=key(Image.open(R/'source/hub_rivet_raw.png').crop((0,0,1000,751)))
hub=trimmed(hub).resize((372,372),Image.Resampling.LANCZOS)
hub=ImageEnhance.Brightness(hub).enhance(.7)
canvas=Image.new('RGBA',(384,384)); canvas.alpha_composite(hub,(6,6))
# Cover the painted centre peg with neighbouring wood from the same rows, so the grain carries on.
from PIL import ImageDraw, ImageFilter
patch=Image.new('L',(384,384)); ImageDraw.Draw(patch).ellipse((134,134,250,250),fill=255)
patch=patch.filter(ImageFilter.GaussianBlur(5))
donor=Image.new('RGBA',(384,384)); donor.paste(canvas.crop((236,128,364,256)),(128,128))
alpha=canvas.getchannel('A'); canvas.paste(donor,(0,0),patch); canvas.putalpha(alpha)
canvas.save(R/'wheel/hub_normal.png')
# The peg head is taken from the painted centre peg on the hub.
peg=key(Image.open(R/'source/hub_rivet_raw.png').crop((450,295,600,450)))
peg=trimmed(peg).resize((48,48),Image.Resampling.LANCZOS)
for state in ('rivet','rivet_disabled'):
    p=peg if state=='rivet' else ImageEnhance.Color(peg).enhance(.1)
    canvas=Image.new('RGBA',(64,64)); canvas.alpha_composite(p,(8,8)); canvas.save(R/f'wheel/{state}.png')
spec={'canvas':1024,'center':[512,512],'inner_radius':190,'outer_radius':460,'hover_outer_radius':488,'gap_px':10,'px_per_slate_unit':2,'n_range':[1,12],'states':states,'strip_size':[2048,320],'rivets':{'radius':420,'hover_radius':448,'side_inset_px':18,'min_arc_for_two':90,'min_arc_for_one':38,'sprite_scale_on_canvas':0.5}}
(R/'wheel/wheel_spec.json').write_text(json.dumps(spec,indent=2))

# ---------- wheel segments: polar warp of the strips ----------
SIZE, INNER, GAP_HALF, CORNER = 1024, 190, 5, 12
OUTLINE = (46, 32, 22)

def ring(outer):
    """(pixel index, radius, angle from straight up) for every pixel that can be covered."""
    out = []
    for y in range(SIZE):
        dy = 512 - y
        for x in range(SIZE):
            dx = x - 512
            r = math.hypot(dx, dy)
            if INNER - 2 <= r <= outer + 2:
                out.append((y * SIZE + x, r, math.atan2(dx, dy)))
    return out

def warp(strip, pixels, outer):
    src = strip.load()
    data = [OUTLINE] * (SIZE * SIZE)
    for index, r, theta in pixels:
        u = (theta % math.tau) / math.tau * 2048
        v = min(319.0, max(0.0, (outer - r) / (outer - INNER) * 319))
        u0, v0 = int(u), int(v)
        fu, fv = u - u0, v - v0
        u0 %= 2048
        u1, v1 = (u0 + 1) % 2048, min(319, v0 + 1)
        a, b, c, d = src[u0, v0], src[u1, v0], src[u0, v1], src[u1, v1]
        data[index] = tuple(round((a[k] * (1 - fu) + b[k] * fu) * (1 - fv) + (c[k] * (1 - fu) + d[k] * fu) * fv) for k in range(3))
    image = Image.new('RGB', (SIZE, SIZE))
    image.putdata(data)
    return image

def masks(n, pixels, outer):
    alpha = bytearray(SIZE * SIZE)
    edge = bytearray(SIZE * SIZE)
    half = math.pi / n
    for index, r, theta in pixels:
        radial = min(outer - r, r - INNER)
        d = radial
        if n > 1:
            side = r * math.sin(half - abs(theta)) - GAP_HALF
            if radial < CORNER and side < CORNER:
                d = CORNER - math.hypot(CORNER - radial, CORNER - side)
            else:
                d = min(radial, side)
        if d <= -0.5:
            continue
        alpha[index] = round(255 * min(1.0, d + 0.5))
        edge[index] = round(255 * max(0.0, min(1.0, 5.0 - d)))
    return (Image.frombytes('L', (SIZE, SIZE), bytes(alpha)),
            Image.frombytes('L', (SIZE, SIZE), bytes(edge)))

def build_segments(counts):
    (R / 'wheel/segments').mkdir(parents=True, exist_ok=True)
    outers = {s: 488 if s == 'hover' else 460 for s in states}
    pixels = {o: ring(o) for o in (460, 488)}
    warped = {s: warp(strips[s], pixels[outers[s]], outers[s]) for s in states}
    for n in counts:
        shape = {o: masks(n, pixels[o], o) for o in (460, 488)}
        for s in states:
            alpha, edge = shape[outers[s]]
            segment = Image.composite(Image.new('RGB', (SIZE, SIZE), OUTLINE), warped[s], edge)
            if s == 'hover':
                # edge fades from the contour inwards; shrinking the shape gives a band just inside it.
                core = alpha.point(lambda v: 255 if v > 250 else 0)
                band = ImageChops.subtract(core.filter(ImageFilter.MinFilter(11)), core.filter(ImageFilter.MinFilter(23)))
                segment.paste((255, 229, 166), mask=band.filter(ImageFilter.GaussianBlur(.8)))
            segment.putalpha(alpha)
            segment.save(R / f'wheel/segments/N{n:02d}_{s}.png')

parser = argparse.ArgumentParser()
parser.add_argument('--n', type=int, help='build only this slice count')
args = parser.parse_args()
build_segments([args.n] if args.n else range(1, 13))

# ---------- state sheet for one N = 6 slice ----------
from PIL import ImageFont
sheet = Image.new('RGB', (1536, 1024), '#746a5d')
d = ImageDraw.Draw(sheet)
label_font = ImageFont.truetype('C:/Windows/Fonts/COOPBL.TTF', 40)
for i, state in enumerate(states):
    piece = Image.open(R / f'wheel/segments/N06_{state}.png').crop((262, 12, 762, 362))
    piece = piece.resize((350, 245), Image.Resampling.LANCZOS)
    x = 17 + i * 380
    sheet.paste(piece, (x, 360), piece)
    d.text((x + 175, 680), state.title(), font=label_font, anchor='mm', fill='#FCE8B8', stroke_width=5, stroke_fill='#431C08')
sheet.save(R / 'concepts/Wheel_States_v3.png')
