# Brings in the start of a round, the switches of laser and torch and the silenced AK: SourceAudio/Pro/start.py and quiet.py make the files out of bought
# recordings, so neither they nor the results go into the repository.   GO=B takes another one of the three hits the round can begin with
import glob, os, unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); E = unreal.EditorAssetLibrary; OUT = ROOT + 'SourceAudio/Pro/out/'
jobs = [(OUT + 'start/SW_%s.wav' % n, '/Game/Sound/Interface', 'SW_' + n) for n in ('Round_Count', 'Round_Drop', 'Side_Pick')] + [(OUT + 'start/SW_Round_Go_%s.wav' % os.environ.get('GO', 'A'), '/Game/Sound/Interface', 'SW_Round_Go')]
jobs += [(f.replace('\\', '/'), '/Game/Sound/Pro', os.path.basename(f)[:-4]) for k in ('Laser', 'Light_O', 'Quiet_AK') for f in sorted(glob.glob(OUT + 'SW_%s*.wav' % k))]
ts = []
for f, to, n in jobs:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=to, destination_name=n, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
shot, near, group = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att'), unreal.load_asset('/Game/Sound/Mix/SCL_Interface'); K = unreal.SoundWaveLoadingBehavior
for f, to, n in jobs:
    s = unreal.load_asset(to + '/' + n); bang = '_Shot_' in n
    if to.endswith('Interface'): s.set_editor_property('sound_class_object', group); s.set_editor_property('priority', 2.)
    else:
        for p in ('sound_class_object', 'virtualization_mode') + (('priority', 'concurrency_set', 'attenuation_settings') if bang else ()): s.set_editor_property(p, shot.get_editor_property(p))
        if not bang: s.set_editor_property('attenuation_settings', near); s.set_editor_property('priority', 1.)
    s.set_editor_property('loading_behavior', K.RETAIN_ON_LOAD if to.endswith('Pro') and not bang else K.FORCE_INLINE)
    unreal.log_warning('[PY] %s %.2f s %s' % (n, s.get_editor_property('duration'), E.save_loaded_asset(s, False)))
