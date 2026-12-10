"""Headless UE Python: put SK_Farmer (+ ABP_Farmer) and SK_Backpack on BP_CFG_Character, then compile + save.
Needs the C++ BackpackMesh component (AChillFarmGameCharacter) to be built first."""
import unreal

EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log_warning(f'[FarmerHookup] {msg}')


bp = EAL.load_asset('/Game/ChillFarmGame/Blueprints/BP_CFG_Character')
farmer = EAL.load_asset('/Game/ChillFarmGame/Characters/Farmer/SK_Farmer')
abp = EAL.load_asset('/Game/ChillFarmGame/Characters/Farmer/Animations/ABP_Farmer')
backpack = EAL.load_asset('/Game/ChillFarmGame/Characters/Backpack/SK_Backpack')

cdo = unreal.get_default_object(bp.generated_class())
capsule = cdo.get_editor_property('capsule_component')
half_height = capsule.get_unscaled_capsule_half_height()

mesh = cdo.get_editor_property('mesh')
log(f'before: mesh={mesh.get_editor_property("skeletal_mesh_asset")} anim={mesh.get_editor_property("anim_class")} '
    f'loc={mesh.get_editor_property("relative_location")} capsule half height={half_height}')
mesh.set_editor_property('skeletal_mesh_asset', farmer)
mesh.set_editor_property('animation_mode', unreal.AnimationMode.ANIMATION_BLUEPRINT)
mesh.set_editor_property('anim_class', abp.generated_class())
mesh.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, -half_height))  # feet on the capsule bottom
mesh.set_editor_property('relative_rotation', unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0))  # asset faces +Y

pack = cdo.get_editor_property('backpack_mesh')
pack.set_editor_property('skeletal_mesh_asset', backpack)
log(f'backpack parent socket: {pack.get_attach_socket_name()}')

unreal.BlueprintEditorLibrary.compile_blueprint(bp)
log(f'saved: {EAL.save_loaded_asset(bp, only_if_is_dirty=False)}')

# read back from the fresh CDO after the compile
cdo = unreal.get_default_object(bp.generated_class())
mesh, pack = cdo.get_editor_property('mesh'), cdo.get_editor_property('backpack_mesh')
log(f'after: mesh={mesh.get_editor_property("skeletal_mesh_asset").get_name()} '
    f'anim={mesh.get_editor_property("anim_class").get_name()} loc={mesh.get_editor_property("relative_location")} '
    f'backpack={pack.get_editor_property("skeletal_mesh_asset").get_name()} socket={pack.get_attach_socket_name()}')
