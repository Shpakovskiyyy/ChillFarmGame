"""Import the Tripo modules with the legacy FBX importer from an Unreal PythonScript commandlet."""
from pathlib import Path
import json

import unreal

OUTPUT = Path('W:/Dev/Hunyuan3D-2/outputs/tripo/farmers')
CHARACTERS = {
    'GirlFarmer': ('SM_GirlFarmer_Hat',),
    'BeardedFarmer': ('SM_BeardedFarmer_Hat',),
    'YoungFarmer': ('SM_YoungFarmer_StrawHat',),
    'Fisher': ('SM_Fisher_Hat',),
    'Beekeeper': ('SM_Beekeeper_Hat', 'SM_Beekeeper_Glasses'),
}
CONTENT = '/Game/ChillFarmGame/Characters'
SKELETON = f'{CONTENT}/Farmer/SK_Farmer_Skeleton'
PARTS = ('Torso', 'Head', 'Legs', 'Feet')
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.AnimEditorScriptLibrary


def folder_for(name):
    return f'{CONTENT}/Tripo{name}'


def import_fbx(source, folder, name, skeleton=None):
    ui = unreal.FbxImportUI()
    skeletal = skeleton is not None
    ui.set_editor_property('automated_import_should_detect_type', False)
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
    task.set_editor_property('filename', str(source / f'{name}.fbx'))
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([task])
    if not task.get_editor_property('imported_object_paths'):
        raise RuntimeError(f'{folder}/{name}: FBX import produced no assets')
    asset = EAL.load_asset(f'{folder}/{name}')
    if asset is None:
        raise RuntimeError(f'{folder}/{name}: intended asset missing after import')
    return asset


def update_textures(source, folder, name):
    """Refresh embedded base colour on reimport and convert an optional glTF normal to DirectX."""
    base = source / f'T_Tripo{name}_BaseColor.png'
    for path in EAL.list_assets(folder, recursive=True):
        asset = EAL.load_asset(path)
        if not isinstance(asset, unreal.Texture2D):
            continue
        label = str(asset.get_name()).lower()
        if 'basecolor' in label and base.is_file():
            task = unreal.AssetImportTask()
            task.set_editor_property('filename', str(base))
            task.set_editor_property('destination_path', folder)
            task.set_editor_property('destination_name', asset.get_name())
            task.set_editor_property('automated', True)
            task.set_editor_property('replace_existing', True)
            task.set_editor_property('save', False)
            TOOLS.import_asset_tasks([task])
            if not task.get_editor_property('imported_object_paths'):
                raise RuntimeError(f'{folder}: could not refresh {asset.get_name()}')
        if ('normal' in label or asset.get_editor_property('compression_settings')
                == unreal.TextureCompressionSettings.TC_NORMALMAP):
            asset.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
            asset.set_editor_property('srgb', False)
            asset.set_editor_property('flip_green_channel', True)


def vector(point):
    return unreal.Vector(point[0], -point[1], point[2])


def configure_materials(mesh, folder, morph):
    for slot in mesh.get_editor_property('materials'):
        interface = slot.get_editor_property('material_interface')
        if interface is None:
            raise RuntimeError(f'{mesh.get_name()}: empty material slot')
        material = interface.get_base_material()
        if not material.get_path_name().startswith(f'{folder}/'):
            raise RuntimeError(f'{mesh.get_name()}: material resolved outside {folder}: {material.get_path_name()}')
        material.set_editor_property('used_with_skeletal_mesh', True)
        if morph:
            material.set_editor_property('used_with_morph_targets', True)
        unreal.MaterialEditingLibrary.recompile_material(material)


def import_character(name, accessories, skeleton):
    source, folder = OUTPUT / name, folder_for(name)
    meshes = {slot: import_fbx(source, folder, f'SK_{name}_{slot}', skeleton) for slot in PARTS}
    for asset in accessories:
        import_fbx(source, folder, asset)
    for slot, mesh in meshes.items():
        configure_materials(mesh, folder, slot == 'Head')
    morphs = {str(m.get_name()) for m in meshes['Head'].get_editor_property('morph_targets')}
    if 'UnderHat' not in morphs:
        raise RuntimeError(f'{name}: UnderHat is missing after FBX import')
    manifest = json.loads((source / 'sockets.json').read_text(encoding='utf-8'))
    for entry in manifest['sockets']:
        axes = entry['axes']
        rotation = unreal.MathLibrary.make_rot_from_xz(vector(axes['x']), vector(axes['z']))
        transform = unreal.Transform(vector(entry['location']), rotation, unreal.Vector(1., 1., 1.))
        if not LIB.set_mesh_socket(meshes['Torso'], entry['name'], entry['bone'], transform):
            raise RuntimeError(f'{name}: could not set socket {entry["name"]} on {entry["bone"]}')
    update_textures(source, folder, name)
    for path in EAL.list_assets(folder, recursive=True):
        if not EAL.save_asset(path, only_if_is_dirty=False):
            raise RuntimeError(f'{name}: cannot save {path}')
    unreal.log(f'[Tripo Farmers] {name}: {len(meshes)} modules, {len(accessories)} accessories, '
               f'{len(manifest["sockets"])} mesh sockets and {sorted(morphs)}')


def main():
    for name, accessories in CHARACTERS.items():
        source = OUTPUT / name
        files = [source / f'SK_{name}_{slot}.fbx' for slot in PARTS]
        files.extend(source / f'{asset}.fbx' for asset in accessories)
        files.append(source / 'sockets.json')
        for path in files:
            if not path.is_file():
                raise FileNotFoundError(path)

    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    skeleton = EAL.load_asset(SKELETON)
    if skeleton is None:
        raise RuntimeError(f'Missing shared skeleton {SKELETON}')
    for name, accessories in CHARACTERS.items():
        import_character(name, accessories, skeleton)


main()
