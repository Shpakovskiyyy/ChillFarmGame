"""Headless UE Python: replace the old (IK-twisted) farmer clips with the new FK-only ones (suffix '1'),
keeping the original names so ABP_Farmer / the blend space reference the FK versions."""
import unreal

EAL = unreal.EditorAssetLibrary
D = '/Game/ChillFarmGame/Characters/Farmer/Animations'
CLIPS = ['MM_Idle', 'MM_Walk_Fwd', 'MM_Run_Fwd', 'MM_Walk_InPlace', 'MM_Jump', 'MM_Fall_Loop', 'MM_Land']


def log(msg):
    unreal.log_warning(f'[FarmerConsolidate] {msg}')


tools = unreal.AssetToolsHelpers.get_asset_tools()
for n in CLIPS:
    old_p, new_p = f'{D}/{n}', f'{D}/{n}1'
    if not EAL.does_asset_exist(new_p):
        log(f'{n}: no FK copy, skipping')
        continue
    new, old = EAL.load_asset(new_p), EAL.load_asset(old_p)
    if old:
        # every reference to the old clip now points at the new one; the old asset is removed
        log(f'{n}: consolidate -> {EAL.consolidate_assets(new, [old])}')
    if EAL.does_asset_exist(old_p):           # a redirector may be left behind at the old path
        log(f'{n}: delete leftover at old path -> {EAL.delete_asset(old_p)}')
    log(f'{n}: rename {n}1 -> {n}: {EAL.rename_asset(new_p, old_p)}')
    seq = EAL.load_asset(old_p)
    seq.set_editor_property('force_root_lock', True)
    seq.set_editor_property('root_motion_root_lock', unreal.RootMotionRootLock.ANIM_FIRST_FRAME)

# fix up any redirectors left in the folder
redirectors = [EAL.load_asset(p) for p in EAL.list_assets(D, recursive=False, include_folder=False)
               if EAL.find_asset_data(p).asset_class_path.asset_name == 'ObjectRedirector']
redirectors = [r for r in redirectors if r]
if redirectors:
    tools.fixup_referencers(redirectors)
    log(f'fixed {len(redirectors)} redirectors')

EAL.save_directory(D, only_if_is_dirty=False)

# report what ABP_Farmer and the blend space reference now
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for a in ('ABP_Farmer', 'BS_MM_WalkRun'):
    deps = reg.get_dependencies(f'{D}/{a}', unreal.AssetRegistryDependencyOptions())
    log(f'{a} -> ' + ', '.join(str(d) for d in deps if 'Animations' in str(d)))
log('files: ' + ', '.join(p.split('/')[-1].split('.')[0] for p in EAL.list_assets(D, recursive=False)))
