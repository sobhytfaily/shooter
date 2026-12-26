# The Glock's slide while it is looked over (F): the two clips, the left hand that pulls it, and the sounds. Run after make_glock.py. Safe to run again.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_inspect.py -nullrhi
# Gun axes, cm: X left, Y barrel, Z up. Times are seconds; how the gun itself turns is in ShooterCharacter.cpp (Inspecting: Racked, Checked)
import math
import unreal

V, M, E = unreal.Vector, unreal.MathLibrary, unreal.EditorAssetLibrary
W, FPS, SHOWN, SLIDE = '/Game/BluePrints/Weapon/', 120, .95 * .88, 'Slide_Bone'
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
def log(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))
def step(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * x * (10 + x * (6 * x - 15))
def ring(t, since, size, speed, fade): u = t - since; return size * math.exp(-fade * u) * math.sin(2 * math.pi * speed * u) if u > 0 else 0.
def unit(v): return v * (1. / max(v.length(), 1e-6))
def one(p): return unreal.Transform(p, unreal.Rotator(), V(1, 1, 1))
def shut(t, open_, go, home): return open_ * (1 - min(1., max(0., (t - go) / (home - go))) ** 1.5) + max(0., ring(t, home, .30, 20., 34.))

# Rolled over: eased open, a breath while the round shows, let go. Turned to the left: one crisp pull
LOOKS = dict(
    Over=dict(long=2.80, leave=.38, on=.96, go=1.86, home=1.885, back=2.42,
        slide=lambda t: 2.60 * step(1.02, 1.50, t) + .40 * step(1.54, 1.80, t), most=3.0),
    Left=dict(long=2.60, leave=.94, on=1.38, go=1.62, home=1.642, back=2.14,
        slide=lambda t: 3.45 * step(1.41, 1.56, t), most=3.45))
def slide_back(d, t): return d['slide'](t) if t < d['go'] else shut(t, d['slide'](d['go']), d['go'], d['home'])

mesh = unreal.load_asset(W + 'Meshes/SK_Glock'); bp = unreal.load_asset(W + 'BP_Glock'); c = unreal.get_default_object(bp.generated_class())
GW = c.get_editor_property('first_person_grip_wrist') + c.get_editor_property('first_person_hands_offset')
GF, GT = unit(c.get_editor_property('first_person_grip_fingers')), unit(c.get_editor_property('first_person_grip_thumb_side'))
def hold(point, f, th): a = M.make_rot_from_xy(f, th); return point * SHOWN - M.get_forward_vector(a) * 8.2 + M.get_up_vector(a) * 2.9
def hand(d, t):
    """Wrist, fingers, thumb side, how open the fingers are, how much it has hold of the slide (then the wrist is given for the closed slide)"""
    grip = (GW, GF, GT, 0., 0.)
    # It comes open, lies down on the front of the slide, closes, and only then pulls. At the end the fingers let go first,
    # the hand comes back a little with the strain that was on it, and then leaves
    touch, loose = d['on'] - .11, step(d['go'] - .012, d['go'] + .05, t)
    def on(t, away=0.):
        pull = min(1., d['slide'](min(t, d['go'])) / d['most'])
        f, th = V(-.92, .12 + .045 * pull, -.36), V(-.10, -.99, -.06 - .03 * pull)      # over the top, thumb to the shooter: port and rear stay in sight
        held = 1. if t < d['go'] else 0.
        shut_ = step(touch, d['on'], t) * (1 - loose); fist = -shut_ if shut_ > .001 else 10. * loose
        return hold(V(4.4, 14.4 - (0. if held else d['slide'](d['go'])), 10.1), f, th) + V(2.0, -1.0, 2.0) * away, f, th, fist, held
    def between(p, q, k):
        arc = math.sin(math.pi * k)
        return p[0] + (q[0] - p[0]) * k + V(3., 2., .8) * arc, unit(p[1] + (q[1] - p[1]) * k), unit(p[2] + (q[2] - p[2]) * k), p[3] + (q[3] - p[3]) * k + 12. * arc, q[4] * k
    let = d['go'] + .14
    if t <= d['leave'] or t >= d['back']: return grip
    if t < touch: return between(grip, on(t), step(d['leave'], touch, t))
    if t <= let: return on(t, step(d['go'] + .01, let + .02, t))
    return between(on(t, 1.), grip, step(let, d['back'], t))

sk = unreal.SkeletonModifier(); sk.set_skeletal_mesh(mesh)
rest = {b: sk.get_bone_transform(b, True) for b in ('Grip_Bone', SLIDE)}
def clip(name, d):
    if not E.does_asset_exist(W + 'Animations/' + name): E.duplicate_asset(W + 'Animations/Reload_Glock_W', W + 'Animations/' + name)
    a = unreal.load_asset(W + 'Animations/' + name); k = a.get_editor_property('controller'); n = int(round(d['long'] * FPS))
    k.open_bracket(name); k.set_frame_rate(unreal.FrameRate(FPS, 1)); k.set_number_of_frames(unreal.FrameNumber(n)); ok = []
    for bone in ('Clip_Bone', SLIDE, 'Trigger_Bone'):
        home = sk.get_bone_transform(bone, True)
        ks = [M.make_relative_transform(M.compose_transforms(home, one(V(0, -slide_back(d, i / float(FPS)) if bone == SLIDE else 0, 0))), rest['Grip_Bone']) for i in range(n + 1)]
        ok.append(k.set_bone_track_keys(bone, [x.translation for x in ks], [x.rotation for x in ks], [V(1, 1, 1)] * (n + 1)))
    k.close_bracket(); log(name, round(a.get_play_length(), 3), ok, E.save_loaded_asset(a, False)); return a

# The slow pull has a scrape of its own (SourceAudio/Glock/mix.sh)
t = unreal.AssetImportTask()
for k, v in dict(filename=ROOT + 'SourceAudio/Glock/SW_Glock_SlideEase.wav', destination_path='/Game/Sound/GunShots/Glock', replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
G = {n: unreal.load_asset('/Game/Sound/GunShots/Glock/SW_Glock_' + n) for n in ('SlideEase', 'SlideBack', 'SlideShut')}
for p in ('sound_class_object', 'concurrency_set', 'attenuation_settings', 'priority', 'virtualization_mode'): G['SlideEase'].set_editor_property(p, G['SlideBack'].get_editor_property(p))
E.save_loaded_asset(G['SlideEase'], False)
G.update({n: unreal.load_asset('/Game/Sound/Handling/SW_Hand_' + n) for n in ('Turn_Small', 'Back_Small')})
def cue(at, name, volume, jolt=0.):   # a jolt marks what belongs to the slide: left out while it stands open
    k = unreal.ReloadCue(); [k.set_editor_property(a, b) for a, b in dict(at=at, sound=G.get(name), volume=volume, jolt=jolt).items()]; return k
def keys(d):
    out = []
    for i in range(int(d['long'] * 200) + 1):
        w, f, th, o, s = hand(d, i / 200.); k = unreal.ReloadKey()
        for a, v in dict(at=i / 200., wrist=w, fingers=unit(f), thumb=unit(th), open=o, slide=s).items(): k.set_editor_property(a, v)
        out.append(k)
    return out
O, L = LOOKS['Over'], LOOKS['Left']
for k, v in dict(inspect_motion=clip('Inspect_Glock_W', L), inspect_motion_over=clip('Inspect_Glock_Over_W', O), inspect_hand=keys(L), inspect_hand_over=keys(O),
    inspect_cues=[cue(.1, 'Turn_Small', .9), cue(1.42, 'SlideBack', .7, 3.), cue(L['go'] + .003, 'SlideShut', .8, 1.), cue(L['home'], None, 0., 10.), cue(2.34, 'Back_Small', .8)],
    inspect_cues_over=[cue(.1, 'Turn_Small', .9), cue(1.07, 'SlideEase', .7, 1.), cue(O['go'] + .003, 'SlideShut', .75, 1.), cue(O['home'], None, 0., 8.), cue(2.55, 'Back_Small', .8)]).items(): c.set_editor_property(k, v)
log('gun saved', E.save_loaded_asset(bp, False), len(c.get_editor_property('inspect_hand')), len(c.get_editor_property('inspect_hand_over')))
