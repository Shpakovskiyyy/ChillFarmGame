"""Headless UE Python: re-export the farmer's animations FK-only.
The auto IK steps of RTG_Manny_To_Farmer (IK Chains / Run IK Rig) twisted the farmer's torso ~90 deg (his Blender bone
axes differ from Manny's). This disables those ops, re-retargets the Manny clips + blend space IN PLACE (same names, so
ABP_Farmer keeps its references) and re-applies Force Root Lock = AnimFirstFrame (root carries pelvis height)."""
import unreal

EAL = unreal.EditorAssetLibrary
ANIM_DIR = '/Game/ChillFarmGame/Characters/Farmer/Animations'
SRC_DIR = '/Game/Characters/Mannequins/Animations/Manny'
CLIPS = ['MM_Idle', 'MM_Walk_Fwd', 'MM_Run_Fwd', 'MM_Walk_InPlace', 'MM_Jump', 'MM_Fall_Loop', 'MM_Land']


def log(msg):
    unreal.log_warning(f'[FarmerFK] {msg}')


rtg = EAL.load_asset('/Game/ChillFarmGame/Characters/Farmer/Retarget/RTG_Manny_To_Farmer')
c = unreal.IKRetargeterController.get_controller(rtg)
for i in range(c.get_num_retarget_ops()):
    name = str(c.get_op_name(i))
    if name in ('IK Chains', 'Run IK Rig') or 'IK Rig' in name or name.startswith('IK '):
        c.set_retarget_op_enabled(i, False)
    log(f'op {i}: {name} enabled={c.get_retarget_op_enabled(i)}')
EAL.save_loaded_asset(rtg, only_if_is_dirty=False)

assets = [unreal.AssetRegistryHelpers.create_asset_data(EAL.load_asset(f'{SRC_DIR}/{n}'), False)
          for n in CLIPS + ['BS_MM_WalkRun']]
inputs = unreal.IKRetargetBatchOperationInputs()
inputs.set_editor_property('assets_to_retarget', assets)
inputs.set_editor_property('source_mesh', EAL.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Manny'))
inputs.set_editor_property('target_mesh', EAL.load_asset('/Game/ChillFarmGame/Characters/Farmer/SK_Farmer'))
inputs.set_editor_property('ik_retarget_asset', rtg)
inputs.set_editor_property('target_path', ANIM_DIR)
inputs.set_editor_property('use_source_path', False)
inputs.set_editor_property('include_referenced_assets', False)
inputs.set_editor_property('overwrite_existing_files', True)
created = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
log('retargeted: ' + ', '.join(str(a.asset_name) for a in created))

for n in CLIPS:
    seq = EAL.load_asset(f'{ANIM_DIR}/{n}')
    seq.set_editor_property('force_root_lock', True)
    seq.set_editor_property('root_motion_root_lock', unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
    log(f'{n}: root lock {seq.get_editor_property("root_motion_root_lock")}')
EAL.save_directory(ANIM_DIR, only_if_is_dirty=False)
log('done')
