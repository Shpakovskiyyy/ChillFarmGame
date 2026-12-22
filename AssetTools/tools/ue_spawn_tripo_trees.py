"""Points the starter tree types at the Tripo trees (editor closed; pythonscript commandlet is enough):

  pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script W:\\Dev\\Hunyuan3D-2\\tools\\ue_spawn_tripo_trees.py

Only the looks and their scale change; where and how densely the trees grow stays as it is.
TREES_REVERT=1 puts the Blender-scripted trees back.
"""
import os
import unreal

TREES = '/Game/ChillFarmGame/World/Trees/SM_'
RESOURCES = '/Game/ChillFarmGame/GenerationTest/Resources/DA_Resource_'
# Grown trees only: the young ones (2.5 to 3 m) are growth stages and look like shrubs next to these.
# Heights in the game: Oak and Birch 4.4 to 5.5 m, ScotsPine 5.1 to 6.3, Spruce 4.3 to 5.3, MountainPine 3 to 3.7.
NOW = {'Oak': (['Oak', 'Birch'], (0.8, 1.0)),
       'Pine': (['ScotsPine', 'Spruce', 'MountainPine'], (0.85, 1.05))}
BEFORE = {'Oak': (['BroadleafTree01', 'BroadleafTree02', 'BroadleafTree03'], (0.85, 1.1)),
          'Pine': (['PineUmbrella01', 'PineUmbrella02', 'PineUmbrella03'], (0.8, 1.05))}

for kind, (names, scale) in (BEFORE if os.environ.get('TREES_REVERT') else NOW).items():
    data = unreal.EditorAssetLibrary.load_asset(RESOURCES + kind)
    meshes = [unreal.EditorAssetLibrary.load_asset(TREES + n) for n in names]
    if not data or not all(meshes):
        unreal.log_error(f'[Trees] {kind}: missing asset')
        continue
    data.set_editor_property('meshes', meshes)
    data.set_editor_property('scale_range', unreal.Vector2D(*scale))
    saved = unreal.EditorAssetLibrary.save_loaded_asset(data, False)
    found = [str(m).split('.')[-1].rstrip("'\"") for m in data.get_editor_property('meshes')]
    (unreal.log_warning if saved else unreal.log_error)(f'[Trees] {kind}: {found}, scale {scale}, saved {saved}')
