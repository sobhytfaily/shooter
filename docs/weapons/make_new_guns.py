# The Desert Eagle and the Dragunov (2026-12-28): blueprints out of the pistol's and the AK's, their moving parts and their values.
# Models: Renovated/SK_DesertEagle, SK_Dragunov, SM_Dragunov_Scope. Safe to run again. Everything in gun axes, cm: X left, Y barrel, Z up
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_new_guns.py -nullrhi     (current C++ editor build)
# Afterwards: hands (make_holds.py, HandShapes.inl, InspectMoves.inl), make_attachments.py + attachment_stats.py, set_reload_cues.py, make_new_guns.py again for the sounds
import math, unreal
V, M, E, L = unreal.Vector, unreal.MathLibrary, unreal.EditorAssetLibrary, unreal.AnimationLibrary
W, R, ICONS = '/Game/BluePrints/Weapon/', '/Game/BluePrints/Weapon/Renovated/', '/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_'
U = unreal.ShooterEditorUtils
sub, lib = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
def copy(src, dst):
    if not E.does_asset_exist(dst): E.duplicate_asset(src, dst)
    return unreal.load_asset(dst)
def there(path): return unreal.load_asset(path) if E.does_asset_exist(path) else None
def one(p=V(), r=None): return unreal.Transform(p, r or unreal.Rotator(), V(1, 1, 1))
def about(point, axis, degrees): return M.compose_transforms(M.compose_transforms(one(point * -1.), one(V(), M.rotator_from_axis_and_angle(axis, degrees))), one(point))
def step(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * (3 - 2 * x)
def rush(a, b, t, p=1.6): return min(1., max(0., (t - a) / (b - a))) ** p
def ring(t, since, size, speed, fade): u = t - since; return size * math.exp(-fade * u) * math.sin(2 * math.pi * speed * u) if u > 0 else 0.

# ---------------------------------------------------------------- clips
FPS = 60                                                    # a clip lasts a whole number of thirtieths, or the editor stops while packing it
def clip(mesh, like, name, seconds, ways):
    k = unreal.SkeletonModifier(); k.set_skeletal_mesh(mesh); base = k.get_bone_transform('Grip_Bone', True)
    c = copy(W + 'Animations/' + like, W + 'Animations/' + name); s = c.get_editor_property('controller'); n = int(round(seconds * FPS)); ok = []
    s.open_bracket(name); s.set_frame_rate(unreal.FrameRate(FPS, 1)); s.set_number_of_frames(unreal.FrameNumber(n))
    for bone, way in ways.items():
        rest = k.get_bone_transform(bone, True); q = [M.make_relative_transform(M.compose_transforms(rest, way(i * seconds / n)), base) for i in range(n + 1)]
        ok.append(s.set_bone_track_keys(bone, [x.translation for x in q], [x.rotation for x in q], [V(1, 1, 1)] * (n + 1)))
    s.close_bracket(); log(name, round(c.get_play_length(), 3), ok, E.save_loaded_asset(c, False)); return c

def eagle_clips(mesh):
    # A heavy slide: slower than the other pistols', and it slams home. The hammer falls, and the slide going back cocks it again
    BACK, OPEN = 7.4, 7.0
    def slide(last):
        def way(t):
            out = min(1., t / .042) ** .85
            if last: return one(V(0, -(BACK * out if t < .042 else BACK + (OPEN - BACK) * step(.042, .08, t) + ring(t, .08, .25, 26., 45.)), 0))
            return one(V(0, -(BACK * out * (1 - rush(.056, .128, t, 1.7)) + max(0., ring(t, .128, .30, 30., 50.))), 0))
        return way
    def hammer(t): return about(V(0, -1.83, 8.16), V(1, 0, 0), -46. * (1 - step(.012, .034, t)) if t > .0005 else 0.)
    def squeeze(t): return one(V(0, -.8 * step(0, .02, t) * (1 - step(.13, .24, t)), 0))
    return [clip(mesh, 'Fire_Pistol_Silent_W', n, .3, dict(Slide_Bone=slide(l), Hammer_Bone=hammer, Trigger_Bone=squeeze)) for n, l in (('Fire_Deagle_W', False), ('Fire_Deagle_Last_W', True))]

def dragunov_clips(mesh):
    BACK, OPEN = 7.2, 6.6
    def bolt(last):
        def way(t):
            out = min(1., t / .036) ** .9
            if last: return one(V(0, -(BACK * out if t < .036 else BACK + (OPEN - BACK) * step(.036, .065, t) + ring(t, .065, .2, 28., 45.)), 0))
            return one(V(0, -(BACK * out * (1 - rush(.046, .108, t, 1.5)) + max(0., ring(t, .108, .22, 32., 50.))), 0))
        return way
    def squeeze(t): return about(V(0, 7.45, 6.86), V(1, 0, 0), 20. * step(0, .02, t) * (1 - step(.12, .22, t)))
    return [clip(mesh, 'Fire_AR_Silent_W', n, .3, dict(Slide_Bone=bolt(l), Trigger_Bone=squeeze)) for n, l in (('Fire_Dragunov_W', False), ('Fire_Dragunov_Last_W', True))]

# ---------------------------------------------------------------- blueprints
def objects(bp): return [(h, lib.get_object(lib.get_data(h))) for h in sub.k2_gather_subobject_data_for_blueprint(bp)]
def build(name, like, mesh, size, scope=None):
    fresh = not E.does_asset_exist(W + name); bp = copy(W + like, W + name); seen = set()
    if fresh:                                    # what hangs on the other gun is not for this one: make_attachments.py puts its own on
        c = unreal.get_default_object(bp.generated_class()); c.set_editor_property('bare', []); c.set_editor_property('mounts', [])
    for h, o in objects(bp):
        if not o or o.get_path_name() in seen: continue
        seen.add(o.get_path_name())
        if isinstance(o, unreal.SkeletalMeshComponent):
            gunpart = h; o.set_editor_property('skeletal_mesh_asset', mesh); o.set_editor_property('override_materials', []); o.set_editor_property('relative_scale3d', V(size, size, size))
        elif isinstance(o, unreal.StaticMeshComponent) and not (scope and o.get_name().startswith('Sight')): log(name, 'taken off', o.get_name(), sub.delete_subobject(objects(bp)[0][0], h, bp))
    if scope:                                    # its name has to begin with Sight: that is the part another scope takes the place of
        if not any(isinstance(o, unreal.StaticMeshComponent) and o.get_name().startswith('Sight') for _, o in objects(bp)):
            h, why = sub.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=gunpart, new_class=unreal.StaticMeshComponent, blueprint_context=bp)); sub.rename_subobject(h, 'Sight'); log(name, 'scope added', why)
        for h, o in objects(bp):
            if isinstance(o, unreal.StaticMeshComponent):
                for k, v in dict(static_mesh=scope[0], relative_location=scope[1], relative_rotation=unreal.Rotator(), relative_scale3d=V(1, 1, 1)).items(): o.set_editor_property(k, v)
                o.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); log(name, 'scope', o.get_name())
    unreal.BlueprintEditorLibrary.compile_blueprint(bp); return bp, unreal.get_default_object(bp.generated_class())
def put(name, bp, c, values):
    for k, v in values.items():
        try: c.set_editor_property(k, v)
        except Exception as e: log(name, 'NOT SET', k, str(e)[:160])
    log(name, 'saved', E.save_loaded_asset(bp, False), 'type', c.get_editor_property('weapon_type'), 'damage', c.get_editor_property('damage'), 'rounds', c.get_editor_property('mag_capacity'))
def sock(mesh, name, p, r=None): U.set_mesh_socket(mesh, name, 'Grip_Bone', V(p[1], -p[0], p[2]), r or unreal.Rotator(0, 0, 0))

def shots(v): return [s for s in (there('/Game/Sound/Guns/SW_%s_Shot_%d' % (v, i)) for i in range(1, 5)) if s]      # docs/sound/make_two_guns.py
eagle, svd, glass = [unreal.load_asset(R + n) for n in ('SK_DesertEagle', 'SK_Dragunov', 'SM_Dragunov_Scope')]
fire, last = eagle_clips(eagle)
S = .792; H = S * .95                                       # in the hands everything is drawn at .95 on top
bp, c = build('BP_DesertEagle', 'BP_Pistol', eagle, .88)    # lying about it is a little bigger, as the other pistols
put('BP_DesertEagle', bp, c, dict(voice='Deagle', shot_sounds=shots('Deagle'), slide_open_sound=there('/Game/Sound/Hands/SW_Open_Deagle_1'), shot_volume=1.12, shot_pitch=1., hud_name='DESERT EAGLE', hud_icon=there(ICONS + 'DesertEagle'), optic_reticle=False,
    ammo=7, mag_capacity=7, damage=55., head_shot_damage=110., fire_delay=.30, use_damage_falloff=True, min_damage_distance=1500., max_damage_distance=4000., min_damage_multiplier=.62,
    hip_fire_sphere_radius=24., recoil_up_deg=4.4, recoil_side_deg=.9, recoil_return=.45, bloom_per_shot_deg=2.2, bloom_max_deg=5.5, bloom_recovery_deg_per_sec=8., bloom_recovery_delay=.2,
    first_person_recoil=2.3, carry_speed=.97, reload_speed=1.,
    carried_size=S, first_person_sight=V(0, -.37 * H, 13.616 * H), first_person_aim_distance=30., first_person_aim_fov=73.,
    hud_mag_size=unreal.Vector2D(38., 92.), fire_animation=fire, last_fire_animation=last))
fire, last = dragunov_clips(svd)
S = .9; H = S * .95
bp, c = build('BP_Dragunov', 'BP_AK', svd, S, (glass, V(0, 9.93, 16.67)))      # as big lying about as in the hands: a long rifle
put('BP_Dragunov', bp, c, dict(voice='Dragunov', shot_sounds=shots('Dragunov'), slide_open_sound=there('/Game/Sound/Hands/SW_Open_Dragunov_1'), shot_volume=1.05, shot_pitch=1., hud_name='DRAGUNOV', hud_icon=there(ICONS + 'Dragunov'), hud_mag_picture=there('/Game/BluePrints/HUD/WeaponIcons/T_Mag_Dragunov'), weapon_type=unreal.WeaponType.EWT_MARKSMAN, automatic=False,
    ammo=10, mag_capacity=10, damage=45., head_shot_damage=75., fire_delay=.36, use_damage_falloff=False,
    hip_fire_sphere_radius=48., move_spread_deg=3.4, aimed_penalty_scale=.3, first_person_recoil=2.1, carry_speed=.95, inspect_magazine=False,
    recoil_up_deg=-1., recoil_side_deg=-1., recoil_return=-1., bloom_per_shot_deg=-1., bloom_max_deg=-1., bloom_recovery_deg_per_sec=-1., bloom_recovery_delay=-1.,
    carried_size=S, first_person_hip_offset=V(37, 11.5, -23.5), through_scope=True, optic_reticle=False, reticle='LongPSO', reticle_tone=unreal.LinearColor(1., .05, .02, 1.), scope_times=[4],
    first_person_sight=V(0, -6.75 * H, 20.81 * H), first_person_aim_distance=12., first_person_aim_fov=38.4, zoomed_fov=15., shoulder_zoom_fov=0., zoom_interp_speed=14.,
    scope_in_sound=unreal.load_asset('/Game/MilitaryWeapSilver/Sound/SniperRifle/Cues/SniperRifle_ZoomIn_Cue'), scope_out_sound=unreal.load_asset('/Game/MilitaryWeapSilver/Sound/SniperRifle/Cues/SniperRifle_ZoomOut_Cue'),
    left_hand_offset=V(-1.2, 9., 2.7), hud_mag_size=unreal.Vector2D(52., 84.), hud_mag_lean=-6., hud_mag_bend=-14., fire_animation=fire, last_fire_animation=last))
