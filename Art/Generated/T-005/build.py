"""Early boy silhouette study; incomplete and not an export pipeline."""
import bpy, math, sys
from pathlib import Path
from mathutils import Vector
R = Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
s = bpy.context.scene
s.unit_settings.scale_length = .01
s.unit_settings.length_unit = 'CENTIMETERS'
s.view_settings.view_transform = 'Standard'
bpy.context.preferences.filepaths.save_version = 0

def mat(name, rgb):
    m = bpy.data.materials.new('M_'+name)
    def linear(c):
        c /= 255
        return c / 12.92 if c <= .04045 else ((c + .055)/1.055)**2.4
    m.diffuse_color = (*[linear(x) for x in rgb], 1)
    return m
skin=mat('Skin',(247,167,105)); hair=mat('Hair',(80,43,23)); shirt=mat('Shirt',(249,212,161)); vest=mat('Vest',(140,84,46)); pants=mat('Trousers',(124,76,41)); straw=mat('Straw',(252,198,115)); rope=mat('Rope',(198,137,67)); shoe=mat('Shoe',(143,88,56)); eye=mat('Eye',(20,13,9)); white=mat('White',(255,250,230)); blush=mat('Cheek',(225,122,98))
parts=[]
def ball(name, loc, scale, material, group=parts):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=16, location=loc)
    o=bpy.context.object; o.name=name; o.scale=scale; bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    o.data.materials.append(material)
    for p in o.data.polygons: p.use_smooth=True
    group.append(o); return o

def link(name, a,b,r,material):
    mid=(Vector(a)+Vector(b))/2; length=(Vector(b)-Vector(a)).length
    o=ball(name,mid,(r,r,length/2+r*.45),material)
    o.rotation_mode='QUATERNION'; o.rotation_quaternion=Vector(b-a if False else Vector(b)-Vector(a)).to_track_quat('Z','Y')
    return o

# Rounded, unrigged forms, deliberately a first silhouette pass.
ball('shirt', (0,0,77), (23,12,23),shirt)
ball('vest_right',(-13,-3,77),(10,11,22),vest); ball('vest_left',(13,-3,77),(10,11,22),vest)
ball('waist',(0,0,59),(21,12,6),pants)
for side in (-1,1):
    x=side*10
    ball('trouser',(x,0,42),(10,11,20),pants)
    ball('cuff',(x,-.1,26),(10.5,11.3,5),vest)
    ball('ankle',(x,0,17),(5,5,7),skin)
    ball('shoe',(x,-4,7),(9,14,7),shoe)
    link('upper sleeve',(side*19,0,88),(side*27,0,77),8,shirt)
    link('forearm',(side*27,0,77),(side*34,0,62),5.4,skin)
    ball('hand',(side*36,0,57),(5,4,6),skin)
    for j in range(4):
        ball('finger',(side*(33.2+j*1.8),-1,52),(1.2,2,3),skin)
    ball('thumb',(side*31,-3,57),(2,2,3),skin)
ball('neck',(0,0,96),(8,7,6),skin)
ball('head',(0,0,112),(20,14,21),skin)
ball('hair_base',(0,4,123),(21,13,11),hair)
for i in range(9):
    x=-18+i*4.5
    ball('curl',(x,-6,127-abs(x)*.20),(4.5,5,4.5),hair)
for side in (-1,1):
    ball('ear',(side*20,0,110),(4.5,4,6),skin)
    ball('eye',(side*6,-13.1,110),(2.3,1.3,3.8),eye)
    ball('eye_glint',(side*6-.6,-14.3,111.5),(.65,.5,.75),white)
    ball('brow',(side*6,-12.3,116),(4,1.2,1.6),hair)
    ball('cheek',(side*11,-12.0,104),(3,1,1.8),blush)
ball('nose',(0,-15,105),(3,3,2.7),skin)
for i in range(7):
    x=(i-3)*1.5
    ball('smile',(x,-13.3,99.5+abs(x)*.15),(.8,.5,.5),hair)
for z in (60,63):
    # sash represented as a flattened rounded band
    ball('sash',(0,-.3,z),(22,12.5,1.4),rope)
ball('knot',(-20,-8,61),(3.8,3,3.8),rope)
for i in range(2): link('tassel',(-20+i*3,-9,59),(-21+i*4,-9,48),1.5,rope)
# Preserve as one unrigged mesh, but do not claim a skeletal export.
bpy.ops.object.select_all(action='DESELECT')
for o in parts: o.select_set(True)
bpy.context.view_layer.objects.active=parts[0]; bpy.ops.object.join(); body=bpy.context.object; body.name='Boy_Silhouette_DRAFT'
hat=[]
ball('brim',(0,0,125),(33,33,1.25),straw,hat)
ball('crown',(0,0,132),(19.5,19.5,13),straw,hat)
bpy.ops.object.select_all(action='DESELECT')
for o in hat: o.select_set(True)
bpy.context.view_layer.objects.active=hat[0]; bpy.ops.object.join(); h=bpy.context.object; h.name='Hat_Silhouette_DRAFT'
# Save scene with two editable draft meshes, camera and lights.
world=bpy.data.worlds.new('World'); s.world=world; world.color=(.5,.5,.5)
bpy.ops.object.camera_add(location=(0,-350,75)); camera=bpy.context.object; camera.rotation_euler=(Vector((0,0,72))-camera.location).to_track_quat('-Z','Y').to_euler(); camera.data.type='ORTHO'; camera.data.ortho_scale=175; camera.data.clip_end=2000; s.camera=camera
for loc,energy,size in [((-180,-220,250),1200,180),((180,-100,200),700,150)]:
    bpy.ops.object.light_add(type='AREA', location=loc); light=bpy.context.object; light.data.energy=energy; light.data.shape='DISK'; light.data.size=size; light.rotation_euler=(Vector((0,0,80))-light.location).to_track_quat('-Z','Y').to_euler()
s.render.engine='BLENDER_WORKBENCH'; s.display.shading.light='STUDIO'; s.display.shading.color_type='MATERIAL'; s.render.film_transparent=True; s.render.resolution_x=800; s.render.resolution_y=1024; s.render.resolution_percentage=100
bpy.ops.wm.save_as_mainfile(filepath=str(R/'out/characters/boy/Boy_Silhouette_DRAFT.blend'))
if '--no-render' not in sys.argv:
    s.render.image_settings.file_format='PNG'; s.render.image_settings.color_mode='RGBA'; s.render.filepath=str(R/'renders/boy/front.png'); bpy.ops.render.render(write_still=True)
