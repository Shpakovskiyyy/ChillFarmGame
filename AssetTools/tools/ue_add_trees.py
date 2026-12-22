"""Headless UE Python: gives every tree its material and rim style, then imports the trees in TREE_NAMES.

Run by .claude/scripts/add-tree.ps1 of ChillFarmGame, in the editor (-ExecutePythonScript), not a commandlet.

  1. For each tree in tree_styles.json and TREE_NAMES: makes MI_<Name> (an instance of M_ToonProp) when a new tree
     has none, and sets its RimStyle. A tree that is not in the table gets the plain rim.
  2. TREE_NAMES="Oak;Spruce": runs ue_import_tree_pads.py for them. Empty: only the styles.

The style numbers are OcclusionRules::ERimStyle. M_ToonProp is only read; SeeThroughSetup adds the parameter to it.
"""
import json, os, runpy
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
FOLDER = '/Game/ChillFarmGame/World/Trees'
MASTER = '/Game/ChillFarmGame/World/Materials/M_ToonProp'
STYLES = {'plain': 0.0, 'broadleaf': 1.0, 'needles': 2.0}
PARAMETER = 'RimStyle'
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary


def set_style(name, style, master, is_new_tree):
    path = f'{FOLDER}/MI_{name}'
    if EAL.does_asset_exist(path):
        instance = EAL.load_asset(path)
    elif is_new_tree:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            f'MI_{name}', FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(instance, master)
        unreal.log_warning(f'[AddTrees] {name}: made MI_{name}')
    else:
        unreal.log_warning(f'[AddTrees] {name}: in the table but not in the game, skipped')
        return True
    if MEL.get_material_instance_scalar_parameter_value(instance, PARAMETER) == STYLES[style]:
        return True
    MEL.set_material_instance_scalar_parameter_value(instance, PARAMETER, STYLES[style])
    MEL.update_material_instance(instance)
    now = MEL.get_material_instance_scalar_parameter_value(instance, PARAMETER)
    ok = bool(now == STYLES[style] and EAL.save_loaded_asset(instance, False))
    (unreal.log_warning if ok else unreal.log_error)(f'[AddTrees] {name}: rim {style}{"" if ok else " NOT saved"}')
    return ok


def main():
    with open(f'{HERE}/tree_styles.json') as f:
        table = json.load(f)
    names = [n for n in os.environ.get('TREE_NAMES', '').split(';') if n]
    for name in names:
        if name not in table:
            unreal.log_warning(f'[AddTrees] {name}: not in tree_styles.json, plain rim')
            table[name] = 'plain'
    unknown = sorted(set(table.values()) - set(STYLES))
    master = EAL.load_asset(MASTER)
    if unknown or not master:
        unreal.log_error(f'[AddTrees] unknown styles {unknown}' if unknown else f'[AddTrees] missing {MASTER}')
        return
    if PARAMETER not in [str(n) for n in MEL.get_scalar_parameter_names(master)]:
        unreal.log_error(f'[AddTrees] M_ToonProp has no {PARAMETER}: run -run=SeeThroughSetup first')
        return
    good = sum(set_style(name, style, master, name in names) for name, style in table.items())
    unreal.log_warning(f'[AddTrees] styles right on {good} of {len(table)} trees')
    if names and good == len(table):
        runpy.run_path(f'{HERE}/ue_import_tree_pads.py', run_name='__main__')      # quits the editor itself


try:
    main()
except Exception as error:
    unreal.log_error(f'[AddTrees] {error}')
finally:
    unreal.SystemLibrary.quit_editor()
