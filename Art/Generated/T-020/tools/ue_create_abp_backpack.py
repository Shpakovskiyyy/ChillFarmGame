"""Headless UE Python: create an empty ABP_Backpack targeting SK_Backpack_Skeleton (graph is authored afterwards)."""
import unreal

EAL = unreal.EditorAssetLibrary
path = '/Game/ChillFarmGame/Characters/Backpack/ABP_Backpack'
if EAL.does_asset_exist(path):
    unreal.log_warning('[ABPBackpack] already exists')
else:
    factory = unreal.AnimBlueprintFactory()
    factory.set_editor_property('target_skeleton', EAL.load_asset('/Game/ChillFarmGame/Characters/Backpack/SK_Backpack_Skeleton'))
    factory.set_editor_property('parent_class', unreal.AnimInstance)
    factory.set_editor_property('preview_skeletal_mesh', EAL.load_asset('/Game/ChillFarmGame/Characters/Backpack/SK_Backpack'))
    abp = unreal.AssetToolsHelpers.get_asset_tools().create_asset('ABP_Backpack', '/Game/ChillFarmGame/Characters/Backpack',
                                                                  unreal.AnimBlueprint, factory)
    unreal.log_warning(f'[ABPBackpack] created {abp} skeleton={abp.get_editor_property("target_skeleton")}')
    EAL.save_loaded_asset(abp, only_if_is_dirty=False)
