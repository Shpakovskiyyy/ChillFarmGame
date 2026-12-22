"""Creates or updates the item assets the game code loads by path (Farmer/FarmItems.cpp): the egg, the chub and the trout.

Run headless: pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script <this file>   (editor closed)
Numbers are from Docs/AnimalsFishingPlan.md. Only the properties listed here are written, so an icon set in the
editor stays. Uses unreal.log_warning because log lines do not reach the console in this commandlet.
"""
import unreal

FOLDER = "/Game/ChillFarmGame/Items"
BIOME = unreal.BiomeType

ITEMS = {
    "DA_Egg": (unreal.ItemType, {"id": "Egg", "display_name": "Egg", "sell_price": 12, "weight": 0.1, "ship_with_all": True}),
    "DA_Chub": (unreal.FishType, {"id": "Chub", "display_name": "Chub", "sell_price": 8, "weight": 1.0, "ship_with_all": True,
                                  "min_cm": 20, "max_cm": 32,
                                  "biome_weights": {BIOME.PLAINS: 80, BIOME.FOREST: 50, BIOME.MOUNTAINS: 20, BIOME.DESERT: 100}}),
    "DA_Trout": (unreal.FishType, {"id": "Trout", "display_name": "Trout", "sell_price": 15, "weight": 1.0, "ship_with_all": True,
                                   "min_cm": 30, "max_cm": 48,
                                   "biome_weights": {BIOME.PLAINS: 20, BIOME.FOREST: 50, BIOME.MOUNTAINS: 80}}),
}


def say(msg):
    unreal.log_warning("[FarmItems] " + msg)


tools = unreal.AssetToolsHelpers.get_asset_tools()
failed = 0
for name, (cls, values) in ITEMS.items():
    path = "{}/{}".format(FOLDER, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        asset = unreal.EditorAssetLibrary.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", cls)
        asset = tools.create_asset(name, FOLDER, cls, factory)
    if not isinstance(asset, cls):
        say("FAILED: {} is not a {}".format(path, cls.__name__))
        failed += 1
        continue
    for key, value in values.items():
        asset.set_editor_property(key, value)
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        say("FAILED: could not save " + path)
        failed += 1
        continue
    say("saved {} ({}, {}g)".format(path, asset.get_editor_property("display_name"), asset.get_editor_property("sell_price")))

if failed:
    raise SystemExit(1)
say("done")
