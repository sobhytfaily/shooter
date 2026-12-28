# The light machine gun: mesh, sight, foregrip, holds, sounds and its belt reload. Safe to run again; BP_LMG must exist (a copy of BP_AK).
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_lmg.py -nullrhi     (current C++ editor build)
# Everything in gun axes, cm: X left, Y barrel, Z up. Times are shares of the reload.
import math
import unreal

V, M, E = unreal.Vector, unreal.MathLibrary, unreal.EditorAssetLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
W, MP = '/Game/BluePrints/Weapon/', '/Game/MilitaryPolygon/Models/'
PART = MP + 'SM_Wep_MachineGun_USA_01_SM_Wep_MachineGun_USA_'
SECONDS, FPS = 4.8, 60
def log(*a): unreal.log_warning('[LMG] ' + ' '.join(str(x) for x in a))
def step(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * x * (10 + x * (6 * x - 15))   # starts and stops like a hand does
def rush(a, b, t, power=2.4): return min(1., max(0., (t - a) / (b - a))) ** power

# ---------------------------------------------------------------- mesh: body, box, belt, cover and handle each on a bone of their own
BELT, LID, BOX, HANDLE = 'Trigger_Bone', 'Ammo', 'Clip_Bone', 'Slide_Bone'
parts = ['01', 'Stock_01', 'Handle_01', 'Trigger_01', 'Top_01', 'Mag_01', 'Belt_01', 'Slide_01']
bones = ['Grip_Bone'] * 4 + [LID, BOX, BELT, HANDLE]
skin = unreal.load_asset(W + 'Meshes/MI_LMG')
# splinter, multicam, digital or tan: the pack's plain sheet with our own pattern on its painted panels (Art/Weapons, not in the repository)
CAMO = 'digital'
import shutil
shutil.copyfile(ROOT + 'Art/Weapons/T_LMG_Camo_%s.png' % CAMO, ROOT + 'Saved/T_LMG_Camo.png')
t = unreal.AssetImportTask()
for k, v in dict(filename=ROOT + 'Saved/T_LMG_Camo.png', destination_path=W + 'Meshes', replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
camo, sheet = unreal.load_asset(W + 'Meshes/T_LMG_Camo'), unreal.load_asset('/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_07')
for k in ('compression_settings', 'mip_gen_settings', 'filter', 'lod_group', 'srgb', 'address_x', 'address_y'): camo.set_editor_property(k, sheet.get_editor_property(k))
E.save_loaded_asset(camo, False)
unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(skin, 'Sheet', camo)
E.save_loaded_asset(skin, False)
mesh = unreal.load_asset(W + 'Meshes/SK_LMG')
U = unreal.ShooterEditorUtils
log('triangles', U.build_weapon_mesh(mesh, [unreal.load_asset(PART + p) for p in parts], bones, unreal.Transform(location=[0, 2.4, 3.2], rotation=[0, 0, 0], scale=[.88, .88, .88]), skin))
U.set_mesh_socket(mesh, 'MuzzleFlash', 'Grip_Bone', V(77.2, 0, 15.2), unreal.Rotator(0, 0, 0))
# With the scope on, the front post would stand in its picture
log('front post off:', len(U.mesh_polygons_in_tube(mesh, 0., 19.6, 3.1, 46., 54., True)))
# The charging handle is a little longer than the pack's: two fingers have room on it, and it stays in sight next to the hand
log('handle longer:', U.move_points(mesh, V(-6.2, 18.3, 11), V(-4, 20.2, 13), V(-2, 0, 0)))
slot = mesh.materials[0]; slot.material_interface = skin; mesh.set_editor_property('materials', [slot])
E.save_loaded_asset(mesh, False)

# ---------------------------------------------------------------- what moves when
HINGE = V(0, 18.5, 15.5)
def ring(t, since, size, speed, fade): u = t - since; return size * math.exp(-fade * u) * math.sin(2 * math.pi * speed * u) if u > 0 else 0.   # swings out
def lid(t):
    up = 58. * step(.092, .182, t) + ring(t, .172, 5.5, 9., 26.)
    down = rush(.79, .822, t)
    return up * (1 - down) + (abs(ring(t, .822, 3.2, 22., 70.)) if t > .822 else 0.)
AWAY = V(15, -17, -40)
def box(t):
    if t < .435:
        a, b = step(.262, .305, t), step(.295, .40, t)
        return V(1.5, 0, -7) * a * (1 - b) + AWAY * b
    a, b = step(.45, .570, t), rush(.572, .598, t, 1.8)
    feel = V(math.sin(t * 95) * .5, math.sin(t * 70) * .4, 0) * step(.52, .56, t) * (1 - b)   # looks for the edge
    return (AWAY * (1 - a) + V(1.5, .5, -7) * a) * (1 - b) + feel + V(0, 0, ring(t, .598, .7, 14., 60.) + ring(t, .632, .5, 16., 60.))
def fold(t):
    if t < .42: return 60. * step(.268, .33, t) + ring(t, .29, 16., 8., 12.)   # comes out of the gun and hangs
    swing = 13. * math.sin(t * 62.) * step(.44, .50, t) * (1 - step(.60, .69, t)) + ring(t, .598, 14., 11., 22.) * (1 - step(.66, .70, t))
    return 105. * (1 - step(.695, .768, t)) + swing + 5. * math.sin(math.pi * step(.735, .775, t))
FOLD_AT = V(6.9, 14, 5.3)
def handle(t): return 7. * step(.880, .915, t) * (1 - rush(.924, .9375, t, 1.5))

def about(point, axis, degrees):
    r = M.rotator_from_axis_and_angle(axis, degrees)
    one = V(1, 1, 1)
    return M.compose_transforms(M.compose_transforms(unreal.Transform(point * -1., unreal.Rotator(), one), unreal.Transform(V(), r, one)), unreal.Transform(point, unreal.Rotator(), one))
def shift(v): return unreal.Transform(v, unreal.Rotator(), V(1, 1, 1))
def lid_way(t): return about(HINGE, V(1, 0, 0), -lid(t))
def box_way(t):
    far = box(t).length() / AWAY.length()
    return M.compose_transforms(about(V(1, 14, 7), V(0, 1, 0), 22. * far), shift(box(t)))
def belt_way(t): return M.compose_transforms(about(FOLD_AT, V(0, 1, 0), fold(t)), box_way(t))

# ---------------------------------------------------------------- the left hand: holds on to things, so it is worked out from them
def unit(v): return v * (1. / max(v.length(), 1e-6))
def hold(point, fingers, thumb):
    """Wrist of a hand closed round this point"""
    a = M.make_rot_from_xy(fingers, thumb)
    return point - M.get_forward_vector(a) * 8.2 + M.get_up_vector(a) * 2.9
GRIP_F, GRIP_T = V(-.58, .8, .14), V(.05, -.12, 1.)
GRIP_AT = V(0, 28.5, .5)
def at_grip(t): return hold(GRIP_AT, GRIP_F, GRIP_T), GRIP_F, GRIP_T, 0.
def at_lid(t):
    way = lid_way(t); p = M.transform_location(way, V(2.6, 1.5, 16.8))
    f, th = V(-.80, .18, -.35), V(.05, -.95, .30)
    return hold(p, M.transform_direction(way, f), M.transform_direction(way, th)), M.transform_direction(way, f), M.transform_direction(way, th), 14.
def at_box(t):
    f, th = V(-.40, .88, .10 + .10 * math.sin(t * 40)), V(.15 + .10 * math.sin(t * 31), .0, 1.)
    way = box_way(t); return hold(M.transform_location(way, V(6.8, 14.5, .5)), f, th), f, th, 10.
def at_tap(t):
    """Under the box: down a little and a slap that seats it"""
    f, th = V(-.72, .55, .30), V(-.25, -.60, .30); low = 5.5 * (1 - rush(.618, .632, t, 1.6)) + 1.5 * step(.634, .645, t)
    return V(6.5, 9.5, -7.2 - low), f, th, 34.
def at_belt(t):
    p = M.transform_location(belt_way(t), V(1.2, 14., 14.6)); f, th = V(-.72, .30, -.45), V(-.25, -.80, .45)
    return hold(p, f, th) + V(0, 0, .8), f, th, 6.
def on_lid(t):
    way = lid_way(t); p = M.transform_location(way, V(1.5, -1.5, 20.5)); f, th = V(-.80, .45, -.25), V(-.40, -.85, .15)
    return p - unit(f) * 9. + V(0, 0, 2.5), f, th, 30.
# place, from when it is there, till when it stays
STAYS = [(at_grip, 0., .006), (at_lid, .086, .188), (at_box, .252, .600), (at_tap, .617, .640), (at_belt, .688, .775), (on_lid, .797, .842), (at_grip, .912, 1.)]
def hand(t):
    for i, (where, a, b) in enumerate(STAYS):
        if a <= t <= b: return where(t)
        if i + 1 < len(STAYS) and b < t < STAYS[i + 1][1]:
            to, c = STAYS[i + 1][0], STAYS[i + 1][1]; k = step(b, c, t); p, q = where(t), to(t); arc = math.sin(math.pi * k)
            return p[0] + (q[0] - p[0]) * k + V(3.2, 1.5, .3) * arc, unit(p[1] + (q[1] - p[1]) * k), unit(p[2] + (q[2] - p[2]) * k), p[3] + (q[3] - p[3]) * k + 20. * arc
    return at_grip(t)

# ---------------------------------------------------------------- clips for the gun's own bones
sk = unreal.SkeletonModifier(); sk.set_skeletal_mesh(mesh)
rest = {b: sk.get_bone_transform(b, True) for b in ('Root_Bone1', 'Grip_Bone', BOX, HANDLE, BELT, LID)}
parent = {BOX: 'Grip_Bone', HANDLE: 'Grip_Bone', BELT: 'Grip_Bone', LID: 'Root_Bone1'}
def key(bone, way): return M.make_relative_transform(M.compose_transforms(rest[bone], way), rest[parent[bone]])
def clip(name, seconds, fps, ways):
    path = W + 'Animations/' + name
    if not E.does_asset_exist(path): E.duplicate_asset(W + 'Animations/Fire_AR_Silent_W', path)
    c = unreal.load_asset(path); k = c.get_editor_property('controller'); n = int(round(seconds * fps))
    k.open_bracket(name); k.set_frame_rate(unreal.FrameRate(fps, 1)); k.set_number_of_frames(unreal.FrameNumber(n))
    ok = []
    for bone, way in ways.items():
        ks = [key(bone, way(i / float(n))) for i in range(n + 1)]
        ok.append(k.set_bone_track_keys(bone, [x.translation for x in ks], [x.rotation for x in ks], [x.scale3d for x in ks]))
    k.close_bracket(); log(name, round(c.get_play_length(), 3), ok, E.save_loaded_asset(c, False)); return c
reload_clip = clip('Reload_LMG_W', SECONDS, FPS, {BOX: box_way, BELT: belt_way, LID: lid_way, HANDLE: lambda t: shift(V(0, -handle(t), 0))})
if unreal.AnimationLibrary.get_animation_notify_events(reload_clip):
    unreal.AnimationLibrary.remove_all_animation_notify_tracks(reload_clip); E.save_loaded_asset(reload_clip, False)   # the copied shot's flash
# Each shot pulls the belt one round further and rattles the cover
def pull(t): return math.sin(math.pi * min(1., t * 1.5)) if t < .67 else 0.
fire_clip = clip('Fire_LMG_W', .1, FPS, {BOX: lambda t: shift(V(0, 0, -.25 * pull(t))), BELT: lambda t: shift(V(-.8 * pull(t), 0, .75 * pull(t))), LID: lambda t: about(HINGE, V(1, 0, 0), -.7 * pull(t)), HANDLE: lambda t: shift(V())})

# ---------------------------------------------------------------- the soldier: the gun stays up, only the left hand works
mont = unreal.load_asset('/Game/BluePrints/Characters/Animation/Reload')
log('section', U.add_montage_section(mont, 'LMG', unreal.load_asset('/Game/BluePrints/Characters/Animation/LyraSet/Aim_Idle'), SECONDS, SECONDS * .97), E.save_loaded_asset(mont, False), round(mont.get_play_length(), 2))

# ---------------------------------------------------------------- sounds (SourceAudio/LMG/mix.sh)
names = ['Shot_1', 'Shot_2', 'Shot_3', 'Shot_4', 'Tail', 'CoverOpen', 'BoxOut', 'BeltRattle', 'BoxIn', 'BeltIn', 'CoverShut', 'Charge']
tasks = []
for n in names:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=ROOT + 'SourceAudio/LMG/SW_LMG_%s.wav' % n, destination_path='/Game/Sound/GunShots/LMG', replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
S = {n: unreal.load_asset('/Game/Sound/GunShots/LMG/SW_LMG_' + n) for n in names}
like = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot')
handling = unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
for n, s in S.items():
    for p in ('sound_class_object', 'concurrency_set', 'attenuation_settings', 'priority', 'virtualization_mode'):
        try: s.set_editor_property(p, like.get_editor_property(p))
        except Exception as e: log(n, p, e)
    if n[:4] not in ('Shot', 'Tail'): s.set_editor_property('attenuation_settings', handling)
    E.save_loaded_asset(s, False)
log('sounds', {n: bool(s) for n, s in S.items()})

# ---------------------------------------------------------------- HUD icon
t = unreal.AssetImportTask()
for k, v in dict(filename=ROOT + 'Art/WeaponIcons/T_WeaponIcon_LMG.png', destination_path='/Game/BluePrints/HUD/WeaponIcons', replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
icon = unreal.load_asset('/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_LMG')
for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS).items(): icon.set_editor_property(k, v)
E.save_loaded_asset(icon, False)

# ---------------------------------------------------------------- blueprint
bp = unreal.load_asset(W + 'BP_LMG')
SIGHT, SIGHT_AT, SIZE = MP + 'SM_Wep_Mod_Scope_13_SM_Wep_Mod_Scope_13', V(0, 9, 17.2), .9
sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib = unreal.SubobjectDataBlueprintFunctionLibrary
for h in sub.k2_gather_subobject_data_for_blueprint(bp):
    o = lib.get_object(lib.get_data(h))
    if isinstance(o, unreal.SkeletalMeshComponent): log('paint pinned on the gun', [m.get_name() if m else None for m in o.get_editor_property('override_materials')]); o.set_editor_property('override_materials', [skin])
    if not isinstance(o, unreal.StaticMeshComponent) or not o.static_mesh: continue
    if 'ForeGrip' in o.static_mesh.get_name(): at, size = V(0, 28.5, 6.1), .86
    else: at, size = SIGHT_AT, SIZE; o.set_static_mesh(unreal.load_asset(SIGHT)); o.set_editor_property('component_tags', ['Cover'])
    o.set_editor_property('relative_location', at); o.set_editor_property('relative_scale3d', V(size, size, size)); o.set_editor_property('override_materials', [skin])
unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class())
def rkey(t):
    w, f, th, o = hand(t); k = unreal.ReloadKey()
    for a, v in dict(at=t, wrist=w, fingers=unit(f), thumb=unit(th), open=o).items(): k.set_editor_property(a, v)
    return k
def cue(at, name, volume, jolt):
    k = unreal.ReloadCue()
    for a, v in dict(at=at, sound=S[name], volume=volume, jolt=jolt).items(): k.set_editor_property(a, v)
    return k
props = dict(
    left_thumb=V(-.45, .88, -.15),   # round the front grip, not up through the gun
    hud_icon=icon, hud_name='LMG', weapon_type=unreal.WeaponType.EWT_LMG,
    # fighting
    damage=24., head_shot_damage=44., fire_delay=.092, mag_capacity=100, ammo=100, carry_speed=.86, reload_speed=1.,
    recoil_up_deg=.62, recoil_side_deg=.42, recoil_return=0., recoil_climb_shots=12, first_person_recoil=1.15,
    bloom_per_shot_deg=.21, bloom_max_deg=4.8, bloom_recovery_deg_per_sec=9., bloom_recovery_delay=.18, aimed_penalty_scale=.28,
    # sight: twice the zoom of the rifles' red dots (58 degrees)
    zoomed_fov=2 * math.degrees(math.atan(math.tan(math.radians(29)) / 2)), zoom_interp_speed=15., shoulder_zoom_fov=58., first_person_sight=V(0, 0, SIGHT_AT.z + 5.05 * SIZE),
    # looked at from further off with a long lens: the far end of the tube, which frames the picture, is then nearly as wide as the near one
    first_person_aim_distance=26., first_person_aim_fov=13., optic_opening=1.93, optic_back=SIGHT_AT.y + 10.6 * SIZE, optic_label='2x',
    # sound and reload
    shot_sounds=[S['Shot_%d' % i] for i in (1, 2, 3, 4)], shot_pitch=1., shot_volume=1., burst_tail=S['Tail'], fire_animation=fire_clip, reload_motion=reload_clip,
    reload_hand=[rkey(i / 240.) for i in range(241)],
    reload_cues=[cue(.098, 'CoverOpen', .8, 6.), cue(.262, 'BoxOut', .85, 8.), cue(.47, 'BeltRattle', .55, 0.), cue(.586, 'BoxIn', 1., -9.), cue(.628, 'BoxOut', .6, 9.), cue(.70, 'BeltIn', .7, 3.), cue(.752, 'BeltRattle', .3, 0.), cue(.815, 'CoverShut', 1., 13.), cue(.876, 'Charge', .95, 6.), cue(.9375, 'BoxIn', 0., 10.)],
)
for k, v in props.items():
    try: c.set_editor_property(k, v)
    except Exception as e: log('NOT SET', k, e)
log('gun saved', E.save_loaded_asset(bp, False), 'zoom', round(c.get_editor_property('zoomed_fov'), 1), 'keys', len(c.get_editor_property('reload_hand')))
log('lid goes up', [round(x, 1) for x in M.transform_location(lid_way(.4), V(0, -8, 18)).to_tuple()], 'belt end folded', [round(x, 1) for x in M.transform_location(belt_way(.65), V(.5, 14, 14.9)).to_tuple()])
