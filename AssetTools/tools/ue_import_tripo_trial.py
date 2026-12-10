"""TRIAL: import only the Tripo carpenter onto SK_Farmer's skeleton; the six farmers are not reimported.

Run tripo_modular_trial.py first. Creates /Game/ChillFarmGame/Characters/TripoCarpenter.
"""
import unreal

source = open(r'W:\Dev\Hunyuan3D-2\tools\ue_import_modular_farmers.py', encoding='utf-8').read().rstrip()
assert source.endswith('\nmain()')
farmers = {'__name__': 'farmers'}
exec(compile(source[:-len('main()')], 'ue_import_modular_farmers.py', 'exec'), farmers)
farmers['ROOT'] = r'W:\Dev\Hunyuan3D-2\outputs\tripo'

unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
EAL = farmers['EAL']
folder = farmers['CONTENT'] + '/TripoCarpenter'
# Start clean: a reimport keeps the textures already there. Only this trial's own folder is removed.
if EAL.does_directory_exist(folder):
    EAL.delete_directory(folder)
skeleton = EAL.load_asset(farmers['SKELETON'])
farmers['import_character']('TripoCarpenter', skeleton)
if not farmers['LIB'].use_mesh_proportions(skeleton, 'pelvis'):
    raise RuntimeError('could not set translation retargeting')
# The GLB's normal map has OpenGL green; Unreal reads DirectX.
normals = [p for p in EAL.list_assets(folder) if '_normal' in p.lower()]
assert len(normals) == 1, normals
normal = EAL.load_asset(normals[0])
normal.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
normal.set_editor_property('srgb', False)
normal.set_editor_property('flip_green_channel', True)
EAL.save_loaded_asset(normal, only_if_is_dirty=False)
EAL.save_loaded_asset(skeleton, only_if_is_dirty=False)
farmers['log']('done')
