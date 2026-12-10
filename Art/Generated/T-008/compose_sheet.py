import os,sys,json
from PIL import Image,ImageDraw,ImageFont
base=os.path.abspath(sys.argv[1] if len(sys.argv)>1 else '.'); root=os.path.abspath(os.path.join(base,'../../..')); data=json.load(open(os.path.join(base,'manifest.json')))['tools']
font=ImageFont.truetype('C:/Windows/Fonts/arial.ttf',24); small=ImageFont.truetype('C:/Windows/Fonts/arial.ttf',19)
def paste(sheet,path,box):
 im=Image.open(path).convert('RGBA'); im.thumbnail((box[2]-box[0],box[3]-box[1]),Image.Resampling.LANCZOS); sheet.paste(im,(box[0]+(box[2]-box[0]-im.width)//2,box[1]+(box[3]-box[1]-im.height)//2),im)
sheet=Image.new('RGB',(2048,2048),'#eee9df'); d=ImageDraw.Draw(sheet)
for i,e in enumerate(data):
 x=(i%2)*1024; y=(i//2)*512; d.text((x+15,y+8),e['id'].replace('_',' ').title()+' | '+str(e['length_cm'])+' cm | '+str(e['triangles'])+' tris',font=font,fill='#38291f')
 paths=[os.path.join(root,'Art/Generated/T-004/cutouts/tool_'+e['id']+'.png')]+[os.path.join(base,'renders',e['id']+'_'+v+'.png') for v in ('front','side')]
 for j,p in enumerate(paths):
  paste(sheet,p,(x+j*335+5,y+55,x+j*335+330,y+455)); d.text((x+j*335+110,y+465),['Concept','Front -Y','Side +X'][j],font=small,fill='#38291f')
sheet.save(os.path.join(base,'sheets/tools.png'))
sheet=Image.new('RGB',(2048,2048),'#eee9df'); d=ImageDraw.Draw(sheet); items=[(e,p) for e in data for p in e['placements']]
for i,(e,p) in enumerate(items):
 x=(i%4)*512; y=(i//4)*682; paste(sheet,os.path.join(base,'renders',e['id']+'_'+p['socket']+'.png'),(x+5,y+45,x+507,y+640)); d.text((x+10,y+5),e['id']+' / '+p['socket'],font=small,fill='#38291f'); d.text((x+10,y+650),'roll: '+str(p['roll_deg'])+' deg',font=small,fill='#38291f')
sheet.save(os.path.join(base,'sheets/sockets.png'))
