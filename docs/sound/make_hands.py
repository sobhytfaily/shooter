# What the hands do with the guns and the knives: SourceAudio/Pro/out/hands/SW_<Set>_<Take>.wav and out/knife/Knife_*.wav (both made by SourceAudio/Pro/hands.js). A set is found by its name
# (UShooterAudioSubsystem::Hand, Another), another take needs no code: new ones go to /Game/Sound/Hands, a sound that has an asset already goes back onto it, everything set on that asset stays.
# Safe to run again; afterwards docs/weapons/set_reload_cues.py places the ones the reloads use.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/sound/make_hands.py -nullrhi
import glob, os, unreal
E, TO = unreal.EditorAssetLibrary, '/Game/Sound/Hands'
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'SourceAudio/Pro/out/'
KEEP = ('attenuation_settings', 'concurrency_set', 'sound_class_object', 'priority', 'virtualization_mode', 'loading_behavior', 'volume', 'pitch', 'looping')
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
jobs, was, new, seen, bad = [], {}, [], set(), 0
ONLY = globals().get('ONLY', '')            # a few new ones: exec this file with ONLY = 'Magnifier' or ('Grip_', 'Knife_Grip'). Then nothing else is touched or taken away
for f in sorted(glob.glob(ROOT + 'hands/SW_*.wav') + glob.glob(ROOT + 'knife/Knife_*.wav')):
    if ONLY and not os.path.basename(f).replace('SW_', '').startswith(ONLY): continue
    n = os.path.basename(f)[:-4]; path = TO + '/' + n
    seen.add(n)
    for d in ('/Game/Sound/Knife', '/Game/Sound/Pro', TO):
        if E.does_asset_exist(d + '/' + n): path = d + '/' + n; s = unreal.load_asset(path); was[path] = {k: s.get_editor_property(k) for k in KEEP}
    if path not in was: new.append(path)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f.replace('\\', '/'), destination_path=path.rsplit('/', 1)[0], replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    jobs.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(jobs)
like, near = unreal.load_asset('/Game/Sound/Guns/SW_Sniper_Bolt'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
for path in new:
    s = unreal.load_asset(path)
    for p in ('sound_class_object', 'priority', 'virtualization_mode'): s.set_editor_property(p, like.get_editor_property(p))
    s.set_editor_property('attenuation_settings', near); s.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD); bad += not E.save_loaded_asset(s, False)
for path, old in was.items():
    s = unreal.load_asset(path)
    for k, v in old.items():
        if s.get_editor_property(k) != v: s.set_editor_property(k, v)
    bad += not E.save_loaded_asset(s, False)
for a in [] if ONLY else unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(TO):
    if str(a.asset_name) not in seen: log('no longer made', a.asset_name, E.delete_asset(str(a.package_name)))
log('hands', len(new), 'onto their own', len(was), 'not saved', bad)
