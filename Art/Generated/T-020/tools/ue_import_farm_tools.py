"""UE Python: import the seven farm tools as static meshes into /Game/ChillFarmGame/Tools.

Needs the output of blender_farm_tools.py. No collision: the tools are attached to character sockets.
Safe to run again: meshes and textures are replaced.
"""
import json
import os

import unreal

SOURCE = r'W:\Dev\Hunyuan3D-2\outputs\ue\Tools'
FOLDER = '/Game/ChillFarmGame/Tools'

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log_warning(f'[FarmTools] {msg}')


def run_import(filename, name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', filename)
    task.set_editor_property('destination_path', FOLDER)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    if options is not None:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    if not task.get_editor_property('imported_object_paths'):
        raise RuntimeError(f'import of {filename} failed')


def mesh_options():
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_as_skeletal', False)
    ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property('import_materials', True)
    ui.set_editor_property('import_textures', True)
    ui.set_editor_property('import_animations', False)
    data = ui.get_editor_property('static_mesh_import_data')
    data.set_editor_property('combine_meshes', True)
    data.set_editor_property('auto_generate_collision', False)
    return ui


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    with open(os.path.join(SOURCE, 'tools.json')) as f:
        tools = json.load(f)['tools']
    for tool in tools:
        name = tool['asset']
        texture = f'{tool["id"]}_basecolor'
        existed = EAL.does_asset_exist(f'{FOLDER}/{texture}')
        run_import(os.path.join(SOURCE, f'{name}.fbx'), name, mesh_options())
        if existed:                                   # a reimported FBX keeps the texture asset already there
            run_import(os.path.join(SOURCE, f'{texture}.png'), texture)
        mesh = EAL.load_asset(f'{FOLDER}/{name}')
        if mesh is None or not EAL.does_asset_exist(f'{FOLDER}/{texture}'):
            raise RuntimeError(f'{name}: mesh or texture {texture} missing after import')
        bounds = mesh.get_bounding_box()
        size = bounds.max - bounds.min
        expected = tool['size_cm']                    # Blender -> Unreal only mirrors Y, so the extents match
        if max(abs(size.x - expected[0]), abs(size.y - expected[1]), abs(size.z - expected[2])) > 0.5:
            raise RuntimeError(f'{name}: imported size {size}, built {expected}')
        materials = [str(s.get_editor_property('material_interface').get_name())
                     for s in mesh.get_editor_property('static_materials')]
        log(f'{name} size=({size.x:.1f}, {size.y:.1f}, {size.z:.1f}) materials={materials}')
    for path in EAL.list_assets(FOLDER, recursive=True):
        EAL.save_asset(path, only_if_is_dirty=False)
    log(f'done, assets: {sorted(p.split("/")[-1].split(".")[0] for p in EAL.list_assets(FOLDER, recursive=True))}')


main()
