# The sounds of the Desert Eagle and the Dragunov: made by SourceAudio/Pro/two_guns.py and hands.js (bought recordings: neither they nor the results ever go into the repository).
# Each new sound gets the settings of its twin on the Pistol and the AK. Safe to run again. Afterwards docs/weapons/make_new_guns.py (shots) and set_reload_cues.py (reload).
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/sound/make_two_guns.py -nullrhi
import glob, os, re, unreal
E, ROOT = unreal.EditorAssetLibrary, unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'SourceAudio/Pro/out/'
KEEP = ('attenuation_settings', 'concurrency_set', 'sound_class_object', 'priority', 'virtualization_mode', 'loading_behavior', 'volume', 'pitch', 'looping')
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
where = {}
for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path('/Game/Sound', recursive=True): where.setdefault(str(a.asset_name), str(a.package_name))
def twin(n):
    m = n.replace('Deagle', 'Pistol').replace('Dragunov', 'AK').replace('AK_Home', 'AK_Bolt'); k = re.sub(r'_\d$', '', m)
    for t in (m, k + '_1', m.replace('_AK', '_AR'), k.replace('_AK', '_AR') + '_1', k, re.sub(r'(Open)_(Pistol|AK)', r'\1_SMG', k) + '_1', 'SW_AK_MagIn_1'):
        if t in where: return where[t]
jobs = []
for f in sorted(glob.glob(ROOT + 'SW_*.wav') + glob.glob(ROOT + 'hands/SW_*.wav')):
    n = os.path.basename(f)[:-4]
    if 'Deagle' in n or 'Dragunov' in n: jobs.append((f.replace('\\', '/'), n, twin(n)))
ts = []
for f, n, t in jobs:
    k = unreal.AssetImportTask()
    for a, v in dict(filename=f, destination_path='/Game/Sound/Guns' if re.match(r'SW_(Deagle|Dragunov)_', n) and '/hands/' not in f else t.rsplit('/', 1)[0] if '/hands/' not in f else '/Game/Sound/Hands', replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): k.set_editor_property(a, v)
    ts.append(k)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts); bad = 0; seen = {}
for (f, n, t), k in zip(jobs, ts):
    s, like = unreal.load_asset(k.get_editor_property('destination_path') + '/' + n), unreal.load_asset(t)
    if not s: log('NOT THERE', n); continue
    for p in KEEP: s.set_editor_property(p, like.get_editor_property(p))
    bad += not E.save_loaded_asset(s, False); seen[re.sub(r'_\d$', '', n)] = re.sub(r'_\d$', '', t.rsplit('/', 1)[1]) + ' in ' + k.get_editor_property('destination_path')
for n, t in seen.items(): log(n, 'as', t)
log('sounds', len(jobs), 'not saved', bad)
