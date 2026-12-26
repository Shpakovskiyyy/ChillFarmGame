"""Imports the wild animals that blender_cut_animals.py and blender_mark_animals.py wrote.

  pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script W:\\Dev\\Hunyuan3D-2\\tools\\ue_import_wild_animals.py

Into /Game/ChillFarmGame/Wildlife, where FaunaModel.cpp looks for them:
  - M_ToonAnimal: the paint with one animal's own coat, from the custom primitive data. Built if it is missing;
    ANIMAL_MATERIAL=1 builds it again.
  - T_<Name>, T_<Name>_Marks and MI_<Name> for each animal
  - SM_<Name>_<Part>, all with MI_<Name>. SM_<Name>_Body gets a socket for every other part, where it turns.
No distance versions: they would open the joints, and an animal has only 2,000 to 5,000 triangles.
Running it again replaces everything. ANIMALS="Fox;Stag" limits the run.
"""
import json
import os

import unreal

SOURCE = 'W:/Dev/Hunyuan3D-2/outputs/wild_animals_parts'
FOLDER = '/Game/ChillFarmGame/Wildlife'
MASTER = 'M_ToonAnimal'

EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

# Paint, Marks: the textures. DarkTone, PaleTone: the animal's marking colours. All as seen, not linear.
# Custom primitive data, as FFaunaLook::ToValues: hue, saturation, value, back; dark, pale.
CODE = """
float4 Coat = GetPrimitiveData(Parameters).CustomPrimitiveData[0];
float2 Reach = GetPrimitiveData(Parameters).CustomPrimitiveData[1].xy;

float3 Seen = pow(max(Paint, 0.0), 1.0 / 2.2);
float4 P = lerp(float4(Seen.bg, -1.0, 2.0 / 3.0), float4(Seen.gb, 0.0, -1.0 / 3.0), step(Seen.b, Seen.g));
float4 Q = lerp(float4(P.xyw, Seen.r), float4(Seen.r, P.yzx), step(P.x, Seen.r));
float Span = Q.x - min(Q.w, Q.y);
float Hue = abs(Q.z + (Q.w - Q.y) / (6.0 * Span + 1e-5)) + Coat.x;
float Saturation = saturate(Span / (Q.x + 1e-5) * (1.0 + Coat.y));
float Value = saturate(Q.x * (1.0 + Coat.z) * (1.0 - 0.34 * Coat.w * saturate((Marks.a - 0.02) / 0.98)));
float3 Wheel = saturate(abs(frac(Hue.xxx + float3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0);
float3 Own = Value * lerp(float3(1.0, 1.0, 1.0), Wheel, Saturation);

float3 Result = lerp(Seen, Own, Marks.r);
float InDark = saturate(0.5 + (Reach.x - Marks.g) / max(fwidth(Marks.g), 0.002)) * step(0.001, Reach.x);
Result = lerp(Result, DarkTone, InDark);
float InPale = saturate(0.5 + (Marks.b - 1.0 + Reach.y) / max(fwidth(Marks.b), 0.002)) * step(0.001, Reach.y);
Result = lerp(Result, PaleTone, InPale);
return pow(Result, 2.2);
"""


def say(text, good=True):
    (unreal.log_warning if good else unreal.log_error)(f'[Animals] {text}')


def load(name):
    path = f'{FOLDER}/{name}'
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else None


def run_task(filename, name, options=None):
    task = unreal.AssetImportTask()
    for key, value in dict(filename=filename, destination_path=FOLDER, destination_name=name, automated=True,
                           replace_existing=True, save=False).items():
        task.set_editor_property(key, value)
    if options:
        task.set_editor_property('options', options)
    TOOLS.import_asset_tasks([task])
    asset = load(name)
    if not asset:
        raise RuntimeError(f'{name} was not imported')
    return asset


def save(asset):
    if not EAL.save_loaded_asset(asset, False):
        raise RuntimeError(f'{asset.get_name()} was not saved')


def import_textures(name):
    paint = run_task(f'{SOURCE}/T_{name}.png', f'T_{name}')
    paint.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    marks = run_task(f'{SOURCE}/T_{name}_Marks.png', f'T_{name}_Marks')
    marks.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    # The markings are cut out of soft ramps, which the usual mask compression would turn into steps.
    marks.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
    marks.set_editor_property('srgb', False)
    save(paint)
    save(marks)
    return paint, marks


def build_master(paint, marks):
    master = load(MASTER)
    if master and os.environ.get('ANIMAL_MATERIAL') != '1':
        return master
    if not master:
        master = TOOLS.create_asset(MASTER, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(master)

    def node(kind, y, **properties):
        made = MEL.create_material_expression(master, kind, -700, y)
        for key, value in properties.items():
            made.set_editor_property(key, value)
        return made

    sources = {
        'Paint': (node(unreal.MaterialExpressionTextureSampleParameter2D, 0, parameter_name='BaseColor', texture=paint,
                       sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR), 'RGB'),
        'Marks': (node(unreal.MaterialExpressionTextureSampleParameter2D, 260, parameter_name='Marks', texture=marks,
                       sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), 'RGBA'),
        'DarkTone': (node(unreal.MaterialExpressionVectorParameter, 520, parameter_name='Dark'), ''),
        'PaleTone': (node(unreal.MaterialExpressionVectorParameter, 740, parameter_name='Pale'), ''),
    }
    custom = MEL.create_material_expression(master, unreal.MaterialExpressionCustom, -300, 0)
    inputs = []
    for name in sources:
        entry = unreal.CustomInput()
        entry.set_editor_property('input_name', name)
        inputs.append(entry)
    custom.set_editor_property('inputs', inputs)
    custom.set_editor_property('code', CODE)
    custom.set_editor_property('description', 'CFG animal coat')
    custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    for name, (source, output) in sources.items():
        if not MEL.connect_material_expressions(source, output, custom, name):
            raise RuntimeError(f'{name} was not connected')
    links = [(custom, unreal.MaterialProperty.MP_BASE_COLOR)]
    for y, value, target in ((300, 1.0, unreal.MaterialProperty.MP_ROUGHNESS), (400, 0.0, unreal.MaterialProperty.MP_SPECULAR)):
        constant = MEL.create_material_expression(master, unreal.MaterialExpressionConstant, -300, y)
        constant.set_editor_property('r', value)
        links.append((constant, target))
    for source, target in links:
        if not MEL.connect_material_property(source, '', target):
            raise RuntimeError(f'{target} was not connected')
    MEL.recompile_material(master)
    save(master)
    say(f'{MASTER} built')
    return master


def import_instance(name, master, paint, marks, tones):
    instance = load(f'MI_{name}') or TOOLS.create_asset(
        f'MI_{name}', FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    MEL.set_material_instance_texture_parameter_value(instance, 'BaseColor', paint)
    MEL.set_material_instance_texture_parameter_value(instance, 'Marks', marks)
    for parameter, tone in (('Dark', tones['dark']), ('Pale', tones['pale'])):
        MEL.set_material_instance_vector_parameter_value(instance, parameter, unreal.LinearColor(*tone, 1.0))
    MEL.update_material_instance(instance)
    save(instance)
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


def import_part(name, part, report, instance):
    asset = f'SM_{name}_{part}'
    mesh = run_task(f'{SOURCE}/{asset}.fbx', asset, mesh_options())
    for slot in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(slot, instance)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)

    wanted = report[part]
    if part == 'Body':
        for joint, entry in report.items():
            if joint == 'Body':
                continue
            socket = mesh.find_socket(joint)
            if not socket:
                socket = unreal.new_object(unreal.StaticMeshSocket, mesh)
                socket.set_editor_property('socket_name', joint)
                mesh.add_socket(socket)
            socket.set_editor_property('relative_location', unreal.Vector(*entry['joint']))
            found = mesh.find_socket(joint)
            if not found or (found.get_editor_property('relative_location') - unreal.Vector(*entry['joint'])).length() > 0.1:
                raise RuntimeError(f'{asset}: socket {joint} is missing')
    # Blender's Y is Unreal's -Y; a wrong axis shows here.
    box = mesh.get_bounding_box()
    low, high = wanted['low'], wanted['high']
    expected = [low[0], -high[1], low[2], high[0], -low[1], high[2]]
    got = [box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z]
    if any(abs(a - b) > 1.0 for a, b in zip(expected, got)):
        raise RuntimeError(f'{asset}: bounds {[round(v, 1) for v in got]} instead of {expected}')
    save(mesh)


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    with open(f'{SOURCE}/animals.json') as file:
        reports = json.load(file)
    with open(f'{SOURCE}/marks.json') as file:
        tones = json.load(file)
    wanted = [n for n in os.environ.get('ANIMALS', '').split(';') if n] or list(reports)
    good = 0
    for name in wanted:
        try:
            paint, marks = import_textures(name)
            instance = import_instance(name, build_master(paint, marks), paint, marks, tones[name])
            for part in reports[name]:
                import_part(name, part, reports[name], instance)
            good += 1
            say(f'{name}: {len(reports[name])} parts ok')
        except Exception as error:
            say(f'{name}: {error}', False)
    say(f'{good} of {len(wanted)} animals imported', good == len(wanted))


main()
