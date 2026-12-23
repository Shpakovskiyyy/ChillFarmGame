"""Imports what make_menu_sign.py and make_menu_sounds.py wrote into Content/ChillFarmGame/UI/MenuSign (D90).

  UnrealEditor-Cmd.exe <uproject> -EnablePlugins=PythonScriptPlugin -ExecutePythonScript=<this file> -nullrhi -unattended

Makes T_SignAtlas, the sign's own material M_MenuSign, the SM_Sign* meshes and the S_Sign* sounds. It changes
nothing outside that folder. Running it again replaces everything but the material.

M_MenuSign: the atlas times the painted light in the vertex colour (half the multiplier, stored sRGB encoded),
then per part the vector parameters Tint and Look (R = how grey, G = glow, B = how unlit). AMenuSign drives both.
An unlit part has no base colour, so a toon post-process leaves its light alone: the lettering reads at night.
"""
import glob
import json
import os

import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SOURCE = os.path.join(ROOT, 'Saved', 'AssetBuild', 'MenuSign').replace('\\', '/')
FOLDER = '/Game/ChillFarmGame/UI/MenuSign'

EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def say(text, good=True):
    (unreal.log_warning if good else unreal.log_error)(f'[Menu sign] {text}')


def save(asset):
    if not EAL.save_loaded_asset(asset, False):
        raise RuntimeError(f'{asset.get_name()} was not saved')


def run_task(filename, name, options=None):
    task = unreal.AssetImportTask()
    for key, value in dict(filename=filename, destination_path=FOLDER, destination_name=name, automated=True,
                           replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    if options:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    asset = EAL.load_asset(f'{FOLDER}/{name}')
    if not asset:
        raise RuntimeError(f'{name} was not imported')
    return asset


def make_texture():
    texture = run_task(f'{SOURCE}/T_SignAtlas.png', 'T_SignAtlas')
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    # The menu is up for a moment before streaming catches up: the sign must not start blurred.
    texture.set_editor_property('never_stream', True)
    save(texture)
    return texture


def make_material(texture):
    path = f'{FOLDER}/M_MenuSign'
    # The sign's class loads it at start-up, which roots it: clearing its nodes then asserts in the engine.
    if EAL.does_asset_exist(path):
        say('M_MenuSign is kept; delete its uasset to build it again')
        return EAL.load_asset(path)
    material = TOOLS.create_asset('M_MenuSign', FOLDER, unreal.Material, unreal.MaterialFactoryNew())

    def node(kind, x, y, **properties):
        expression = MEL.create_material_expression(material, kind, x, y)
        for key, value in properties.items():
            expression.set_editor_property(key, value)
        return expression

    sample = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, -100, parameter_name='Atlas',
                  texture=texture)
    colour = node(unreal.MaterialExpressionVertexColor, -900, 200)
    tint = node(unreal.MaterialExpressionVectorParameter, -900, 400, parameter_name='Tint',
                default_value=unreal.LinearColor(1, 1, 1, 1))
    look = node(unreal.MaterialExpressionVectorParameter, -900, 600, parameter_name='Look',
                default_value=unreal.LinearColor(0, 0, 0, 0))

    def custom(x, y, code, names, output):
        expression = node(unreal.MaterialExpressionCustom, x, y, code=code, output_type=output)
        inputs = []
        for name in names:
            entry = unreal.CustomInput()
            entry.set_editor_property('input_name', name)
            inputs.append(entry)
        expression.set_editor_property('inputs', inputs)
        return expression

    base = custom(-500, 0,
                  'float3 C = Tex * (pow(abs(Shade), 2.2) * 2.0);\n'
                  'C = lerp(C, dot(C, float3(0.3, 0.59, 0.11)).xxx * float3(1.03, 1.0, 0.95), Look.r);\n'
                  'return C * Tint;',
                  ['Tex', 'Shade', 'Tint', 'Look'], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    MEL.connect_material_expressions(sample, 'RGB', base, 'Tex')
    MEL.connect_material_expressions(colour, 'R', base, 'Shade')
    MEL.connect_material_expressions(tint, '', base, 'Tint')
    MEL.connect_material_expressions(look, '', base, 'Look')
    glow = custom(-200, 250, 'return Base * Look.g;', ['Base', 'Look'], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    MEL.connect_material_expressions(base, '', glow, 'Base')
    MEL.connect_material_expressions(look, '', glow, 'Look')

    rough = node(unreal.MaterialExpressionConstant, -200, 450, r=0.92)
    specular = node(unreal.MaterialExpressionConstant, -200, 550, r=0.12)
    lit = custom(-200, 100, 'return Base * (1.0 - Look.b);', ['Base', 'Look'], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    MEL.connect_material_expressions(base, '', lit, 'Base')
    MEL.connect_material_expressions(look, '', lit, 'Look')
    MEL.connect_material_property(lit, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(glow, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(specular, '', unreal.MaterialProperty.MP_SPECULAR)
    # Without it -game draws the bent ropes in the default material.
    MEL.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_SPLINE_MESH)
    MEL.recompile_material(material)
    save(material)
    return material


def mesh_options():
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False,
                           import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False,
                           import_uniform_scale=1.0,
                           vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                           normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    return ui


def import_mesh(name, expected, material):
    mesh = run_task(f'{SOURCE}/{name}.fbx', name, mesh_options())
    for slot in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(slot, material)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).remove_collisions(mesh)
    save(mesh)
    extent = mesh.get_bounds().box_extent
    origin = mesh.get_bounds().origin
    size = [round(extent.x * 2, 1), round(extent.y * 2, 1), round(extent.z * 2, 1)]
    good = all(abs(a - b) < 1.0 for a, b in zip(size, expected['size_cm']))
    say(f'{name}: {mesh.get_num_triangles(0)} triangles (built {expected["triangles"]}), size {size} '
        f'(built {expected["size_cm"]}), middle {[round(origin.x, 1), round(origin.y, 1), round(origin.z, 1)]}', good)


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    with open(f'{SOURCE}/report.json') as file:
        report = json.load(file)
    material = make_material(make_texture())
    for name, expected in report.items():
        import_mesh(name, expected, material)
    for path in sorted(glob.glob(f'{SOURCE}/*.wav')):
        name = 'S_' + os.path.splitext(os.path.basename(path))[0]
        sound = run_task(path.replace('\\', '/'), name)
        save(sound)
        say(f'{name}: {sound.get_editor_property("duration"):.2f} s')
    say(f'assets: {[str(p).split("/")[-1].split(".")[0] for p in EAL.list_assets(FOLDER, recursive=False)]}')


try:
    main()
except Exception as failure:
    say(f'FAILED: {failure}', False)
finally:
    unreal.SystemLibrary.quit_editor()
