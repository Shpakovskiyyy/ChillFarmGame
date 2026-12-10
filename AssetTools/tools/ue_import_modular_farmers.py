"""UE Python: import the six modular farmers onto SK_Farmer's skeleton.

Needs the editor module built with UAnimEditorScriptLibrary.use_mesh_proportions / set_mesh_socket, and the
output of blender_modular_farmer.py. Creates /Game/ChillFarmGame/Characters/<name> per character and the shared
A_Farmer_Grip pose. On SK_Farmer_Skeleton it adds the finger bones the torsos carry and sets translation
retargeting. BP_CFG_Character is left alone.
Safe to run again: assets are replaced and sockets moved.
"""
import glob
import json
import os

import unreal

ROOT = r'W:\Dev\Hunyuan3D-2\outputs\ue'
CONTENT = '/Game/ChillFarmGame/Characters'
CHARACTERS = ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer', 'Fisher', 'Beekeeper', 'Carpenter')
GRIP_FOLDER = f'{CONTENT}/Farmer/Animations'
SKELETON = '/Game/ChillFarmGame/Characters/Farmer/SK_Farmer_Skeleton'
PARTS = ('Torso', 'Head', 'Legs', 'Feet')        # Torso is the leader: it carries the sockets

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.AnimEditorScriptLibrary


def log(msg):
    unreal.log_warning(f'[ModularFarmer] {msg}')


def import_fbx(character, name, skeleton=None, folder=None):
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
    task.set_editor_property('filename', os.path.join(ROOT, character, f'{name}.fbx'))
    folder = folder or f'{CONTENT}/{character}'
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([task])
    asset = EAL.load_asset(f'{folder}/{name}')
    if asset is None:
        raise RuntimeError(f'import of {name} failed')
    return asset


def import_texture(character, path):
    name = os.path.splitext(os.path.basename(path))[0]
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', path)
    task.set_editor_property('destination_path', f'{CONTENT}/{character}')
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    TOOLS.import_asset_tasks([task])
    if not task.get_editor_property('imported_object_paths'):
        raise RuntimeError(f'import of {path} failed')
    log(f'{character} texture {name} replaced from {path}')


def allow_morphs(mesh):
    """Without the saved usage flag a game build draws the default material on a mesh with morph targets."""
    for slot in mesh.get_editor_property('materials'):
        material = slot.get_editor_property('material_interface').get_base_material()
        material.set_editor_property('used_with_skeletal_mesh', True)
        material.set_editor_property('used_with_morph_targets', True)
        unreal.MaterialEditingLibrary.recompile_material(material)
        EAL.save_loaded_asset(material, only_if_is_dirty=False)
        log(f'{mesh.get_name()}: {material.get_name()} usable with morph targets')


def fill_new_slots(character, mesh, skeleton):
    """A reimport adds slots for materials the FBX gained but does not create them. A fresh import into a
    scratch folder does; the new materials and their textures are moved next to the mesh and assigned."""
    slots = list(mesh.get_editor_property('materials'))
    empty = [s for s in slots if s.get_editor_property('material_interface') is None]
    if not empty:
        return
    target = f'{CONTENT}/{character}'
    scratch = f'{CONTENT}/_NewSlots_{character}'
    import_fbx(character, f'SK_{character}_Torso', skeleton, scratch)
    fresh = {}
    for path in EAL.list_assets(scratch, recursive=True):
        asset = EAL.load_asset(path)
        fresh[str(asset.get_name())] = asset
    for slot in empty:
        name = str(slot.get_editor_property('material_slot_name'))
        if not EAL.does_asset_exist(f'{target}/{name}'):
            if name not in fresh:
                raise RuntimeError(f'{character}: no material for slot {name}; fresh import has {sorted(fresh)}')
            # The material's own textures carry its name; the commandlet cannot list a material's textures.
            # A material whose name extends this one (M_X_Underarm, M_X_Underarm_Forearm) owns its own textures.
            materials = [n for n in fresh if isinstance(fresh[n], unreal.MaterialInterface)]

            def owner(texture):
                return max((m for m in materials if texture.startswith(m + '_')), key=len, default=None)

            for texture in sorted(n for n in fresh if isinstance(fresh[n], unreal.Texture) and owner(n) == name):
                if not EAL.rename_asset(f'{scratch}/{texture}', f'{target}/{texture}'):
                    raise RuntimeError(f'could not move {texture}')
                log(f'{character}: texture {texture}')
            if not EAL.rename_asset(f'{scratch}/{name}', f'{target}/{name}'):
                raise RuntimeError(f'could not move {name}')
        slot.set_editor_property('material_interface', EAL.load_asset(f'{target}/{name}'))
        log(f'{character}: filled slot {name}')
    mesh.set_editor_property('materials', slots)
    for path in EAL.list_assets(target, recursive=True):
        EAL.save_asset(path, only_if_is_dirty=False)
    EAL.delete_directory(scratch)


def allow_skinning(mesh):
    """The hand materials are new with each import and need the saved skeletal usage flag too."""
    for slot in mesh.get_editor_property('materials'):
        interface = slot.get_editor_property('material_interface')
        if interface is None:
            raise RuntimeError(f'{mesh.get_name()}: empty material slot {slot.get_editor_property("material_slot_name")}')
        material = interface.get_base_material()
        material.set_editor_property('used_with_skeletal_mesh', True)
        unreal.MaterialEditingLibrary.recompile_material(material)
        EAL.save_loaded_asset(material, only_if_is_dirty=False)
        log(f'{mesh.get_name()}: slot {material.get_name()}')


def import_grip(skeleton):
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', False)
    ui.set_editor_property('import_as_skeletal', True)
    ui.set_editor_property('import_animations', True)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property('skeleton', skeleton)
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', os.path.join(ROOT, 'YoungFarmer', 'A_Farmer_Grip.fbx'))
    task.set_editor_property('destination_path', GRIP_FOLDER)
    task.set_editor_property('destination_name', 'A_Farmer_Grip')
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property('imported_object_paths')]
    if not paths:
        raise RuntimeError('import of A_Farmer_Grip failed')
    for path in paths:
        animation = EAL.load_asset(path)
        EAL.save_loaded_asset(animation, only_if_is_dirty=False)
        log(f'grip pose: {path} ({animation.get_class().get_name()})')


def to_unreal(v):
    """Blender component space (character faces -Y) -> Unreal mesh space (faces +Y)."""
    return unreal.Vector(v[0], -v[1], v[2])


def import_character(character, skeleton):
    source = os.path.join(ROOT, character)
    meshes = {part: import_fbx(character, f'SK_{character}_{part}', skeleton) for part in PARTS}
    for hat in glob.glob(os.path.join(source, 'SM_*.fbx')):
        import_fbx(character, os.path.splitext(os.path.basename(hat))[0])
    fill_new_slots(character, meshes['Torso'], skeleton)
    allow_skinning(meshes['Torso'])
    allow_morphs(meshes['Head'])
    repainted = os.path.join(source, 'Image_0.png')
    if os.path.isfile(repainted):               # a reimported FBX keeps the texture asset that is already there
        import_texture(character, repainted)

    with open(os.path.join(source, 'sockets.json')) as f:
        data = json.load(f)
    leader = meshes['Torso']
    for s in data['sockets']:
        x, z = to_unreal(s['axes']['x']), to_unreal(s['axes']['z'])
        transform = unreal.Transform(to_unreal(s['location']), unreal.MathLibrary.make_rot_from_xz(x, z),
                                     unreal.Vector(1.0, 1.0, 1.0))
        if not LIB.set_mesh_socket(leader, s['name'], s['bone'], transform):
            raise RuntimeError(f'socket {s["name"]}: no bone {s["bone"]}')
        log(f'{character} socket {s["name"]} on {s["bone"]} (bone head expected at {to_unreal(s["bone_head"])})')

    for part, mesh in meshes.items():
        bounds = mesh.get_bounds()
        log(f'{character} {part}: skeleton={mesh.get_editor_property("skeleton").get_name()} '
            f'centre={bounds.origin} extent={bounds.box_extent} '
            f'morphs={[str(m.get_name()) for m in mesh.get_editor_property("morph_targets")]}')
    for path in EAL.list_assets(f'{CONTENT}/{character}', recursive=True):
        EAL.save_asset(path, only_if_is_dirty=False)


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    skeleton = EAL.load_asset(SKELETON)
    for character in CHARACTERS:
        import_character(character, skeleton)
    if not LIB.use_mesh_proportions(skeleton, 'pelvis'):     # after the imports, so the finger bones are covered
        raise RuntimeError('could not set translation retargeting')
    import_grip(skeleton)
    EAL.save_loaded_asset(skeleton, only_if_is_dirty=False)
    log('done')


main()
