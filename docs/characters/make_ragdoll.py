# Builds /Game/BluePrints/Characters/PA_SoldierFall, the joints of a falling soldier: Epic's mannequin setup, moved onto our soldiers' bones.
# All soldiers share one skeleton, so one asset does for all of them. The bought meshes stay as they are: DeathFallComponent uses it from the moment of death.
import unreal
FROM, TO = '/Game/Characters/Mannequin_UE4/Meshes/SK_Mannequin_PhysicsAsset', '/Game/BluePrints/Characters/PA_SoldierFall'
MESH = '/Game/MilitaryPolygon/Characters_Rigged_to_UE_Skeleton/SM_Chr_Soldier_Male_01'
SIZE = 0.95   # the soldiers are a little shorter than the mannequin
E = unreal.EditorAssetLibrary
if E.does_asset_exist(TO): E.delete_asset(TO)
asset = E.duplicate_asset(FROM, TO)
print_ = lambda m: unreal.log_warning('[PH] ' + str(m))
print_('joints moved: %d' % unreal.ShooterEditorUtils.fit_joints(asset, unreal.load_asset(MESH), SIZE))
print_('saved: %s' % E.save_loaded_asset(asset, False))
