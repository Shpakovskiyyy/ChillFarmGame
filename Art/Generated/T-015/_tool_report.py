import bpy,sys,json
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).parent
sys.path.insert(0,str(ROOT))
from fit_back import *
for name in ('Fisher','Beekeeper'):
    folder=ROOT/'out'/name
    bpy.ops.wm.open_mainfile(filepath=str(folder/(name+'.blend')))
    parts={k:bpy.data.objects[f'SK_{name}_{k}'] for k in ('Head','Torso','Legs','Feet')}
    hats=[o for o in bpy.context.scene.objects if o.name.startswith('SM_')]
    data=json.loads((folder/'sockets.json').read_text())
    socket=next(p for p in data['sockets'] if p['name']=='back_tool')
    parts['Head'].data.shape_keys.key_blocks['UnderHat'].value=1.
    geometry=back_geometry(parts,hats)
    trees={label:tree_for(*mesh) for label,mesh in geometry.items()}
    tools=tool_geometry()
    placements=back_placements()
    placements.update(data['back_tool_placements'])
    sole=float(geometry['Feet'][0][:,2].min())
    for k in tools:
        out=measure(k,tools[k],socket,placements[k],trees,sole)
        print(name,k,round(out['gap_cm'],3),round(out['shaft_penetration_cm'],3),out['forbidden_faces'],out['nonshaft_torso_faces'],flush=True)
    if name=='Fisher':
        print('ROD FIT:',fit_rod(socket,parts,hats),flush=True)
