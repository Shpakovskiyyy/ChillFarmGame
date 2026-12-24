"""Imports the crop models that blender_crops.py wrote, with their own distance versions.

  pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -InEditor -Script W:\\Dev\\Hunyuan3D-2\\tools\\ue_import_crops.py

Needs the full editor (-InEditor), closed before: LODs go through the static mesh editor subsystem, which a
commandlet does not have.

For each outputs/crops/SM_<Name>.json, into /Game/ChillFarmGame/Crops, where CropBook looks for them:
  - T_<Crop> and MI_<Crop>, an instance of M_ToonProp. One for all stages of a crop. M_ToonProp is only read.
  - SM_<Name> with SM_<Name>_LOD1 and _LOD2 as its distance versions, not Unreal's reduction, which tears thin leaves.
  - LOD screen sizes from the mesh's bounds, so that every plant swaps at SWAP_METRES in the farming camera.
Running it again replaces everything. CROP_NAMES="Carrot;Corn_Young" limits the run.
"""
import glob
import json
import os

import unreal

SOURCE = 'W:/Dev/Hunyuan3D-2/outputs/crops'
FOLDER = '/Game/ChillFarmGame/Crops'
MASTER = '/Game/ChillFarmGame/World/Materials/M_ToonProp'

# Where the versions were compared (blender_crops.py). Giants are about 3.5 times as big, so they swap that much later.
SWAP_METRES = (18, 35)
GIANT_FACTOR = 3.5
# Unreal compares the bounding sphere's diameter with the screen: 16:9 / tan(half of the farming camera's 55 degrees).
SCREEN_FACTOR = 3.415

EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def say(text, good=True):
    (unreal.log_warning if good else unreal.log_error)(f'[Crops] {text}')


def run_task(filename, name, options=None):
    task = unreal.AssetImportTask()
    for key, value in dict(filename=filename, destination_path=FOLDER, destination_name=name, automated=True,
                           replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    if options:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    path = f'{FOLDER}/{name}'
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else None


def import_material(texture_name, master):
    """T_Carrot gives T_Carrot and MI_Carrot."""
    texture = run_task(f'{SOURCE}/{texture_name}.png', texture_name)
    if not texture:
        raise RuntimeError(f'no texture {texture_name}')
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    name = 'MI_' + texture_name[2:]
    path = f'{FOLDER}/{name}'
    instance = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
        name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    MEL.set_material_instance_texture_parameter_value(instance, 'BaseColor', texture)
    if not all(EAL.save_loaded_asset(asset, False) for asset in (texture, instance)):
        raise RuntimeError(f'{texture_name} was not saved')
    return instance


def mesh_options():
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                           import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False,
                           import_uniform_scale=1.0,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    return ui


def find_problems(meshes, mesh, report):
    problems = []
    lods = meshes.get_lod_count(mesh)
    if lods != 3:
        return [f'{lods} LODs instead of 3']
    # import_lod reports success even when it failed, so the triangles are the proof.
    wanted = [report['triangles']] + [lod['triangles'] for lod in report['lods']]
    found = [mesh.get_num_triangles(lod) for lod in range(lods)]
    if any(abs(a - b) > max(4, b * 0.03) for a, b in zip(found, wanted)):
        problems.append(f'triangles {found} instead of {wanted}')
    extent = mesh.get_bounds().box_extent
    size = [extent.x * 2, extent.y * 2, extent.z * 2]
    if any(abs(a - b) > max(2.0, b * 0.05) for a, b in zip(size, report['size_cm'])):
        problems.append(f'size {[round(s, 1) for s in size]} instead of {report["size_cm"]}')
    for lod in range(lods):
        slot = meshes.get_lod_material_slot(mesh, lod, 0)
        if slot != 0:
            problems.append(f'LOD {lod} uses material slot {slot}')
    return problems


def import_crop(report, instance):
    name = 'SM_' + report['name']
    mesh = run_task(f'{SOURCE}/{name}.fbx', name, mesh_options())
    if not mesh:
        raise RuntimeError('not imported')
    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    meshes.remove_lods(mesh)
    for lod in (1, 2):
        meshes.import_lod(mesh, lod, f'{SOURCE}/{name}_LOD{lod}.fbx')
        # A second slot would draw the far versions in the default grey.
        if meshes.get_lod_count(mesh) > lod and meshes.get_lod_material_slot(mesh, lod, 0) != 0:
            meshes.set_lod_material_slot(mesh, 0, lod, 0)
    for slot in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(slot, instance)

    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)

    radius = mesh.get_bounds().sphere_radius
    factor = GIANT_FACTOR if report['name'].startswith('Giant') else 1.0
    screens = [1.0] + [SCREEN_FACTOR * radius / (metres * 100 * factor) for metres in SWAP_METRES]
    problems = find_problems(meshes, mesh, report)
    if not meshes.set_lod_screen_sizes(mesh, screens):
        problems.append('screen sizes not set')
    if not EAL.save_loaded_asset(mesh, False):
        problems.append('not saved')
    say(f'{name}: {"; ".join(problems) or "ok"}, screen sizes {[round(s, 3) for s in screens]}', not problems)
    return not problems


def main():
    # Off for the whole run: import_lod asks Interchange first as well.
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    master = EAL.load_asset(MASTER)
    if not master:
        raise RuntimeError(f'no {MASTER}')
    wanted = {name for name in os.environ.get('CROP_NAMES', '').split(';') if name}
    reports = []
    for path in sorted(glob.glob(f'{SOURCE}/SM_*.json')):
        with open(path) as file:
            report = json.load(file)
        if not wanted or report['name'] in wanted:
            reports.append(report)
    if not reports:
        raise RuntimeError(f'no models in {SOURCE}')

    before = set(EAL.list_assets(FOLDER, recursive=False)) if EAL.does_directory_exist(FOLDER) else set()
    instances, good = {}, 0
    for report in reports:
        try:
            texture = report['texture']
            if texture not in instances:
                instances[texture] = import_material(texture, master)
            good += import_crop(report, instances[texture])
        except Exception as error:
            say(f'{report["name"]}: {error}', False)

    # Materials or textures the FBX files brought along. Only what this run made.
    expected = {'SM_' + report['name'] for report in reports} | set(instances) | {'MI_' + name[2:] for name in instances}
    for path in set(EAL.list_assets(FOLDER, recursive=False)) - before:
        if path.split('/')[-1].split('.')[0] not in expected:
            say(f'removed {path}')
            EAL.delete_asset(path)
    say(f'{good} of {len(reports)} models imported', good == len(reports))


try:
    main()
except Exception as failure:
    say(f'FAILED: {failure}', False)
finally:
    if '-unattended' in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
