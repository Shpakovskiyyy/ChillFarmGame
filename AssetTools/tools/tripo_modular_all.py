"""Build the five Tripo farmers on SK_Farmer with four swappable skeletal modules.

W:/Dev/Blender/blender.exe -b --factory-startup --python-exit-code 1 -P W:/Dev/Hunyuan3D-2/tools/tripo_modular_all.py
Pass -- GirlFarmer to build only that character, or -- --probe GirlFarmer to inspect the source fit.
"""
import argparse
import json
from math import pi
from pathlib import Path
from shutil import copyfile
import sys

import bpy
from mathutils import Matrix, Vector

TOOLS = Path(__file__).resolve().parent
ASSETS = Path('W:/Dev/Hunyuan3D-2')
REFERENCE = ASSETS / 'outputs/ue/Farmer.blend'
OUTPUT = ASSETS / 'outputs/tripo/farmers'

sys.dont_write_bytecode = True
sys.path[:0] = [str(TOOLS), str(ASSETS / 'tools')]

import tripo_preview
import tripo_recipe as recipe
import tripo_finger_rig
import tripo_head
import tripo_parts
import tripo_rig
import tripo_skin
import tripo_wrist
from farmer_parts import smooth_sections
from farmer_skin import CHEEK_SRGB
import farmer_grip

SETTINGS = {
    'GirlFarmer': dict(source='char_girl_nohat', smooth=.70, smooth_rims=True, neck=.336, neck_tilt=.07,
                       waist=-.095, shoe=-.744, bun=True, tall_boots=True, hat_raise=1.5,
                       cuff_web=(-.74, -.51), skin_cuff=.7),
    'BeardedFarmer': dict(source='char_bearded_nohat', smooth=.65, smooth_rims=True, neck=.304, neck_tilt=.22,
                          waist=-.160, shoe=-.840, tassels='red', hat_raise=2.5,
                          cuff_web=(-.70, -.46), skin_cuff=.9, ankle_top=-.662, throat_low=.078),
    'YoungFarmer': dict(source='char_boy_nohat', smooth=.70, smooth_rims=True, neck=.306, neck_tilt=.11,
                        waist=-.152, shoe=-.831, tassels='gold', hat_raise=1.8, skin_cuff=.6, ankle_top=-.696,
                        mirror_hand=True, existing_open_edges={'Torso': 24}),
    'Fisher': dict(source='char_fisher_nohat', smooth=.62, smooth_rims=True, neck=.353, neck_tilt=.095,
                   waist=-.153, shoe=-.793, braid=True, tassels='gold', hat_raise=3.0,
                   skin_cuff=.3, ankle_top=-.595, bright_ankle_skin=True),
    'Beekeeper': dict(source='char_beekeeper_nohat', smooth=.62, smooth_rims=True, neck=.386, neck_tilt=.16,
                      waist=-.555, shoe=-.873, apron=True, sleeves=True, hat_raise=2.2,
                      skin_cuff=-4.5, ankle_top=-.753, inward_palms=True, flatten_dorsum=.24),
}


def bounds(points):
    points = list(points)
    return (Vector(min(p[i] for p in points) for i in range(3)),
            Vector(max(p[i] for p in points) for i in range(3)))


def spans(low, high):
    return ' '.join(f'{a:.3f}:{b:.3f}' for a, b in zip(low, high))


def load_aligned(recipe, raw, settings):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(raw))
    target = bounds(obj.matrix_world @ v.co for obj in bpy.context.scene.objects if obj.type == 'MESH'
                    for v in obj.data.vertices)
    body = recipe.load_mesh()
    low, high = bounds(v.co for v in body.data.vertices)
    if high.y - low.y > high.x - low.x:
        body.data.transform(Matrix.Rotation(-pi / 2, 4, 'Z'))
        low, high = bounds(v.co for v in body.data.vertices)
    if settings.get('rotate', 0):
        body.data.transform(Matrix.Rotation(settings['rotate'], 4, 'Z'))
        low, high = bounds(v.co for v in body.data.vertices)
    scale = (target[1].z - target[0].z) / (high.z - low.z)
    centre, wanted = (low + high) / 2, (target[0] + target[1]) / 2
    body.data.transform(Matrix.Translation(wanted) @ Matrix.Scale(scale, 4) @ Matrix.Translation(-centre))
    body.data.update()
    print(f'ALIGN {recipe.PREFIX} {spans(*bounds(v.co for v in body.data.vertices))} '
          f'old {spans(*target)} faces={len(body.data.polygons)}', flush=True)
    space = recipe.Space(body.data)
    body.data.transform(Matrix.Scale(space.scale, 4) @ Matrix.Translation(-space.offset))
    body.data.update()
    return body, space


def probe(body, folder, height):
    eye = tripo_preview.setup()
    for tag, direction in (('front', (0, -1, 0)), ('back', (0, 1, 0)), ('side', (1, 0, 0))):
        tripo_preview.render(eye, folder / f'source_{tag}.png', (0, 0, height / 2), direction, height * 1.10)
    bpy.data.objects.remove(eye, do_unlink=True)


def build(name, probe_only, keep_accessories=False, output=OUTPUT):
    settings = dict(SETTINGS[name], skin=CHEEK_SRGB[name])
    sources = ASSETS / 'outputs/tripo' / settings['source']
    clean = sources / f'{name}_clean.glb'
    source = clean if clean.is_file() else sources / f'{name}.glb'
    out = output / name
    renders = out / 'renders'
    renders.mkdir(parents=True, exist_ok=True)
    raw = ASSETS / 'outputs' / f'{settings["source"]}_textured.glb'
    recipe.configure(source, name)
    recipe.C['neck'] = (settings['neck'], *recipe.C['neck'][1:])
    recipe.C['neck_tilt'] = settings['neck_tilt']
    recipe.NECK_HIGH = max(recipe.NECK_HIGH, settings['neck'])
    reference = recipe.reference_bones(str(REFERENCE))
    body, space = load_aligned(recipe, raw, settings)
    positions = tripo_rig.fit_joints(body, space, recipe, settings)
    tripo_preview.joints(body, positions, renders, recipe.HEIGHT)
    if probe_only:
        probe(body, renders, recipe.HEIGHT)
        return
    if settings.get('mirror_hand'):
        tripo_wrist.mirror_hand(body, positions)
    print(f'SOURCE {source}; {len(body.data.polygons)} exterior triangles', flush=True)
    tripo_skin.base_colour(body.data.materials[0])
    if settings.get('cuff_web'):
        tripo_parts.separate_cuffs(body, space, settings['cuff_web'])
    for level in ('shoe', 'waist', 'neck'):
        recipe.cut_level(body, space, settings[level], front_tilt=settings['neck_tilt'] if level == 'neck' else 0.)
    body.data.update()
    slots, rigid = tripo_parts.classify(body, space, recipe, settings, tripo_head.face_colours(body))
    node, base, debug = tripo_skin.recolour(body, space, recipe, settings, out)
    arm = recipe.build_armature(space, reference)
    tripo_rig.attach_skin(body, arm, space, recipe, slots, rigid, settings)
    parts = recipe.split(body, slots)
    tripo_parts.cap_parts(parts, space, settings)
    drop = recipe.match_reference_pose(list(parts.values()), arm, reference)
    drop = recipe.normalize_height(arm, parts, space, drop)
    accessories, hat_frame = tripo_head.fit(recipe, parts['Head'], arm, space, drop, settings)
    manifest = {'space': 'Blender component space, cm, Z up, character faces -Y, _l is +X',
                'height_cm': recipe.HEIGHT, 'sockets': recipe.sockets(arm, parts, hat_frame)}
    if 'rod_carry' in recipe.C:
        offset, roll = recipe.C['rod_carry']
        x, y, z, axe_roll = recipe.C['axe_carry']
        manifest['back_tool_placements'] = {
            'fishing_rod': {'offset_cm': [0., 0., offset], 'rotation_deg': [0., 0., roll]},
            'axe': {'offset_cm': [x, y, z], 'rotation_deg': [0., 0., axe_roll]},
        }
    torso = parts['Torso']
    tripo_rig.roll_palms(arm, torso, manifest, settings)
    smooth_sections(parts)
    eye = tripo_preview.setup()
    for accessory in accessories:
        accessory.hide_render = True
    framing = tripo_preview.hand_frames(arm, torso)
    tripo_preview.hands(eye, renders, parts, framing, 'before')
    tripo_rig.smooth_hands(arm, torso, settings['smooth'])
    smooth_sections(parts)
    tripo_preview.hands(eye, renders, parts, framing, 'after')
    grips = tripo_finger_rig.apply(arm, torso, manifest, ASSETS / 'outputs/ue/Carpenter/Carpenter.blend',
                                check_grip=settings.get('inward_palms', False))
    tripo_preview.hands(eye, renders, parts, framing, 'grip')
    farmer_grip.save_grip_action(arm, grips)
    arm['farmer_grip'] = json.dumps(grips)
    tripo_parts.face_outward(parts, settings.get('existing_open_edges'))
    smooth_sections(parts)
    tripo_preview.repair_views(eye, renders, arm, parts, name, 'after', recipe.HEIGHT)
    (out / 'sockets.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    tripo_preview.character(eye, renders, arm, parts, accessories, node, base, debug, recipe.HEIGHT)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.file.pack_all()
    recipe.activate(arm)
    bpy.ops.wm.save_as_mainfile(filepath=str(out / f'{name}.blend'))
    for part in parts.values():
        recipe.export_fbx(str(out / f'{part.name}.fbx'), [part, arm], {'MESH', 'ARMATURE'})
        extracted = out / f'{part.name}.fbm' / f'T_Tripo{name}_BaseColor.png'
        if extracted.is_file():
            copyfile(out / extracted.name, extracted)
    for accessory in accessories:
        if keep_accessories and (out / f'{accessory.name}.fbx').is_file():
            continue
        accessory.hide_set(False)
        accessory.parent = None
        accessory.matrix_world = Matrix.Identity(4)
        recipe.export_fbx(str(out / f'{accessory.name}.fbx'), [accessory], {'MESH'})
    print(f'DONE {name}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', action='store_true')
    parser.add_argument('--keep-accessories', action='store_true', help='Keep existing static FBXs on a corrective build')
    parser.add_argument('--out', type=Path, default=OUTPUT, help='Build somewhere else to compare')
    parser.add_argument('characters', nargs='*')
    args = parser.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    for name in args.characters or SETTINGS:
        if name not in SETTINGS:
            parser.error(f'unknown character {name}')
        build(name, args.probe, args.keep_accessories, args.out.resolve())


if __name__ == '__main__':
    main()

