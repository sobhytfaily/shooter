"""The knife's sounds (SourceAudio/Knife/mix.sh made them) into /Game/Sound/Knife, set up like the other sounds in the hand. Run in the editor's Python"""
import glob, os, unreal
E = unreal.EditorAssetLibrary; ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); OUT = '/Game/Sound/Knife'
files = [f.replace('\\', '/') for f in sorted(glob.glob(ROOT + 'SourceAudio/Knife/out/*.wav'))]; ts = []
for f in files:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=OUT, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
shot, near = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
for f in files:
    s = unreal.load_asset(OUT + '/' + os.path.basename(f)[:-4])
    for p in ('sound_class_object', 'virtualization_mode'): s.set_editor_property(p, shot.get_editor_property(p))
    s.set_editor_property('attenuation_settings', near); s.set_editor_property('priority', 1.4); s.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD); E.save_loaded_asset(s, False)
unreal.log_warning('[PY] knife sounds %d' % len(files))
