import bpy,sys,json,numpy as np
from pathlib import Path
from itertools import product
sys.dont_write_bytecode=True
ROOT=Path(__file__).parent
sys.path.insert(0,str(ROOT))
from fit_back import *
name=sys.argv[sys.argv.index('--')+1]
folder=ROOT/'out'/name
bpy.ops.wm.open_mainfile(filepath=str(folder/(name+'.blend')))
parts={k:bpy.data.objects[f'SK_{name}_{k}'] for k in ('Head','Torso','Legs','Feet')}
hats=[o for o in bpy.context.scene.objects if o.name.startswith('SM_')]
parts['Head'].data.shape_keys.key_blocks['UnderHat'].value=1.
geometry=back_geometry(parts,hats)
trees={label:tree_for(*mesh) for label,mesh in geometry.items()}
data=json.loads((folder/'sockets.json').read_text())
socket=next(p for p in data['sockets'] if p['name']=='back_tool')
p=data['back_tool_placements']['axe']
obj=load_tool(tool_entries()['axe'])
mesh=evaluated_mesh(obj,bpy.context.evaluated_depsgraph_get())
points,faces=mesh
blade=points[faces[(points[faces,2].min(axis=1)>30)&(~shaft_faces('axe',points,faces))]]
def yaw(arr):
    return np.stack((.966*arr[...,0]-.259*arr[...,1],.259*arr[...,0]+.966*arr[...,1],arr[...,2]),axis=-1)
a,af=geometry['Arms']
side=rear_surface(tree_for(a,af)); changed=rear_surface(tree_for(yaw(a),af))
feet=float(geometry['Feet'][0][:,2].min())
blend=np.stack((blade.mean(axis=1),*[(blade[:,i]+blade[:,(i+1)%3])*.5 for i in range(3)]),axis=1)
def projection(world,surface):
    x,y,z=world.reshape((-1,3)).T
    return (np.isfinite(sample_depth(surface,x,z))&(y>sample_depth(surface,x,z))).reshape((-1,4)).mean(axis=1)
def coverage(p):
    mat=placement_matrix(socket,p)
    cuts=points_in(blade.reshape((-1,3)),mat).reshape((-1,3,3))
    area=.5*np.abs(np.cross(cuts[:,1]-cuts[:,0],cuts[:,2]-cuts[:,0])[:,1])
    world=points_in(blend.reshape((-1,3)),mat)
    return sum(area*(projection(world,side)*.7+projection(yaw(world),changed)*.3))
baseline=coverage(p)
print('AXE BASE',p,round(baseline,2),measure('axe',mesh,socket,p,trees,feet),flush=True)
xs,ys,zs=p['offset_cm']
roll=p['rotation_deg'][-1]
trials=[]
for x,y,z,r in product((0,-.75,.75,-1.5,1.5), (0,-2,2,-4,4,-6,6), (0,-2,2,-4,4,-6,6), (0,-10,10,-20,20,-30,30)):
    if x*x+y*y+z*z>49: continue
    trial={'offset_cm':[xs+x,ys+y,zs+z],'rotation_deg':[0.,0.,roll+r]}
    score=coverage(trial)
    trials.append((score+.09*np.hypot(y,z)+.04*abs(r),score,trial))
for _,overlap,p in sorted(trials,key=lambda t:t[0])[:800]:
    result=measure('axe',mesh,socket,p,trees,feet,detailed=False,reject=True)
    if result and not violation(result) and result['gap_cm']<=2.98:
        result=measure('axe',mesh,socket,p,trees,feet)
        if not violation(result):
            print('AXE BEST',p,round(overlap,2),result,flush=True)
            break
else:
    raise RuntimeError('No acceptable nudge')

