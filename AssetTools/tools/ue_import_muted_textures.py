"""Puts the toned-down textures of mute_textures.py over the generated ones. Meshes and materials stay as they are.

  pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -InEditor -Script W:\\Dev\\Hunyuan3D-2\\tools\\ue_import_muted_textures.py

ue_import_props.py brings the bright ones back, so run this again after it.
Only some: set MUTED_NAMES to their names with commas in between, so the other assets are not saved again.
"""
import glob
import os

import unreal

SOURCE = 'W:/Dev/Hunyuan3D-2/outputs/ue/props_muted'
WORLD = '/Game/ChillFarmGame/World'
EAL = unreal.EditorAssetLibrary


def main():
    good = bad = 0
    only = [n for n in os.environ.get('MUTED_NAMES', '').split(',') if n]
    for path in sorted(glob.glob(SOURCE + '/T_*.png')):
        name = os.path.basename(path)[:-4]
        if only and name[2:-len('_BaseColor')] not in only:
            continue
        folder = next((f'{WORLD}/{f}' for f in ('Structures', 'Props') if EAL.does_asset_exist(f'{WORLD}/{f}/{name}')), None)
        if not folder:
            unreal.log_error(f'[Muted textures] {name}: not in the project')
            bad += 1
            continue
        task = unreal.AssetImportTask()
        for key, value in dict(filename=path, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(key, value)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        texture = EAL.load_asset(f'{folder}/{name}')
        texture.set_editor_property('srgb', True)
        texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
        imported = [str(p) for p in task.get_editor_property('imported_object_paths')]
        ok = bool(imported) and texture.blueprint_get_size_x() == 512 and EAL.save_loaded_asset(texture, False)
        good, bad = good + ok, bad + (not ok)
        (unreal.log_warning if ok else unreal.log_error)(f'[Muted textures] {name}: {"PASS" if ok else "FAIL"} {imported}')
    unreal.log_warning(f'[Muted textures] {good} done, {bad} failed')


try:
    main()
finally:
    if '-unattended' in unreal.SystemLibrary.get_command_line().lower():
        unreal.SystemLibrary.quit_editor()
