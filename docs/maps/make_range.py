# make_range.py : builds the shooting range, /Game/Maps/ShootingRange (menu: SHOOTING RANGE). Run again after changing a number: the map is made anew.
#   A black hall without a window: a low, warm firing line with twelve guns on two counters, and a high hall behind it with targets up to 100 m.
#   A frame of light at 10, 25, 50, 75 and 100 m, a thin warm line along the floor, a wall of warm light behind the last targets.
# Editor python (no window needed, editor closed): bash docs/props/run.sh ../maps/make_range.py. Needs a build that knows ARangeGameMode, ARangeTargetPlace and ARangeGunPlace (Source/Shooter/Range).
# All light is dynamic, nothing to bake; no sun and no sky. The exposure is fixed: with an automatic one a dark hall turns grey.
# No walking map: the targets go to and fro by themselves. Packs stay untouched: what needs exact collision is copied to ShootingRangeParts.
# The range in the open air that was here before: Saved/Backups/20261223_range_outdoor.
import math, os, shutil, sys, unreal
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.dont_write_bytecode = True
MAP = '/Game/Maps/ShootingRange'
PACK, OWN, FOLDER = '/Game/MilitaryPolygon/Models/', '/Game/Maps/ShootingRangeParts/', 'Range'
LOGO = '/Game/BluePrints/HUD/Menu/T_MenuLogo'
CONCRETE = '/Game/LearningKit_Games/MaterialLibrary/Tileable/T_EnvTile_Concrete_'
LIB, M, V, R = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.Vector, lambda pitch=0, yaw=0, roll=0: unreal.Rotator(roll, pitch, yaw)
P = unreal.MaterialProperty
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
say = lambda *a: unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
made = []

# ---- all in cm: f = down the range from the counters, r = to the right, z = up from the floor
HALF = 1450.                 # half the width between the walls
BACK, END = -950., 12000.    # the wall behind the player, the wall behind the bank
HIGH = 760.                  # the hall
LOW, LIP = 350., 190.        # the ceiling over the firing line, and how far down the range it reaches
TOP, STEP, GAP, DEEP = 77., 221., 200., 39.   # the counters: height, room for one gun, the way through in the middle, half their depth
GUNS = ['BP_Pistol', 'BP_Glock', 'BP_DesertEagle', 'BP_SMG', 'BP_AK', 'BP_AssualtRifle', 'BP_LMG', 'BP_shotgun', 'BP_Dragunov', 'BP_SniperRifle', 'BP_GranadeLuncher', 'BP_RocketLuncher']
SIDE = len(GUNS) // 2        # guns on each counter
MARKS = [10, 25, 50, 75, 100]
BOARD = (1500., -1150., 400., 500.)   # the spray wall: f, r, width, height. No target in front of it, and none behind it seen from the middle
# kind, metres, r, how far to each side, gun
TARGETS = [
    ('STAND', 10, -640, 0, 'BP_AK'),
    ('STRAFE', 15, 850, 220, 'BP_SMG'),
    ('STAND', 25, -450, 0, 'BP_AssualtRifle'),
    ('WALK', 25, 500, 750, 'BP_AK'),
    ('DUCK', 35, -1000, 0, 'BP_AK'),
    ('STAND', 50, 1150, 0, 'BP_AK'),
    ('RUN', 50, -150, 1000, 'BP_SMG'),
    ('STAND', 75, -1150, 0, 'BP_AssualtRifle'),
    ('WALK', 75, 250, 950, 'BP_AK'),
    ('STAND', 100, -350, 0, 'BP_AK'),
    ('STRAFE', 100, 600, 250, 'BP_AssualtRifle')]
# colours of the light
WHITE, WARM = (.86, .93, 1.), (1., .60, .26)
FLOOR = float(os.environ.get('HALL_FLOOR', .14))   # how blurred the floor mirrors the lamps: 0 = glass
EXPOSURE = .42               # fixed; smaller = brighter

# The range looks along -X, and its middle is the middle of the map
W = lambda f, r, z=0.: V((BACK + END) / 2. - f, -r, z)

# ---- materials

def fresh(name, kind, factory):
    """The asset, empty again if it is there already"""
    own = OWN + name
    if LIB.does_asset_exist(own): return unreal.load_asset(own), True
    return TOOLS.create_asset(name, OWN[:-1], kind, factory), False

def surface():
    """Black things: one colour with a sheen; Rough is the sheen, Wear how much the colour varies. The wear is the pack's concrete laid over the world, so slabs of any size match"""
    m, there = fresh('M_RangeHall', unreal.Material, unreal.MaterialFactoryNew())
    if there: return m
    new = lambda kind, x, y: M.create_material_expression(m, getattr(unreal, 'MaterialExpression' + kind), x, y)
    def number(name, value, y):
        n = new('ScalarParameter', -900, y); n.set_editor_property('parameter_name', name); n.set_editor_property('default_value', value)
        return n
    join = M.connect_material_expressions
    where, size, uv = new('WorldPosition', -1500, 0), number('Tile', 420., 120), new('Divide', -1200, 0)
    flat = new('ComponentMask', -1350, 0); flat.set_editor_property('r', True); flat.set_editor_property('g', True); flat.set_editor_property('b', False); flat.set_editor_property('a', False)
    join(where, '', flat, ''); join(flat, '', uv, 'A'); join(size, '', uv, 'B')
    def picture(which, kind, y):
        t = new('TextureSample', -900, y); t.set_editor_property('texture', unreal.load_asset(CONCRETE + which)); t.set_editor_property('sampler_type', kind)
        join(uv, '', t, 'UVs')
        return t
    look = picture('BC', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 250)
    colour = new('VectorParameter', -900, -200); colour.set_editor_property('parameter_name', 'Colour'); colour.set_editor_property('default_value', unreal.LinearColor(.02, .02, .022, 1.))
    wear, rough, metal = number('Wear', 0., 1000), number('Rough', .5, 1100), number('Metal', 0., 1200)
    one = new('Constant', -900, 1300); one.set_editor_property('r', 1.)
    # colour * lerp(1, concrete * 2.6, wear)
    more = new('Multiply', -650, 250); more.set_editor_property('const_b', 2.6); join(look, 'R', more, 'A')
    mix = new('LinearInterpolate', -450, 200); join(one, '', mix, 'A'); join(more, '', mix, 'B'); join(wear, '', mix, 'Alpha')
    base = new('Multiply', -250, 0); join(colour, '', base, 'A'); join(mix, '', base, 'B')
    M.connect_material_property(base, '', P.MP_BASE_COLOR)
    M.connect_material_property(rough, '', P.MP_ROUGHNESS)   # the same everywhere, and no bumps: in the reflections of the thin lines either one shimmers
    M.connect_material_property(metal, '', P.MP_METALLIC)
    M.recompile_material(m); LIB.save_asset(OWN + 'M_RangeHall', False)
    return m

def look(name, rgb, rough, metal=0., wear=0.):
    m, _ = fresh(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(m, surface())
    M.set_material_instance_vector_parameter_value(m, 'Colour', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.))
    for key, value in (('Rough', rough), ('Metal', metal), ('Wear', wear)): M.set_material_instance_scalar_parameter_value(m, key, value)
    M.update_material_instance(m); LIB.save_asset(OWN + name, False)
    return m

def glowing(name, rgb, power):
    """The lit part of a lamp"""
    m, there = fresh('M_RangeGlow', unreal.Material, unreal.MaterialFactoryNew())
    if not there:
        m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
        c = M.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -300, 0)
        c.set_editor_property('parameter_name', 'Colour'); c.set_editor_property('default_value', unreal.LinearColor(1., 1., 1., 1.))
        M.connect_material_property(c, '', P.MP_EMISSIVE_COLOR)
        M.recompile_material(m); LIB.save_asset(OWN + 'M_RangeGlow', False)
    i, _ = fresh(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    M.set_material_instance_parent(i, m)
    M.set_material_instance_vector_parameter_value(i, 'Colour', unreal.LinearColor(rgb[0] * power, rgb[1] * power, rgb[2] * power, 1.))
    M.update_material_instance(i); LIB.save_asset(OWN + name, False)
    return i

def lettering():
    """The engine's text, lit by itself: its colour is the text's own"""
    own = OWN + 'M_RangeText'
    if LIB.does_asset_exist(own): return unreal.load_asset(own)
    m = LIB.duplicate_asset('/Engine/EngineMaterials/DefaultTextMaterialOpaque', own)
    c = M.get_material_property_input_node(m, P.MP_BASE_COLOR)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    x = M.create_material_expression(m, unreal.MaterialExpressionMultiply, -200, 300); x.set_editor_property('const_b', 1.6)
    M.connect_material_expressions(c, '', x, 'A'); M.connect_material_property(x, '', P.MP_EMISSIVE_COLOR)
    M.recompile_material(m); LIB.save_asset(own, False)
    return m

def logo_look():
    """The game's own logo as a lit sign"""
    m, there = fresh('M_RangeLogo', unreal.Material, unreal.MaterialFactoryNew())
    if there: return m
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    t = M.create_material_expression(m, unreal.MaterialExpressionTextureSample, -600, 0)
    t.set_editor_property('texture', unreal.load_asset(LOGO)); t.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    x = M.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 0); x.set_editor_property('const_b', 1.7)
    M.connect_material_expressions(t, 'RGB', x, 'A'); M.connect_material_property(x, '', P.MP_EMISSIVE_COLOR); M.connect_material_property(t, 'A', P.MP_OPACITY)
    M.recompile_material(m); LIB.save_asset(OWN + 'M_RangeLogo', False)
    return m

# ---- pieces

def mesh(name):
    """The pack's mesh; if its collision is only a rough shape, our own copy that collides exactly as it looks."""
    m = unreal.load_asset(PACK + '%s_%s' % (name.split('/')[0], name.split('/')[-1]))
    assert isinstance(m, unreal.StaticMesh), name
    exact = unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE
    if m.get_editor_property('body_setup').get_editor_property('collision_trace_flag') == exact: return m
    own = OWN + name.split('/')[-1]
    if not LIB.does_asset_exist(own):
        c = LIB.duplicate_asset(m.get_path_name().split('.')[0], own)
        c.get_editor_property('body_setup').set_editor_property('collision_trace_flag', exact)
        LIB.save_asset(own, False)
    return unreal.load_asset(own)

def keep(a, name):
    a.set_folder_path(FOLDER); a.set_actor_label('RG_%s_%d' % (name, len(made))); made.append(a)
    return a

def model(m, at, rot, scale, mat, solid, name, shadow=True):
    a = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, at, rot)
    a.set_actor_scale3d(scale)
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)   # a mesh cannot be given to a static one
    c.set_static_mesh(m)
    if mat:
        for i in range(c.get_num_materials()): c.set_material(i, mat)
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_collision_profile_name('BlockAll' if solid else 'NoCollision')
    if not shadow: c.set_cast_shadow(False)
    return keep(a, name)

def put(name, f, r, z=0., turn=0., s=1., mat=None, solid=True):
    """Its middle at f, r and its lowest point at z, wherever the model has its origin. turn = 0: its front (+X) down the range"""
    m = mesh(name)
    s = V(*s) if isinstance(s, tuple) else V(s, s, s)
    b = m.get_bounding_box()
    x, y, a = (b.min.x + b.max.x) / 2. * s.x, (b.min.y + b.max.y) / 2. * s.y, math.radians(180. + turn)
    at = W(f, r, z)
    return model(m, V(at.x - x * math.cos(a) + y * math.sin(a), at.y - x * math.sin(a) - y * math.cos(a), z - b.min.z * s.z), R(yaw=180. + turn), s, mat, solid, name.split('/')[-1].replace('SM_', ''))

def slab(name, f0, f1, r0, r1, z0, z1, mat, solid=True):
    at = W((f0 + f1) / 2., (r0 + r1) / 2., (z0 + z1) / 2.)
    return model(unreal.load_asset('/Engine/BasicShapes/Cube'), at, R(), V(abs(f1 - f0) / 100., abs(r1 - r0) / 100., abs(z1 - z0) / 100.), mat, solid, name, solid)

def strip(f0, f1, r0, r1, z0, z1, mat):
    """A line of light: only what one sees of it. The light itself comes from a lamp beside it, the same at every picture setting"""
    a = slab('Strip', f0, f1, r0, r1, z0, z1, mat, False)
    a.static_mesh_component.set_editor_property('affect_dynamic_indirect_lighting', False)
    return a

def text(words, f, r, z, size, rgb, turn=0.):
    a = ACTORS.spawn_actor_from_class(unreal.TextRenderActor, W(f, r, z), R(yaw=turn))   # its front looks along +X, back to the player
    t = a.text_render
    t.set_text(words); t.set_world_size(size); t.set_text_render_color(unreal.Color(r=rgb[0], g=rgb[1], b=rgb[2], a=255))
    t.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    t.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    t.set_material(0, lettering()); t.set_cast_shadow(False)
    return keep(a, 'Text')

def light(kind, f, r, z, bright, reach, rgb, pitch=0., yaw=180., cone=(25., 66.), shadow=False, size=None, haze=1., shine=1.):
    """bright in candela. pitch = -90: straight down; yaw = 180: down the range"""
    a = ACTORS.spawn_actor_from_class(kind, W(f, r, z), R(pitch=pitch, yaw=yaw))
    c = a.light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
    c.set_intensity(bright); c.set_light_color(unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.)); c.set_attenuation_radius(reach); c.set_cast_shadows(shadow)
    c.set_volumetric_scattering_intensity(haze); c.set_editor_property('specular_scale', shine)
    if kind == unreal.SpotLight: c.set_inner_cone_angle(cone[0]); c.set_outer_cone_angle(cone[1])
    if kind == unreal.RectLight: c.set_source_width(size[0]); c.set_source_height(size[1]); c.set_editor_property('barn_door_length', 0.)   # no doors: they cut the light off in hard edges
    return keep(a, 'Lamp')

# ---- the empty map

FIXED = ('WorldSettings', 'Brush', 'LevelScriptActor', 'DefaultPhysicsVolume', 'GameplayDebuggerPlayerManager', 'PostProcessVolume', 'ExponentialHeightFog')

def empty():
    tools = unreal.EditorLoadingAndSavingUtils
    old = os.path.join(ROOT, 'Content/Maps/ShootingRange.umap')
    safe = os.path.join(ROOT, 'Saved/Backups/ShootingRange_before.umap')
    os.makedirs(os.path.dirname(safe), exist_ok=True); shutil.copy2(old, safe)
    world = tools.load_map(MAP)
    assert world, 'no map'
    ACTORS.destroy_actors([a for a in ACTORS.get_all_level_actors() if a and a.get_class().get_name() not in FIXED])
    for a in ACTORS.get_all_level_actors():
        if isinstance(a, unreal.PostProcessVolume):
            a.set_editor_property('unbound', True)
            s = a.settings
            for key, value in (('auto_exposure_min_brightness', EXPOSURE), ('auto_exposure_max_brightness', EXPOSURE), ('auto_exposure_bias', 1.), ('bloom_intensity', .55), ('vignette_intensity', .35),
                               ('ambient_occlusion_intensity', .6),
                               ('lumen_final_gather_screen_traces', False), ('lumen_reflections_screen_traces', False)):   # or bounced light and reflections find the thin bright lines by chance: walls and floor beside them glitter
                s.set_editor_property('override_' + key, True); s.set_editor_property(key, value)
            a.set_editor_property('settings', s)
        if isinstance(a, unreal.ExponentialHeightFog):   # a breath of haze: the lamps show in the air
            c = a.component
            c.set_fog_density(.012); c.set_fog_height_falloff(.001); c.set_fog_max_opacity(.0)
            c.set_volumetric_fog(True); c.set_volumetric_fog_distance(9000.); c.set_volumetric_fog_extinction_scale(.35)
            c.set_volumetric_fog_albedo(unreal.Color(r=255, g=255, b=255, a=255))
            c.set_fog_inscattering_color(unreal.LinearColor(0., 0., 0., 1.))
    return world

def rules(world):
    ws = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.WorldSettings)
    ws = ws[0] if ws else world.get_world_settings()
    ws.set_editor_property('default_game_mode', unreal.RangeGameMode.static_class())
    ws.set_editor_property('force_no_precomputed_lighting', True)
    ws.set_editor_property('kill_z', -3000.)

# ---- the range

def shell():
    floor, panel, deep = LOOK['floor'], LOOK['panel'], LOOK['deep']
    slab('Floor', BACK - 60, END + 60, -HALF - 80, HALF + 80, -40, 0, floor)
    slab('Roof', LIP, END + 60, -HALF - 80, HALF + 80, HIGH, HIGH + 40, deep)
    slab('RoofLow', BACK - 60, LIP, -HALF - 80, HALF + 80, LOW, HIGH + 40, panel)   # low over the guns, and its front is the edge to the high hall
    slab('BackWall', BACK - 60, BACK, -HALF - 80, HALF + 80, -40, LOW + 20, deep)
    slab('EndWall', END, END + 60, -HALF - 80, HALF + 80, -40, HIGH + 40, panel)
    for side in (-1, 1):
        # the wall itself, and panels in front of it with thin black gaps: two rows, the lower one a little deeper
        slab('Wall', BACK - 60, END + 60, side * HALF, side * (HALF + 60), -40, HIGH + 40, deep)
        n, wide = 26, (END - BACK) / 26.
        for i in range(n):
            f0, f1 = BACK + i * wide + 3, BACK + (i + 1) * wide - 3
            slab('Panel', f0, f1, side * (HALF - 14), side * HALF, 26, min(LOW - 8, 342), panel)
            if f0 > LIP - 20 or f1 > LIP + 60: slab('Panel', max(f0, LIP), f1, side * (HALF - 8), side * HALF, 350, HIGH - 8, panel)
        strip(LIP, END - 1150, side * (HALF - 6), side * HALF, 8, 12, GLOW['line'])   # the thin line along the floor
        strip(BACK, LIP, side * (HALF - 6), side * HALF, 8, 12, GLOW['line'])
        long = (END - 1150 - BACK) / 12.
        for i in range(12): light(unreal.RectLight, BACK + long * (i + .5), side * (HALF - 9), 16, 3., 1100., WARM, pitch=0., yaw=side * 90., size=(long, 5.), haze=0., shine=0.)   # what it gives to the floor; its shine would end in hard blocks
    for f in range(700, int(END), 625):   # beams under the roof
        if min(abs(f - m * 100) for m in MARKS) > 120: slab('Beam', f - 12, f + 12, -HALF, HALF, HIGH - 34, HIGH, deep, False)
    # lamps close to the walls, their light runs down the panels
    for i in range(9):
        f = 420. + i * 1210.
        for side in (-1, 1): light(unreal.SpotLight, f, side * (HALF - 62), HIGH - 14, 115., 900., WHITE, pitch=-86., yaw=90. * side, cone=(4., 34.), haze=.8)
    # the bank that stops the bullets: black rubber, and warm light on the wall behind it
    f, high = END - 1150, 380.
    deepness = END - f; long = math.hypot(deepness, high); tilt = math.degrees(math.atan2(high, deepness)); thick = 60.
    s, c = math.sin(math.radians(tilt)), math.cos(math.radians(tilt))
    model(unreal.load_asset('/Engine/BasicShapes/Cube'), W(f + deepness / 2. + s * thick / 2., 0, high / 2. - c * thick / 2.), R(pitch=-tilt), V(long / 100., HALF * 2 / 100. + .8, thick / 100.), LOOK['rubber'], True, 'Bank')
    strip(f - 6, f, -HALF, HALF, 1, 5, GLOW['warm'])
    light(unreal.RectLight, f - 20, 0, 12, 620., 2600., WARM, pitch=24., size=(2700., 8.), haze=.4)

def marks():
    """At each distance a frame of light round the hall: up the walls and across the roof. Its number beside it"""
    white, plate = GLOW['white'], LOOK['deep']
    for m in MARKS:
        f = m * 100.
        for side in (-1, 1):
            slab('Rib', f - 16, f + 16, side * (HALF - 34), side * HALF, 0, HIGH, plate)
            strip(f - 19, f - 16, side * (HALF - 34), side * (HALF - 28), 0, HIGH - 28, white)
            # the glow on the wall beside it and the streak on the floor
            light(unreal.RectLight, f - 24, side * (HALF - 36), HIGH / 2. - 14, 3.2, 2400., WHITE, pitch=0., yaw=side * -28., size=(5., HIGH - 40.), haze=.3)
            r, big = side * (HALF - 34 - 52 - m * .28), 62. + .5 * m
            slab('Board', f - 6, f + 6, side * (HALF - 34), side * (HALF - 34 - 104 - m * .56), 190 - big * .6, 190 + big * .6, plate)
            text(str(m), f - 7.5, r, 190, big, (235, 240, 250))
        slab('Rib', f - 16, f + 16, -HALF, HALF, HIGH - 34, HIGH, plate, False)
        strip(f - 19, f - 16, -HALF + 28, HALF - 28, HIGH - 34, HIGH - 28, white)
        strip(f - 2, f + 2, -HALF + 34, HALF - 34, -1, .6, GLOW['faint'])
        # what the frame gives: a long soft lamp in front of it, straight down
        light(unreal.RectLight, f - 24, 0, HIGH - 40, 95., 2400., WHITE, pitch=-90., size=(2600., 10.))
        # and two lamps that light who stands there from the front
        for r in (-620, 620): light(unreal.SpotLight, f - 520, r, HIGH - 45, 540. + 5. * m, 1500., WHITE, pitch=-50., cone=(18., 50.), shadow=True)

def spray_wall():
    """A light board with a grid of 50 cm: what a gun's bullets make on it can be read. The game wipes it when a new spray starts (ARangeGameMode finds it by its tag)"""
    f, r, wide, high = BOARD
    board, grid, dark = LOOK['board'], LOOK['grid'], LOOK['deep']
    slab('SprayWall', f, f + 12, r - wide / 2, r + wide / 2, -10, high, board).set_editor_property('tags', [unreal.Name('SprayWall')])
    for i in range(int(wide / 50) + 1): slab('Grid', f - .4, f + 1, r - wide / 2 + i * 50 - 1, r - wide / 2 + i * 50 + 1, 0, high, grid, False)
    for i in range(1, int(high / 50) + 1): slab('Grid', f - .4, f + 1, r - wide / 2, r + wide / 2, i * 50 - 1, i * 50 + 1, grid, False)
    for w, h in ((12, 1.5), (1.5, 12)): slab('Aim', f - .8, f + 1, r - w, r + w, 150 - h, 150 + h, dark, False)   # where to aim: at the height of the eyes
    for side in (-1, 1): slab('Post', f + 12, f + 26, r + side * 150 - 7, r + side * 150 + 7, -10, high - 25, dark)
    light(unreal.SpotLight, f - 420, r, HIGH - 45, 230., 1100., WHITE, pitch=-48., cone=(20., 40.), haze=.5)
    # its sign, like the boards with the metres
    at = r + wide / 2 + 75
    slab('Post', f + 5, f + 13, at - 4, at + 4, -10, 170, dark)
    slab('Board', f, f + 5, at - 54, at + 54, 118, 210, dark)
    text('15', f - 1.5, at, 176, 49., (235, 240, 250)); text('50 cm grid', f - 1.5, at, 136, 19, (150, 155, 165))

def line():
    top, body, mat = LOOK['top'], LOOK['deep'], LOOK['mat']
    long = GAP / 2. + STEP * SIDE
    for side in (-1, 1):
        a, b = side * GAP / 2., side * long
        slab('CounterTable', -DEEP, DEEP, a, b, 2 + TOP - 5, 2 + TOP, top)
        slab('CounterBody', -DEEP + 14, DEEP - 6, a + side * 8, b - side * 8, 0, 2 + TOP - 5, body)
        strip(-DEEP + 12, -DEEP + 14, a + side * 8, b - side * 8, 2 + TOP - 9, 2 + TOP - 6, GLOW['warm'])   # under the edge, on the player's side
        strip(DEEP - 3, DEEP, a, b, 2 + TOP - 3.4, 2 + TOP - 2, GLOW['line'])
        light(unreal.RectLight, -DEEP + 4, (a + b) / 2., 2 + TOP - 8, 10., 420., WARM, pitch=-70., yaw=0., size=(STEP * SIDE, 5.), haze=.3)
    for i, gun in enumerate(GUNS):
        side = -1 if i < SIDE else 1
        r = side * (GAP / 2. + STEP / 2. + STEP * (SIDE - 1 - i if i < SIDE else i - SIDE))
        slab('Mat', -27, 27, r - 78, r + 78, 2 + TOP - 1, 2 + TOP + .8, mat, False)   # the guns are black
        a = ACTORS.spawn_actor_from_class(unreal.RangeGunPlace, W(0, r, 2 + TOP + 1.), R(yaw=180))
        cls = unreal.load_class(None, '/Game/BluePrints/Weapon/%s.%s_C' % (gun, gun))
        assert cls, gun
        a.set_editor_property('gun', cls)
        keep(a, gun)
        light(unreal.SpotLight, -30, r, LOW - 6, 13., 420., (1., .84, .66), pitch=-84., cone=(14., 30.), haze=.6)   # each gun in its own light
        slab('Lamp', -36, -24, r - 6, r + 6, LOW - 5, LOW, body, False)
        strip(-34, -26, r - 4, r + 4, LOW - 6, LOW - 5, GLOW['spot'])
    # the low ceiling: two lines of light, and one on its edge to the hall
    for f in (-330., -700.):
        strip(f - 2, f + 2, -HALF + 60, HALF - 60, LOW - 1.5, LOW, GLOW['warm'])
        light(unreal.RectLight, f, 0, LOW - 4, 7., 900., WARM, pitch=-90., size=(2700., 6.), haze=.3)
    # from behind and above, so the player, the hands and the gun are not a dark shape
    for r in (-1160, -580, 0, 580, 1160): light(unreal.SpotLight, -720, r, LOW - 8, 38., 1100., (1., .88, .74), pitch=-27., cone=(12., 26.), haze=0.)
    strip(LIP, LIP + .4, -HALF + 14, HALF - 14, LOW + 16, LOW + 20, GLOW['white'])   # flat and well above the edge: lower or thicker, a hair of it shows from under the ceiling
    # what the hands and the gun are seen by: soft light from the ceiling just in front of the player
    light(unreal.RectLight, 60, 0, LOW - 8, 30., 700., (1., .93, .86), pitch=-100., size=(2600., 30.), haze=0.)
    # the back wall: the logo in the middle, light running down beside it
    t = unreal.load_asset(LOGO); wide, tall = 520., 520. * t.blueprint_get_size_y() / t.blueprint_get_size_x()
    say('logo', t.blueprint_get_size_x(), t.blueprint_get_size_y())
    sign = model(unreal.load_asset('/Engine/BasicShapes/Plane'), W(BACK + 3, 0, 205), unreal.MathLibrary.make_rot_from_xy(V(0, 1, 0), V(0, 0, -1)), V(wide / 100., tall / 100., 1.), logo_look(), False, 'Logo', False)
    for r in (-1250, -950, -480, 480, 950, 1250): light(unreal.SpotLight, BACK + 46, r, LOW - 6, 34., 560., WARM, pitch=-85., yaw=0., cone=(4., 34.), haze=.5)
    # along the back wall, out of the way
    for r in (-1090, -950, -810): put('SM_Prop_Gunrack_01', BACK + 40, r, z=0, turn=90, mat=LOOK['steel'])
    put('SM_Prop_Lockers_01', BACK + 45, 950, z=0, turn=90, mat=LOOK['steel'])
    a = ACTORS.spawn_actor_from_class(unreal.PlayerStart, W(-150, 0, 96), R(yaw=180))
    keep(a, 'Start')

def targets():
    for kind, metres, r, reach, gun in TARGETS:
        a = ACTORS.spawn_actor_from_class(unreal.RangeTargetPlace, W(metres * 100., r, 1), R())   # looks back at the counters
        a.set_editor_property('kind', getattr(unreal.RangeTarget, kind))
        a.set_editor_property('reach', float(reach))
        a.set_editor_property('gun', gun)
        keep(a, 'Target')
        assert abs(r) + reach < HALF - 60, 'this one walks into the wall: %s %d m' % (kind, metres)
        if kind == 'DUCK':   # something to duck behind
            f = metres * 100. - 130
            slab('Cover', f - 14, f + 14, r - 130, r + 130, 0, 104, LOOK['top'])
            strip(f - 14.6, f - 14, r - 130, r + 130, 99, 101, GLOW['line'])
    for f, r in ((3500., -900.), (1500., 850.)): light(unreal.SpotLight, f - 520, r, HIGH - 45, 420., 1500., WHITE, pitch=-50., cone=(18., 42.), shadow=True)

def build():
    del made[:]
    world = empty()
    rules(world)
    LOOK.update(floor=look('MI_HallConcrete', (.034, .035, .038), FLOOR, 0., .45), panel=look('MI_HallPanel', (.040, .041, .045), .48), deep=look('MI_HallDeep', (.010, .010, .012), .5),
                rubber=look('MI_HallRubber', (.075, .07, .065), .9), top=look('MI_HallTop', (.016, .016, .018), .22), mat=look('MI_HallMat', (.21, .21, .22), .85), steel=look('MI_HallMetal', (.05, .05, .056), .42, .8),
                board=look('MI_HallBoard', (.34, .34, .345), .8), grid=look('MI_HallGrid', (.15, .15, .155), .8))
    GLOW.update(white=glowing('MI_GlowWhite', WHITE, 7.), faint=glowing('MI_GlowFaint', WHITE, .8), warm=glowing('MI_GlowWarm', WARM, 6.), line=glowing('MI_GlowLine', WARM, 1.6), spot=glowing('MI_GlowSpot', (1., .84, .66), 9.))
    shell(); marks(); spray_wall(); line(); targets()
    say('built', len(made), 'pieces, lamps', sum(isinstance(a, unreal.Light) for a in made))
    say('saved', unreal.EditorLoadingAndSavingUtils.save_map(world, MAP))
LOOK, GLOW = {}, {}
build()
