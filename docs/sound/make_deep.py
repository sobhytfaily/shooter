# The handling sounds with some body under the click (SourceAudio/before_deep has them as they were): each file goes back onto its own asset, everything set on that asset stays.
import glob, os, re, unreal
E, KEEP = unreal.EditorAssetLibrary, ('attenuation_settings', 'sound_class_object', 'priority', 'virtualization_mode', 'loading_behavior', 'volume', 'pitch', 'looping')
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'SourceAudio/'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
reg = unreal.AssetRegistryHelpers.get_asset_registry(); at = {}
for a in reg.get_assets_by_path('/Game/Sound', recursive=True): at.setdefault(str(a.asset_name), []).append(str(a.package_name))
jobs, was = [], {}
for f in sorted(glob.glob(ROOT + 'before_deep/**/*.wav', recursive=True)):
    f = f.replace('\\', '/'); n = os.path.basename(f)[:-4]; src = f.replace('before_deep/', '')
    if len(at.get(n, [])) != 1: log('SKIP', n, at.get(n)); continue
    path = at[n][0]; s = unreal.load_asset(path); was[path] = ({k: s.get_editor_property(k) for k in KEEP}, s.get_editor_property('duration'))
    t = unreal.AssetImportTask()
    for k, v in dict(filename=src, destination_path=path.rsplit('/', 1)[0], replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    jobs.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(jobs); bad = 0
for path, (old, long) in was.items():
    s = unreal.load_asset(path)
    for k, v in old.items():
        if s.get_editor_property(k) != v: log('put back', path, k); s.set_editor_property(k, v)
    if abs(s.get_editor_property('duration') - long) > .001: log('other length', path, round(long, 3), round(s.get_editor_property('duration'), 3))
    bad += not E.save_loaded_asset(s, False)
log('sounds', len(jobs), 'not saved', bad)
