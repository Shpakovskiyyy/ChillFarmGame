"""Headless UE Python (run with UnrealEditor-Cmd -run=pythonscript -script=<this>):
IK Rig for SK_Farmer (auto-characterized), fresh IK Retargeter Manny -> Farmer, then duplicate+retarget
ABP_Manny with its animations / blend space into /Game/ChillFarmGame/Characters/Farmer/Animations.
Idempotent: skips steps whose output assets already exist."""
import unreal

EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
SRC, TGT = unreal.RetargetSourceOrTarget.SOURCE, unreal.RetargetSourceOrTarget.TARGET

RIG_DIR = '/Game/ChillFarmGame/Characters/Farmer/Retarget'
ANIM_DIR = '/Game/ChillFarmGame/Characters/Farmer/Animations'
farmer = EAL.load_asset('/Game/ChillFarmGame/Characters/Farmer/SK_Farmer')
manny = EAL.load_asset('/Game/Characters/Mannequins/Meshes/SKM_Manny')
ik_mannequin = EAL.load_asset('/Game/Characters/Mannequins/Rigs/IK_Mannequin')
abp_manny = EAL.load_asset('/Game/Characters/Mannequins/Animations/ABP_Manny')


def log(msg):
    unreal.log_warning(f'[FarmerRetarget] {msg}')   # warning level so it stands out in the log


for name, obj in (('SK_Farmer', farmer), ('SKM_Manny', manny), ('IK_Mannequin', ik_mannequin), ('ABP_Manny', abp_manny)):
    if not obj:
        raise RuntimeError(f'missing input asset {name}')

# ---- IK Rig
rig_path = f'{RIG_DIR}/IK_Farmer'
if EAL.does_asset_exist(rig_path):
    rig = EAL.load_asset(rig_path)
    log('IK_Farmer exists, reusing')
else:
    rig = tools.create_asset('IK_Farmer', RIG_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    rc = unreal.IKRigController.get_controller(rig)
    log(f'set mesh: {rc.set_skeletal_mesh(farmer)}')
    log(f'auto retarget definition: {rc.apply_auto_generated_retarget_definition()}')
    log(f'auto FBIK: {rc.apply_auto_fbik()}')
rc = unreal.IKRigController.get_controller(rig)
chains = rc.get_retarget_chains()
log(f'IK_Farmer chains ({len(chains)}): ' + ', '.join(
    f'{c.chain_name}[{rc.get_retarget_chain_start_bone(c.chain_name)}->{rc.get_retarget_chain_end_bone(c.chain_name)}]'
    for c in chains))
log(f'IK_Farmer retarget root: {rc.get_retarget_root()}')

# ---- IK Retargeter (fresh, so no stale Manny->Manny chain data)
rtg_path = f'{RIG_DIR}/RTG_Manny_To_Farmer'
if EAL.does_asset_exist(rtg_path):
    rtg = EAL.load_asset(rtg_path)
    log('RTG exists, reusing')
else:
    rtg = tools.create_asset('RTG_Manny_To_Farmer', RIG_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
    c = unreal.IKRetargeterController.get_controller(rtg)
    c.set_ik_rig(SRC, ik_mannequin)
    c.set_ik_rig(TGT, rig)
    c.set_preview_mesh(SRC, manny)
    c.set_preview_mesh(TGT, farmer)
    if c.get_num_retarget_ops() == 0:
        c.add_default_ops()
    c.assign_ik_rig_to_all_ops(SRC, ik_mannequin)
    c.assign_ik_rig_to_all_ops(TGT, rig)
    c.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    c.auto_align_all_bones(TGT)
    log(f'RTG ops: {c.get_num_retarget_ops()}')
EAL.save_directory(RIG_DIR, only_if_is_dirty=False)

# ---- Duplicate + retarget ABP_Manny (pulls its blend space and sequences along)
if EAL.does_asset_exist(f'{ANIM_DIR}/ABP_Farmer'):
    log('ABP_Farmer exists, skipping batch retarget')
else:
    inputs = unreal.IKRetargetBatchOperationInputs()
    inputs.set_editor_property('assets_to_retarget', [unreal.AssetRegistryHelpers.create_asset_data(abp_manny, True)])
    inputs.set_editor_property('source_mesh', manny)
    inputs.set_editor_property('target_mesh', farmer)
    inputs.set_editor_property('ik_retarget_asset', rtg)
    inputs.set_editor_property('search', 'Manny')
    inputs.set_editor_property('replace', 'Farmer')
    inputs.set_editor_property('target_path', ANIM_DIR)
    inputs.set_editor_property('use_source_path', False)
    inputs.set_editor_property('include_referenced_assets', True)
    inputs.set_editor_property('overwrite_existing_files', False)
    created = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
    log('created: ' + ', '.join(str(a.asset_name) for a in created))
EAL.save_directory(ANIM_DIR, only_if_is_dirty=False)
log('done')
