"""Key and assemble the generated menu mockups; requires Pillow."""
from pathlib import Path
from PIL import Image, ImageOps
R=Path(__file__).resolve().parent
raw=Image.open(R/'source/menu_overlay_raw.png').convert('RGB')
out=Image.new('RGBA',raw.size)
data=[]
for r,g,b in raw.getdata():
    mag=max(0,min(r,b)-g)
    a=max(0,min(255,255-int(mag*1.6)))
    if a<5: data.append((0,0,0,0)); continue
    if a<255:
        ratio=a/255
        r=max(0,min(255,round((r-255*(1-ratio))/ratio)))
        b=max(0,min(255,round((b-255*(1-ratio))/ratio)))
    data.append((r,g,b,a))
out.putdata(data)
bbox=out.getchannel('A').getbbox()
if not bbox: raise ValueError('No overlay foreground')
out=out.crop(bbox); out.thumbnail((700,1024),Image.Resampling.LANCZOS)
ov=Image.new('RGBA',(1536,1024)); ov.alpha_composite(out,(25,0))
(R/'ui').mkdir(exist_ok=True); ov.save(R/'ui/menu_overlay.png')
scrim=Image.new('RGBA',(1536,1024)); scrim.putdata([(0,0,0,round(89*max(0,1-x/768))) for y in range(1024) for x in range(1536)])
scrim.save(R/'ui/menu_scrim.png')
for scene in ['fishing','farming','resting','evening']:
    bg=Image.open(R/f'concepts/backdrops/scene_{scene}.png').convert('RGBA')
    bg=Image.alpha_composite(Image.alpha_composite(bg,scrim),ov)
    bg.convert('RGB').save(R/f'concepts/Menu_{scene.capitalize()}_v2.png')
