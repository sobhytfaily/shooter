# The click of a trigger pulled on an empty magazine (all guns, see AWeapon::PlayDryClick). SourceAudio/Game/SW_Dry_Click.wav is cut from the
# weapon pack's SniperRifle_Reload03 (the snap) and SniperRifle_Reload01 (the trigger just before it).
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_dry_click.py -nullrhi
import unreal
root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
t = unreal.AssetImportTask()
for k, v in dict(filename=root + 'SourceAudio/Game/SW_Dry_Click.wav', destination_path='/Game/Sound/GunShots/New', replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
s, like = unreal.load_asset('/Game/Sound/GunShots/New/SW_Dry_Click'), unreal.load_asset('/Game/Sound/GunShots/New/SW_Pistol_Shot')
s.set_editor_property('sound_class_object', like.get_editor_property('sound_class_object'))
unreal.log_warning('[LMG] click %s' % unreal.EditorAssetLibrary.save_loaded_asset(s, False))
