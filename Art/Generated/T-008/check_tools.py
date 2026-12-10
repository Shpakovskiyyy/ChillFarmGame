import bpy, bmesh, json, os, sys, math
from mathutils import Vector
from mathutils.bvhtree import BVHTree
folder=os.path.abspath(sys.argv[sys.argv.index('--')+1]); entries={e['id']:e for e in json.load(open(os.path.join(folder,'manifest.json')))['tools']}
targets=[('fishing_rod','FishingRod',150,1800,'Z','Z'),('axe','Axe',65,1500,'Z','Z'),('hoe','Hoe',105,1500,'Z','Z'),('pickaxe','Pickaxe',75,1500,'Z','Z'),('watering_can','WateringCan',40,2500,'Y','Z'),('harvest_basket','HarvestBasket',40,4000,'Z','Y'),('seed_bag','SeedBag',22,1800,'Z','Z')]
fail=0
for ident,name,length,ceiling,axis,bar in targets:
 errors=[]; bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False); bpy.context.scene.unit_settings.scale_length=.01
 bpy.ops.import_scene.fbx(filepath=os.path.join(folder,'fbx','SM_'+name+'.fbx')); meshes=[o for o in bpy.context.scene.objects if o.type=='MESH']
 if len(meshes)!=1: errors.append('mesh count '+str(len(meshes)))
 if meshes:
  o=meshes[0]; bm=bmesh.new(); bm.from_mesh(o.data); bm.transform(o.matrix_world); bm.verts.ensure_lookup_table(); bm.edges.ensure_lookup_table(); bm.faces.ensure_lookup_table(); vs=[v.co.copy() for v in bm.verts]; dims=[max(v[i] for v in vs)-min(v[i] for v in vs) for i in range(3)]; tris=sum(len(f.verts)-2 for f in bm.faces)
  if abs(dims['XYZ'.index(axis)]/length-1)>.05: errors.append('length %.2f'%dims['XYZ'.index(axis)])
  if tris>ceiling or tris!=entries[ident]['triangles']: errors.append('triangles %d'%tris)
  if any(len(e.link_faces)!=2 for e in bm.edges): errors.append('nonmanifold')
  if any(not v.link_edges for v in bm.verts) or any(f.calc_area()<1e-8 for f in bm.faces): errors.append('loose/zero area')
  shells=[]; remaining=set(bm.faces)
  while remaining:
   todo=[remaining.pop()]; component=[]
   while todo:
    face=todo.pop(); component.append(face)
    for e in face.edges:
     for n in e.link_faces:
      if n in remaining: remaining.remove(n); todo.append(n)
   vv=list({v for f in component for v in f.verts}); lookup={v:i for i,v in enumerate(vv)}; shells.append(BVHTree.FromPolygons([v.co for v in vv],[[lookup[v] for v in f.verts] for f in component]))
  def hits(tree,direction):
   pos=Vector((0,0,0)); dist=0; found=[]
   for _ in range(100):
    p,n,index,d=tree.ray_cast(pos,direction)
    if p is None: break
    dist+=d; found.append(dist); pos=p+direction*.0001; dist+=.0001
   return found
  direction=Vector((.391,.527,.754)).normalized(); inside=[tree for tree in shells if len(hits(tree,direction))%2]
  if not inside: errors.append('origin outside shells')
  axes=[i for i in range(3) if i!='XYZ'.index(bar)]; widths=[]
  for i in axes:
   distances=[]
   for sign in (-1,1):
    v=Vector((0,0,0)); v[i]=sign; h=[h[0] for tree in inside if (h:=hits(tree,v))]; distances.append(max(h) if h else 99)
   widths.append(sum(distances))
   if max(distances)>3 or not 2.4<=sum(distances)<=4.6: errors.append('grip '+str([round(d,2) for d in distances]))
  if ident in ('watering_can','harvest_basket','seed_bag') and max(v.z for v in vs)>{'watering_can':8,'harvest_basket':3,'seed_bag':9}[ident]: errors.append('vertical reach')
  if ident in ('fishing_rod','axe','hoe','watering_can') and -min(v.y for v in vs)<=max(v.y for v in vs): errors.append('Y direction')
  bm.free()
 else: tris=0; dims=[0,0,0]
 bpy.ops.wm.open_mainfile(filepath=os.path.join(folder,'blend','SM_'+name+'.blend')); objects=[o for o in bpy.context.scene.objects if o.type=='MESH']
 if len(objects)!=1: errors.append('blend mesh count')
 elif any(abs(objects[0].matrix_world[i][j]-(1 if i==j else 0))>1e-5 for i in range(4) for j in range(4)): errors.append('blend transform')
 print(ident, 'tris',tris,'size',*[round(x,2) for x in dims], 'PASS' if not errors else 'FAIL '+', '.join(errors)); fail+=bool(errors)
if fail: raise SystemExit(1)
