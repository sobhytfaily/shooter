# The automatic shotgun (Benelli M4 look): mesh, working bolt, shell-by-shell reload, sounds. BP_shotgun stays the blueprint, so every
# place on the maps keeps its gun. Safe to run again. The pump gun it replaced: Saved/Backups/20261222/Weapon/BP_shotgun.uasset
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_m4.py -nullrhi     (current C++ editor build)
# Everything in gun axes, cm: X left, Y barrel, Z up. Times in seconds unless they are called t (share of the reload)
import math
import unreal

V, M, E = unreal.Vector, unreal.MathLibrary, unreal.EditorAssetLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
W, PART = '/Game/BluePrints/Weapon/', '/Game/MilitaryPolygon/Models/SM_Wep_Shotgun_01_SM_Wep_Shotgun_'
U, TOOLS = unreal.ShooterEditorUtils, unreal.AssetToolsHelpers.get_asset_tools()
# Clips need an even number of frames
# One shell every .60 s: the reload runs from the first push (FIRST) to the second (SECOND) and round again, then out
SECONDS, FINISH, FIRST, SECOND, FPS = 1.80, 1.68, .70, 1.30, 60
SKIN = '/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_%s_Mat' % '09'
def log(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))
def step(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * x * (10 + x * (6 * x - 15))
def rush(a, b, t, power=2.4): return min(1., max(0., (t - a) / (b - a))) ** power
def ring(t, since, size, speed, fade): u = t - since; return size * math.exp(-fade * u) * math.sin(2 * math.pi * speed * u) if u > 0 else 0.
def copy(src, dst):
    if not E.does_asset_exist(dst): E.duplicate_asset(src, dst)
    return unreal.load_asset(dst)

# ---------------------------------------------------------------- mesh
SLIDE, TRIGGER, S0, AT = 'Slide_Bone', 'Trigger_Bone', .82, V(0, 1.6, 3.9)
def g(x, y, z): return V(x * S0 + AT.x, y * S0 + AT.y, z * S0 + AT.z)      # from the model's own numbers
mesh = copy('/Game/MilitaryWeapSilver/Weapons/Shotgun_A', W + 'Meshes/SK_M4'); skin = unreal.load_asset(SKIN)
log('triangles', U.build_weapon_mesh(mesh, [unreal.load_asset(PART + p) for p in ('01', 'Slide_01', 'Trigger_01')], ['Grip_Bone', SLIDE, TRIGGER], unreal.Transform(location=AT, rotation=[0, 0, 0], scale=[S0, S0, S0]), skin))
def sock(name, p, r=None): U.set_mesh_socket(mesh, name, 'Grip_Bone', V(p.y, -p.x, p.z), r or unreal.Rotator(0, 0, 0))
sock('MuzzleFlash', g(0, 88.5, 9.0)); sock('AmmoEject', g(-2.4, 19., 8.6), unreal.Rotator(pitch=18.9, yaw=89., roll=89.2)); sock('LeftHandSocket', V(8.9, 31., 6.2))
slot = mesh.materials[0]; slot.material_interface = skin; mesh.set_editor_property('materials', [slot])

# Sights: the pack's ring is a pinhole and its post a needle. A wide ghost ring to look through, a solid post with a glowing dot (materials: make_glock.py)
black, glow = unreal.load_asset(W + 'Meshes/M_Glock_Frame'), unreal.load_asset(W + 'Meshes/M_Glock_Dots')
RING, EYE, IN, OUT = 14.15, 6.1, .77, .98
def solid(slot, mat, a, b):
    if U.add_weapon_solid(mesh, 'Grip_Bone', slot, mat, [V(*p) for p in a], [V(*p) for p in b]) < 0: log('NO SOLID', slot)
def across(y, xz): return [(x, y, z) for x, z in xz]
def spot(r, i, n): return r * math.cos(2 * math.pi * i / n), RING + r * math.sin(2 * math.pi * i / n)
log('old sights off', U.mesh_pieces_in_box(mesh, unreal.Box(V(-.7, 5.7, 12.5), V(.7, 6.5, 14.3)), True), U.mesh_pieces_in_box(mesh, unreal.Box(V(-.4, 68.5, 11.8), V(.4, 71.5, 13.7)), True))
for i in range(20):
    seg = [spot(IN, i, 20), spot(OUT, i, 20), spot(OUT, i + 1, 20), spot(IN, i + 1, 20)]; solid('Sight', black, across(EYE - .27, seg), across(EYE + .27, seg))
stem = [(-.42, 12.5), (.42, 12.5), (.34, RING - .90), (-.34, RING - .90)]; solid('Sight', black, across(EYE - .24, stem), across(EYE + .24, stem))
foot, post = [(-.62, 11.9), (.62, 11.9), (.40, 12.75), (-.40, 12.75)], [(-.36, 12.75), (.36, 12.75), (.32, RING), (-.32, RING)]
solid('Sight', black, across(68.6, foot), across(71.6, foot)); solid('Sight', black, across(69.2, post), [(x, 70.9 if z < 13 else 70.1, z if z < 13 else z - .06) for x, z in post])
dot = [(.21 * math.cos(2 * math.pi * i / 14), RING - .36 + .21 * math.sin(2 * math.pi * i / 14)) for i in range(14)]; solid('Dots', glow, across(69.17, dot), across(69.25, dot))
log('mesh', E.save_loaded_asset(mesh, False))

# ---------------------------------------------------------------- clips for the gun's own bones
sk = unreal.SkeletonModifier(); sk.set_skeletal_mesh(mesh)
rest = {b: sk.get_bone_transform(b, True) for b in ('Grip_Bone', SLIDE, TRIGGER)}
def key(bone, d): return M.make_relative_transform(M.compose_transforms(rest[bone], unreal.Transform(d, unreal.Rotator(), V(1, 1, 1))), rest['Grip_Bone'])
def clip(name, seconds, ways, flash):
    path = W + 'Animations/' + name; c = copy('/Game/MilitaryWeapSilver/Weapons/Animations/ShotgunFire_W', path); L = unreal.AnimationLibrary
    if not flash and L.get_animation_notify_events(c): L.remove_all_animation_notify_tracks(c)
    if flash:
        for n in ('ShotgunA_Fire_Cue', 'Shotgun_Reload_Cue'): L.remove_animation_notify_events_by_name(c, n)          # sounds are the gun's own now
    k = c.get_editor_property('controller'); n = int(round(seconds * FPS)); k.open_bracket(name); k.remove_all_bone_tracks(); k.set_frame_rate(unreal.FrameRate(FPS, 1)); k.set_number_of_frames(unreal.FrameNumber(n)); ok = []
    for bone in (SLIDE, TRIGGER):
        way = ways.get(bone, lambda s: V()); ks = [key(bone, way(i / float(FPS))) for i in range(n + 1)]
        k.add_bone_curve(bone); ok.append(k.set_bone_track_keys(bone, [x.translation for x in ks], [x.rotation for x in ks], [x.scale3d for x in ks]))
    k.close_bracket(); log(name, round(c.get_play_length(), 3), ok, [str(e.notify_name) for e in L.get_animation_notify_events(c)], E.save_loaded_asset(c, False)); return c
BACK = 6.6
def shot(last):
    def way(s):
        out = min(1., s / .042) ** .8
        if last: return V(0, -BACK * out + (.5 * step(.045, .08, s)), 0)
        return V(0, -(BACK * out * (1 - rush(.052, .112, s, 1.5)) + max(0., ring(s, .112, .35, 30., 55.))), 0)
    return way
def squeeze(s): return V(0, -.8 * step(0, .02, s) * (1 - step(.12, .20, s)), 0)
fire = clip('Fire_M4_W', 16. / FPS, {SLIDE: shot(False), TRIGGER: squeeze}, True)
fire_last = clip('Fire_M4_Last_W', 16. / FPS, {SLIDE: shot(True), TRIGGER: squeeze}, True)
HOME = 1.44                                                 # shot empty, the bolt goes home once the tube is loaded
load = clip('Reload_M4_W', SECONDS, {}, False)
load_empty = clip('Reload_M4_Empty_W', SECONDS, {SLIDE: lambda s: V(0, -((BACK - .5) * (1 - rush(HOME, HOME + .04, s, 1.4)) + max(0., ring(s, HOME + .04, .35, 26., 50.))), 0)}, False)

# ---------------------------------------------------------------- the left hand
def unit(v): return v * (1. / max(v.length(), 1e-6))
def hold(p, f, th): a = M.make_rot_from_xy(f, th); return p - M.get_forward_vector(a) * 8.2 + M.get_up_vector(a) * 2.9
GW, GF, GT = V(7.6, 30.5, 2.2), unit(V(-.8, .5, .05)), unit(V(.55, .75, .35))
def at_grip(s): return GW, GF, GT, 0.
def at_pouch(s): f, th = V(-.35, .35, -.87), V(.55, .82, .1); return V(17, -8, -27), f, th, 4.
PORT = g(0, 19.5, 2.2)                                     # the gate in front of the trigger guard
def at_port(first):
    """Palm up under the gun with the shell at the fingertips; then the thumb pushes it up and forward"""
    def where(s):
        end = FIRST if first else SECOND; push = rush(end - .10, end, s, 1.5) * (1 - .55 * step(end + .02, end + .10, s))
        f, th = V(-.66, .70, .28), V(.60, .74, .30); wob = V(math.sin(s * 60) * .25, math.cos(s * 47) * .2, 0) * step(end - .2, end - .12, s) * (1 - push)
        return hold(PORT + V(.6, -1.2, -2.4) + V(-.4, 3.6, 1.6) * push + wob, f, th), f, th, 6. + 12. * push
    return where
STAYS = [(at_grip, 0., .02), (at_pouch, .30, .34), (at_port(True), .54, FIRST + .05), (at_pouch, .93, .97), (at_port(False), 1.14, SECOND + .05), (at_grip, 1.60, SECONDS)]
def hand(s):
    for i, (where, a, b) in enumerate(STAYS):
        if a <= s <= b: return where(s)
        if i + 1 < len(STAYS) and b < s < STAYS[i + 1][1]:
            to, e = STAYS[i + 1][0], STAYS[i + 1][1]; k = step(b, e, s); p, q = where(b), to(e); arc = math.sin(math.pi * k); side = V(3., -1.5, 0) if i < 4 else V(3.5, 0, -2.5)
            return p[0] + (q[0] - p[0]) * k + side * arc, unit(p[1] + (q[1] - p[1]) * k), unit(p[2] + (q[2] - p[2]) * k), p[3] + (q[3] - p[3]) * k + 12. * arc
    return at_grip(s)

# ---------------------------------------------------------------- the soldier: only the left hand works. A round again needs both "Shell" marks
mont = unreal.load_asset('/Game/BluePrints/Characters/Animation/Reload')
log('section', U.add_montage_section(mont, 'M4', unreal.load_asset('/Game/BluePrints/Characters/Animation/LyraSet/Aim_Idle'), SECONDS, FINISH), 'shells', U.add_montage_notify(mont, 'M4', 'Shell', FIRST, True), U.add_montage_notify(mont, 'M4', 'Shell', SECOND, False), E.save_loaded_asset(mont, False), round(mont.get_play_length(), 2))

# ---------------------------------------------------------------- sounds (SourceAudio/M4/mix.sh) and HUD picture
def bring(files, path, factory):
    ts = []
    for f in files:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=ROOT + f, destination_path=path, replace_existing=True, automated=True, save=False, factory=factory()).items(): t.set_editor_property(k, v)
        ts.append(t)
    TOOLS.import_asset_tasks(ts)
names = ['Shot_1', 'Shot_2', 'Shot_3', 'Shot_4', 'Shell_1', 'Shell_2', 'Pouch', 'BoltShut', 'Grab']
bring(['SourceAudio/M4/SW_M4_%s.wav' % n for n in names], '/Game/Sound/GunShots/M4', unreal.SoundFactory)
S = {n: unreal.load_asset('/Game/Sound/GunShots/M4/SW_M4_' + n) for n in names}
like, handling = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
for n, s in S.items():
    for p in ('sound_class_object', 'concurrency_set', 'attenuation_settings', 'priority', 'virtualization_mode'): s.set_editor_property(p, like.get_editor_property(p))
    if n[:4] != 'Shot': s.set_editor_property('attenuation_settings', handling)
    E.save_loaded_asset(s, False)
bring(['Art/WeaponIcons/T_WeaponIcon_M4.png'], '/Game/BluePrints/HUD/WeaponIcons', unreal.TextureFactory)
icon = unreal.load_asset('/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_M4')
for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS).items(): icon.set_editor_property(k, v)
E.save_loaded_asset(icon, False)

# ---------------------------------------------------------------- blueprint
bp = unreal.load_asset(W + 'BP_shotgun'); sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib = unreal.SubobjectDataBlueprintFunctionLibrary
handles = sub.k2_gather_subobject_data_for_blueprint(bp)
for h in handles:
    o = lib.get_object(lib.get_data(h))
    if isinstance(o, unreal.SkeletalMeshComponent): o.set_editor_property('skeletal_mesh_asset', mesh); o.set_editor_property('override_materials', [])
    elif isinstance(o, unreal.StaticMeshComponent): log('red dot taken off', sub.delete_subobject(handles[0], h, bp))
unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class())
def rkey(i, n):
    w, f, th, o = hand(SECONDS * i / n); k = unreal.ReloadKey()
    for a, v in dict(at=i / float(n), wrist=w, fingers=unit(f), thumb=unit(th), open=o).items(): k.set_editor_property(a, v)
    return k
def cue(at, name, volume, jolt, empty=False):
    k = unreal.ReloadCue()
    for a, v in dict(at=at / SECONDS, sound=S.get(name), volume=volume, jolt=jolt, empty_only=empty).items(): k.set_editor_property(a, v)
    return k
props = dict(
    hud_icon=icon, hud_name='M1014', optic_reticle=False,
    # Shoots as fast as the finger or by itself while held: less in every shell than the pump gun had (16 a pellet every .8 s), two good hits instead of one
    # 8 of the 10 pellets kill, up to 8.5 m (was 11 / 16 / 7 m down to half at 24 m: all 10 had to land, so close kills were luck)
    damage=12.5, head_shot_damage=18., min_damage_distance=850., max_damage_distance=2600., fire_delay=.36, mag_capacity=7, ammo=7, bloom_per_shot_deg=.55, bloom_max_deg=1.8, bloom_recovery_deg_per_sec=4.5,
    recoil_up_deg=3.1, recoil_side_deg=.9, recoil_return=.5, first_person_recoil=1.6,
    first_person_sight=V(0, EYE * .95, RING * .95), first_person_aim_distance=12., first_person_aim_fov=74., zoomed_fov=66.,
    left_hand_offset=V(), first_person_grip_wrist=GW, first_person_grip_fingers=GF, first_person_grip_thumb_side=GT,
    shot_sounds=[S['Shot_%d' % i] for i in (1, 2, 3, 4)], shot_pitch=1., shot_volume=1.,
    fire_animation=fire, last_fire_animation=fire_last, reload_motion=load, reload_motion_empty=load_empty,
    reload_hand=[rkey(i, 216) for i in range(217)], reload_shells=[unreal.Vector2D(.31 / SECONDS, FIRST / SECONDS), unreal.Vector2D(.95 / SECONDS, SECOND / SECONDS)], reload_shell_home=V(0, 20.5, 8.5), first_person_finger_fit=unreal.Vector4(16., -10., 0., 14.),
    reload_cues=[cue(.28, 'Pouch', .7, 0.), cue(FIRST - .10, 'Shell_1', .8, 0.), cue(FIRST - .02, None, 0., 6.), cue(.91, 'Pouch', .6, 0.), cue(SECOND - .10, 'Shell_2', .8, 0.), cue(SECOND - .02, None, 0., 6.),
                 cue(HOME, 'BoltShut', .95, 10., True), cue(1.55, 'Grab', .7, 5.)])
for k, v in props.items():
    try: c.set_editor_property(k, v)
    except Exception as e: log('NOT SET', k, e)
log('gun saved', E.save_loaded_asset(bp, False), 'sight', [round(x, 2) for x in c.get_editor_property('first_person_sight').to_tuple()])
