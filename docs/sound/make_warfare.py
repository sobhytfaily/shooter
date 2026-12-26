# The war beyond the map: brings in the bed and the far scenes and gives them to the player controllers. Safe to run again.
# The files are made by SourceAudio/WarBed/mix.py out of the bought sound collection (never in the repository).
# When and where they are heard: AShooterPlayerController::UpdateFarWar. The Ambience slider in the settings moves all of it.
# To switch it off: BED = 0 and SCENES = 0. To hear more of it: raise them a little.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/sound/make_warfare.py -nullrhi
import glob, os
import unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); E = unreal.EditorAssetLibrary; TO = '/Game/Sound/FarWar'
BED, SCENES = 0.22, .20
def log(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))
files = sorted(glob.glob(ROOT + 'SourceAudio/WarBed/SW_War_*.wav')); ts = []
for f in files:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f.replace('\\', '/'), destination_path=TO, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
group = unreal.load_asset('/Game/Sound/Mix/SCL_Ambience'); S = {}
for f in files:
    n = os.path.basename(f)[:-4]; s = S[n] = unreal.load_asset(TO + '/' + n); bed = n == 'SW_War_Bed'
    s.set_editor_property('sound_class_object', group)
    s.set_editor_property('looping', bed)
    s.set_editor_property('priority', .5 if bed else .2)             # never takes a voice from a shot or a step
    if bed: s.set_editor_property('virtualization_mode', unreal.VirtualizationMode.PLAY_WHEN_SILENT)   # comes back when the slider does
    E.save_loaded_asset(s, False)
pick = lambda *kinds: [S[n] for n in sorted(S) if n.split('_')[2] in kinds]
values = dict(far_war_bed=S['SW_War_Bed'], far_war_sounds=pick('Boom', 'Tank'), far_war_scenes=pick('Salvo', 'Rifles', 'MG'), far_war_rare=pick('Heli', 'Siren'), far_war_bed_volume=BED, far_war_volume=SCENES)
log('sounds', len(S), {k: len(v) for k, v in values.items() if isinstance(v, list)})
for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path('/Game/BluePrints', recursive=True):
    if 'PlayerController' not in str(a.asset_name): continue
    bp = a.get_asset()
    if not isinstance(bp, unreal.Blueprint) or bp.generated_class() is None: continue
    c = unreal.get_default_object(bp.generated_class())
    if not isinstance(c, unreal.ShooterPlayerController): continue
    for k, v in values.items(): c.set_editor_property(k, v)
    log(a.package_name, 'saved', E.save_loaded_asset(bp, False))
