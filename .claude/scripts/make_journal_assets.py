"""Imports the drawings of the farmer's journal as T_<name> textures (UI/JournalIcons.cpp names them).

Run headless: pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script <this file>   (editor closed)
Every PNG in Art/Journal is imported; running it again replaces the pictures. Uses unreal.log_warning because
log lines do not reach the console in this commandlet.
"""
import glob
import os

import unreal

FOLDER = "/Game/ChillFarmGame/UI/Journal"
SOURCE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Art", "Journal")


def say(msg):
    unreal.log_warning("[Journal] " + msg)


files = sorted(glob.glob(os.path.join(SOURCE, "*.png")))
if not files:
    say("FAILED: no pictures in " + SOURCE)
    raise SystemExit(1)

tasks = []
for path in files:
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = FOLDER
    task.destination_name = "T_" + os.path.splitext(os.path.basename(path))[0]
    task.automated = True
    task.replace_existing = True
    task.save = False
    tasks.append(task)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

failed = 0
for task in tasks:
    path = "{}/{}".format(FOLDER, task.destination_name)
    texture = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not isinstance(texture, unreal.Texture2D):
        say("FAILED: no texture " + path)
        failed += 1
        continue
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("never_stream", True)
    # Icons are drawn much smaller than they are: without mips they would flicker. The notebook has no
    # power of two size and is drawn at about its own.
    is_notebook = task.destination_name == "T_Notebook"
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS if is_notebook
                                else unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    texture.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR if is_notebook else unreal.TextureFilter.TF_TRILINEAR)
    if not unreal.EditorAssetLibrary.save_loaded_asset(texture, False):
        say("FAILED: could not save " + path)
        failed += 1

say("{} of {} pictures saved".format(len(tasks) - failed, len(tasks)))
if failed:
    raise SystemExit(1)
