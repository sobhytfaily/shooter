# The black pistol of the attackers (and of everybody in free for all): mesh, moving slide, own reload, sounds. Safe to run again.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_glock.py -nullrhi     (current C++ editor build)
# Everything in gun axes, cm: X left, Y barrel, Z up. Times are shares of the reload. Who gets it: AShooterCharacter::GetSidePistol
import math
import unreal

V, M, E, A = unreal.Vector, unreal.MathLibrary, unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
W, PART = '/Game/BluePrints/Weapon/', '/Game/MilitaryPolygon/Models/SM_Wep_Pistol_01_SM_Wep_Pistol_'
SECONDS, FINISH, FPS = 1.70, 1.593, 60      # as long as the other pistol's: only the look differs
U, TOOLS = unreal.ShooterEditorUtils, unreal.AssetToolsHelpers.get_asset_tools()
def log(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))
def step(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * x * (10 + x * (6 * x - 15))
def rush(a, b, t, power=2.4): return min(1., max(0., (t - a) / (b - a))) ** power
def ring(t, since, size, speed, fade): u = t - since; return size * math.exp(-fade * u) * math.sin(2 * math.pi * speed * u) if u > 0 else 0.
def copy(src, dst):
    if not E.does_asset_exist(dst): E.duplicate_asset(src, dst)
    return unreal.load_asset(dst)

# ---------------------------------------------------------------- gunmetal, not a black hole: charcoal polymer frame, the steel slide a step lighter
# and glossier. Tinted cold: with a neutral dark paint the evening sun made it brown
def paint(name, tint, rough, metal=0., light=None):
    p = W + 'Meshes/' + name
    m = unreal.load_asset(p) if E.does_asset_exist(p) else TOOLS.create_asset(name, W + 'Meshes', unreal.Material, unreal.MaterialFactoryNew())
    # Values are changed in place: taking nodes out of a material the game already holds stops the editor
    def node(what, kind, y):
        n = A.get_material_property_input_node(m, what)
        if not n: n = A.create_material_expression(m, kind, -400, y); A.connect_material_property(n, '', what)
        return n
    P = unreal.MaterialProperty
    node(P.MP_ROUGHNESS, unreal.MaterialExpressionConstant, 150).set_editor_property('r', rough)
    node(P.MP_METALLIC, unreal.MaterialExpressionConstant, 300).set_editor_property('r', metal)
    node(P.MP_BASE_COLOR, unreal.MaterialExpressionConstant3Vector, 0).set_editor_property('constant', unreal.LinearColor(*tint, 1))
    if light: node(P.MP_EMISSIVE_COLOR, unreal.MaterialExpressionConstant3Vector, 450).set_editor_property('constant', unreal.LinearColor(*light, 1))
    A.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    A.recompile_material(m); E.save_loaded_asset(m, False); return m
frame, steel = paint('M_Glock_Frame', (.021, .027, .028), .66, .25), paint('M_Glock_Slide', (.031, .040, .041), .42, .8)
dots, glass = paint('M_Glock_Dots', (.02, .05, .02), .6, 0., (.35, 1.9, .5)), paint('M_Glock_Lens', (.16, .004, .003), .12, 0., (.05, 0, 0))

# ---------------------------------------------------------------- mesh
MAG, SLIDE, TRIGGER = 'Clip_Bone', 'Slide_Bone', 'Trigger_Bone'
mesh = copy('/Game/MilitaryWeapSilver/Weapons/Pistols_A', W + 'Meshes/SK_Glock')
S0 = .94
FIT = unreal.Transform(location=[0, 1.1, 3.35], rotation=[0, 0, 0], scale=[S0, S0, S0])
log('triangles', U.build_weapon_mesh(mesh, [unreal.load_asset(PART + p) for p in ('01', 'Slide_01', 'Mag_01', 'Trigger_01')], ['Grip_Bone', SLIDE, MAG, TRIGGER], FIT, frame))
log('slide painted', U.give_bones_material(mesh, [SLIDE], 'Slide', steel))

# Sights: the pack's are one lump behind and a needle in front. A post that fills two thirds of the notch, tops level with the barrel, three dots
def solid(bone, slot, mat, a, b):
    n = U.add_weapon_solid(mesh, bone, slot, mat, [V(*p) for p in a], [V(*p) for p in b])
    if n < 0: log('NO SOLID', bone, slot)
def across(y, xz): return [(x, y, z) for x, z in xz]
def disc(y, x, z, r, n=14): return [(x + r * math.cos(2 * math.pi * i / n), y, z + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
SIGHT = 11.5
log('old sights off', U.mesh_pieces_in_box(mesh, unreal.Box(V(-1.3, -3.5, 10.4), V(1.3, 20.2, 11.6)), True))
for s in (1, -1):
    blade = [(.31 * s, 10.5), (1.42 * s, 10.5), (1.36 * s, 10.95), (1.08 * s, SIGHT), (.31 * s, SIGHT)]
    solid(SLIDE, 'Weapon', frame, across(-3.25, blade), across(-1.35, blade[:3] + [(1.02 * s, SIGHT - .12), (.31 * s, SIGHT - .12)]))
    solid(SLIDE, 'Dots', dots, disc(-3.27, .70 * s, 11.13, .15), disc(-3.2, .70 * s, 11.13, .15))
solid(SLIDE, 'Weapon', frame, across(-3.25, [(-.32, 10.5), (.32, 10.5), (.32, 10.72), (-.32, 10.72)]), across(-1.35, [(-.32, 10.5), (.32, 10.5), (.32, 10.72), (-.32, 10.72)]))
solid(SLIDE, 'Weapon', frame, across(18.2, [(-.30, 10.5), (.30, 10.5), (.27, SIGHT), (-.27, SIGHT)]), [(-.30, 19.9, 10.5), (.30, 19.9, 10.5), (.25, 19.2, SIGHT - .06), (-.25, 19.2, SIGHT - .06)])
solid(SLIDE, 'Dots', dots, disc(18.18, 0, 11.19, .185), disc(18.25, 0, 11.19, .185))
# Laser on the rail in front of the trigger guard. Not any more: the gun starts bare since 2026-12-24 and the laser is an attachment (see the end of this part)
body = [(-1.18, 5.3), (1.18, 5.3), (1.18, 3.65), (.72, 3.05), (-.72, 3.05), (-1.18, 3.65)]
small = [(x * .86, 4.2 + (z - 4.2) * .84) for x, z in body]
solid('Grip_Bone', 'Weapon', frame, across(12.9, body), across(19.0, body))
solid('Grip_Bone', 'Weapon', frame, across(12.45, small), across(12.9, body))
solid('Grip_Bone', 'Weapon', frame, across(19.0, body), across(19.45, small))
for s in (1, -1):
    solid('Grip_Bone', 'Weapon', frame, across(14.3, [(1.0 * s, 4.75), (1.62 * s, 4.95), (1.86 * s, 5.5), (1.80 * s, 6.05), (1.0 * s, 5.9)]), across(17.6, [(1.0 * s, 4.75), (1.62 * s, 4.95), (1.86 * s, 5.5), (1.80 * s, 6.05), (1.0 * s, 5.9)]))
    solid('Grip_Bone', 'Slide', steel, [(1.15 * s, y, z) for x, y, z in ((0, 15.95 + .42 * math.cos(a * math.pi / 5), 4.25 + .42 * math.sin(a * math.pi / 5)) for a in range(10))], [(1.36 * s, y, z) for x, y, z in ((0, 15.95 + .36 * math.cos(a * math.pi / 5), 4.25 + .36 * math.sin(a * math.pi / 5)) for a in range(10))])
solid('Grip_Bone', 'Slide', steel, disc(19.4, 0, 4.12, .60), disc(19.85, 0, 4.12, .54))
solid('Grip_Bone', 'Lens', glass, disc(19.80, 0, 4.12, .40), disc(19.88, 0, 4.12, .36))
log('laser off', U.mesh_pieces_in_box(mesh, unreal.Box(V(-2, 12.3, 2.9), V(2, 20, 6.15)), True))
U.set_mesh_socket(mesh, 'Laser', 'Grip_Bone', V(19.95, 0, 4.12), unreal.Rotator(0, 0, 0))
U.set_mesh_socket(mesh, 'MuzzleFlash', 'Grip_Bone', V(21.6, 0, 8.9), unreal.Rotator(0, 0, 0))
U.set_mesh_socket(mesh, 'AmmoEject', 'Grip_Bone', V(8.5, 1.2, 10.4), unreal.Rotator(roll=89.94, pitch=89.834, yaw=21.294))
log('materials', [(str(s.material_slot_name), s.material_interface.get_name()) for s in mesh.materials], E.save_loaded_asset(mesh, False))

# ---------------------------------------------------------------- what moves when
DOWN = V(0, -.2, -.98)                                      # the way the magazine goes through the grip
OUT, NEW, SEAT, PULL, LET_GO, SHUT = .045, .27, .475, .665, .755, .778
POUCH = V(15, -13, -36)
def one(p, r=None): return unreal.Transform(p, r or unreal.Rotator(), V(1, 1, 1))
def about(point, axis, degrees):
    r = M.rotator_from_axis_and_angle(axis, degrees)
    return M.compose_transforms(M.compose_transforms(one(point * -1.), one(V(), r)), one(point))
def mag_at(t):
    a, b = step(NEW, .425, t), rush(.430, SEAT, t, 2.0)      # up under the grip, then straight in
    under = DOWN * 12.5
    feel = V(math.sin(t * 90) * .3, math.cos(t * 75) * .3, 0) * step(.39, .42, t) * (1 - b)
    return (POUCH * (1 - a) + under * a + V(3.5, 0, 0) * math.sin(math.pi * a)) * (1 - b) + feel + DOWN * ring(t, SEAT, .35, 16., 55.)
def mag_way(t):
    if t < OUT: return one(V())
    if t < NEW - .015:
        s = (t - OUT) * SECONDS; fall = 40. * s + 490. * s * s                                  # drops clear by itself
        return M.compose_transforms(about(V(0, 0, 0), V(1, 0, 0), 55. * max(0., s - .08) / .3), one(DOWN * min(fall, 13.) + V(0, 0, -max(0., fall - 13.))))
    far = min(1., mag_at(t).length() / POUCH.length())
    return M.compose_transforms(about(V(0, 0, 0), V(0, 1, 0), 18. * far), one(mag_at(t)))
def mag_seen(t): return 0.001 if NEW - .035 < t < NEW - .005 else 1.
TRAVEL = 3.7
def slide_back(t, empty):
    pulled = step(PULL, .735, t) if not empty else .86 + .14 * step(PULL, .72, t)
    if t < LET_GO: return TRAVEL * pulled
    return TRAVEL * (1 - rush(LET_GO, SHUT, t, 1.5)) + max(0., ring(t, SHUT, .35, 20., 60.))
def slide_way(empty): return lambda t: one(V(0, -slide_back(t, empty), 0))

# ---------------------------------------------------------------- the left hand: worked out from the things it holds
def unit(v): return v * (1. / max(v.length(), 1e-6))
SIZE = .792                                                 # the blueprint's scale: a slide of about 19.5 cm, like the real one
SHOWN = .95 * SIZE                                          # everything in the hands is drawn at .95 (the body's own scale) on top; hands and eyes work in real cm
def hold(point, f, th):
    a = M.make_rot_from_xy(f, th); return point * SHOWN - M.get_forward_vector(a) * 8.2 + M.get_up_vector(a) * 2.9
bp = copy(W + 'BP_Pistol', W + 'BP_Glock'); c = unreal.get_default_object(bp.generated_class())
GW = c.get_editor_property('first_person_grip_wrist') + c.get_editor_property('first_person_hands_offset')
GF, GT = unit(c.get_editor_property('first_person_grip_fingers')), unit(c.get_editor_property('first_person_grip_thumb_side'))
def at_grip(t): return GW, GF, GT, 0.
def at_mag(t):
    f, th = V(-.62, .70, .25), V(.12, -.10, 1.); way = mag_way(max(t, NEW))
    return hold(M.transform_location(way, V(1.2, -1.2, -4.2)), M.transform_direction(way, f), M.transform_direction(way, th)), f, th, 8.
def at_slap(t):
    f, th = V(-.62, .66, .10), V(.20, .10, 1.); push = 1.8 * rush(SEAT, .49, t, 1.2) - 3.5 * step(.495, .53, t)
    return hold(V(1.2, -1.2, -5.8 + push), f, th), f, th, 16.
def on_slide(empty):
    def where(t):
        # From above, across the back of the slide, thumb towards the shooter
        f, th = V(-.72, .62, -.32), V(-.60, -.78, .10); back = min(slide_back(t, empty), TRAVEL)
        gone = step(LET_GO, .80, t)
        return hold(V(-.2, .6 - (back if t < LET_GO else TRAVEL), 10.6), f, th) + V(1.5, -3.5, 1.5) * gone, f, th, 8. + 22. * gone
    return where
def hand(t, empty=False):
    s = on_slide(empty)
    stays = [(at_grip, 0., .015), (at_mag, NEW - .02, SEAT), (at_slap, SEAT + .004, .515), (s, .645, .79), (at_grip, .925, 1.)]
    for i, (where, a, b) in enumerate(stays):
        if a <= t <= b: return where(t)
        if i + 1 < len(stays) and b < t < stays[i + 1][1]:
            to, e = stays[i + 1][0], stays[i + 1][1]; k = step(b, e, t); p, q = where(t), to(t); arc = math.sin(math.pi * k)
            swing = V(4., -1., .5) if i != 0 else V(3., 2., 0)
            return p[0] + (q[0] - p[0]) * k + swing * arc, unit(p[1] + (q[1] - p[1]) * k), unit(p[2] + (q[2] - p[2]) * k), p[3] + (q[3] - p[3]) * k + 16. * arc
    return at_grip(t)

# ---------------------------------------------------------------- clips
sk = unreal.SkeletonModifier(); sk.set_skeletal_mesh(mesh)
rest = {b: sk.get_bone_transform(b, True) for b in ('Root_Bone1', 'Grip_Bone', MAG, SLIDE, TRIGGER)}
def key(bone, way): return M.make_relative_transform(M.compose_transforms(rest[bone], way), rest['Grip_Bone'])
def clip(name, seconds, ways, sizes={}):
    c = copy(W + 'Animations/Fire_Pistol_Silent_W', W + 'Animations/' + name); k = c.get_editor_property('controller'); n = int(round(seconds * FPS))
    k.open_bracket(name); k.set_frame_rate(unreal.FrameRate(FPS, 1)); k.set_number_of_frames(unreal.FrameNumber(n)); ok = []
    for bone in (MAG, SLIDE, TRIGGER):
        way, size = ways.get(bone, lambda t: one(V())), sizes.get(bone, lambda t: 1.); ks = [key(bone, way(i / float(n))) for i in range(n + 1)]
        ok.append(k.set_bone_track_keys(bone, [x.translation for x in ks], [x.rotation for x in ks], [V(1, 1, 1) * size(i / float(n)) for i in range(n + 1)]))
    k.close_bracket(); return c, ok
def finish(c, ok, flash):
    if not flash and unreal.AnimationLibrary.get_animation_notify_events(c): unreal.AnimationLibrary.remove_all_animation_notify_tracks(c)
    log(c.get_name(), round(c.get_play_length(), 3), ok, E.save_loaded_asset(c, False)); return c
load = finish(*clip('Reload_Glock_W', SECONDS, {MAG: mag_way, SLIDE: slide_way(False)}, {MAG: mag_seen}), False)
load_empty = finish(*clip('Reload_Glock_Empty_W', SECONDS, {MAG: mag_way, SLIDE: slide_way(True)}, {MAG: mag_seen}), False)
# A shot: back in 35 ms, shut again at 90. The last one stays open
SHOT = .2
def shot(last):
    def way(t):
        s = t * SHOT; out = min(1., s / .033) ** .8
        if last: return one(V(0, -TRAVEL * (.86 + .14 * (1 - step(.035, .07, s))) * out, 0))
        return one(V(0, -(TRAVEL * out * (1 - rush(.042, .088, s, 1.6)) + max(0., ring(s, .088, .25, 34., 60.))), 0))
    return way
def squeeze(t): s = t * SHOT; return one(V(0, -.9 * step(0, .02, s) * (1 - step(.10, .18, s)), 0))
fire = finish(*clip('Fire_Glock_W', SHOT, {SLIDE: shot(False), TRIGGER: squeeze}), True)
fire_last = finish(*clip('Fire_Glock_Last_W', SHOT, {SLIDE: shot(True), TRIGGER: squeeze}), True)
mont = unreal.load_asset('/Game/BluePrints/Characters/Animation/Reload')
log('section', U.add_montage_section(mont, 'Glock', unreal.load_asset('/Game/BluePrints/Characters/Animation/LyraSet/Aim_Idle'), SECONDS, FINISH), E.save_loaded_asset(mont, False), round(mont.get_play_length(), 2))

# ---------------------------------------------------------------- sounds (SourceAudio/Glock/mix.sh) and HUD picture
def bring(files, path, factory):
    ts = []
    for f in files:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=ROOT + f, destination_path=path, replace_existing=True, automated=True, save=False, factory=factory()).items(): t.set_editor_property(k, v)
        ts.append(t)
    TOOLS.import_asset_tasks(ts)
names = ['Shot_1', 'Shot_2', 'Shot_3', 'Shot_4', 'MagOut', 'Pouch', 'MagIn', 'SlideBack', 'SlideShut', 'SlideOpen']
bring(['SourceAudio/Glock/SW_Glock_%s.wav' % n for n in names], '/Game/Sound/GunShots/Glock', unreal.SoundFactory)
S = {n: unreal.load_asset('/Game/Sound/GunShots/Glock/SW_Glock_' + n) for n in names}
like, handling = unreal.load_asset('/Game/Sound/GunShots/New/SW_Pistol_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
for n, s in S.items():
    for p in ('sound_class_object', 'concurrency_set', 'attenuation_settings', 'priority', 'virtualization_mode'): s.set_editor_property(p, like.get_editor_property(p))
    if n[:4] != 'Shot': s.set_editor_property('attenuation_settings', handling)
    E.save_loaded_asset(s, False)
icon = None
if unreal.Paths.file_exists(ROOT + 'Art/WeaponIcons/T_WeaponIcon_Glock.png'):
    bring(['Art/WeaponIcons/T_WeaponIcon_Glock.png'], '/Game/BluePrints/HUD/WeaponIcons', unreal.TextureFactory)
    icon = unreal.load_asset('/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_Glock')
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS).items(): icon.set_editor_property(k, v)
    E.save_loaded_asset(icon, False)

# ---------------------------------------------------------------- blueprint: a copy of the other pistol, damage and rounds stay as they are
sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib = unreal.SubobjectDataBlueprintFunctionLibrary
handles = sub.k2_gather_subobject_data_for_blueprint(bp)
for h in handles:
    o = lib.get_object(lib.get_data(h))
    if isinstance(o, unreal.SkeletalMeshComponent): o.set_editor_property('skeletal_mesh_asset', mesh); o.set_editor_property('relative_scale3d', V(SIZE, SIZE, SIZE)); o.set_editor_property('override_materials', [])
    elif isinstance(o, unreal.StaticMeshComponent): log('red dot taken off', sub.delete_subobject(handles[0], h, bp))
unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class())
def rkey(t):
    # On the slide the wrist is given for the closed slide and the game moves it along with the real one (it stands open when the magazine was empty)
    w, f, th, o = hand(t); k = unreal.ReloadKey(); s = step(.53, .64, t) if t < LET_GO else 0.
    for a, v in dict(at=t, wrist=w + V(0, s * slide_back(t, False) * SHOWN, 0), fingers=unit(f), thumb=unit(th), open=o, slide=s).items(): k.set_editor_property(a, v)
    return k
def cue(at, name, volume, jolt):
    k = unreal.ReloadCue()
    for a, v in dict(at=at, sound=S.get(name), volume=volume, jolt=jolt).items(): k.set_editor_property(a, v)
    return k
props = dict(
    hud_name='G9', hud_icon=icon, optic_reticle=False, 
    carried_size=SIZE, first_person_aim_distance=32., first_person_aim_fov=74.,     # aimed at arm's length, not in the face
    first_person_sight=V(0, -2.2 * SHOWN, SIGHT * SHOWN), first_person_aim_rotation=unreal.Rotator(roll=0, pitch=0, yaw=0), has_laser=False, laser_spread=.6, aimed_penalty_scale=.35,
    shot_sounds=[S['Shot_%d' % i] for i in (1, 2, 3, 4)], shot_pitch=1., shot_volume=1., slide_open_sound=S['SlideOpen'],
    fire_animation=fire, last_fire_animation=fire_last, reload_motion=load, reload_motion_empty=load_empty,
    reload_hand=[rkey(i / 200.) for i in range(201)],
    reload_cues=[cue(OUT - .01, 'MagOut', .85, 4.), cue(.24, 'Pouch', .6, 0.), cue(SEAT - .04, 'MagIn', 1., 0.), cue(SEAT, None, 0., 14.), cue(PULL, 'SlideBack', .9, 4.), cue(LET_GO + .004, 'SlideShut', 1., 0.), cue(SHUT, None, 0., 12.)])
for k, v in props.items():
    try: c.set_editor_property(k, v)
    except Exception as e: log('NOT SET', k, e)
log('gun saved', E.save_loaded_asset(bp, False), 'damage', c.get_editor_property('damage'), 'rounds', c.get_editor_property('mag_capacity'), 'grip', GW.to_tuple())
