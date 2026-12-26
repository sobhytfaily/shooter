# The sound of the whole game out of the Pro Sound Collection: brings the files in and gives every gun its voice. Safe to run again; only changed files are read again.
# The files are made by SourceAudio/Pro/mix.py, guns.py, rattles.py and voices.py (bought recordings: neither they nor the results ever go into the repository).
# /Game/Sound/Pro     sets SW_<Set>_<N>: UShooterAudioSubsystem finds them by name. One more take = one more file, no code.
# /Game/Sound/Guns    what belongs to one gun: its shots and the pieces of its reload
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/sound/make_pro.py -nullrhi        (then docs/weapons/make_handling.py for the rattles)
import glob, os, re, json, sys
import unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); E = unreal.EditorAssetLibrary
SRC, SETS, GUNS = ROOT + 'SourceAudio/Pro/out/', '/Game/Sound/Pro', '/Game/Sound/Guns'
W, MARK = '/Game/BluePrints/Weapon/', ROOT + 'SourceAudio/Pro/out/imported.json'
def log(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))
OWN = re.compile(r"SW_(AR|AK|SMG|Pistol|GlockB|Sniper|Shotgun|Launcher|Rocket)_")
files = [f.replace('\\', '/') for f in sorted(glob.glob(SRC + 'SW_*.wav')) if '_Rattle_' not in f and not f.endswith('_B.wav')]
name = lambda f: os.path.basename(f)[:-4]
path = lambda n: (GUNS if OWN.match(n) else SETS) + '/' + n
done = json.load(open(MARK)) if os.path.exists(MARK) else {}
sign = lambda f: '%d %d' % (os.path.getsize(f), int(os.path.getmtime(f)))
new = [f for f in files if done.get(name(f)) != sign(f) or not E.does_asset_exist(path(name(f)))]
ts = []
for f in new:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=path(name(f)).rsplit('/', 1)[0], replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
shot, near = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
steps = unreal.load_asset('/Game/Sound/Mix/SCL_Footsteps')
for f in new:
    n = name(f); s = unreal.load_asset(path(n)); own, bang = bool(OWN.match(n)), '_Shot_' in n
    for p in ('sound_class_object', 'priority', 'virtualization_mode') + (('concurrency_set', 'attenuation_settings') if bang else ()): s.set_editor_property(p, shot.get_editor_property(p))
    if n.startswith('SW_Step_') and steps: s.set_editor_property('sound_class_object', steps)
    if own and not bang: s.set_editor_property('attenuation_settings', near)
    # a shot takes a voice from a pebble, never the other way round
    if not bang: s.set_editor_property('priority', 1.5 if n.startswith(('SW_Blast', 'SW_Fly', 'SW_Step', 'SW_Out', 'SW_In_', 'SW_Hall', 'SW_Far')) else .6 if n.startswith(('SW_Shell', 'SW_Knock', 'SW_Slide', 'SW_Gear', 'SW_Boom_Debris')) else 1.)
    E.save_loaded_asset(s, False); done[n] = sign(f)
json.dump(done, open(MARK, 'w'))
log('sounds', len(files), 'new', len(new))
# Read from disk on its first use, a sound comes late or not at all: shots are always in memory, the rest once it was loaded
KEEP = unreal.SoundWaveLoadingBehavior; kept = 0
extra = [str(a.package_name) for d in ('/Game/Sound/GunShots', '/Game/Sound/Handling') for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(d, recursive=True)]
for n in [path(name(f)) for f in files] + extra:
    s = unreal.load_asset(n)
    if not isinstance(s, unreal.SoundWave): continue
    want = KEEP.FORCE_INLINE if '_Shot' in n else KEEP.RETAIN_ON_LOAD
    if s.get_editor_property('loading_behavior') != want: s.set_editor_property('loading_behavior', want); E.save_loaded_asset(s, False); kept += 1
log('kept in memory', kept)
# ---------------------------------------------------------------- the guns
sys.path.insert(0, ROOT + 'SourceAudio/Pro'); import wave, audioop
def hits(n):                                                # when a file is first heard, and its loudest moment
    with wave.open(SRC + n + '.wav') as w: r, d = w.getframerate(), w.readframes(w.getnframes())
    s = r // 200 * 2; e = [audioop.rms(d[i:i + s], 2) for i in range(0, len(d) - s, s)]; m = max(e); return next(i for i, v in enumerate(e) if v > m * .2) * .005, e.index(m) * .005
def G(n): return unreal.load_asset(GUNS + '/SW_' + n)
def cues(gun, l):                                           # the hand is there at this second: the file starts early enough. top: its loudest moment is the hand's, else its first
    out = []
    for at, piece, volume, *how in l:
        n = 'SW_%s_%s' % (gun, piece); first, top = hits(n); k = unreal.ReloadCue()
        for a, b in dict(at=max(0.005, at - (top if 'top' in how else first)), sound=G('%s_%s' % (gun, piece)), volume=volume, jolt=0.).items(): k.set_editor_property(a, b)
        for flag in ('empty_only', 'b_empty_only'):
            try: k.set_editor_property(flag, 'empty' in how); break
            except Exception: pass
        out.append(k)
    return out
def shots(v): return [a for a in (G('%s_Shot_%d' % (v, i)) for i in range(1, 9) if E.does_asset_exist(GUNS + '/SW_%s_Shot_%d' % (v, i))) if a]
def silent(clip, to):                                       # the same recoil, but the bang now comes from the gun itself
    to = W + 'Animations/' + to
    if not E.does_asset_exist(to): E.duplicate_asset(clip, to)
    a = unreal.load_asset(to); n = 0
    for e in unreal.AnimationLibrary.get_animation_notify_events(a):
        k = e.get_editor_property('notify')
        if isinstance(k, unreal.AnimNotify_PlaySound): k.set_editor_property('volume_multiplier', 0.); n += 1
    log(to, 'silenced', n, E.save_loaded_asset(a, False)); return a
# Seconds of the shared reload clips, measured on the left hand: when it lets the magazine go, is in the pouch, pushes the new one home
RELOAD = dict(
    AR=[(.52, 'MagOut', .85), (1.02, 'Pouch', .7), (1.78, 'MagIn', .95, 'top'), (1.98, 'Bolt', .9, 'top', 'empty')],
    AK=[(.52, 'MagOut', .85), (1.02, 'Pouch', .7), (1.78, 'MagIn', .95, 'top'), (1.97, 'Bolt', .85, '', 'empty')],
    SMG=[(.07, 'MagOut', .85), (.52, 'Pouch', .7), (1.16, 'MagIn', .95, 'top'), (1.36, 'Bolt', .85, '', 'empty')],
    Pistol=[(.06, 'MagOut', .85), (.52, 'Pouch', .7), (1.37, 'MagIn', .95, 'top'), (1.56, 'Slide', .85, 'top', 'empty')],
    Sniper=[(.56, 'MagOut', .85), (1.10, 'Pouch', .7), (1.60, 'MagIn', .95, 'top'), (1.95, 'Bolt', .85)],
    Launcher=[(.46, 'Open', .9), (1.02, 'Pouch', .7), (1.74, 'Shell', .9), (2.02, 'Shut', .8, 'top')],
    Rocket=[(.32, 'Grab', .8), (.84, 'Slide', .8), (1.17, 'Lock', .9, 'top')])
SET = dict(AssualtRifle=dict(v='AR'), AK=dict(v='AK', name='AK', pitch=1.), SMG=dict(v='SMG'), Pistol=dict(v='Pistol'), Glock=dict(v='GlockB', name='Glock'), SniperRifle=dict(v='Sniper', shot='/Game/Sound/GunShots/New/SW_Sniper_Shot'),   # the user's favourite: the recording it always had, tail and all
    shotgun=dict(v='Shotgun', loud=1.25),
    RocketLuncher=dict(v='Rocket', clip=('/Game/MilitaryWeapSilver/Weapons/Animations/Fire_RocketLauncher_W', 'Fire_Rocket_Silent_W')), GranadeLuncher=dict(v='Launcher', clip=('/Game/MilitaryWeapSilver/Weapons/Animations/Fire_GrenadeLauncher_W', 'Fire_Launcher_Silent_W')))
for gun, d in SET.items():
    bp = unreal.load_asset(W + 'BP_' + gun); c = unreal.get_default_object(bp.generated_class()); v = d['v']; p = dict(shot_sounds=[unreal.load_asset(d['shot'])] if 'shot' in d else shots(v))
    if 'name' in d: p['voice'] = d['name']
    if 'pitch' in d: p['shot_pitch'] = d['pitch']
    if 'loud' in d: p['shot_volume'] = d['loud']
    if v in RELOAD: p['reload_sounds'] = cues(v, RELOAD[v])
    if 'clip' in d:
        now = c.get_editor_property('fire_animation'); p['fire_animation'] = now if now and 'Silent' in now.get_name() else silent(now.get_path_name().split('.')[0], d['clip'][1])
    if gun == 'Glock':                                      # its own reload and look-over keep their times, only the recordings are better
        for prop in ('reload_cues', 'inspect_cues', 'inspect_cues_over'):
            l = list(c.get_editor_property(prop))
            for k in l:
                s = k.get_editor_property('sound'); n = s.get_name().replace('SW_Glock_', 'SW_GlockB_') if s else ''
                if s and n != s.get_name() and E.does_asset_exist(GUNS + '/' + n): k.set_editor_property('sound', unreal.load_asset(GUNS + '/' + n))
            p[prop] = l
    for k, x in p.items(): c.set_editor_property(k, x)
    log(gun, E.save_loaded_asset(bp, False), 'shots', len(p['shot_sounds']), 'reload', [(round(k.get_editor_property('at'), 2), k.get_editor_property('sound').get_name()) for k in p.get('reload_sounds', [])])
