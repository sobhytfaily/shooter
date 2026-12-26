# The sniper rifle's look: the L96A1 of the pack, with a bolt of our own (the model has none), a rail on top and a scope that is a part of its own, so
# another one can take its place. BP_SniperRifle stays the blueprint, so every place on the maps keeps its gun; damage, pace and sounds are untouched.
# Safe to run again. The gun it replaced: Saved/Backups/20261223_sniper/
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_sniper.py -nullrhi     (current C++ editor build)
# Afterwards make_attachments.py and attachment_stats.py; after changing the hold make_holds.py. Everything in gun axes, cm: X left, Y barrel, Z up
import gc, math, os
import unreal
V, E, ML, M, U = unreal.Vector, unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MathLibrary, unreal.ShooterEditorUtils
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); tools = unreal.AssetToolsHelpers.get_asset_tools()
W, PART, SHEETS = '/Game/BluePrints/Weapon/', '/Game/MilitaryPolygon/Models/SM_Wep_Sniper_01_SM_Wep_Sniper_', '/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_'
SKIN = '04'
SIZE, AT = .78, V(0, 1.45, 5.4)                             # 1.20 m long, as the real one; the trigger where the old rifle had it
CUT = -9.6                                                  # behind the grip hole: from here back it is the stock, which other stocks replace
BOLT_Z, LIFT, BACK = 12.75, 58., 8.                         # middle of the bolt, degrees, cm
KNOB = (-4.25, 5.35, 10.7)                                  # AWeapon::GetBoltKnob has the same numbers
bad = 0
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
def copy(src, dst):
    if not E.does_asset_exist(dst): E.duplicate_asset(src, dst)
    return unreal.load_asset(dst)

# ---------------------------------------------------------------- mesh
if not E.does_asset_exist(W + 'Meshes/MI_L96A1'): tools.create_asset('MI_L96A1', W + 'Meshes', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
skin = unreal.load_asset(W + 'Meshes/MI_L96A1')
ML.set_material_instance_parent(skin, unreal.load_asset('/Game/Materials/CharacterMaterials/TeamSkins/M_TeamSkin'))
ML.set_material_instance_texture_parameter_value(skin, 'Sheet', unreal.load_asset(SHEETS + SKIN)); E.save_loaded_asset(skin, False)
def paint(name, grey, rough, metal):                        # bare steel for the bolt, black for the rail. Values are changed in place: a material the game holds must keep its nodes
    p = W + 'Meshes/' + name; m = unreal.load_asset(p) if E.does_asset_exist(p) else tools.create_asset(name, W + 'Meshes', unreal.Material, unreal.MaterialFactoryNew()); K = unreal.MaterialProperty
    def node(what, kind, y):
        n = ML.get_material_property_input_node(m, what)
        if not n: n = ML.create_material_expression(m, kind, -400, y); ML.connect_material_property(n, '', what)
        return n
    node(K.MP_ROUGHNESS, unreal.MaterialExpressionConstant, 150).set_editor_property('r', rough); node(K.MP_METALLIC, unreal.MaterialExpressionConstant, 300).set_editor_property('r', metal)
    node(K.MP_BASE_COLOR, unreal.MaterialExpressionConstant3Vector, 0).set_editor_property('constant', unreal.LinearColor(grey, grey, grey * 1.02, 1))
    ML.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH); ML.recompile_material(m); E.save_loaded_asset(m, False); return m
steel, black = paint('M_L96_Steel', .16, .38, .9), paint('M_L96_Black', .017, .55, .3)
mesh = copy('/Game/MilitaryWeapSilver/Weapons/Sniper_Rifle_A', W + 'Meshes/SK_L96A1')
log('triangles', U.build_weapon_mesh(mesh, [unreal.load_asset(PART + p) for p in ('01', 'Mag_01', 'Trigger_01')], ['Grip_Bone', 'Clip_Bone', 'Trigger_Bone'], unreal.Transform(location=AT, rotation=[0, 0, 0], scale=[SIZE] * 3), skin))

# The stock gets a material of its own, so it can be hidden (split_stocks.py does the same for the other guns)
G, B, Q, P = unreal.GeometryScript_AssetUtils, unreal.GeometryScript_MeshBooleans, unreal.GeometryScript_MeshQueries, unreal.GeometryScript_Materials
d = unreal.DynamicMesh(); G.copy_mesh_from_skeletal_mesh(mesh, d, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
o = unreal.GeometryScriptMeshPlaneSliceOptions(); o.set_editor_property('gap_width', 0.); o.set_editor_property('hole_fill_material_id', 0)
B.apply_mesh_plane_slice(d, unreal.Transform(location=V(0, CUT, 0), rotation=M.make_rot_from_z(V(0, 1, 0))), o); n = across = 0
for i in range(Q.get_num_triangle_i_ds(d)):
    q = Q.get_triangle_positions(d, i); q = [x for x in (q if isinstance(q, tuple) else ()) if isinstance(x, V)]
    if len(q) != 3: continue
    lo, hi = min(p.y for p in q), max(p.y for p in q)        # the front edge of the cheek rest reaches over the cut: it goes with the stock
    if hi <= CUT + .001 or (lo >= CUT - .001 and hi < -9.2 and min(p.z for p in q) > 12.5): P.set_triangle_material_id(d, i, 1, True); n += 1
    elif lo < CUT - .001: across += 1
o = unreal.GeometryScriptCopyMeshToAssetOptions()
for k, v in dict(replace_materials=True, new_materials=[skin, skin], new_material_slot_names=['Gun', 'OwnStock'], enable_recompute_normals=False, enable_recompute_tangents=False).items(): o.set_editor_property(k, v)
log('stock triangles', n, 'across the cut', across); bad += across > 0 or n < 100
G.copy_mesh_to_skeletal_mesh(d, mesh, o, unreal.GeometryScriptMeshWriteLOD()); d = None

def solid(bone, slot, mat, a, b):
    global bad
    if U.add_weapon_solid(mesh, bone, slot, mat, [V(*p) for p in a], [V(*p) for p in b]) < 0: log('NO SOLID', slot); bad += 1
def ring(at, way, r, n=10):                                 # a circle round a point, square to a direction
    k = math.sqrt(sum(x * x for x in way)); w = [x / k for x in way]; s = (0, 0, 1) if abs(w[2]) < .8 else (0, 1, 0)
    a = (w[1] * s[2] - w[2] * s[1], w[2] * s[0] - w[0] * s[2], w[0] * s[1] - w[1] * s[0]); k = math.sqrt(sum(x * x for x in a)); a = [x / k for x in a]
    b = (w[1] * a[2] - w[2] * a[1], w[2] * a[0] - w[0] * a[2], w[0] * a[1] - w[1] * a[0])
    return [tuple(p + r * (math.cos(2 * math.pi * i / n) * x + math.sin(2 * math.pi * i / n) * y) for p, x, y in zip(at, a, b)) for i in range(n)]
def rod(bone, slot, mat, way, *rings):                      # rings: how far along the way, how thick
    for (s, r), (t, q) in zip(rings, rings[1:]): solid(bone, slot, mat, ring([a + s * w for a, w in zip(way[0], way[1])], way[1], r), ring([a + t * w for a, w in zip(way[0], way[1])], way[1], q))
rod('Ammo', 'Bolt', steel, ((0, 0, BOLT_Z), (0, 1, 0)), (1.7, .42), (2.0, .62), (3.1, .62), (3.3, .92), (5.0, .92), (5.1, 1.12), (6.5, 1.12), (6.6, .92), (18.5, .92))
root = (-.8, 5.8, 12.35); way = [a - b for a, b in zip(KNOB, root)]; k = math.sqrt(sum(x * x for x in way)); way = [x / k for x in way]
rod('Ammo', 'Bolt', steel, (root, way), (0, .42), (k - .7, .34))
rod('Ammo', 'Knob', black, (KNOB, way), (-.95, .36), (-.78, .62), (-.40, .88), (.10, .95), (.55, .80), (.86, .45))
# Rail on the receiver: a flat bar with slots, as wide as the scopes' feet
TOP = 11.28 * SIZE + AT.z - .05
bar = [(-.85, TOP), (.85, TOP), (.85, TOP + .42), (-.85, TOP + .42)]; tooth = [(-.85, TOP + .42), (.85, TOP + .42), (1.12, TOP + .62), (.9, TOP + .86), (-.9, TOP + .86), (-1.12, TOP + .62)]
def across_(y, xz): return [(x, y, z) for x, z in xz]
solid('Grip_Bone', 'Rail', black, across_(8.1, bar), across_(24.2, bar))
for i in range(16): solid('Grip_Bone', 'Rail', black, across_(8.1 + i * 1.02, tooth), across_(8.1 + i * 1.02 + .62, tooth))
def sock(name, p, r=None): U.set_mesh_socket(mesh, name, 'Grip_Bone', V(p.y, -p.x, p.z), r or unreal.Rotator(0, 0, 0))
sock('MuzzleFlash', V(0, 88.6, 8.45 * SIZE + AT.z)); sock('AmmoEject', V(-1.6, 14.5, 12.9), unreal.Rotator(pitch=-90., yaw=0., roll=0.))
log('slots', [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None) for s in mesh.materials], 'mesh', E.save_loaded_asset(mesh, False))

# ---------------------------------------------------------------- the bolt after a shot: lifted, pulled, pushed home, lowered. The hand follows by itself (FirstPersonRigComponent), which has the times too
FPS, SECONDS = 30, 1.2
def ease(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * (3 - 2 * x)
clip = copy(W + 'Animations/Fire_Sniper_Silent_W', W + 'Animations/Fire_L96A1_W')
bones = unreal.SkeletonModifier(); bones.set_skeletal_mesh(mesh); rest = {b: bones.get_bone_transform(b, True) for b in ('Root_Bone1', 'Grip_Bone', 'Ammo', 'Slide_Bone', 'Trigger_Bone')}
one = V(1, 1, 1)
def moved(back, lift):
    turn = unreal.Transform(V(), M.rotator_from_axis_and_angle(V(0, 1, 0), lift), one)
    about = M.compose_transforms(M.compose_transforms(unreal.Transform(V(0, 0, -BOLT_Z), unreal.Rotator(), one), turn), unreal.Transform(V(0, -back, BOLT_Z), unreal.Rotator(), one))
    return M.make_relative_transform(M.compose_transforms(rest['Ammo'], about), rest['Root_Bone1'])
def pressed(t):                                             # the trigger goes back about a centimetre's third and comes home
    k = ease(0., .03, t) * (1 - ease(.10, .24, t))
    return M.make_relative_transform(M.compose_transforms(rest['Trigger_Bone'], unreal.Transform(V(0, -.35 * k, 0), unreal.Rotator(), one)), rest['Grip_Bone'])
frames = int(round(FPS * SECONDS)); keys = {'Ammo': [], 'Trigger_Bone': [], 'Slide_Bone': []}
for i in range(frames + 1):
    t = i / float(FPS)
    keys['Ammo'].append(moved(BACK * ease(.57, .73, t) * (1 - ease(.81, .96, t)), LIFT * ease(.45, .56, t) * (1 - ease(.97, 1.08, t))))
    keys['Trigger_Bone'].append(pressed(t)); keys['Slide_Bone'].append(M.make_relative_transform(rest['Slide_Bone'], rest['Grip_Bone']))
c = clip.get_editor_property('controller'); c.open_bracket('Bolt'); c.set_frame_rate(unreal.FrameRate(FPS, 1)); c.set_number_of_frames(unreal.FrameNumber(frames))
for bone, k in keys.items(): log(bone, c.set_bone_track_keys(bone, [x.translation for x in k], [x.rotation for x in k], [x.scale3d for x in k]))
c.close_bracket(); log('clip', clip.get_play_length(), E.save_loaded_asset(clip, False))

# ---------------------------------------------------------------- HUD picture (Art/WeaponIcons, not in the repository)
png = ROOT + 'Art/WeaponIcons/T_WeaponIcon_Sniper.png'
if os.path.exists(png):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=png, destination_path='/Game/BluePrints/HUD/WeaponIcons', replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
    tools.import_asset_tasks([t]); icon = unreal.load_asset('/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_Sniper')
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS).items(): icon.set_editor_property(k, v)
    log('icon', E.save_loaded_asset(icon, False))

# ---------------------------------------------------------------- the scope it comes with: a part of its own (component Sight), taken away when another one goes on
SCOPE, SCOPE_SIZE, SCOPE_AT = 'Scope_05', .85, V(0, 17.9, TOP + .95)      # its feet hold the rail
sc = copy('/Game/MilitaryPolygon/Models/SM_Wep_Mod_%s_SM_Wep_Mod_%s' % (SCOPE, SCOPE), W + 'Attachments/Models/SM_L96_Scope'); dark = unreal.load_asset(W + 'Attachments/MI_Attachment')
for i in range(len(sc.static_materials)): sc.set_material(i, dark)
E.save_loaded_asset(sc, False)
bp = unreal.load_asset(W + 'BP_SniperRifle'); sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); L = unreal.SubobjectDataBlueprintFunctionLibrary
def objects(): return [(h, L.get_object(L.get_data(h))) for h in sub.k2_gather_subobject_data_for_blueprint(bp)]
hs = objects(); gunpart = next(h for h, x in hs if isinstance(x, unreal.SkeletalMeshComponent)); body = next(x for h, x in hs if isinstance(x, unreal.SkeletalMeshComponent))
body.set_editor_property('skeletal_mesh_asset', mesh); body.set_editor_property('override_materials', [])      # the old rifle's paint was laid over the mesh
if not any(isinstance(x, unreal.StaticMeshComponent) and str(x.get_name()).startswith('Sight') for _, x in hs):
    h, why = sub.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=gunpart, new_class=unreal.StaticMeshComponent, blueprint_context=bp)); sub.rename_subobject(h, 'Sight'); log('sight added', why)
for h, x in objects():
    if isinstance(x, unreal.StaticMeshComponent):
        for k, v in dict(static_mesh=sc, relative_location=SCOPE_AT, relative_rotation=unreal.Rotator(), relative_scale3d=V(*[SCOPE_SIZE] * 3)).items(): x.set_editor_property(k, v)
        x.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); log('sight', x.get_name())
unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class())
EYE = (SCOPE_AT.z + 6.3 * SCOPE_SIZE) * .954                # the middle of its tube; in the hands everything is .954 as big
F = unreal.Vector4
HOLD = dict(first_person_sight=V(0, -5.8, EYE), first_person_grip_wrist=V(7.3, 29.0, 5.3), first_person_grip_fingers=V(-.8, .5, .05), first_person_grip_thumb_side=V(.55, .75, .35), first_person_finger_fit=F(0, 0, 0, 0),
    left_hand_offset=V(4.4, -2., -1.8), left_hand_rotation=unreal.Rotator(pitch=-28.3, yaw=159.6, roll=111.2), left_finger_curl=F(-9.5, -20.9, 46.7, 31.5), fire_animation=clip)
for k, v in HOLD.items(): c.set_editor_property(k, v)
log('blueprint', E.save_loaded_asset(bp, False), [(k, c.get_editor_property(k)) for k in ('damage', 'head_shot_damage', 'fire_delay', 'mag_capacity')], 'eye', round(EYE, 2), 'rail', round(TOP + .86, 2))
log('DONE, problems:', bad)
mesh = body = skin = steel = black = clip = bones = sc = dark = bp = c = hs = icon = x = h = gunpart = sub = None; gc.collect()
