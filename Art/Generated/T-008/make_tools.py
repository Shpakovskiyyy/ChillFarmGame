import bpy, math, os, sys, json
from mathutils import Vector, Matrix
out=os.path.abspath(sys.argv[sys.argv.index('--')+1]); os.makedirs(out,exist_ok=True)
for d in ['fbx','blend','renders','sheets']: os.makedirs(os.path.join(out,d),exist_ok=True)
root=os.path.abspath(os.path.join(out,'../../..'))
data=[('fishing_rod','FishingRod',150,22,40,48,1800),('axe','Axe',65,12,20,24,1500),('hoe','Hoe',105,20,33,38,1500),('pickaxe','Pickaxe',75,14,24,28,1500),('watering_can','WateringCan',40,0,None,None,2500),('harvest_basket','HarvestBasket',40,0,None,None,4000),('seed_bag','SeedBag',22,0,None,None,1800)]
colors={'wood':'C37F48','light':'D9BD9C','wrap':'61422E','dark':'3E2B1B','metal':'8B8377','edge':'CABC9F','wicker':'C3A677','weave':'D2AF86','shade':'94704D','sack':'E7D4B6','leaf':'787D5B'}
def material(k):
 h=colors[k]; c=[int(h[i:i+2],16)/255 for i in (0,2,4)]; c=[x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in c]; m=bpy.data.materials.get(k) or bpy.data.materials.new(k); m.diffuse_color=(*c,1); m.use_nodes=True; b=m.node_tree.nodes.get('Principled BSDF'); b.inputs['Base Color'].default_value=(*c,1); b.inputs['Roughness'].default_value=.85; return m
def assign(o,k): o.data.materials.append(material(k)); return o
def cyl(a,b,r,k, r2=None, vertices=12):
 a,b=Vector(a),Vector(b); v=b-a; bpy.ops.mesh.primitive_cone_add(vertices=vertices,radius1=r,radius2=r if r2 is None else r2,depth=v.length,location=(a+b)/2); o=bpy.context.object; o.rotation_euler=v.to_track_quat('Z','Y').to_euler(); return assign(o,k)
def ball(loc,scale,k,seg=12,rings=8):
 bpy.ops.mesh.primitive_uv_sphere_add(segments=seg,ring_count=rings,location=loc); o=bpy.context.object; o.scale=scale; bpy.ops.object.transform_apply(location=False,rotation=False,scale=True); return assign(o,k)
def box(loc,scale,k):
 bpy.ops.mesh.primitive_cube_add(size=1,location=loc); o=bpy.context.object; o.dimensions=scale; bpy.ops.object.transform_apply(location=False,rotation=False,scale=True); return assign(o,k)
def path(points,r,k):
 for a,b in zip(points,points[1:]): cyl(a,b,r,k)
def torus(loc,major,minor,k,rot=(0,0,0)):
 bpy.ops.mesh.primitive_torus_add(major_segments=16,minor_segments=6,location=loc,major_radius=major,minor_radius=minor,rotation=rot); return assign(bpy.context.object,k)
def wedge(coords,thick,k):
 verts=[(x,y,z) for x in (-thick/2,thick/2) for y,z in coords]; n=len(coords); faces=[tuple(range(n-1,-1,-1)),tuple(range(n,2*n))]+[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]; mesh=bpy.data.meshes.new('wedge'); mesh.from_pydata(verts,[],faces); mesh.update(); o=bpy.data.objects.new('head',mesh); bpy.context.collection.objects.link(o); assign(o,k)
def render(pathname, camera, target, span):
 bpy.ops.object.camera_add(location=camera); c=bpy.context.object; c.rotation_euler=(Vector(target)-c.location).to_track_quat('-Z','Y').to_euler(); c.data.type='ORTHO'; c.data.ortho_scale=span; bpy.context.scene.camera=c
 s=bpy.context.scene; s.render.engine='BLENDER_WORKBENCH'; s.display.shading.light='STUDIO'; s.display.shading.color_type='TEXTURE'; s.display.shading.show_shadows=False; s.display.shading.show_cavity=True; s.render.resolution_x=512; s.render.resolution_y=512; s.render.resolution_percentage=100; s.render.image_settings.file_format='PNG'; s.render.film_transparent=False; s.display.shading.background_type='WORLD'; s.world=s.world or bpy.data.worlds.new('World'); s.world.color=(0.8,0.8,0.8); s.render.filepath=pathname; bpy.ops.render.render(write_still=True); bpy.data.objects.remove(c,do_unlink=True)
manifest=[]
for ident,name,length,g,second,back,ceiling in data:
 bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False); s=bpy.context.scene; s.unit_settings.system='METRIC'; s.unit_settings.scale_length=.01
 if g:
  cyl((0,0,-g),(0,0,30 if ident=='fishing_rod' else length-g-3),1.7,'wood',1.55); cyl((0,0,-5.5),(0,0,5.5),2,'wrap'); ball((0,0,-g+1.5),(2.3,2.3,1.5),'wood')
 if ident=='fishing_rod':
  cyl((0,0,28),(0,-1,65),1.55,'wood',1.25); cyl((0,-1,65),(0,-5,100),1.25,'wood',.8); cyl((0,-5,100),(0,-12,128),.8,'wood',.6)
  for z,y in [(25,0),(60,-1),(95,-5)]: torus((0,y,z),1.9,.55,'metal')
  cyl((-1,-4,9),(1,-4,9),4,'wood'); cyl((1,-4,9),(2,-4,9),2.3,'metal'); cyl((2,-4,9),(3,-7,7),.8,'metal'); ball((3,-7,7),(1,1,1),'wood')
 elif ident=='axe':
  wedge([(-16,43),(-15,53),(-2,49),(5,49),(5,42),(-2,42)],4,'metal'); wedge([(-17,42),(-16,53),(-13,51),(-14,43)],4.3,'edge')
 elif ident=='hoe':
  path([(0,0,79),(0,-2,83),(0,-7,84),(0,-10,81)],2.3,'metal'); wedge([(-20,75),(-19,78),(-10,83),(-5,81),(-5,75)],6,'metal'); box((0,-13,75),(7,14,1.5),'edge')
 elif ident=='pickaxe':
  box((0,0,56),(6,7,8),'metal'); wedge([(-20,52),(-16,57),(-7,60),(0,59),(0,55),(-9,55)],3.5,'metal'); wedge([(0,59),(8,60),(16,57),(20,52),(10,55),(0,55)],3.5,'metal')
 elif ident=='watering_can':
  cyl((0,-5,-26),(0,-5,-4),11,'metal',9); torus((0,-5,-5),9,.9,'edge'); torus((0,-5,-24),10.5,.9,'edge'); cyl((0,-5,-5),(0,-5,-4.8),8.4,'dark'); cyl((0,-12,-17),(0,-26,-6),3.2,'metal',2.4); cyl((0,-26,-6),(0,-27,-5),4,'edge');
  for x,z in [(-1.5,-5),(1.5,-5),(0,-7),(0,-3)]: ball((x,-27.5,z),(.6,.4,.6),'dark',8,6)
  path([(0,0,-15),(0,6,-14),(0,8,-9),(0,8,2),(0,5,4),(0,2,2),(0,0,0)],1.4,'metal'); cyl((0,0,-4),(0,0,4),1.4,'metal')
 elif ident=='harvest_basket':
  cyl((0,0,-39),(0,0,-17),16,'wicker',21,20); torus((0,0,-18),20,1.4,'shade'); torus((0,0,-20),20,1.2,'weave'); cyl((0,0,-18),(0,0,-17.8),18.3,'shade');
  pts=[(0,20*math.cos(math.pi*i/12),-18+18*math.sin(math.pi*i/12)) for i in range(13)]; path(pts,1.4,'weave'); cyl((0,-3,0),(0,3,0),1.4,'weave')
  for z in (-31,-25):
   for i in range(12):
    a=2*math.pi*i/12; ball((17.5*math.cos(a),17.5*math.sin(a),z),(2.4,2.4,2),'weave',8,6)
 elif ident=='seed_bag':
  ball((0,-7,-9),(8,9,7),'sack'); cyl((0,-7,-8),(0,-7,-3),5,'sack',7); torus((0,-7,-8),5,1.2,'wood'); path([(0,-2,-8),(0,3,-8),(0,5,-5),(0,5,3),(0,2,5),(0,-2,3)],1.4,'wood'); cyl((0,0,-4),(0,0,4),1.4,'wood')
  for x in (-7.8,7.8):
   ball((x,-9,-10),(.6,2.2,3.2),'leaf',8,6); ball((x,-5,-10),(.6,2.2,3.2),'leaf',8,6); cyl((x,-7,-15),(x,-7,-10),.6,'leaf',vertices=8)
 bpy.ops.object.select_all(action='SELECT'); bpy.context.view_layer.objects.active=bpy.context.selected_objects[0]; bpy.ops.object.convert(target='MESH'); bpy.ops.object.join(); o=bpy.context.object; o.name='SM_'+name; bpy.ops.object.transform_apply(location=True,rotation=True,scale=True); o.data.materials.clear() if False else None
 for p in o.data.polygons: p.use_smooth=True
 tris=sum(len(p.vertices)-2 for p in o.data.polygons); coords=[v.co for v in o.data.vertices]; size=[round(max(v[i] for v in coords)-min(v[i] for v in coords),2) for i in range(3)]
 placements=[{'socket':'hand_l_tool' if ident in ('harvest_basket','seed_bag') else 'hand_r_tool','offset_cm':[0,0,0],'roll_deg':90 if ident=='watering_can' else 0}]
 if back: placements.append({'socket':'back_tool','offset_cm':[0,0,back],'roll_deg':0})
 if ident=='seed_bag': placements.append({'socket':'hip_l_tool','offset_cm':[0,0,0],'roll_deg':0})
 manifest.append({'id':ident,'file':'fbx/SM_'+name+'.fbx','length_cm':length,'length_axis':'Y' if ident=='watering_can' else 'Z','triangles':tris,'ceiling':ceiling,'size_cm':size,'bar_axis':'Y' if ident=='harvest_basket' else 'Z','grip_diameter_cm':2.8 if not g else 4,'grip':[0,0,0],'second_grip':[0,0,second] if second else None,'back_carry':[0,0,back] if back else None,'placements':placements})
 bpy.context.preferences.filepaths.save_version=0; bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out,'blend','SM_'+name+'.blend')); bpy.ops.export_scene.fbx(filepath=os.path.join(out,'fbx','SM_'+name+'.fbx'),use_selection=True,object_types={'MESH'},apply_scale_options='FBX_SCALE_NONE',global_scale=1,axis_forward='-Z',axis_up='Y',mesh_smooth_type='FACE',add_leaf_bones=False,use_armature_deform_only=False,bake_anim=False,path_mode='COPY',embed_textures=True)
 center=[(min(v[i] for v in coords)+max(v[i] for v in coords))/2 for i in range(3)]; span=max(size)*1.3
 render(os.path.join(out,'renders',ident+'_front.png'),(center[0],center[1]-300,center[2]),center,span); render(os.path.join(out,'renders',ident+'_side.png'),(center[0]+300,center[1],center[2]),center,span)
with open(os.path.join(out,'manifest.json'),'w') as f: json.dump({'tools':manifest},f,indent=2)
# Placement previews; the farmer is loaded only as a read-only source.
farmer='W:/Dev/Hunyuan3D-2/outputs/ue/YoungFarmer/YoungFarmer.blend'
sockets=json.load(open('W:/Dev/Hunyuan3D-2/outputs/ue/YoungFarmer/sockets.json'))['sockets']; sockets={s['name']:s for s in sockets}
for entry in manifest:
 for p in entry['placements']:
  bpy.ops.wm.open_mainfile(filepath=farmer)
  bpy.ops.import_scene.fbx(filepath=os.path.join(out,entry['file']))
  obj=bpy.context.selected_objects[0]; s=sockets[p['socket']]; a=s['axes']; basis=Matrix((a['x'],a['y'],a['z'])).transposed().to_4x4(); obj.matrix_world=Matrix.Translation(Vector(s['location'])) @ basis @ Matrix.Rotation(math.radians(p['roll_deg']),4,'Z') @ Matrix.Translation(-Vector(p['offset_cm']))
  target=(0,0,70); backview=p['socket']=='back_tool'; camera=(220,250 if backview else -250,150); render(os.path.join(out,'renders',entry['id']+'_'+p['socket']+'.png'),camera,target,240)



