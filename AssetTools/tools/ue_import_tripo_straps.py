"""UE Python (commandlet): the farmers' backpack straps and the pack without its old loops (tripo_straps.py).

Imports SK_<model>_Straps beside each farmer's parts, SK_Backpack_Strapless beside SK_Backpack (same skeleton and
materials, so the flap and its animation stay) and moves BackpackSocket on the farmers' torsos to where the straps
were fitted, and reimports their textures with the elbows repainted. Needs ue_import_tripo_step5.py beside it for its helpers. Nothing else is saved.
"""
import json

SOURCE = open('W:/Dev/Hunyuan3D-2/tools/ue_import_tripo_step5.py', encoding='utf-8').read()
exec(SOURCE.replace('\nmain()', ''))

PACK = f'{CONTENT}/Backpack'


def main():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX False')
    original = EAL.load_asset(f'{PACK}/SK_Backpack')
    materials = original.get_editor_property('materials')
    pack = run_import(TRIPO / 'straps/pack/SK_Backpack_Strapless.fbx', PACK, 'SK_Backpack_Strapless',
                      options(original.get_editor_property('skeleton'), False))
    pack.set_editor_property('materials', materials)
    save(pack)

    skeleton = EAL.load_asset(SKELETON)
    for name in ('YoungFarmer', 'GirlFarmer', 'BeardedFarmer'):
        folder, _, torso, texture = parts(name)
        asset = f'SK_{name}_Straps'
        straps = run_import(TRIPO / f'straps/{name}/{asset}.fbx', folder, asset, options(skeleton, False))
        slots = straps.get_editor_property('materials')
        leather = materials[0].get_editor_property('material_interface')
        for slot in slots:
            slot.set_editor_property('material_interface', leather)
        straps.set_editor_property('materials', slots)
        save(straps)

        # The elbows without their orange patches (tripo_sleeves.py).
        save(run_import(TRIPO / f'sleeves/{name}/{texture}.png', folder, texture))

        body = EAL.load_asset(f'{folder}/{torso}')
        set_pack_socket(body, name, json.loads((TRIPO / f'straps/{name}/socket.json').read_text(encoding='utf-8')))
        save(body)


main()
