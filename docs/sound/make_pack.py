# The sounds of opening a pack: brings SourceAudio/Pro/out/pack/SW_Pack_*.wav in as /Game/Sound/Pack. Mixed by SourceAudio/Pro/pack.py out of bought
# recordings, so neither the files nor the results go into the repository. Played by PacksPage.cpp. They follow the volume of the interface.
import glob, os, unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); E = unreal.EditorAssetLibrary; OUT = '/Game/Sound/Pack'
files = sorted(glob.glob(ROOT + 'SourceAudio/Pro/out/pack/SW_Pack_*.wav')); ts = []
for f in files:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=OUT, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
group = unreal.load_asset('/Game/Sound/Mix/SCL_Interface'); bad = []
for f in files:
    n = os.path.basename(f)[:-4]; s = unreal.load_asset(OUT + '/' + n)
    if not isinstance(s, unreal.SoundWave): bad.append(n); continue
    s.set_editor_property('sound_class_object', group); s.set_editor_property('priority', 2.0); s.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    E.save_loaded_asset(s, False)
unreal.log_warning('[PY] pack sounds %d, wrong: %s' % (len(files), ' '.join(bad) or 'none'))
