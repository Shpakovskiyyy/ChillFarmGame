from pathlib import Path
import json, math
from PIL import Image, ImageDraw, ImageFont

R = Path(__file__).resolve().parent
BG = '#EEEAE0'
INK = '#3E2B1B'
people = [('boy','Young Farmer',145,False),('girl','Girl Farmer',148,False),('bearded','Bearded Farmer',182,False),('fisher','Fisher',172,True),('beekeeper','Beekeeper',156,True),('carpenter','Carpenter',176,True)]
tool_info = [('fishing_rod','Fishing rod',180),('axe','Axe',70),('hoe','Hoe',130),('pickaxe','Pickaxe',85),('watering_can','Watering can',55),('harvest_basket','Harvest basket',45),('seed_bag','Seed bag',25)]
for d in ('cutouts','sheets','concepts'):
    (R/d).mkdir(exist_ok=True)
def font(size):
    for f in ('C:/Windows/Fonts/COOPBL.TTF','C:/Windows/Fonts/constanb.ttf'):
        if Path(f).exists(): return ImageFont.truetype(f,size)
    return ImageFont.load_default(size)
def text(draw, xy, s, size=24, anchor=None, fill=INK):
    draw.text(xy,s,font=font(size),fill=fill,anchor=anchor)
def keyed(im):
    im = im.convert('RGB')
    out = Image.new('RGBA',im.size)
    data=[]
    for r,g,b in im.getdata():
        mag=max(0,min(r,b)-g)
        a=max(0,min(255,255-int(mag*1.6)))
        if a<24: data.append((0,0,0,0)); continue
        if a>=235: a=255
        if a<255:
            ratio=a/255
            r=max(0,min(255,round((r-255*(1-ratio))/ratio)))
            b=max(0,min(255,round((b-255*(1-ratio))/ratio)))
        data.append((r,g,b,a))
    out.putdata(data)
    return out
def trim(im):
    box=im.getchannel('A').getbbox()
    if not box: raise ValueError('empty image')
    return im.crop(box),box
def resize_h(im,h):
    return im.resize((round(im.width*h/im.height),h),Image.Resampling.LANCZOS)
layout={'background':BG,'sheets':{},'lineup':{'px_per_cm':4.2,'ground_y':900,'characters':[]}}
fronts={}
for ident,label,height,new in people:
    raw=keyed(Image.open(R/'source'/f'{ident}_raw.png'))
    sheet=Image.new('RGB',(1792,1024),BG); d=ImageDraw.Draw(sheet)
    for y in (120,940): d.line((0,y,1791,y),fill='#D2AF86',width=2)
    text(d,(896,35),label.upper()+'  |  '+('NEW' if new else 'EXISTING'),36,'mt')
    views={}
    for i,view in enumerate(('front','side','back')):
        part,_=trim(raw.crop((i*raw.width//3,0,(i+1)*raw.width//3,raw.height)))
        part=resize_h(part,820)
        part.save(R/'cutouts'/f'{ident}_{view}.png')
        x=round((i+0.5)*1792/3-part.width/2); y=120
        sheet.paste(part,(x,y),part)
        views[view]=[x,y,x+part.width,y+part.height]
        text(d,(round((i+0.5)*1792/3),960),view.upper(),25,'mt')
        if view=='front': fronts[ident]=part
    sheet.save(R/'sheets'/f'{ident}.png')
    layout['sheets'][ident]={'ground_y':940,'views':views}
line=Image.new('RGB',(3200,1024),BG); d=ImageDraw.Draw(line)
for cm in range(0,201,25):
    y=900-round(cm*4.2); d.line((45,y,3199,y),fill='#DDD4C4',width=1); text(d,(5,y-12),str(cm),18)
for i,(ident,label,height,new) in enumerate(people):
    part=resize_h(fronts[ident],round(height*4.2))
    x=round(80+(i+0.5)*510-part.width/2); y=900-part.height
    line.paste(part,(x,y),part)
    text(d,(80+(i+0.5)*510,922),label,25,'mt')
    text(d,(80+(i+0.5)*510,955),f'{height} cm'+('  |  NEW' if new else ''),21,'mt')
    layout['lineup']['characters'].append({'id':ident,'label':label,'height_cm':height,'new':new,'rect':[x,y,x+part.width,900]})
line.save(R/'concepts/Lineup.png')
(R/'layout.json').write_text(json.dumps(layout,indent=2)+'\n',encoding='utf-8')
convention='Character faces -Y, Z up, right is -X. Tool origin and axes snap to socket. Hand +Z exits thumb toward working end, -Y points along knuckles away from forearm. Frames are right-handed. One back tool at a time.'
specs=[('hand_r_tool','right hand','hand_r','centre of right palm','+Z grip axis exits thumb side toward working end','-Y knuckles away from forearm'),('hand_l_tool','left hand','hand_l','centre of left palm','+Z grip axis exits thumb side toward working end','-Y knuckles away from forearm'),('back_tool','upper back','spine_05','between shoulder blades just off clothing','+Z along shaft, working end over right shoulder, 30 degrees from vertical','-Y in back plane perpendicular to shaft, right and down'),('hip_r_tool','right hip','pelvis','outer right hip at belt height','+Z up','-Y forward, item hangs below origin'),('hip_l_tool','left hip','pelvis','outer left hip at belt height','+Z up','-Y forward, item hangs below origin'),('head_hat','head','head','crown where headwear seats','+Z up','-Y forward; hats are separate meshes')]
assign={}
for ident,_,_ in tool_info:
    long=ident in ('fishing_rod','axe','hoe','pickaxe')
    assign[ident]={'use':'hand_l_tool' if ident in ('harvest_basket','seed_bag') else 'hand_r_tool','second_hand':'hand_l_tool' if long else None,'carry':'back_tool' if long else ('hip_l_tool' if ident=='seed_bag' else None)}
sockets={'convention':convention,'sockets':[dict(zip(('name','parent_part','parent_bone','position','grip_axis','working_axis'),s)) for s in specs],'assignments':assign}
(R/'sockets.json').write_text(json.dumps(sockets,indent=2)+'\n',encoding='utf-8')
# Source tool positions are in the original 2172 by 724 generated sheet.
raw=keyed(Image.open(R/'source/tools_raw.png'))
boxes=[(300,0,600,420),(690,0,950,420),(1080,0,1350,420),(1470,0,1870,420),(370,425,850,724),(930,425,1290,724),(1370,425,1700,724)]
points=[((397,340),(397,230),(397,210)),((870,340),(870,220),(870,200)),((1285,340),(1285,220),(1285,200)),((1670,340),(1670,220),(1670,200)),((791,530),None,None),((1110,440),None,None),((1640,520),None,None)]
tools=[]; toolimgs=[]
for (ident,label,length),box,pt in zip(tool_info,boxes,points):
    img,b=trim(raw.crop(box)); ox=box[0]+b[0]; oy=box[1]+b[1]
    conv=lambda p: [p[0]-ox,p[1]-oy] if p else None
    img.save(R/'cutouts'/f'tool_{ident}.png')
    tools.append({'id':ident,'sprite':f'cutouts/tool_{ident}.png','length_cm':length,'grip':conv(pt[0]),'grip_axis':[0,-1],'second_grip':conv(pt[1]),'back_carry':conv(pt[2])})
    toolimgs.append(img)
(R/'tools.json').write_text(json.dumps({'tools':tools},indent=2)+'\n',encoding='utf-8')
canvas=Image.new('RGB',(1792,1024),BG); d=ImageDraw.Draw(canvas)
text(d,(896,18),'FARM TOOLS  |  sizes not to a common scale',30,'mt')
for i,((ident,label,length),img,t) in enumerate(zip(tool_info,toolimgs,tools)):
    col=i if i<4 else i-4; row=0 if i<4 else 1
    cx=224+col*448 if row==0 else 320+col*576
    top=75+row*470; scale=min(350/img.width,350/img.height)
    scaled=img.resize((round(img.width*scale),round(img.height*scale)),Image.Resampling.LANCZOS)
    x=round(cx-scaled.width/2); y=top
    canvas.paste(scaled,(x,y),scaled)
    gx=x+round(t['grip'][0]*scale); gy=y+round(t['grip'][1]*scale)
    d.ellipse((gx-6,gy-6,gx+6,gy+6),fill='#A14940',outline='white',width=2)
    d.line((gx,gy,gx,gy-35),fill='#426E83',width=3); d.polygon([(gx,gy-42),(gx-5,gy-32),(gx+5,gy-32)],fill='#426E83')
    text(d,(gx+10,gy),'grip  +Z',17)
    if t['second_grip']:
        sx=x+round(t['second_grip'][0]*scale); sy=y+round(t['second_grip'][1]*scale); d.ellipse((sx-7,sy-7,sx+7,sy+7),outline='#A14940',width=3)
    text(d,(cx,top+365),f'{label}  {length} cm',22,'mt')
canvas.save(R/'concepts/Tools.png')
socket=Image.new('RGB',(1792,1400),BG); socket.paste(Image.open(R/'sheets/boy.png'),(0,0)); d=ImageDraw.Draw(socket)
# Normalised locations are selected on the observed boy views.
boxes=layout['sheets']['boy']['views']
def pos(view,u,v):
    x0,y0,x1,y1=boxes[view]; return (round(x0+u*(x1-x0)),round(y0+v*(y1-y0)))
for view,u,v,name,dx,dy in [('front',.08,.64,'hand_r_tool',-130,0),('front',.92,.64,'hand_l_tool',70,0),('front',.27,.57,'hip_r_tool',-150,-40),('front',.73,.57,'hip_l_tool',70,-40),('front',.5,.04,'head_hat',95,-30),('back',.5,.43,'back_tool',110,-80)]:
    x,y=pos(view,u,v); ex=max(90,min(1700,x+dx)); ey=y+dy
    d.ellipse((x-7,y-7,x+7,y+7),fill='#A14940',outline='white',width=2); d.line((x,y,ex,ey),fill=INK,width=2)
    text(d,(ex,ey-23),name,19,'mm')
bx,by=pos('back',.5,.43)
for i in range(-5,7):
    x=bx+i*10; y=by-i*18; d.line((x,y,x+5,y-9),fill='#426E83',width=4)
hx,hy=pos('front',.08,.64)
d.line((hx,hy,hx+12,hy-45),fill='#426E83',width=4)
d.polygon([(hx+14,hy-52),(hx+5,hy-40),(hx+18,hy-38)],fill='#426E83')
d.line((hx,hy,hx-38,hy+12),fill='#A14940',width=4)
d.polygon([(hx-45,hy+14),(hx-32,hy+4),(hx-29,hy+17)],fill='#A14940')
d.rectangle((0,1024,1791,1399),fill=BG)
text(d,(35,1040),'TOOL ASSIGNMENTS',27)
for i,(ident,label,length) in enumerate(tool_info):
    a=assign[ident]; text(d,(35,1082+i*38),f'{label}: {a["use"]}  /  {a["second_hand"] or "one hand"}  /  {a["carry"] or "inventory"}',19)
text(d,(940,1040),'SOCKET ORIENTATION',27)
for i,s in enumerate(['Hand: +Z along grip toward thumb / working end;', '-Y along knuckles, away from forearm.', 'Back: +Z along shaft, 30 degrees toward right shoulder;', '-Y in back plane, right and down. One tool at a time.', 'Hips and head: +Z up, -Y forward.', 'Hat is separate; carpenter head socket is empty.']): text(d,(940,1082+i*34),s,19)
d.ellipse((1510,1280,1580,1350),fill='#E3AA7C',outline=INK,width=2)
d.line((1545,1315,1545,1260),fill='#426E83',width=5); d.polygon([(1545,1250),(1538,1265),(1552,1265)],fill='#426E83')
d.line((1545,1315,1605,1315),fill='#A14940',width=5); d.polygon([(1615,1315),(1600,1308),(1600,1322)],fill='#A14940')
text(d,(1555,1250),'+Z',19); text(d,(1620,1302),'-Y',19); text(d,(1450,1360),'HAND AXES (schematic)',18)
socket.save(R/'concepts/Sockets.png')
