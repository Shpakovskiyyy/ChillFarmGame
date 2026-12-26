"""UE Python (commandlet): bring the grips, the slimmed tool handles and the trouser waists onto existing assets.

Needs outputs/tripo/grip (tripo_grip_fit.py), grip_tools (blender_tool_grips.py) and waist (tripo_waist.py), and
the editor module built. Imports one grip clip per model, reimports each tool mesh and each Legs mesh and atlas over
themselves (materials kept) and moves the hand sockets on the torsos, which also get SK_Farmer's BackpackSocket (the
player wears them). Nothing else is saved.
"""
import json
from pathlib import Path

import unreal

TRIPO = Path('W:/Dev/Hunyuan3D-2/outputs/tripo')
CONTENT = '/Game/ChillFarmGame/Characters'
FARMERS = ('GirlFarmer', 'BeardedFarmer', 'YoungFarmer', 'Fisher', 'Beekeeper', 'Carpenter')
ANIMATIONS = f'{CONTENT}/Farmer/Animations'
SKELETON = f'{CONTENT}/Farmer/SK_Farmer_Skeleton'
ORIGINAL = f'{CONTENT}/Farmer/SK_Farmer'
TOOL_FOLDER = '/Game/ChillFarmGame/Tools'
TOOL_NAMES = ('Axe', 'Hoe', 'Pickaxe', 'FishingRod', 'WateringCan', 'HarvestBasket', 'SeedBag')
# Moves the pack from where SK_Farmer's spine would put it, cm (Unreal mesh space, the farmer faces +Y).
# The girl's ponytail ran into the pack.
BACKPACK_OFFSET = {'GirlFarmer': (0., -2., 0.)}

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def run_import(source, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', str(source))
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    if options is not None:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    if not task.get_editor_property('imported_object_paths'):
        raise RuntimeError(f'{folder}/{name}: import of {source} produced nothing')
    return EAL.load_asset(f'{folder}/{name}')


def save(asset):
    if not EAL.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f'cannot save {asset.get_path_name()}')
    unreal.log_warning(f'[Step5] saved {asset.get_path_name()}')


def options(skeleton, animation):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('automated_import_should_detect_type', False)
    ui.set_editor_property('import_mesh', not animation)
    ui.set_editor_property('import_as_skeletal', True)
    ui.set_editor_property('import_animations', animation)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_ANIMATION if animation
                           else unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property('skeleton', skeleton)
    if not animation:
        ui.set_editor_property('create_physics_asset', False)
        data = ui.get_editor_property('skeletal_mesh_import_data')
        data.set_editor_property('import_morph_targets', True)
        data.set_editor_property('update_skeleton_reference_pose', False)
        data.set_editor_property('use_t0_as_ref_pose', False)
    return ui


def vector(point):
    return unreal.Vector(point[0], -point[1], point[2])


def model(name):
    return 'TripoCarpenter' if name == 'Carpenter' else name


def static_options():
    ui = unreal.FbxImportUI()
    ui.set_editor_property('automated_import_should_detect_type', False)
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('import_animations', False)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    return ui


def parts(name):
    stem = model(name)
    texture = 'TripoCarpenter_BaseColor' if name == 'Carpenter' else f'T_Tripo{name}_BaseColor'
    return f'{CONTENT}/Tripo{name}', f'SK_{stem}_Legs', f'SK_{stem}_Torso', texture


def set_pack_socket(body, name, seat):
    """Put BackpackSocket where the straps were fitted: seat is in the mesh's Unreal space at the reference pose."""
    place = unreal.Transform(unreal.Vector(*seat['location']), unreal.Rotator(roll=seat.get('roll', 0.), pitch=0., yaw=seat['yaw']),
                             unreal.Vector(1., 1., 1.))
    if not unreal.AnimEditorScriptLibrary.set_mesh_socket(body, 'BackpackSocket', 'spine_02', place):
        raise RuntimeError(f'{name}: could not place BackpackSocket')


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    skeleton = EAL.load_asset(SKELETON)

    for name in FARMERS:
        clip = f'A_Farmer_Grip_{model(name)}'
        save(run_import(TRIPO / f'grip/{clip}.fbx', ANIMATIONS, clip, options(skeleton, True)))

    for name in TOOL_NAMES:
        asset = f'SM_{name}'
        mesh = EAL.load_asset(f'{TOOL_FOLDER}/{asset}')
        materials = mesh.get_editor_property('static_materials')
        mesh = run_import(TRIPO / f'grip_tools/{asset}.fbx', TOOL_FOLDER, asset, static_options())
        mesh.set_editor_property('static_materials', materials)
        save(mesh)

    for name in FARMERS:
        folder, legs, torso, texture = parts(name)
        mesh = EAL.load_asset(f'{folder}/{legs}')
        materials = mesh.get_editor_property('materials')
        mesh = run_import(TRIPO / f'waist/{name}/{legs}.fbx', folder, legs, options(skeleton, False))
        mesh.set_editor_property('materials', materials)
        save(mesh)
        if not EAL.does_asset_exist(f'{folder}/{texture}'):
            raise RuntimeError(f'{name}: no texture {folder}/{texture}, assets are {EAL.list_assets(folder)}')
        repainted = TRIPO / f'sleeves/{name}/{texture}.png'     # elbows repainted (tripo_sleeves.py)
        save(run_import(repainted if repainted.exists() else TRIPO / f'waist/{name}/{texture}.png', folder, texture))

        body = EAL.load_asset(f'{folder}/{torso}')
        manifest = json.loads((TRIPO / f'grip/{model(name)}/sockets.json').read_text(encoding='utf-8'))
        for entry in manifest['sockets']:
            if entry['name'] not in ('hand_l_tool', 'hand_r_tool'):
                continue
            axes = entry['axes']
            rotation = unreal.MathLibrary.make_rot_from_xz(vector(axes['x']), vector(axes['z']))
            transform = unreal.Transform(vector(entry['location']), rotation, unreal.Vector(1., 1., 1.))
            if not unreal.AnimEditorScriptLibrary.set_mesh_socket(body, entry['name'], entry['bone'], transform):
                raise RuntimeError(f'{name}: could not set socket {entry["name"]}')
        seat = TRIPO / f'straps/{name}/socket.json'
        if seat.exists():       # the farmers' pack is carried by its straps (tripo_straps.py)
            set_pack_socket(body, name, json.loads(seat.read_text(encoding='utf-8')))
        else:
            offset = unreal.Vector(*BACKPACK_OFFSET.get(name, (0., 0., 0.)))
            if not unreal.AnimEditorScriptLibrary.copy_mesh_socket(EAL.load_asset(ORIGINAL), body, 'BackpackSocket', offset):
                raise RuntimeError(f'{name}: could not copy BackpackSocket')
        save(body)


main()
