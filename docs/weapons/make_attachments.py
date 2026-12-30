# Everything that can be put on a gun: own copies of the pack's parts with a real material, one DA_... asset for each with what it does, its sounds,
# and on every gun the places where it goes. What and where stands in attachments.js next to this, our own models in own_models.json. Changes no gun's own look or numbers. Safe to run again.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_attachments.py -nullrhi     (current C++ editor build)
# Sounds first: SourceAudio/Pro/quiet.py. How it works: docs/systems/attachments.md
import glob, hashlib, json, math, os
import unreal
V, E, ML, LIB = unreal.Vector, unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MathLibrary
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); tools = unreal.AssetToolsHelpers.get_asset_tools()
W, OUT, MP, SND = '/Game/BluePrints/Weapon/', '/Game/BluePrints/Weapon/Attachments/', '/Game/MilitaryPolygon/Models/', '/Game/Sound/Pro'
SHEETS = '/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
T = json.loads(open(ROOT + 'docs/weapons/attachments.js', encoding='utf-8').read().split('module.exports =', 1)[1]); ITEMS, SETS, GUNS = T['items'], T['sets'], T['guns']
bad = 0

# ---------------------------------------------------------------- sounds
SRC = ROOT + 'SourceAudio/Pro/out/'; files = [f.replace('\\', '/') for k in ('Quiet', 'Attach', 'Laser', 'Light_O') for f in sorted(glob.glob(SRC + 'SW_%s_*.wav' % k))]
name = lambda f: os.path.basename(f)[:-4]
def when(n): p = ROOT + 'Content' + SND[5:] + '/' + n + '.uasset'; return os.path.getmtime(p) if os.path.exists(p) else 0
new = [f for f in files if when(name(f)) < os.path.getmtime(f)]; ts = []
for f in new:
    t = unreal.AssetImportTask()
    for k, v in dict(filename=f, destination_path=SND, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
if ts: tools.import_asset_tasks(ts)
shot, near = unreal.load_asset('/Game/Sound/GunShots/New/SW_AR_Shot'), unreal.load_asset('/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att')
for f in new:
    n = name(f); s = unreal.load_asset(SND + '/' + n); bang = '_Shot_' in n
    for p in ('sound_class_object', 'virtualization_mode') + (('priority', 'concurrency_set', 'attenuation_settings') if bang else ()): s.set_editor_property(p, shot.get_editor_property(p))
    if not bang: s.set_editor_property('attenuation_settings', near); s.set_editor_property('priority', 1.)
    s.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE if bang else unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD); E.save_loaded_asset(s, False)
log('sounds', len(files), 'new', len(new))
def snd(n): return unreal.load_asset(SND + '/SW_' + n) if E.does_asset_exist(SND + '/SW_' + n) else None
VOICES = ('AR', 'AK', 'LMG', 'SMG', 'Pistol', 'Glock', 'Sniper', 'Shotgun', 'Deagle', 'Dragunov')
def shots(v):
    s = unreal.AttachShots(); s.set_editor_property('shots', [a for a in (snd('Quiet_%s_Shot_%d' % (v, i)) for i in range(1, 5)) if a]); return s
QUIET = {v: shots(v) for v in VOICES}; QUIET.update(Rifle=shots('AR'), Small=shots('Pistol'), Big=shots('Sniper'))
ONOFF = dict(Muzzle='Screw', Optic='Rail', Magnifier='Rail', Canted='Rail', Side='Rail', Extra='Rail', Grip='Grip', Bipod='Grip', Magazine='Grip', Stock='Grip', Charm='Rail')

# ---------------------------------------------------------------- materials: the game's weapon material with the pack's sheet, and glass that only takes a little light away
def make(name_, cls, factory):
    return unreal.load_asset(OUT + name_) if E.does_asset_exist(OUT + name_) else tools.create_asset(name_, OUT[:-1], cls, factory)
skin = make('MI_Attachment', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
def dress(mi, sheet):                             # writes only what is new, a running game holds the file
    p = unreal.load_asset(OUT + 'M_Attach_Metal') if E.does_asset_exist(OUT + 'M_Attach_Metal') else unreal.load_asset('/Game/Materials/CharacterMaterials/TeamSkins/M_TeamSkin')   # the metal: make_attach_metal.py
    if mi.get_editor_property('parent') == p and ML.get_material_instance_texture_parameter_value(mi, 'Sheet') == sheet: return
    ML.set_material_instance_parent(mi, p); ML.set_material_instance_texture_parameter_value(mi, 'Sheet', sheet); E.save_loaded_asset(mi, False)
dress(skin, unreal.load_asset(SHEETS + '07'))
if not E.does_asset_exist(OUT + 'M_Attachment_Glass'):
    glass = make('M_Attachment_Glass', unreal.Material, unreal.MaterialFactoryNew())
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE, two_sided=True).items(): glass.set_editor_property(k, v)
    def node(c, x, y, **kw):
        e = ML.create_material_expression(glass, c, x, y)
        for k, v in kw.items(): e.set_editor_property(k, v)
        return e
    P_ = unreal.MaterialProperty
    ML.connect_material_property(node(unreal.MaterialExpressionConstant3Vector, -500, 0, constant=unreal.LinearColor(.012, .03, .045)), '', P_.MP_BASE_COLOR)
    ML.connect_material_property(node(unreal.MaterialExpressionConstant, -500, 160, r=.08), '', P_.MP_ROUGHNESS)
    f = node(unreal.MaterialExpressionFresnel, -700, 300, exponent=3., base_reflect_fraction=.0); m = node(unreal.MaterialExpressionLinearInterpolate, -450, 300, const_a=.42, const_b=.75)
    ML.connect_material_expressions(f, '', m, 'Alpha'); ML.connect_material_property(m, '', P_.MP_OPACITY)
    ML.recompile_material(glass); E.save_loaded_asset(glass, False)
glass = unreal.load_asset(OUT + 'M_Attachment_Glass')

# ---------------------------------------------------------------- the models
def pack_path(n): a = n.split('/'); return MP + 'SM_Wep_Mod_%s_SM_Wep_Mod_%s' % (a[0], a[-1])
NEWER = W + 'Renovated/Smooth/SM_'              # what was only ever made in the smooth style
def path_of(n): return (OUT + 'Own/SM_' + n if E.does_asset_exist(OUT + 'Own/SM_' + n) else NEWER + n) if n.startswith('UA_') else pack_path(n)
def model(src, clear=False):                     # an own copy, so the pack stays as it came
    global bad
    if src.startswith((OUT + 'Own/', NEWER)): return unreal.load_asset(src)
    n = 'SM_' + src.split('_SM_Wep_Mod_', 1)[1]
    if not E.does_asset_exist(src): log('MISSING', src); bad += 1; return None
    if not E.does_asset_exist(OUT + 'Models/' + n): E.duplicate_asset(src, OUT + 'Models/' + n)
    s = unreal.load_asset(OUT + 'Models/' + n); want = glass if clear else skin
    if any(m.material_interface != want for m in s.static_materials) or s.static_materials[0].material_interface is None:
        for i in range(len(s.static_materials)): s.set_material(i, want)
        E.save_loaded_asset(s, False)
    return s
pack = [str(a.package_name) for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(MP[:-1], recursive=False) if '_Glass' in str(a.asset_name)]
def lenses(n):
    n = {'UA_Magnifier_Top': 'UA_Magnifier'}.get(n, n); p = path_of(n)
    if n.startswith('UA_'): return [p + '_Glass'] if 'glass' in UA.get(n, ()) else []
    return [g for g in sorted(pack) if g.startswith(p + '_Glass')]

# ---------------------------------------------------------------- our own parts (UA_...): built from own_models.json, coloured by own_palette.png. own_models.py draws them.
OWN = OUT + 'Own/'; J = json.load(open(ROOT + 'docs/weapons/own_models.json')); UA, PAL = J['models'], J['palette']
def own_paint():
    src, u = ROOT + 'docs/weapons/own_palette.png', ROOT + 'Content' + OWN[5:] + 'T_UA_Palette.uasset'
    if os.path.exists(u) and os.path.getmtime(u) > os.path.getmtime(src) and E.does_asset_exist(OWN + 'MI_UA'): return unreal.load_asset(OWN + 'MI_UA')
    t = unreal.AssetImportTask()
    for k, v in dict(filename=src, destination_path=OWN[:-1], destination_name='T_UA_Palette', replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
    tools.import_asset_tasks([t]); i = unreal.load_asset(OWN + 'T_UA_Palette')
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, filter=unreal.TextureFilter.TF_NEAREST, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, srgb=True, never_stream=True).items(): i.set_editor_property(k, v)
    E.save_loaded_asset(i, False); p = OWN + 'MI_UA'; mi = unreal.load_asset(p) if E.does_asset_exist(p) else tools.create_asset('MI_UA', OWN[:-1], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    dress(mi, i); return mi
def rounds(g):                                   # for a model with an angle "s": which corners of neighbouring faces share a point, so that they are shaded as one round surface
    v, ns, at, group = g['v'], [], {}, {}; lim = math.cos(math.radians(g['s']))
    for i, f in enumerate(g['f']):
        ps = [v[k * 3:k * 3 + 3] for k in f[1:]]; w = [0, 0, 0]
        for a, b in zip(ps, ps[1:] + ps[:1]): w = [w[0] + (a[1] - b[1]) * (a[2] + b[2]), w[1] + (a[2] - b[2]) * (a[0] + b[0]), w[2] + (a[0] - b[0]) * (a[1] + b[1])]
        k = math.sqrt(sum(a * a for a in w)) or 1; ns.append([a / k for a in w])
        for k in f[1:]: at.setdefault(k, []).append(i)
    for k, fs in at.items():
        for i in fs:
            if (i, k) in group: continue
            group[(i, k)] = (i, k); todo = [i]
            while todo:
                a = todo.pop()
                for b in fs:
                    if (b, k) not in group and sum(x * y for x, y in zip(ns[a], ns[b])) > lim: group[(b, k)] = (i, k); todo.append(b)
    return group
def own_mesh(n, g, clear):                       # every face has its own corners, so it stays flat, unless the model says what is round. Slot 0 stays empty: a gun that paints its parts (the LMG) paints slot 0 and leaves these colours alone.
    global bad
    mark = hashlib.md5(json.dumps([g, PAL, 'v3']).encode()).hexdigest(); p = OWN + 'SM_' + n
    if E.does_asset_exist(p):
        s = unreal.load_asset(p)
        if E.get_metadata_tag(s, 'Made') == mark: return
    else: s = tools.create_asset('SM_' + n, OWN[:-1], unreal.StaticMesh, None)
    s.set_editor_property('static_materials', []); names = [s.add_material(glass if clear else ua_skin) for _ in range(1 if clear else 2)]
    d = s.create_static_mesh_description(s); pg = d.create_polygon_group(); d.set_polygon_group_material_slot_name(pg, names[-1]); v = g['v']; same, points = rounds(g) if g.get('s') else {}, {}
    for j, f in enumerate(g['f']):
        c, ps = PAL[f[0]]['uv'], [v[i * 3:i * 3 + 3] for i in reversed(f[1:])]; ks = f[:0:-1]; u = [b - a for a, b in zip(ps[0], ps[1])]; k = math.sqrt(sum(a * a for a in u)) or 1; u = [a / k for a in u]
        w = [0, 0, 0]                            # the face's normal, for a second direction
        for a, b in zip(ps, ps[1:] + ps[:1]): w = [w[0] + (a[1] - b[1]) * (a[2] + b[2]), w[1] + (a[2] - b[2]) * (a[0] + b[0]), w[2] + (a[0] - b[0]) * (a[1] + b[1])]
        k = math.sqrt(sum(a * a for a in w)) or 1; w = [a / k for a in w]; t = [w[1] * u[2] - w[2] * u[1], w[2] * u[0] - w[0] * u[2], w[0] * u[1] - w[1] * u[0]]; ins = []
        for q, k in zip(ps, ks):
            e = [a - b for a, b in zip(q, ps[0])]; a, b = (max(-1, min(1, sum(i * j for i, j in zip(e, x)) / 40)) for x in (u, t))
            i = points.get(same.get((j, k)))
            if i is None:
                i = d.create_vertex(); d.set_vertex_position(i, V(*q))
                if same: points[same[(j, k)]] = i
            i = d.create_vertex_instance(i); d.set_vertex_instance_uv(i, unreal.Vector2D(c[0] + a * .03, c[1] + b * .03), 0); ins.append(i)
        for i in range(1, len(ins) - 1): d.create_triangle(pg, [ins[0], ins[i], ins[i + 1]])
    s.build_from_static_mesh_descriptions([d], False, False)
    s.set_editor_property('light_map_resolution', 64); s.set_editor_property('light_map_coordinate_index', 1)      # the rest are the engine's own settings: flat faces from the corners, a second UV for light, one LOD
    if len(s.static_materials) != len(names): log('WRONG SLOTS', n, len(s.static_materials)); bad += 1
    E.set_metadata_tag(s, 'Made', mark); E.save_loaded_asset(s, False); made.append(n)
ua_skin = own_paint(); made = []
for n, g in UA.items():
    own_mesh(n, g, False)
    if 'glass' in g: own_mesh(n + '_Glass', g['glass'], True)
log('own models', len(UA), 'made now', len(made))

# ---------------------------------------------------------------- silhouettes, drawn by attachment_icons.html
PICS = '/Game/BluePrints/HUD/AttachmentIcons/'
def bring_icons():
    fresh = lambda f: os.path.getmtime(f) > (os.path.getmtime(u) if os.path.exists(u := ROOT + 'Content' + PICS[5:] + os.path.basename(f)[:-4] + '.uasset') else 0)
    todo = [f for f in glob.glob(ROOT + 'Art/AttachmentIcons/T_Attach_*.png') if fresh(f)]; ts = []
    for f in todo:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=f, destination_path=PICS[:-1], replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
        ts.append(t)
    if ts: tools.import_asset_tasks(ts)
    for f in todo:
        i = unreal.load_asset(PICS + os.path.basename(f)[:-4])
        for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_BC7, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, srgb=True, never_stream=True).items(): i.set_editor_property(k, v)
        E.save_loaded_asset(i, False)
def icon_of(n): n = ITEMS[n].get('icon', n); p = PICS + 'T_Attach_' + n; return unreal.load_asset(p) if E.does_asset_exist(p) else None

# ---------------------------------------------------------------- where: the same sums as the preview (attachments.js)
C = math.sqrt(.5)
AXES = dict(up=((1, 0, 0), (0, 1, 0), (0, 0, 1)), turn=((-1, 0, 0), (0, -1, 0), (0, 0, 1)), down=((-1, 0, 0), (0, 1, 0), (0, 0, -1)), left=((0, 0, -1), (0, 1, 0), (1, 0, 0)),
    right=((0, 0, 1), (0, 1, 0), (-1, 0, 0)), flat=((0, 0, 1), (0, 1, 0), (-1, 0, 0)), tilt=((C, 0, C), (0, 1, 0), (-C, 0, C)))
def tf(way, at, size=1., pitch=0.):              # pitch: the muzzle side goes up
    a, b = math.cos(math.radians(pitch)), math.sin(math.radians(pitch)); x, y, z = [(p, q * a - r * b, q * b + r * a) for p, q, r in AXES[way]]; s = size if isinstance(size, (list, tuple)) else (size,) * 3
    return unreal.Transform(location=V(*at), rotation=LIB.make_rotation_from_axes(V(*x), V(*y), V(*z)), scale=V(*s))
then, back = LIB.compose_transforms, LIB.invert_transform      # then(a, b): first a, then b
def fill(o, **kw):
    for k, v in kw.items(): o.set_editor_property(k, v)
    return o
def piece(mesh, at, clear=False): return fill(unreal.AttachPiece(), mesh=mesh, at=at, glass=clear)
def ends(n, way):                                # how far it reaches along the barrel, turned the right way
    b = unreal.load_asset(path_of(n)).get_bounding_box(); return (-b.max.y, -b.min.y) if way == 'turn' else (b.min.y, b.max.y)
fits = {}; fronts = {}                           # what fits a mount -> its nudge and what goes under it
for gun, g in GUNS.items():
    for i, m in enumerate(g['mounts']):
        for n in [n for f in m['fits'] for n in SETS.get(f, [f])]:
            it = ITEMS[n]; x, y, z, k = m.get('tweak', {}).get(n, (0, 0, 0, 1)); rail = [piece(model(path_of(b[0])), tf(b[1], b[2], b[3])) for b in m.get('base', [])]; lift = 0
            if m['slot'] == 'Optic' and it['pieces'] and m.get('eye'):
                a, b = ends(it['pieces'][0][0], it['pieces'][0][1]); y -= (a + b) / 2
                need = m['eye'] - (m['at'][2] + m['size'] * it['sight'][0])
                if need > .25: lift = need / m['size']; rail.append(piece(model(path_of('Sight_Add_01')), tf('up', m['at'], (m['size'], m['size'] * .95, need / 2.45))))
            nudge = tf('up', (k * x, k * y, k * (z + lift)), k); fits.setdefault((gun, i), []).append((n, nudge, rail))
            if any(len(p) > 3 and p[3] == 'front' for p in it['pieces']): fronts[n] = then(tf('up', (x, 0, z), 1.), then(tf('up', m['front'], m['size']), back(then(nudge, tf(m.get('dir', 'up'), m['at'], m['size'])))))

# ---------------------------------------------------------------- one asset for each
S = unreal.AttachSlot; SLOT = dict(Optic=S.OPTIC, Magnifier=S.MAGNIFIER, Muzzle=S.MUZZLE, Grip=S.GRIP, Bipod=S.BIPOD, Side=S.SIDE, Canted=S.CANTED, Extra=S.EXTRA, Magazine=S.MAGAZINE, Stock=S.STOCK, Charm=S.CHARM)
own = unreal.get_default_object(unreal.load_object(None, W + 'BP_SniperRifle.BP_SniperRifle_C'))
bring_icons()
DA = {}
for n, it in ITEMS.items():
    f = unreal.DataAssetFactory(); f.set_editor_property('data_asset_class', unreal.WeaponAttachment); d = make('DA_' + n, unreal.WeaponAttachment, f); DA[n] = d; ps = []
    for p in it['pieces']:
        at = tf(p[1], p[2])
        if len(p) > 3 and p[3] == 'front': at = then(at, fronts[n]) if n in fronts else at
        ps.append(piece(model(path_of(p[0])), at)); ps[-1].set_editor_property('stays', len(p) > 3 and p[3] == 'front'); mine = [ps[-1]] + [piece(model(l, True), at, True) for l in lenses(p[0])]; ps += mine[1:]
        for q in mine: q.set_editor_property('folds', len(p) > 3 and p[3] == 'fold')
    was = d.get_editor_property('sight'); sight = unreal.AttachSight()
    fill(sight, reticle=was.get_editor_property('reticle'), reticle_tone=was.get_editor_property('reticle_tone'))   # attachment_stats.py sets them: not lost when only this one runs
    if 'sight' in it:
        z, y, r = it['sight']; zoom, times = it.get('zoom'), it.get('times'); side = it['pieces'][0][2][0] if it['pieces'] else 0
        fill(sight, sight=True, middle=V(side, y, z), dot=bool(it.get('dot', 1)))
        if 'lean' in it: fill(sight, lean=float(it['lean']), middle=tf(*it['pieces'][1][1:3]).transform_location(V(0, y, z)))
        if zoom: fill(sight, fov=float(zoom[0]), label=zoom[1], opening=r)
        if times: fill(sight, scope_times=times, sound=own.get_editor_property('scope_in_sound'), out_sound=own.get_editor_property('scope_out_sound'))
    hold = unreal.AttachHold()
    if 'hold' in it:                             # the machine gun's hand on its grip, from the grip's foot
        x, y, z = it['hold']; fill(hold, hold=True, wrist=V(7.12 + x, -3.57 + y, -6.38 + z), outer_wrist=V(6.62 + x, -4.66 + y, -6.79 + z), outer_turn=unreal.Rotator(pitch=9.3, yaw=126.5, roll=-178.2))
    if 'own' in it: fill(hold, shift=V(*it['own']))
    lens = it.get('laser') or it.get('light'); o = ONOFF[it['slot']]
    fill(d, icon=icon_of(n), label=it['label'], slot=SLOT[it['slot']], pieces=ps, sight=sight, hold=hold, muzzle_end=float(it.get('end', 0)), flash=0. if it.get('silent') else float(it.get('flash', 1)), heard=.35 if it.get('silent') else 1.,
        silent_shots=QUIET if it.get('silent') else {}, laser='laser' in it, light='light' in it, lens=V(*lens) if lens else V(), on_sound=snd('Attach_%s_On_%d' % (o, 1 + len(DA) % 2)), off_sound=snd('Attach_%s_Off_%d' % (o, 1 + len(DA) % 2)))
    if 'laser' in it: d.set_editor_property('laser_tone', unreal.LinearColor(*it.get('tone', (1, .004, .012)), 1))
    if not d.get_editor_property('on_sound') and it['pieces']: log('no sound', n); bad += 1
    E.save_loaded_asset(d, False)
log('attachments', len(DA), 'models', len(E.list_assets(OUT + 'Models')))

# ---------------------------------------------------------------- the rifle's sight is a part of its own now, in the same place, so it can be swapped
bp = unreal.load_asset(W + 'BP_AssualtRifle'); sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); L = unreal.SubobjectDataBlueprintFunctionLibrary
def objects(b): return [(h, L.get_object(L.get_data(h))) for h in sub.k2_gather_subobject_data_for_blueprint(b)]
if not any(isinstance(o, unreal.StaticMeshComponent) and str(o.get_name()).startswith('Sight') for _, o in objects(bp)):
    hs = objects(bp); gunpart = next(h for h, o in hs if isinstance(o, unreal.SkeletalMeshComponent))
    h, why = sub.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=gunpart, new_class=unreal.StaticMeshComponent, blueprint_context=bp)); sub.rename_subobject(h, 'Sight'); log('sight added', why)
src = MP + 'SM_Wep_Preset_A_Rifle_01_SM_Wep_Preset_A_Rifle_01_Sight'
if not E.does_asset_exist(OUT + 'Models/SM_M4_Sight'): E.duplicate_asset(src, OUT + 'Models/SM_M4_Sight')
m4 = unreal.load_asset(OUT + 'Models/SM_M4_Sight'); m4.set_material(0, unreal.load_asset(W + 'Meshes/MI_M4A1')); E.save_loaded_asset(m4, False)
if E.does_asset_exist(W + 'Renovated/SM_M4_Sight'): m4 = unreal.load_asset(W + 'Renovated/SM_M4_Sight')      # the renovated one, with its own material
if E.does_asset_exist(W + 'Renovated/Smooth/SM_M4_Sight'): m4 = unreal.load_asset(W + 'Renovated/Smooth/SM_M4_Sight')      # and the smooth one before both: forgotten once (2026-12-29), the old blocky sight came back
for h, o in objects(bp):
    if isinstance(o, unreal.StaticMeshComponent):
        g12 = 1.2; at = V(0, 2.4 - .88 * (g12 - 1) * 11, 3.2 - .88 * (g12 - 1) * 13.9)       # grown a fifth on its rail: see make_ar.py
        fill(o, static_mesh=m4, relative_location=at, relative_rotation=unreal.Rotator(), relative_scale3d=V(.88 * g12, .88 * g12, .88 * g12)); o.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); log('sight', o.get_name(), at)

# ---------------------------------------------------------------- the guns
SKIP = os.environ.get('SKIP_GUNS', '').split(',')      # guns somebody else is working on, with commas
for gun, g in GUNS.items():
    if gun in SKIP: log(gun, 'left alone'); continue
    bp = unreal.load_asset(W + gun); unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class()); parts = {o.get_name().replace('_GEN_VARIABLE', '') for _, o in objects(bp) if o}; ms = []
    for i, m in enumerate(g['mounts']):
        for r in m.get('replaces', []):
            if r not in parts: log('NO PART', gun, r, parts); bad += 1
        fs = [fill(unreal.AttachFit(), what=DA[n], nudge=nudge, base=rail) for n, nudge, rail in fits[(gun, i)]]
        one = fill(unreal.AttachMount(), slot=SLOT[m['slot']], at=tf(m.get('dir', 'up'), m['at'], m['size'], m.get('pitch', 0.)), bone=m.get('bone', 'None'), replaces=m.get('replaces', []), fits=fs)
        if 'hides' in m:                        # the gun's own stock goes away: split_stocks.py
            try: one.set_editor_property('replaces_slot', m['hides'])
            except Exception: log('NO replaces_slot IN THIS BUILD', gun, m['hides']); bad += 1
        ms.append(one)
    c.set_editor_property('bare', [DA[n] for n in g.get('bare', [])])      # its iron sights, while nothing else is in that place
    c.set_editor_property('mounts', ms); c.set_editor_property('attach_skin', unreal.load_asset(W + 'Meshes/' + g['skin']) if 'skin' in g else None)
    log(gun, 'saved', E.save_loaded_asset(bp, False), 'fits', sum(len(m.get_editor_property('fits')) for m in ms))
exec(open(ROOT + 'docs/weapons/use_smooth_attachments.py', encoding='utf-8').read(), dict(__name__='smooth'))      # the renovated models on top
log('DONE, problems:', bad)

T = ITEMS = DA = QUIET = fits = fronts = shot = near = skin = glass = own = bp = c = m4 = ms = ua_skin = d = ps = sight = hold = f = h = o = fs = m = hs = gunpart = sub = own_mesh = None; import gc; gc.collect(); unreal.SystemLibrary.collect_garbage()
