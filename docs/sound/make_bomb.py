# The bomb of Search and Destroy: brings SourceAudio/Bomb/out/SW_Bomb_*.wav in as /Game/Sound/Pro, where the game finds its sets by name. Mixed by SourceAudio/Bomb/mix.sh out of
# bought recordings, so neither the files nor the results go into the repository. Played by Search/BombBlast.cpp and Audio/ShooterAudioSubsystem.cpp (PlayBlast).
import glob, os, unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); E = unreal.EditorAssetLibrary; OUT = '/Game/Sound/Pro'
files = sorted(glob.glob(ROOT + 'SourceAudio/Bomb/out/SW_Bomb_*.wav')); ts = []
for f in files:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=OUT, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
like = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'); bad = []
for f in files:
    n = os.path.basename(f)[:-4]; s = unreal.load_asset(OUT + '/' + n)
    if not isinstance(s, unreal.SoundWave): bad.append(n); continue
    for k in ('sound_class_object', 'virtualization_mode'): s.set_editor_property(k, like.get_editor_property(k))
    for k, v in dict(priority=3.0, loading_behavior=unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD, looping='Fire' in n).items(): s.set_editor_property(k, v)
    E.save_loaded_asset(s, False)
unreal.log_warning('[PY] bomb sounds %d, wrong: %s' % (len(files), ' '.join(bad) or 'none'))
