# The two looks of the smoke grenade's cloud (Source/Shooter/Weapon/SmokeCloud.cpp), in /Game/BluePrints/Weapon/Smoke:
#   M_SmokeWall : the smoke. Walks along each line of sight through the cells the code paints ("Cells") and stops where it is thick. Close to
#                 the eye it is a haze (about a metre of sight), further on a wall: whoever is a hand's breadth inside cannot be seen.
#   T_SmokePuffs : the round lumps on it, made here from a heap of balls: how high they are and which way they slope.
#   M_SmokeCore : the solid blocks deep inside. Never seen themselves; they write depth, so flashes, tracers, beams and the outlines of guns,
#                 which are painted after the smoke, are covered too.
# How thick, how big and how long is in SmokeCloud.cpp, because bots, aim assist and crosshair use the same numbers. Here is only the look: LOOK.
# Before 2026-12-22: docs/wave_0.5.0/make_smoke_material.py (M_SmokeCloud, still used if these two are missing).
# The game holds both materials from its start and they cannot be changed then: to repeat, delete M_SmokeWall.uasset and M_SmokeCore.uasset in
# Content/BluePrints/Weapon/Smoke first, with no game or editor open.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_smoke.py -nullrhi
import array, os, random, struct, unreal, zlib
A, E, P = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.MaterialProperty
PATH = '/Game/BluePrints/Weapon/Smoke'
LOOK = dict(
    Lumps=(.90, .55, .90, .25),     # how far the lumps push the edge out (in m), where the smoke begins, where it is full, share of the small lumps
    Sizes=(760, 300, 0, 0),         # how far apart the big and the small lumps repeat, in cm (four across)
    Tune=(.5, .35, .8, .75),         # brightness, that of lamps, how much the lumps stand out in the light, how grey
    SkyTint=(.86, .84, .92, .5),    # light from the sky, and how much
    Floor=(1, .92, .85, .08),       # what is left in the dark
    Inside=(1.2, 1.36, 1.5, 0),     # for whoever stands in it: lighter, and grey (the maps' colours are warm)
    Glare=(.25, .75, .25, .03))     # close to strong lamps: from this brightness on the screen it takes less and less, never more than that; what is left under the lumps, and in the dark
say = lambda t: unreal.log_warning('[PY] ' + t)

WALL = '''
if (Parameters.TwoSidedSign > 0) return 0;   // the far sides of the box: they are there from inside as well
const float Cell = 40; const float3 Num = float3(34, 34, 28);
float3 Dir = normalize(WP - Cam);
float3 Inv = 1.0 / (abs(Dir) < 1e-5 ? 1e-5 : Dir);
float3 A0 = (Least.xyz - Cam) * Inv, B0 = (Most.xyz - Cam) * Inv;
float3 Lo = min(A0, B0), Hi = max(A0, B0);
float T0 = max(max(Lo.x, max(Lo.y, Lo.z)), 3.0), T1 = min(Hi.x, min(Hi.y, Hi.z));
T1 = min(T1, Depth / max(dot(Dir, ResolvedView.ViewForward), 0.05));
if (T1 <= T0) return 0;
const float Age = State.x, Share = State.y, Gone = State.z, Lead = State.w, Soft = 100;
const float Fading = saturate(Gone * 5), Relief = Lumps.x;
float CosS = dot(Dir, ToSun.xyz);
float Phase = 0.72 + 0.9 * pow(saturate(CosS), 6.0) + 0.18 * saturate(-CosS);
float3 SunRaw = SunLight.rgb * 0.3183 * 0.8 * Tune.x; float SunL = dot(SunRaw, float3(0.3, 0.59, 0.11)); float3 SunC = lerp(SunRaw, SunL.xxx, Tune.w);
float3 Body = (Own.xyz - Cam) * Own.w; float Long = max(dot(Body, Body), 1);   // third person: the way from the camera to one's own body
float3 Mid = Corner.xyz + float3(17.5, 17.5, 14.5) * Cell;
const float3x3 Turn = float3x3(0.7830, 0.5084, 0.3584, -0.5446, 0.8387, 0, -0.3006, -0.1952, 0.9336);   // the heap of balls lies askew, or one sees its rows
float3 LampC = Lamp.rgb * (0.3183 * Tune.x * Tune.y); float LampL = dot(LampC, float3(0.3, 0.59, 0.11)) * ResolvedView.PreExposure;   // as bright as the screen shows it
float Swell = 1 + 1.6 * exp(-Age * 2.6);     // while it is pushed out the lumps grow with it; afterwards the two layers slide through each other
float T = T0 + 8 * InterleavedGradientNoise(Parameters.SvPosition.xy, ResolvedView.StateFrameIndexMod8), Last = 0, Known = 0;
float3 Sum = 0; float Through = 1;
LOOP for (int i = 0; i < 112; ++i)
{
	if (T >= T1 || Through < 0.012) break;
	float3 At = Cam + Dir * T;
	float3 C = clamp((At - Corner.xyz) / Cell, 0.5, Num - 0.5);
	float Zf = C.z - 0.5, Z0 = floor(Zf), Z1 = min(Z0 + 1, Num.z - 1);
	float2 UvA = float2((Z0 * Num.x + C.x) / (Num.x * Num.z), C.y / (2 * Num.y)), UvB = float2((Z1 * Num.x + C.x) / (Num.x * Num.z), UvA.y);
	float4 V = lerp(Cells.SampleLevel(CellsSampler, UvA, 0), Cells.SampleLevel(CellsSampler, UvB, 0), Zf - Z0);
	float F = V.r * 2 - 1 + Lead;            // depth in the gas in metres: 0 = its edge
	float Off = Lumps.y - Relief - F;        // the furthest lump is this far away at least
	// Outside: a step as long as that. Came in with a long one: back, and on in short ones
	if (Off > 0) { Last = T < Known ? 8 : 8 + Off * Soft * 0.6; T += Last; continue; }
	if (Last > 12) { Known = T; T -= Last - 8; Last = 8; continue; }
	Last = 8;
	float Dt = min(lerp(lerp(12, 8, saturate((T - 50) * 0.01)), 20, Fading), T1 - T);
	// Lumps only in the rim: deep inside it is even
	float Rough = max(saturate((0.9 - F) * 4), Fading * 0.6), High = 0.6, Under = 1, Ridge = 0.6; float3 N = 0;
	const bool Glows = LampL > Glare.x && T > 150 && Through > 0.1;   // under a strong lamp the lumps are shaded even where it is dense at once
	BRANCH if (Rough > 0 || Glows)
	{
		float4 Low = lerp(Cells.SampleLevel(CellsSampler, UvA + float2(0, 0.5), 0), Cells.SampleLevel(CellsSampler, UvB + float2(0, 0.5), 0), Zf - Z0);
		float3 Q = (At - Mid) * Swell;
		float4 Big = Puffs.SampleLevel(PuffsSampler, mul(Turn, Q - float3(4, 3, 10) * Age) / Sizes.x, 0), Little = Puffs.SampleLevel(PuffsSampler, mul(Turn, Q + float3(6, 9, -14) * Age).yzx / Sizes.y + 0.37, 0);
		High = lerp(Big.r, Little.r, Lumps.w);
		float3 Up = mul((Big.gba - 0.502) * ((1 - Lumps.w) / Sizes.x) + (Little.agb - 0.502) * (Lumps.w / Sizes.y), Turn);
		N = Low.rgb * 2 - 1.004 - Up * (24 * 100 * Relief * Low.a * Tune.z);
		N *= rsqrt(max(dot(N, N), 1e-4));
		// The shade of the lumps under a lamp, in full: beside walls they may not bulge out, but they still have to be seen
		float3 Ball = Low.rgb * 2 - 1.004 - Up * (24 * 100 * Relief * Tune.z);
		Under = lerp(Glare.z, 1.25, saturate(Ball.z * rsqrt(max(dot(Ball, Ball), 1e-4)) * 0.5 + 0.5)) * lerp(0.45, 1.1, High);
		Ridge = High;
		High = lerp(0.6, High, Rough);
		F += Relief * Low.a * High;
	}
	else F += Relief * High;
	// They only push the edge out. Half a metre inside it is full whatever they do: that is what the game counts on
	Off = distance(At - Cam, Body * saturate(dot(At - Cam, Body) / Long));     // how far from the eye
	float D = smoothstep(Lumps.y, Lumps.z, F) * lerp(1, lerp(0.3, 1.7, High), Fading);
	if (D < 0.003) { T += Dt; continue; }
	float A = 1 - exp(-D * lerp(Thick.x, Thick.y, smoothstep(Thick.z, Thick.w, Off)) * 0.01 * Share * Dt);
	// Dense at once: seen from outside that is still the skin of the cloud, not the even light for whoever stands in it
	float Face = Glows ? max(Rough, saturate((T - 150) * 0.01) * saturate((LampL - Glare.x) * 2)) : Rough;
	float Day = lerp(0.5, 1.25 * pow(saturate(dot(N, ToSun.xyz) * 0.55 + 0.45), 1.4), Face), Crease = lerp(0.8, lerp(0.35, 1.15, Face > Rough ? Ridge : High), Face), Open = lerp(0.6, 0.6 + 0.4 * N.z, Face);
	// Lamps: below Glare.x as they are. Above it a soft limit, or the cloud is a white patch; and as they hang above, the lumps get a dark underside
	float Lit = V.a * V.a, Dim = min(0.04, Glare.w / max(LampL, 0.001)), Bright = LampL * (Lit + Dim), Room = Glare.y - Glare.x;
	float Keep = Bright > Glare.x ? (Glare.x + Room * (1 - exp((Glare.x - Bright) / Room))) / Bright : 1;
	Under = lerp(1, Under, saturate(1.5 - 1.5 * Keep) * saturate(Face * 3));
	float3 Light = SunC * (V.g * lerp(0.85, Phase, Face) * Day * Crease) + SunL * lerp(SkyTint.rgb, SunRaw / max(SunL, 1e-3), 0.4) * (V.b * SkyTint.a * Open * Crease) + SunL * Floor.rgb * Floor.a
		+ LampC * (Lit * Crease * Under + Dim) * Keep;
	Light *= lerp(Inside.rgb, 1, Face);
	Sum += Light * A * Through; Through *= 1 - A;
	T += Dt;
}
if (Through < 0.012) { Sum /= 1 - Through; Through = 0; }   // nothing at all comes through a wall
return float4(Sum, 1 - Through);
'''

# A block appears when the gas is well past it (Grow.x), and is out of the way close to the eye (Grow.z). Taken away = all its corners in one
# point, far below. The others are a little larger than their cells: a flash finds the finest gap between two
CORE = '''
float3 Mid = Corner.xyz + Place;
float3 Body = (Own.xyz - Cam) * Own.w;
if (Way >= Grow.x || distance(Mid - Cam, Body * saturate(dot(Mid - Cam, Body) / max(dot(Body, Body), 1))) < Grow.z) return Mid - WP - float3(0, 0, 60000);
return (WP - Mid) * 0.03;
'''

def open_material(name):
    if E.does_asset_exist(PATH + '/' + name): raise Exception('delete %s.uasset first, see above' % name)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PATH, unreal.Material, unreal.MaterialFactoryNew())

def node(m, kind, y, **values):
    e = A.create_material_expression(m, kind, -900, y)
    for k, v in values.items(): e.set_editor_property(k, v)
    return e

def sampler(t):
    if 'MASKS' in str(t.get_editor_property('compression_settings')): return unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    return unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if t.get_editor_property('srgb') else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR

def vector(m, y, name, value): return (node(m, unreal.MaterialExpressionVectorParameter, y, parameter_name=name, default_value=unreal.LinearColor(*value)), 'RGBA')

def custom(m, code, kind, inputs, title):
    """The code node with its inputs {name: (expression, output)}"""
    c = A.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
    pins = []
    for n in inputs: i = unreal.CustomInput(); i.set_editor_property('input_name', n); pins.append(i)
    for k, v in dict(inputs=pins, code=code, output_type=kind, description=title).items(): c.set_editor_property(k, v)
    for n, (e, out) in inputs.items():
        if not A.connect_material_expressions(e, out, c, n): unreal.log_error('[PY] %s: not connected %s' % (title, n))
    return c

def finish(m, name):
    A.recompile_material(m)
    say('%s saved %s' % (name, E.save_loaded_asset(m, False)))

def puffs():
    """A heap of balls that repeats on all sides: red = height, the other three = slope"""
    n, rnd = 64, random.Random(7)
    heap = array.array('d', [0.0]) * (n * n * n)
    for cell in range(64):
        mid = [(c + .5 + rnd.uniform(-.3, .3)) * n / 4 for c in (cell % 4, cell // 4 % 4, cell // 16)]
        r = rnd.uniform(.84, 1.16) * n / 4; reach = int(r) + 1
        for z in range(-reach, reach + 1):
            pz = int(mid[2]) + z; dz = (pz + .5 - mid[2]) ** 2
            for y in range(-reach, reach + 1):
                py = int(mid[1]) + y; dy = dz + (py + .5 - mid[1]) ** 2
                if dy >= r * r: continue
                row = (pz % n * n + py % n) * n
                for x in range(-reach, reach + 1):
                    px = int(mid[0]) + x; d = 1 - (dy + (px + .5 - mid[0]) ** 2) / (r * r)
                    if d > 0: heap[row + px % n] += d ** 8     # the highest ball wins, with a soft fold between two
    high = [min(1.0, v ** .125) for v in heap]
    say('lumps: %.2f high on average' % (sum(high) / len(high)))
    wide, picture = n * 8, bytearray(n * 8 * n * 8 * 4)
    byte = lambda v: max(0, min(255, int(v * 255 + .5)))
    at = lambda x, y, z: high[(z % n * n + y % n) * n + x % n]
    for z in range(n):
        for y in range(n):
            o = ((z // 8 * n + y) * wide + z % 8 * n) * 4
            for x in range(n):
                g = [(a - b) * n / 2 / 24 + .5 for a, b in ((at(x + 1, y, z), at(x - 1, y, z)), (at(x, y + 1, z), at(x, y - 1, z)), (at(x, y, z + 1), at(x, y, z - 1)))]
                picture[o:o + 4] = bytes((byte(high[(z * n + y) * n + x]), byte(g[0]), byte(g[1]), max(1, byte(g[2])))); o += 4
    chunk = lambda kind, data: struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    file = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + 'T_SmokePuffsFlat.png'
    with open(file, 'wb') as f: f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', wide, wide, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(b''.join(b'\0' + bytes(picture[y * wide * 4:(y + 1) * wide * 4]) for y in range(wide)))) + chunk(b'IEND', b''))
    t = unreal.AssetImportTask()
    for k, v in dict(filename=file, destination_path=PATH, destination_name='T_SmokePuffsFlat', automated=True, replace_existing=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); os.remove(file)
    flat = unreal.load_asset(PATH + '/T_SmokePuffsFlat')
    own = PATH + '/T_SmokePuffs'
    v = unreal.load_asset(own) if E.does_asset_exist(own) else unreal.AssetToolsHelpers.get_asset_tools().create_asset('T_SmokePuffs', PATH, unreal.VolumeTexture, unreal.VolumeTextureFactory())
    for a in (flat, v):
        for k, x in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True).items(): a.set_editor_property(k, x)
    for k, x in dict(source2d_tile_size_x=n, source2d_tile_size_y=n, source2d_texture=flat).items(): v.set_editor_property(k, x)
    say('T_SmokePuffs saved %s %s' % (E.save_loaded_asset(flat, False), E.save_loaded_asset(v, False)))
    return v

def wall(lumps):
    m = open_material('M_SmokeWall')
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, disable_depth_test=True,
                     translucency_pass=unreal.MaterialTranslucencyPass.MTP_AFTER_DOF).items(): m.set_editor_property(k, v)
    inputs = dict(WP=(node(m, unreal.MaterialExpressionWorldPosition, -400), ''), Cam=(node(m, unreal.MaterialExpressionCameraPositionWS, -300), ''), Depth=(node(m, unreal.MaterialExpressionSceneDepth, -200), ''))
    inputs['Puffs'] = (node(m, unreal.MaterialExpressionTextureObject, -100, texture=lumps, sampler_type=sampler(lumps)), '')
    blank = next(t for t in (unreal.load_asset(p) for p in ('/Engine/EngineMaterials/Good64x64TilingNoiseHighFreq', '/Engine/EngineResources/WhiteSquareTexture', '/Engine/EngineResources/Black')) if t)
    inputs['Cells'] = (node(m, unreal.MaterialExpressionTextureObjectParameter, 100, parameter_name='Cells', texture=blank, sampler_type=sampler(blank)), '')
    given = dict(Corner=(0, 0, 0, 0), Least=(0, 0, 0, 0), Most=(1360, 1360, 1120, 0), State=(5, 1, 0, 0), Thick=(.8, 24, 70, 225), ToSun=(0, 0, 1, 0), SunLight=(10, 10, 10, 1), Lamp=(0, 0, 0, 0), Own=(0, 0, 0, 0))
    for i, (n, v) in enumerate(list(given.items()) + list(LOOK.items())): inputs[n] = vector(m, 200 + i * 60, n, v)
    c = custom(m, WALL, unreal.CustomMaterialOutputType.CMOT_FLOAT4, inputs, 'Smoke wall')
    for y, part, to in ((0, 'rgb', P.MP_EMISSIVE_COLOR), (120, 'a', P.MP_OPACITY)):
        k = A.create_material_expression(m, unreal.MaterialExpressionComponentMask, -50, y)
        for ch in 'rgba': k.set_editor_property(ch, ch in part)
        A.connect_material_expressions(c, '', k, ''); A.connect_material_property(k, '', to)
    finish(m, 'M_SmokeWall')

def core():
    m = open_material('M_SmokeCore')
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_OPAQUE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT).items(): m.set_editor_property(k, v)
    A.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    inputs = dict(
        WP=(node(m, unreal.MaterialExpressionWorldPosition, -300, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS), ''),
        Cam=(node(m, unreal.MaterialExpressionCameraPositionWS, -200), ''),
        Way=(node(m, unreal.MaterialExpressionPerInstanceCustomData, -100, data_index=0), ''),
        Place=(node(m, unreal.MaterialExpressionPerInstanceCustomData3Vector, 0, data_index=1), ''),
        Corner=vector(m, 100, 'Corner', (0, 0, 0, 0)), Grow=vector(m, 200, 'Grow', (1000, 0, 200, 0)), Own=vector(m, 300, 'Own', (0, 0, 0, 0)))
    c = custom(m, CORE, unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs, 'Smoke core')
    if not A.connect_material_property(c, '', P.MP_WORLD_POSITION_OFFSET): unreal.log_error('[PY] core: no offset')
    # The same limit as for the smoke in front
    t = custom(m, 'return Tint.rgb * min(1, Glare.y / max(dot(Tint.rgb, float3(0.3, 0.59, 0.11)) * ResolvedView.PreExposure, 1e-4));', unreal.CustomMaterialOutputType.CMOT_FLOAT3,
               dict(Tint=vector(m, 400, 'Tint', (.5, .5, .5, 1)), Glare=vector(m, 500, 'Glare', LOOK['Glare'])), 'Smoke core tint')
    A.connect_material_property(t, '', P.MP_EMISSIVE_COLOR)
    finish(m, 'M_SmokeCore')

wall(unreal.load_asset(PATH + '/T_SmokePuffs') or puffs())   # the lumps only change if T_SmokePuffs is deleted too
core()
