"""Headless UE Python: import the trees that blender_tree_pads.py split, over the existing Tripo trees.

  UnrealEditor-Cmd.exe <project> -ExecutePythonScript="W:/Dev/Hunyuan3D-2/tools/ue_import_tree_pads.py"
      -EnablePlugins=PythonScriptPlugin -nullrhi -unattended      (in the editor, for the LODs)

For each outputs/ue/props_pads/Trees/SM_<Name>.json: replaces SM_<Name> (UCX_ collision, four UV channels at full
precision, three LODs) and T_<Name>_BaseColor, and keeps MI_<Name>. M_ToonProp is only read, never saved.
Then writes every LOD back out as FBX to outputs/ue/props_pads/roundtrip/, so the pad data can be checked
(blender_check_tree_pads.py). TREE_NAMES="Oak;Spruce" limits the run.
"""
import glob, json, os
import unreal

ROOT = 'W:/Dev/Hunyuan3D-2/outputs/ue/props_pads'
FOLDER = '/Game/ChillFarmGame/World/Trees'
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def run_task(filename, name, options=None):
    task = unreal.AssetImportTask()
    for key, value in dict(filename=filename, destination_path=FOLDER, destination_name=name, automated=True,
                           replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    if options:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    return EAL.load_asset(f'{FOLDER}/{name}')


def full_precision(meshes, mesh, lod):
    build = meshes.get_lod_build_settings(mesh, lod)
    if not build.get_editor_property('use_full_precision_u_vs'):
        build.set_editor_property('use_full_precision_u_vs', True)
        meshes.set_lod_build_settings(mesh, lod, build)


def import_tree(name):
    texture = run_task(f'{ROOT}/Trees/T_{name}_BaseColor.png', f'T_{name}_BaseColor')
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)

    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                           import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False,
                           import_uniform_scale=1.0,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    mesh = run_task(f'{ROOT}/Trees/SM_{name}.fbx', f'SM_{name}', ui)

    instance = EAL.load_asset(f'{FOLDER}/MI_{name}')
    MEL.set_material_instance_texture_parameter_value(instance, 'BaseColor', texture)
    mesh.set_material(0, instance)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)

    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    # Pad centres and radii are whole numbers in the thousands: half precision would round them away.
    # Set before the LODs are made, which copy it; each change afterwards would rebuild the mesh again.
    full_precision(meshes, mesh, 0)
    options = unreal.EditorScriptingMeshReductionOptions()
    options.set_editor_property('auto_compute_lod_screen_size', False)
    steps = []
    for percent, screen in ((1.0, 1.0), (0.5, 0.3), (0.25, 0.1)):
        step = unreal.EditorScriptingMeshReductionSettings()
        step.set_editor_property('percent_triangles', percent)
        step.set_editor_property('screen_size', screen)
        steps.append(step)
    options.set_editor_property('reduction_settings', steps)
    lods = meshes.set_lods(mesh, options)
    for lod in range(lods):
        full_precision(meshes, mesh, lod)

    saved = all(EAL.save_loaded_asset(asset, False) for asset in (texture, instance, mesh))
    channels = meshes.get_num_uv_channels(mesh, 0)      # generated LODs report 0; the round trip checks them
    hulls = meshes.get_convex_collision_count(mesh) + meshes.get_simple_collision_count(mesh)
    triangles = [mesh.get_num_triangles(lod) for lod in range(lods)]
    ok = bool(saved and lods == 3 and channels >= 4 and hulls >= 1 and texture and instance)
    (unreal.log_warning if ok else unreal.log_error)(
        f'[TreePads] {name}: {"ok" if ok else "BAD"} triangles {triangles}, UV channels {channels}, hulls {hulls}, saved {saved}')

    export = unreal.AssetExportTask()
    fbx_options = unreal.FbxExportOption()
    fbx_options.set_editor_property('level_of_detail', True)
    fbx_options.set_editor_property('collision', False)
    for key, value in dict(object=mesh, filename=f'{ROOT}/roundtrip/{name}.fbx', automated=True, prompt=False,
                           replace_identical=True, options=fbx_options, exporter=unreal.StaticMeshExporterFBX()).items():
        export.set_editor_property(key, value)
    unreal.Exporter.run_asset_export_task(export)
    return ok


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    os.makedirs(f'{ROOT}/roundtrip', exist_ok=True)
    wanted = [n for n in os.environ.get('TREE_NAMES', '').split(';') if n]
    names = [os.path.basename(p)[3:-5] for p in sorted(glob.glob(f'{ROOT}/Trees/SM_*.json'))]
    names = [n for n in names if not wanted or n in wanted]
    good = 0
    for name in names:
        try:
            good += import_tree(name)
        except Exception as error:
            unreal.log_error(f'[TreePads] {name}: {error}')
    unreal.log_warning(f'[TreePads] {good} of {len(names)} trees imported')
    for kind in ('Oak', 'Pine'):
        data = EAL.load_asset(f'/Game/ChillFarmGame/GenerationTest/Resources/DA_Resource_{kind}')
        unreal.log_warning(f'[TreePads] {kind}: ' + ', '.join(f'{p}={data.get_editor_property(p)}' for p in (
            'meshes', 'scale_range', 'min_spacing', 'wind_response', 'density', 'clumping')))


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
