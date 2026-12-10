import bpy,sys,math,numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import barycentric_transform
from pathlib import Path
ROOT=Path(__file__).parent
who=sys.argv[sys.argv.index('--')+1]
p=Path('W:/Dev/Hunyuan3D-2/outputs')/f'char_{who}_nohat_textured.glb'
if who=='carpenter':
    p=ROOT/'out/char_carpenter_nohat_fixed.glb'
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(p))
obj=next(x for x in bpy.context.scene.objects if x.type=='MESH')
mesh=obj.data
mesh.calc_loop_triangles()
coords=[obj.matrix_world@v.co for v in mesh.vertices]
faces=list(mesh.loop_triangles)
tree=BVHTree.FromPolygons(coords,[tuple(f.vertices) for f in faces],all_triangles=True)
image=next(n.image for n in obj.data.materials[0].node_tree.nodes if n.type=='TEX_IMAGE')
w,h=image.size
px=np.empty(w*h*4,dtype=np.float32)
image.pixels.foreach_get(px)
px=px.reshape(h,w,4)
uv=mesh.uv_layers.active.data
def hit(x,z,sign):
    p,_,i,_=tree.ray_cast((x,sign*2,z),(0,-sign,0))
    if p is None: return float('nan'),(226,232,227)
    f=faces[i]
    at=barycentric_transform(p,*(coords[j] for j in f.vertices),*(Vector((*uv[j].uv,0)) for j in f.loops))
    return p.y,tuple(np.clip(px[int(at.y%1*(h-1)),int(at.x%1*(w-1)),:3]*255,0,255).astype(int))
stats=[]
for sign in (-1,1):
    for z in np.arange(.45,-.81,-.005):
        for x in np.arange(-.4,.401,.005):
            y,col=hit(x,z,sign)
            stats.append((sign,x,z,y,*col))
np.save(str(ROOT/'out'/f'_probe_{who}.npy'),stats)
