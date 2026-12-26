# green_area.py : gives both ends of the green strip a purpose (2026-12-22). Same work for ShooterMap and Teams.
#   North: a transport helicopter clipped the road wall, tore a furrow through the trees and broke in two. The hole in the wall is a way in.
#   South: a checkpoint on a dirt track that leads from the town road through the fence gate to the airfield.
# Editor python: load the map first, then call build(); saving is up to the caller. Everything new lies in the folder GreenArea.
# It takes away trees, grass, two pieces of the road wall and moves a gate and three crates, so run it on a map that has not had it yet.
# After it: unreal.ShooterEditorUtils.build_navigation(), then save; the minimap picture is made by minimap_airfield.py.
# To undo: put Saved/Backups/20261222/Maps back.
import math, os, re, sys, unreal
sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'docs/props')); sys.dont_write_bytecode = True
from prop_list import PROPS   # what falls over or breaks: the game knows it by the pack's own mesh, never by a copy
PACK, OWN, FOLDER = '/Game/MilitaryPolygon/Models/', '/Game/Maps/GreenArea/', 'GreenArea'
LIB, V, R = unreal.EditorAssetLibrary, unreal.Vector, lambda pitch=0, yaw=0, roll=0: unreal.Rotator(roll, pitch, yaw)
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
made, PAINT = [], {}

def mesh(name):
    """The pack's mesh; if its collision is only a rough shape, our own copy that collides exactly as it looks."""
    parts = name.split('/')
    full = '%s_%s' % (parts[0], parts[-1])
    m = unreal.load_asset(PACK + full)
    assert isinstance(m, unreal.StaticMesh), full
    if parts[0] in PROPS: return m
    if m.get_editor_property('body_setup').get_editor_property('collision_trace_flag') == unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE: return m
    own = OWN + parts[-1]
    if not LIB.does_asset_exist(own):
        c = LIB.duplicate_asset(PACK + full, own)
        c.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        LIB.save_asset(own, False)
    return unreal.load_asset(own)

def paint(m, fallback=None):
    """Many models of the pack point at materials that were never made and show white: the pack's own sheet for that kind of thing"""
    n = m.static_materials[0].material_interface.get_name() if m.static_materials and m.static_materials[0].material_interface else ''
    if fallback is None:
        if n == 'AircraftBurntSHD': fallback = 'Air_Vehicle_Burnt_Mat'
        elif n == 'AircraftSHD': fallback = 'Air_Vehicle_Master_01_Mat'
        elif n in ('Vehicles', 'Vehicles2', 'VehicleSHD'): fallback = 'Land_Vehicle_Master_03_Mat'
        elif n == 'A_Veh_Burnt': fallback = 'Land_Vehicle_Master_Burnt_01_Mat'
        elif re.fullmatch(r'lambert\d*|[mM]ilitarySHD\d*|PolygonMilitary', n): fallback = 'PolygonMilitary_Texture_04_A_Mat'
        else: return None
    if not PAINT:
        for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'Material')) + unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'MaterialInstanceConstant')):
            PAINT[str(a.asset_name)] = str(a.package_name)
    assert fallback in PAINT, 'no material ' + fallback
    return unreal.load_asset(PAINT[fallback])

def ground(x, y, top=60):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    hit = unreal.SystemLibrary.line_trace_single(world, V(x, y, top), V(x, y, -200), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, made, unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit else -20.   # the grass; without a window the probe finds nothing and this is used

def put(name, x, y, up=0., yaw=0., pitch=0., roll=0., s=1., z=None, solid=True, mat=None):
    """up = height above the ground; s = size, one number or three"""
    m = mesh(name)
    a = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, V(x, y, (ground(x, y) if z is None else z) + up), R(pitch, yaw, roll))
    a.set_actor_scale3d(V(*s) if isinstance(s, tuple) else V(s, s, s))
    a.set_folder_path(FOLDER)
    a.set_actor_label('GA_%s_%d' % (name.split('/')[-1].replace('SM_', ''), len(made)))
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)   # a mesh cannot be given to a static one
    c.set_static_mesh(m)
    look = paint(m, mat)
    if look:
        for i in range(c.get_num_materials()): c.set_material(i, look)
    # The work light is one prop in three pieces: the stand falls and takes pole and lamps along
    prop, rider = name.split('/')[0] in PROPS, name.split('/')[-1] in ('SM_Prop_Light_Portable_Pole_01', 'SM_Prop_Light_Portable_Lights_01')
    if not prop: c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_collision_profile_name('BlockAll' if solid and not rider else 'NoCollision')
    made.append(a)
    return a

def whole(name, parts, x, y, **k):
    """A model that comes in several pieces around one origin"""
    z = ground(x, y)
    for p in parts: put(name + '/' + p, x, y, z=z, **k)

def named(a, name):
    a.set_folder_path(FOLDER); a.set_actor_label('GA_%s_%d' % (name, len(made))); made.append(a)

NOISE = """struct F { float h(float2 p) { p = frac(p * float2(123.34, 345.45)); p += dot(p, p + 34.345); return frac(p.x * p.y); }
 float n(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); return lerp(lerp(h(i), h(i + float2(1, 0)), f.x), lerp(h(i + float2(0, 1)), h(i + 1), f.x), f.y); }
 float b(float2 p) { return n(p) * .55 + n(p * 2.1 + 7) * .3 + n(p * 4.3 + 3) * .15; } } q; float h = 1 - uv.y;"""
SMOKE = NOISE + """float c = .5 + (q.n(float2(h * 2 - t * .12, 3)) - .5) * .35 * h + h * .1, w = lerp(.1, .42, pow(h, .7));
float a = smoothstep(1, .25, abs(uv.x - c) / w) * smoothstep(.12, .5, q.b(float2(uv.x * 4, h * 5 - t * .35))) * smoothstep(0, .06, h) * smoothstep(1, .35, h);
return float4(lerp(float3(.018, .016, .02), float3(.09, .075, .09), h), saturate(a * .9));"""
FLAME = NOISE + """float x = (uv.x - .5) * 2 + (q.n(float2(uv.x * 2, h * 2 - t * 1.6)) - .5) * h * 1.1, w = .62 * pow(1 - h, .7) * smoothstep(-.1, .25, h);
float a = smoothstep(w, w * .35, abs(x)) * smoothstep(.2, .5, q.b(float2(uv.x * 3, h * 2.4 - t * 1.9)) + (1 - h) * .3);
return float4(lerp(float3(5, 2.2, .35), float3(3, .45, .04), saturate(h * 1.2 + abs(x))), saturate(a * .9));"""

def material(name, code):
    """A sheet that always turns to the eye and draws moving smoke or fire; costs next to nothing"""
    own = OWN + name
    if LIB.does_asset_exist(own): return unreal.load_asset(own)
    M = unreal.MaterialEditingLibrary
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, OWN[:-1], unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    new = lambda c: M.create_material_expression(m, c)
    def custom(code, out, pins):
        c = new(unreal.MaterialExpressionCustom)
        c.set_editor_property('code', code); c.set_editor_property('output_type', out)
        ins = []
        for n in pins:
            i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
        c.set_editor_property('inputs', ins)
        for n, (e, o) in pins.items(): assert M.connect_material_expressions(e, o, c, n), n
        return c
    def minus(a, b):
        s = new(unreal.MaterialExpressionSubtract); M.connect_material_expressions(a, '', s, 'A'); M.connect_material_expressions(b, '', s, 'B'); return s
    uv, time = new(unreal.MaterialExpressionTextureCoordinate), new(unreal.MaterialExpressionTime)
    look = custom(code, unreal.CustomMaterialOutputType.CMOT_FLOAT4, {'uv': (uv, ''), 't': (time, '')})
    for pick, prop in (('rgb', unreal.MaterialProperty.MP_EMISSIVE_COLOR), ('a', unreal.MaterialProperty.MP_OPACITY)):
        k = new(unreal.MaterialExpressionComponentMask)
        for ch in 'rgba': k.set_editor_property(ch, ch in pick)
        M.connect_material_expressions(look, '', k, ''); M.connect_material_property(k, '', prop)
    here, eye, spot = new(unreal.MaterialExpressionObjectPositionWS), new(unreal.MaterialExpressionCameraPositionWS), new(unreal.MaterialExpressionWorldPosition)
    size = new(unreal.MaterialExpressionVectorParameter); size.set_editor_property('parameter_name', 'Size'); size.set_editor_property('default_value', unreal.LinearColor(*((520, 1700, 0, 0) if 'Smoke' in name else (75, 105, 0, 0))))
    turn = custom('float3 r = normalize(cross(float3(0, 0, 1), float3(eye.xy, 0) + float3(.001, 0, 0))); return off + r * (uv.x - .5) * size.x + float3(0, 0, (.5 - uv.y) * size.y);', unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                  {'uv': (uv, ''), 'eye': (minus(eye, here), ''), 'off': (minus(here, spot), ''), 'size': (size, '')})
    M.connect_material_property(turn, '', unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    M.recompile_material(m); LIB.save_asset(own, False)
    return m

def sheet(name, code, x, y, z, wide, high):
    """z = the lower edge"""
    a = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, V(x, y, z + high / 2.), R(roll=90))
    a.set_actor_scale3d(V(wide / 100., high / 100., wide / 100.))
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.load_asset('/Engine/BasicShapes/Plane'))
    c.set_material(0, material(name, code))
    c.set_collision_profile_name('NoCollision'); c.set_cast_shadow(False)
    c.set_editor_property('can_ever_affect_navigation', False)
    c.set_editor_property('bounds_scale', 2.)
    named(a, name)

def fire(x, y, z):
    """A small fire with its glow"""
    sheet('M_WreckFire', FLAME, x, y, z, 75, 105)
    a = ACTORS.spawn_actor_from_class(unreal.PointLight, V(x, y, z + 55), R())
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
    c.set_intensity(2.4); c.set_light_color(unreal.LinearColor(1., .3, .07, 1.)); c.set_attenuation_radius(450.)
    c.set_cast_shadows(False)
    named(a, 'Glow')

def lamp(x, y, z):
    a = ACTORS.spawn_actor_from_class(unreal.PointLight, V(x, y, z), R())
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property('intensity_units', unreal.LightUnits.CANDELAS)
    c.set_intensity(2.5); c.set_light_color(unreal.LinearColor(1., .72, .42, 1.)); c.set_attenuation_radius(420.); c.set_cast_shadows(False)
    named(a, 'Lamp')

def off(p, a, b):
    """distance from p to the line a-b"""
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0., min(1., ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)

def near(p, path): return min(off(p, a, b) for a, b in zip(path, path[1:]))

def road(path, wide, lap=170):
    """Dirt track along the points"""
    for i, (a, b) in enumerate(zip(path, path[1:])):
        l = math.hypot(b[0] - a[0], b[1] - a[1]) + 2 * lap
        yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])) - 90
        g = max(ground(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for t in (.1, .5, .9))
        u = (math.sin(math.radians(yaw)) * lap, -math.cos(math.radians(yaw)) * lap)   # start a little before the point
        put('SM_Env_DirtRoad_Straight_01', a[0] + u[0], a[1] + u[1], yaw=yaw, s=(wide / 267., l / 842., .5), z=g - 10 + i * .7)

# ---- where things lie
CRASH = [(-5745, -950), (-5560, 300), (-5400, 1500)]
WRECK, TAIL = (-5400, 1330), (-5700, 330)
TRACK = [(-12430, -1050), (-12580, -150), (-12420, 700), (-12240, 1700), (-12225, 2940)]
FOOT = [[(-5700, 500), (-6300, 560), (-7050, 700)], [(-10650, 1300), (-11500, 1000), (-12250, 800)]]   # worn paths through the grass to the old camp

def clear():
    """Trees, grass and wall in the way"""
    gone = {'trees': [], 'grass': 0, 'other': 0}
    for a in ACTORS.get_all_level_actors():
        if not isinstance(a, unreal.StaticMeshActor) or not a.static_mesh_component.static_mesh: continue
        n, l = a.static_mesh_component.static_mesh.get_name(), a.get_actor_bounds(False)[0]
        p = (l.x, l.y)
        if not (-14300 < l.x < -4000 and -1300 < l.y < 3400): continue
        big = 'Tree' in n and 'Bush' not in n
        low = 'Grass' in n or 'Bush' in n or 'Plant' in n or 'Flowers' in n
        if big and (near(p, CRASH) < 330 or near(p, TRACK) < 330 or math.dist(p, WRECK) < 560 or math.dist(p, (-11800, 1000)) < 420 or math.dist(p, (-12900, 1150)) < 430):
            gone['trees'].append((n.split('_SM_')[0], round(l.x), round(l.y))); a.destroy_actor()
        elif low and (near(p, CRASH) < 190 or near(p, TRACK) < (300 if 'Tree_Bush' in n else 215) or math.dist(p, WRECK) < 380 or math.dist(p, TAIL) < 260 or min(near(p, f) for f in FOOT) < 75
                      or (-11980 < p[0] < -11340 and 740 < p[1] < 1520) or math.dist(p, (-12930, 1180)) < 330):
            gone['grass'] += 1; a.destroy_actor()
        elif ('Barrier_Tall_Group' in n and (math.dist(p, (-5660, -1071)) < 120 or math.dist(p, (-12418, -1077)) < 120)):
            gone['other'] += 1; a.destroy_actor()
    return gone

def move(name, at, to, yaw=None):
    for a in ACTORS.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh and name in a.static_mesh_component.static_mesh.get_name():
            c = a.get_actor_bounds(False)[0]
            if math.dist((c.x, c.y), at) < 60:
                l = a.get_actor_location()
                a.set_actor_location(V(l.x + to[0] - at[0], l.y + to[1] - at[1], l.z), False, False)
                if yaw is not None: a.set_actor_rotation(R(yaw=yaw), False)
                return a
    raise Exception('not found: %s at %s' % (name, at))

def north():
    # the wall the helicopter came through
    put('SM_Prop_Barrier_Tall_01', -5306, -1000, yaw=90)
    put('SM_Prop_Barrier_Tall_05', -5480, -1000, yaw=90)
    put('SM_Prop_Barrier_Tall_01', -6014, -1000, yaw=90)
    put('SM_Prop_Barrier_Tall_06', -5930, -760, yaw=70)
    put('SM_Prop_Rubble_Pile_03', -5570, -880, yaw=30)
    put('SM_Prop_Rubble_Pile_04', -5830, -930, yaw=80)
    # furrow with the earth it threw up
    road([(-5690, -420), (-5560, 300), (-5470, 950)], 330)
    put('SM_Prop_Barrier_Base_Dirt_01', -5310, 60, up=-14, yaw=82, s=(1., 1., .9))
    put('SM_Prop_Barrier_Base_Dirt_01', -5790, 860, up=-14, yaw=80, s=(.8, 1., .8))
    put('SM_Env_Crater_01', WRECK[0], WRECK[1] + 60, up=-6, s=(2., 2., 1.1), mat='Road_Texture_Mat')
    # the wreck
    put('SM_Veh_Helicopter_Transport_01_Destroyed_Front', WRECK[0], WRECK[1], up=-8, yaw=12)
    put('SM_Veh_Helicopter_Transport_01_Destroyed_Back', TAIL[0], TAIL[1], yaw=-48)
    put('SM_Veh_Helicopter_Transport_01/SM_Veh_Helicopter_Transport_01_Door_1', -5250, 560, up=-100, yaw=25, pitch=90, mat='Air_Vehicle_Burnt_Mat')
    for i, (n, x, y, yaw) in enumerate([(1, -5640, 40, 20), (2, -5420, 520, 100), (3, -5590, 800, 210), (1, -5880, 560, 140), (3, -5500, -250, 60), (2, -5120, 980, 300)]):
        put('SM_Prop_Vehicle_Debris_0%d' % n, x, y, yaw=yaw)
    fire(-5470, 960, ground(-5470, 960)); fire(-5645, 400, ground(-5645, 400))
    sheet('M_WreckSmoke', SMOKE, -5450, 1060, 120, 520, 1700)
    # broken trees along its way
    for x, y, s in [(-5790, -160, 1.3), (-5400, -180, 1.5), (-5690, 1160, 1.4), (-5290, 330, 1.2)]: put('SM_Generic_TreeStump_01', x, y, up=-4, yaw=x % 360, s=s)
    put('SM_Generic_TreeDead_01', -5400, -60, up=30, yaw=20, pitch=-82, s=1.1)
    put('SM_Generic_TreeDead_01', -5860, 1250, up=30, yaw=150, pitch=-80, s=1.2)
    # the load that fell out
    put('SM_Prop_Crate_Wood_01', -5560, 1010, yaw=35)
    put('SM_Prop_Crate_Ammo_01', -5650, 700, yaw=-20)
    put('SM_Prop_Crate_Tuckbox_01', -5330, 830, yaw=65)
    put('SM_Prop_Crate_Tuckbox_01', -5790, 480, yaw=10)
    # people who got to it from the airfield
    put('SM_Prop_Barrier_Base_Row_01', -5760, 1480, yaw=60)
    put('SM_Prop_Barrier_Base_Row_02', -5010, 1300, yaw=80)
    put('SM_Prop_Bed_Stretcher_01', -5180, 1640, yaw=20)
    put('SM_Prop_MedicalBox_01', -5290, 1720, yaw=-30)
    put('SM_Prop_Generator_Small_01', -5450, 2010, yaw=15)
    z = ground(-5560, 1900)
    for q in ('SM_Prop_Light_Portable_01', 'SM_Prop_Light_Portable_Pole_01', 'SM_Prop_Light_Portable_Lights_01'): put('SM_Prop_Light_Portable_01/' + q, -5560, 1900, z=z, yaw=165)

def south():
    move('Crate_Cube_02', (-12397, -950), (-12830, -640))
    move('Crate_Cube_01', (-12547, -988), (-12960, -600))
    move('Crate_Cube_03', (-12545, -988), (-12958, -600))
    move('Road_Lights_01', (-12445, -1167), (-12730, -1167))
    move('Fence_Gate_01', (-12221, 2644), (-12221, 2644), yaw=-97)   # the gate stands open along the track
    road(TRACK, 400)
    # the barrier, opened, and the guard's hut
    z = ground(-12140, 640)
    put('SM_Prop_Road_Barrier_01', -12140, 640, z=z)
    lift = math.radians(68)
    put('SM_Prop_Road_Barrier_01/SM_Prop_Road_Barrier_Arm_01', -12140 - 110 * math.sin(lift), 640, z=z + 110 - 110 * math.cos(lift), pitch=-68)
    put('SM_Prop_Road_Barrier_01/SM_Prop_Road_Barrier_Base_01', -12140, 640, z=z)
    put('SM_Bld_Plywood_Shed_Small_01', -11720, 1130, yaw=90)
    z = ground(-11720, 1130) + 52   # its floor
    put('SM_Prop_Table_Metal', -11455, 1330, z=z, yaw=90, s=.8)
    put('SM_Prop_Radio_01', -11450, 1370, z=z + 77.5, yaw=190)
    put('SM_Prop_Chair_Folding_01', -11560, 1320, z=z, yaw=-90)
    put('SM_Prop_Bed_Military_01', -11465, 935, z=z)
    put('SM_Prop_Crate_Ammo_01', -11590, 870, z=z, yaw=5)
    lamp(-11600, 1130, z + 185)
    # sandbags that look up the track to the town
    put('SM_Prop_Barrier_Base_Row_02', -12860, 560, yaw=0)
    put('SM_Prop_Barrier_Base_Row_01', -13120, 700, yaw=78)
    put('SM_Prop_Barrier_Base_Row_01', -11960, 420, yaw=-8)
    put('SM_Prop_Barrier_06', -12330, 330, yaw=14)
    put('SM_Prop_Barrier_06', -12690, 200, yaw=-6)
    # the net with the radio table, and the truck next to it
    put('SM_Bld_CamoNet_Tent_03', -12930, 1180, yaw=90)
    z = ground(-12960, 1240)
    put('SM_Prop_Table_Metal', -12960, 1240, yaw=90)
    put('SM_Prop_Radio_01', -12950, 1270, z=z + 95, yaw=100)
    put('SM_Prop_Briefing_Board_01', -13080, 1060, yaw=70)
    put('SM_Prop_Chair_Folding_01', -12860, 1180, yaw=-60)
    put('SM_Prop_Crate_Ammo_01', -12760, 1420, yaw=12)
    put('SM_Prop_Crate_Tuckbox_01', -13090, 1400, yaw=88)
    truck = ['SM_Veh_Truck_01' + q for q in ('', '_Canopy', '_Canopy_Structure', '_Glass', '_SteeringW', '_Tanker', '_Tray', '_Wheel_fl', '_Wheel_fr', '_Wheel_rl', '_Wheel_rr') if q != '_Tanker']
    z = ground(-11830, 1890)
    for q in truck: put('%s/%s' % (q if 'Canopy' in q or q.endswith('_Tray') else 'SM_Veh_Truck_01', q), -11830, 1890, z=z, yaw=172, mat='Glass' if q.endswith('Glass') else 'Land_Vehicle_Master_01_Mat')
    put('SM_Prop_Barrel_Stack_01', -12560, 1960, yaw=20)
    put('SM_Prop_Pallet_01', -12640, 2120, yaw=5)
    put('SM_Prop_Crate_Wood_01', -12650, 2140, up=14, yaw=10)
    z = ground(-11960, 700)
    for q in ('SM_Prop_Light_Portable_01', 'SM_Prop_Light_Portable_Pole_01', 'SM_Prop_Light_Portable_Lights_01'): put('SM_Prop_Light_Portable_01/' + q, -11980, 760, z=z, yaw=20)
    put('SM_Prop_Cone_01', -12330, -560); put('SM_Prop_Cone_01', -12700, -520, yaw=40)

def bots():
    """Places on their rounds, looking where someone would come from"""
    for x, y, yaw in [(-5600, 1230, -80), (-5130, 1180, 170), (-12870, 720, -75), (-12100, 1500, 95)]:
        a = ACTORS.spawn_actor_from_class(unreal.BotHintPoint, V(x, y, ground(x, y) + 90), R(yaw=yaw))
        a.set_editor_property('hint_type', unreal.BotHintType.PATROL_POINT)
        named(a, 'BotPlace')

def rocks():
    """The rocks next to the wreck were white for want of a material"""
    for a in ACTORS.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh:
            m, l = a.static_mesh_component.static_mesh, a.get_actor_location()
            if 'Env_Rock_0' in m.get_name() and -14300 < l.x < -4000 and -700 < l.y < 2700 and paint(m): a.static_mesh_component.set_material(0, paint(m))

def build():
    del made[:]
    gone = clear()
    rocks(); north(); south(); bots()
    unreal.log('[GLOCK] trees gone %d, grass %d, wall %d, new %d' % (len(gone['trees']), gone['grass'], gone['other'], len(made)))
    return gone
