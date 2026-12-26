# The small sounds of every gun in the hands: the rattle on a run, to the shoulder and off it, the look-over, a jump, the empty bolt.
# Made by SourceAudio/rattle.py, SourceAudio/Pro/rattles.py and SourceAudio/Handling/mix.sh. Every gun shakes in its own way: the sniper and the LMG heavy and slow, the SMG by its strap. Safe to run again.
# To switch the rattle off: RATTLE = 0. To take a gun's sound away: leave its name empty.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_handling.py -nullrhi
import glob, os
import unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); E = unreal.EditorAssetLibrary
RATTLE = 1.                                                 # everything about it is meant to be felt more than heard
def log(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))
def bring(folder, path):
    files = sorted(glob.glob(ROOT + 'SourceAudio/%s/SW_*.wav' % folder)); ts = []
    for f in files:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=f.replace('\\', '/'), destination_path=path, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
        ts.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts); out = {}
    for f in files:
        n = os.path.basename(f)[:-4]; s = out[n] = unreal.load_asset(path + '/' + n)
        for p in ('sound_class_object', 'priority', 'virtualization_mode'): s.set_editor_property(p, like.get_editor_property(p))
        s.set_editor_property('attenuation_settings', near); E.save_loaded_asset(s, False)
    return out
like, near = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
H, R = bring('Handling', '/Game/Sound/Handling'), bring('Rattle', '/Game/Sound/Handling/Rattle')
log('sounds', len(H), 'rattles', len(R))
def h(n): return H['SW_Hand_' + n] if n else None
def cues(*l):
    out = []
    for at, n, v in l:
        k = unreal.ReloadCue(); [k.set_editor_property(a, b) for a, b in dict(at=at, sound=h(n), volume=v, jolt=0.).items()]; out.append(k)
    return out
def rattle(kind, pace): return [R[n] for n in sorted(R) if n.startswith('SW_Rattle_%s_%s_' % (kind, pace))]
# in, out: to the shoulder; land; empty: the last round; after: a while after the shot; look / over: seconds of the two ways to look it over (ShooterCharacter.cpp, Inspecting)
GUNS = dict(
    AssualtRifle=dict(aim=('AimIn_Rifle', 'AimOut_Rifle'), land='Land_Rifle', empty='Open_Rifle', shake=('AR', .20), look=[(.12, 'Turn_1', .8), (.95, 'AR_Tap', .9), (1.45, 'Turn_2', .7), (2.32, 'Back_Rifle', .8)], over=[(.14, 'Turn_2', .8), (1.05, 'AR_Tap', .7), (2.12, 'Back_Rifle', .8)]),
    AK=dict(aim=('AimIn_AK', 'AimOut_Rifle'), land='Land_Rifle', empty='Open_AK', shake=('AK', .15), look=[(.14, 'Turn_1', .8), (1.36, 'AK_Shake', 1.), (2.2, 'Back_Rifle', .9)], over=[(.14, 'Turn_1', .8), (1.0, 'AR_Tap', .8), (2.1, 'Back_Rifle', .9)]),
    LMG=dict(aim=('AimIn_Heavy', 'AimOut_Heavy'), land='Land_Heavy', empty='Open_Heavy', shake=('LMG', .22), look=[(.3, 'Turn_1', .9), (.9, 'LMG_Belt', .9), (2.6, 'Back_Heavy', .9)], over=[(.3, 'Turn_1', .9), (1.2, 'LMG_Belt', .7), (2.5, 'Back_Heavy', .9)]),
    SniperRifle=dict(aim=None, land='Land_Rifle', empty='', shake=('Sniper', .12), look=[(.2, 'Turn_1', .8), (1.2, 'Sniper_Knob', .8), (2.45, 'Back_Rifle', .8)], over=[(.2, 'Turn_2', .8), (1.15, 'Sniper_Knob', 1.), (2.35, 'Back_Rifle', .8)]),
    shotgun=dict(aim=('AimIn_Shotgun', 'AimOut_Rifle'), land='Land_Rifle', empty='Open_Shotgun', shake=('Shotgun', .15), look=[(.14, 'Turn_1', .8), (1.0, 'Shell_Tick', 1.), (1.95, 'Back_Shotgun', .8)], over=[(.14, 'Turn_2', .8), (1.05, 'Shell_Tick', .7), (2.0, 'Back_Shotgun', .8)]),
    SMG=dict(aim=('AimIn_SMG', 'AimOut_Rifle'), land='Land_Small', empty='Open_SMG', shake=('SMG', .13), look=[(.1, 'Turn_Small', .9), (1.06, 'SMG_Flick', .9), (1.78, 'Back_Small', .9)], over=[(.1, 'Turn_Small', .9), (.9, 'SMG_Flick', .7), (1.75, 'Back_Small', .9)]),
    RocketLuncher=dict(aim=('AimIn_Tube', 'AimOut_Heavy'), land='Land_Tube', empty='', after=('After_Tube', .28), shake=None, look=[(.2, 'Turn_1', .8), (1.15, 'Tube_Knock', .8), (2.0, 'Back_Tube', .9)], over=[(.2, 'Turn_2', .8), (1.15, 'Tube_Knock', .8), (2.0, 'Back_Tube', .9)]),
    GranadeLuncher=dict(aim=('AimIn_Tube', 'AimOut_Rifle'), land='Land_Tube', empty='', after=('After_Drum', .30), shake=None, look=[(.2, 'Turn_1', .8), (.95, 'Drum_Spin', 1.), (2.0, 'Back_Tube', .8)], over=[(.2, 'Turn_2', .8), (.95, 'Drum_Spin', 1.), (2.0, 'Back_Tube', .8)]),
    Pistol=dict(aim=('AimIn_Pistol', ''), land='Land_Small', empty=None, shake=None, look=[(.1, 'Turn_Small', .9), (1.15, 'Slide_Check', .8), (2.05, 'Back_Small', .8)], over=[(.1, 'Turn_Small', .9), (.95, 'Slide_Check', .7), (1.95, 'Back_Small', .8)]),
    Glock=dict(aim=('AimIn_Pistol', ''), land='Land_Small', empty=None, shake=None, look=[(.1, 'Turn_Small', .9), (1.15, 'Slide_Check', .9), (2.05, 'Back_Small', .8)], over=[(.1, 'Turn_Small', .9), (.95, 'Slide_Check', .8), (1.95, 'Back_Small', .8)]))
for gun, d in GUNS.items():
    bp = unreal.load_asset('/Game/BluePrints/Weapon/BP_' + gun); c = unreal.get_default_object(bp.generated_class())
    p = dict(land_rattle=h(d['land']))
    if not c.get_editor_property('inspect_motion'): p.update(inspect_cues=cues(*d['look']), inspect_cues_over=cues(*d['over']))   # the Glock's belong to its slide: make_inspect.py
    if d['aim']: p.update(scope_in_sound=h(d['aim'][0]), scope_out_sound=h(d['aim'][1]))
    if d['empty']: p.update(slide_open_sound=h(d['empty']))
    if d.get('after'): p.update(after_shot_sound=h(d['after'][0]), after_shot_delay=d['after'][1])
    if d['shake'] and RATTLE > 0: p.update(rattle_run=rattle(d['shake'][0], 'Run'), rattle_walk=rattle(d['shake'][0], 'Walk'), rattle_volume=d['shake'][1] * RATTLE)
    else: p.update(rattle_run=[], rattle_walk=[])
    for k, v in p.items(): c.set_editor_property(k, v)
    log(gun, E.save_loaded_asset(bp, False))
