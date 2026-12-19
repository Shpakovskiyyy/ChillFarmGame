"""Creates /Game/ChillFarmGame/Maps/CFG_MainMenu: the menu game mode, global sky and sun, and three
AMenuScene actors (farming, resting, evening) far apart, each with a ground plane, the farmer and a camera.

Run headless: pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script <this file>   (editor closed)
Layout is a rough first pass; frame cameras and add props by eye in the editor.
Uses unreal.log_warning because log lines do not reach the console in this commandlet.
"""
import unreal

MAP = "/Game/ChillFarmGame/Maps/CFG_MainMenu"
FARMER = "/Game/ChillFarmGame/Characters/Farmer/SK_Farmer"
ANIM = "/Game/ChillFarmGame/Characters/Farmer/Animations/Stylized/A_Farmer_{}"
SCENES = [("MenuScene_Farming", "Water"), ("MenuScene_Resting", "Idle"), ("MenuScene_Evening", "Harvest")]
SPACING = 20000.0


def say(msg):
    unreal.log_warning("[MainMenuMap] " + msg)


def fail(msg):
    say("FAILED: " + msg)
    raise SystemExit(1)


def spawn(cls, location=unreal.Vector(), rotation=unreal.Rotator()):
    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(cls, location, rotation)
    if actor is None:
        fail("could not spawn " + str(cls))
    return actor


if not unreal.EditorAssetLibrary.does_asset_exist(FARMER):
    fail("missing " + FARMER)

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    fail(MAP + " already exists; delete it first so nothing is overwritten")

if not unreal.EditorLoadingAndSavingUtils.new_blank_map(False):
    fail("new_blank_map")

world = unreal.EditorLevelLibrary.get_editor_world()
if world is None:
    fail("no editor world in this commandlet")

world.get_world_settings().set_editor_property("default_game_mode", unreal.MenuGameMode)

# Global lighting: scenes share one sky and sun.
spawn(unreal.SkyAtmosphere)
sky = spawn(unreal.SkyLight)
sky.get_component_by_class(unreal.SkyLightComponent).set_editor_property("real_time_capture", True)
sun = spawn(unreal.DirectionalLight, unreal.Vector(0, 0, 500), unreal.Rotator(0, -35, 40))
sun.get_component_by_class(unreal.DirectionalLightComponent).set_editor_property("atmosphere_sun_light", True)

farmer_mesh = unreal.load_asset(FARMER)
plane = unreal.load_asset("/Engine/BasicShapes/Plane")
for i, (name, anim_name) in enumerate(SCENES):
    origin = unreal.Vector(i * SPACING, 0, 0)
    scene = spawn(unreal.MenuScene, origin)
    scene.set_actor_label(name)

    anim = unreal.load_asset(ANIM.format(anim_name))
    if anim is None:
        fail("missing animation " + anim_name)
    scene.set_editor_property("farmer_animation", anim)

    farmer = scene.get_editor_property("farmer")
    farmer.set_editor_property("skeletal_mesh_asset", farmer_mesh)
    farmer.set_relative_rotation(unreal.Rotator(0, 0, 150), False, False)

    # Subject right of centre so the menu panel on the left stays clear.
    camera = scene.get_editor_property("camera")
    camera.set_relative_location(unreal.Vector(-900, 0, 110), False, False)
    camera.set_relative_rotation(unreal.Rotator(0, -2, -8), False, False)

    ground = spawn(unreal.StaticMeshActor, origin)
    ground.static_mesh_component.set_static_mesh(plane)
    ground.set_actor_scale3d(unreal.Vector(400, 400, 1))  # 400 m wide: no black edge under the horizon
    ground.attach_to_actor(scene, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                           unreal.AttachmentRule.KEEP_WORLD, False)
    say("scene " + name + " at " + str(origin))

# A new blank map has no filename yet, so save_current_level would only log an error.
unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)
say("saved " + MAP + ": " + str(unreal.EditorAssetLibrary.does_asset_exist(MAP)))
