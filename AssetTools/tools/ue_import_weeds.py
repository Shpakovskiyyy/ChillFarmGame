"""Imports the weed models that blender_weeds.py wrote into /Game/ChillFarmGame/Weeds, where WeedVisuals looks for them.

  pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -InEditor -Script <this file>

The same import as the crops' (ue_import_crops.py, CROPS_IMPORT to use another copy), from another folder to another one.
The models are read from WEEDS_SOURCE, outputs/weeds of Hunyuan3D-2 when it is not set.
"""
import os

import unreal

CROPS_IMPORT = os.environ.get('CROPS_IMPORT', 'W:/Dev/Hunyuan3D-2/tools/ue_import_crops.py')
WEEDS_SOURCE = os.environ.get('WEEDS_SOURCE', 'W:/Dev/Hunyuan3D-2/outputs/weeds')
CHANGES = {
    "SOURCE = 'W:/Dev/Hunyuan3D-2/outputs/crops'": f'SOURCE = {WEEDS_SOURCE!r}',
    "FOLDER = '/Game/ChillFarmGame/Crops'": "FOLDER = '/Game/ChillFarmGame/Weeds'",
}

try:
    with open(CROPS_IMPORT, encoding='utf-8') as file:
        code = file.read()
    for old, new in CHANGES.items():
        if code.count(old) != 1:
            raise RuntimeError(f'{CROPS_IMPORT} has no single line {old}')
        code = code.replace(old, new)
    exec(compile(code, CROPS_IMPORT, 'exec'))
except Exception as failure:
    unreal.log_error(f'[Weeds] FAILED: {failure}')
    unreal.SystemLibrary.quit_editor()
