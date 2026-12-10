"""Headless UE Python (pipeline step 3): import every prop that blender_prep.py prop wrote.

  UnrealEditor-Cmd.exe <project> -ExecutePythonScript="W:/Dev/Hunyuan3D-2/tools/ue_import_props.py" -EnablePlugins=PythonScriptPlugin -nullrhi -unattended

Run in the editor (as above), not as the pythonscript commandlet: LODs and the collision check need the
static mesh editor subsystem, which a commandlet does not have. With -unattended the editor quits when done.

Reads outputs/ue/props/<Category>/SM_<Name>.json (written by the prop mode) and for each:
  - imports SM_<Name>.fbx into /Game/ChillFarmGame/World/<Category>/ with the classic FBX importer (keeps the
    UCX_ collision hull, no generated collision), embedded texture included;
  - gives it MI_<Name>, an instance of M_ToonProp with the texture as BaseColor, and drops the material the
    importer made;
  - two auto LODs (50% and 25% of the triangles), Nanite off (instanced, low poly; measure later).
M_ToonProp (World/Materials) is made once: BaseColor texture parameter, roughness 1, no specular. Lighting,
toon bands, wetness and so on come from the toon post-process. Wind and season tint come later.
Re-running replaces the meshes and keeps the material instances.
"""
import glob, json, os
import unreal

PROPS_ROOT = 'W:/Dev/Hunyuan3D-2/outputs/ue/props'
CONTENT_ROOT = '/Game/ChillFarmGame/World'
MATERIAL_PATH = CONTENT_ROOT + '/Materials/M_ToonProp'

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log(f'[PropImport] {msg}')


def set_usages(mat):
    """Resources are drawn as instances. Without these flags the game (not the editor, which sets them on the
    fly) falls back to the default material, and every prop renders dark grey."""
    changed = False
    for usage in (unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, unreal.MaterialUsage.MATUSAGE_STATIC_LIGHTING):
        needs_recompile = MEL.set_material_usage(mat, usage)
        changed = changed or bool(needs_recompile)
    if changed:
        MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)


def ensure_master_material():
    if EAL.does_asset_exist(MATERIAL_PATH):
        mat = EAL.load_asset(MATERIAL_PATH)
        set_usages(mat)
        return mat
    folder, name = MATERIAL_PATH.rsplit('/', 1)
    mat = TOOLS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
    tex.set_editor_property('parameter_name', 'BaseColor')
    tex.set_editor_property('texture', EAL.load_asset('/Engine/EngineResources/DefaultTexture'))
    MEL.connect_material_property(tex, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    # Constants, not parameters: script-made scalar parameters have read as 0 in this project.
    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 200)
    rough.set_editor_property('r', 1.0)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    spec = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 300)
    spec.set_editor_property('r', 0.0)
    MEL.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    set_usages(mat)
    log('created M_ToonProp')
    return mat


def import_fbx(fbx, folder, name):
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
    data.set_editor_property('generate_lightmap_u_vs', False)
    data.set_editor_property('import_uniform_scale', 1.0)

    task = unreal.AssetImportTask()
    task.set_editor_property('filename', fbx)
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    task.set_editor_property('options', ui)
    TOOLS.import_asset_tasks([task])
    return EAL.load_asset(f'{folder}/{name}')


def setup_mesh(mesh, folder, name, master, palette=False):
    # The texture the importer pulled out of the FBX, and the material it made, which MI_ replaces.
    # Exact name: a substring match would give SM_BushBerry01 the texture of SM_BushBerry01Picked.
    texture, made_materials = None, []
    for path in EAL.list_assets(folder, recursive=False):
        asset = EAL.load_asset(path)
        if isinstance(asset, unreal.Texture2D) and asset.get_name() == f'T_{name[3:]}_BaseColor':
            texture = asset
        elif isinstance(asset, unreal.Material):
            made_materials.append(path)

    mi_path = f'{folder}/MI_{name[3:]}'
    mi = EAL.load_asset(mi_path) if EAL.does_asset_exist(mi_path) else TOOLS.create_asset(
        f'MI_{name[3:]}', folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, master)
    if texture:
        MEL.set_material_instance_texture_parameter_value(mi, 'BaseColor', texture)
        texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
        if palette:
            # Procedural assets (blender_assets/): a 64 px palette of flat cells. Nearest filtering and no mips
            # keep every face on its exact colour; blending would mix neighbouring cells.
            texture.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
            texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        EAL.save_loaded_asset(texture)
    EAL.save_loaded_asset(mi)
    mesh.set_material(0, mi)

    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)

    # The subsystem does not exist in a commandlet; the older library has the same calls.
    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or getattr(unreal, 'EditorStaticMeshLibrary', None)
    if meshes is None:
        raise RuntimeError('Neither StaticMeshEditorSubsystem nor EditorStaticMeshLibrary is available')
    options = unreal.EditorScriptingMeshReductionOptions()
    options.set_editor_property('auto_compute_lod_screen_size', False)
    settings = []
    for percent, screen in ((1.0, 1.0), (0.5, 0.3), (0.25, 0.1)):
        s = unreal.EditorScriptingMeshReductionSettings()
        s.set_editor_property('percent_triangles', percent)
        s.set_editor_property('screen_size', screen)
        settings.append(s)
    options.set_editor_property('reduction_settings', settings)
    lods = meshes.set_lods(mesh, options)
    EAL.save_loaded_asset(mesh)

    for path in made_materials:
        EAL.delete_asset(path)

    convex = meshes.get_convex_collision_count(mesh)
    shapes = meshes.get_simple_collision_count(mesh)  # boxes, spheres and capsules
    log(f'{name}: LODs {lods}, collision {convex} convex + {shapes} simple, texture {texture.get_name() if texture else "missing"}, '
        f'removed {len(made_materials)} imported material(s)')
    return dict(mesh=mesh.get_path_name(), lods=lods, convex=convex, simple=shapes, texture=bool(texture))


def main():
    # The classic importer reads UCX_ hulls and leaves materials to us; Interchange would make its own.
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    master = ensure_master_material()
    results = []
    for report_path in sorted(glob.glob(os.path.join(PROPS_ROOT, '*', 'SM_*.json'))):
        with open(report_path) as f:
            report = json.load(f)
        name, category = report['name'], report['category']
        fbx = os.path.join(os.path.dirname(report_path), f'{name}.fbx')
        folder = f'{CONTENT_ROOT}/{category}'
        mesh = import_fbx(fbx, folder, name)
        if not mesh:
            unreal.log_error(f'[PropImport] {name}: import failed')
            continue
        palette = str(report.get('source', '')).startswith('procedural')
        results.append(setup_mesh(mesh, folder, name, master, palette))
    log(f'imported {len(results)} prop(s)')


try:
    main()
finally:
    if '-unattended' in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
