"""UE Python: import the modular young farmer onto SK_Farmer's skeleton.

Needs the editor module built with UAnimEditorScriptLibrary.use_mesh_proportions / set_mesh_socket, and the
output of blender_modular_farmer.py. Creates /Game/ChillFarmGame/Characters/YoungFarmer and changes only the
translation retargeting of SK_Farmer_Skeleton. BP_CFG_Character is left alone.
Safe to run again: assets are replaced and sockets moved.
"""
import json
import os

import unreal

SOURCE = r'W:\Dev\Hunyuan3D-2\outputs\ue\YoungFarmer'
FOLDER = '/Game/ChillFarmGame/Characters/YoungFarmer'
SKELETON = '/Game/ChillFarmGame/Characters/Farmer/SK_Farmer_Skeleton'
PARTS = ('Torso', 'Head', 'Legs', 'Feet')        # Torso is the leader: it carries the sockets

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.AnimEditorScriptLibrary


def log(msg):
    unreal.log_warning(f'[YoungFarmer] {msg}')


def import_fbx(name, skeleton=None):
    ui = unreal.FbxImportUI()
    skeletal = skeleton is not None
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', skeletal)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_SKELETAL_MESH if skeletal
                           else unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property('import_materials', True)
    ui.set_editor_property('import_textures', True)
    ui.set_editor_property('import_animations', False)
    if skeletal:
        ui.set_editor_property('skeleton', skeleton)
        ui.set_editor_property('create_physics_asset', False)
        data = ui.get_editor_property('skeletal_mesh_import_data')
        data.set_editor_property('import_morph_targets', True)
        data.set_editor_property('update_skeleton_reference_pose', False)
        data.set_editor_property('use_t0_as_ref_pose', False)
    else:
        data = ui.get_editor_property('static_mesh_import_data')
        data.set_editor_property('combine_meshes', True)
        data.set_editor_property('auto_generate_collision', False)
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', os.path.join(SOURCE, f'{name}.fbx'))
    task.set_editor_property('destination_path', FOLDER)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([task])
    asset = EAL.load_asset(f'{FOLDER}/{name}')
    if asset is None:
        raise RuntimeError(f'import of {name} failed')
    return asset


def allow_morphs(mesh):
    """Without the saved usage flag a game build draws the default material on a mesh with morph targets."""
    for slot in mesh.get_editor_property('materials'):
        material = slot.get_editor_property('material_interface').get_base_material()
        material.set_editor_property('used_with_skeletal_mesh', True)
        material.set_editor_property('used_with_morph_targets', True)
        unreal.MaterialEditingLibrary.recompile_material(material)
        EAL.save_loaded_asset(material, only_if_is_dirty=False)
        log(f'{mesh.get_name()}: {material.get_name()} usable with morph targets')


def to_unreal(v):
    """Blender component space (character faces -Y) -> Unreal mesh space (faces +Y)."""
    return unreal.Vector(v[0], -v[1], v[2])


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    skeleton = EAL.load_asset(SKELETON)
    meshes = {part: import_fbx(f'SK_YoungFarmer_{part}', skeleton) for part in PARTS}
    import_fbx('SM_YoungFarmer_StrawHat')
    allow_morphs(meshes['Head'])

    if not LIB.use_mesh_proportions(skeleton, 'pelvis'):
        raise RuntimeError('could not set translation retargeting')

    with open(os.path.join(SOURCE, 'sockets.json')) as f:
        data = json.load(f)
    leader = meshes['Torso']
    for s in data['sockets']:
        x, z = to_unreal(s['axes']['x']), to_unreal(s['axes']['z'])
        transform = unreal.Transform(to_unreal(s['location']), unreal.MathLibrary.make_rot_from_xz(x, z),
                                     unreal.Vector(1.0, 1.0, 1.0))
        if not LIB.set_mesh_socket(leader, s['name'], s['bone'], transform):
            raise RuntimeError(f'socket {s["name"]}: no bone {s["bone"]}')
        log(f'socket {s["name"]} on {s["bone"]} at {transform.translation} (bone head expected at '
            f'{to_unreal(s["bone_head"])})')

    for part, mesh in meshes.items():
        bounds = mesh.get_bounds()
        log(f'{part}: skeleton={mesh.get_editor_property("skeleton").get_name()} '
            f'centre={bounds.origin} extent={bounds.box_extent} '
            f'morphs={[str(m.get_name()) for m in mesh.get_editor_property("morph_targets")]}')
    for path in EAL.list_assets(FOLDER, recursive=True):
        EAL.save_asset(path, only_if_is_dirty=False)
    EAL.save_loaded_asset(skeleton, only_if_is_dirty=False)
    log('done')


main()
