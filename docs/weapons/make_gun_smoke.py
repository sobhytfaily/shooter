# The smoke of a big pistol (ShotMarks.cpp, GunBlast): M_GunSmoke is one soft ball of flame and haze, M_SmokeVeil the ribbon that streams out of the barrel.
# From the code. Ball: strength, how old, glow, seed. Ribbon: UV0 across and along, UV1 strength and seed, UV2 how old.
# Delete the .uasset in Content/BluePrints/Weapon/Marks first to make one again: the game's class holds on to them.
import unreal
OUT = '/Game/BluePrints/Weapon/Marks'; E, ME, P = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
F1, F2, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT2, unreal.CustomMaterialOutputType.CMOT_FLOAT3
# Smooth noise with soft hills, no picture: a picture shows its lumps
NOISE = '''struct FSoft {
float Dot(float2 p) { p = frac(p * float2(0.1031, 0.1130)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x * 7.13); }
float Hill(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * f * (f * (f * 6 - 15) + 10); return lerp(lerp(Dot(i), Dot(i + float2(1, 0)), f.x), lerp(Dot(i + float2(0, 1)), Dot(i + 1), f.x), f.y); }
} S;
'''
class Sheet:
    def __init__(s, name):
        s.ok, s.name = [], name
        s.m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
        for k, v in dict(blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_UNLIT).items(): s.m.set_editor_property(k, v)
    def node(s, kind, x, y, **p):
        n = ME.create_material_expression(s.m, kind, x, y)
        for k, v in p.items(): n.set_editor_property(k, v)
        return n
    def wire(s, a, b, pin, out=''): s.ok.append(ME.connect_material_expressions(a, out, b, pin))
    def custom(s, name, kind, code, y, **inputs):
        c = s.node(unreal.MaterialExpressionCustom, -700, y, description=name, output_type=kind, code=code); pins = []
        for k in inputs: i = unreal.CustomInput(); i.set_editor_property('input_name', k); pins.append(i)
        c.set_editor_property('inputs', pins)
        for k, v in inputs.items(): s.wire(*(v if isinstance(v, tuple) else (v,)), c, k) if not isinstance(v, tuple) else s.wire(v[0], c, k, v[1])
        return c
    def around(s):
        '''How bright the picture is as a whole: six fixed places of the screen. Taken behind the smoke itself it would carry a ghost of the gun along'''
        looks = {}
        for i, (x, y) in enumerate(((.2, .3), (.5, .22), (.8, .3), (.22, .62), (.5, .5), (.78, .62))):
            at = s.node(unreal.MaterialExpressionConstant2Vector, -1300, 900 + i * 90, r=x, g=y)
            look = s.node(unreal.MaterialExpressionSceneColor, -1100, 900 + i * 90, input_mode=unreal.MaterialSceneAttributeInputMode.COORDINATES); s.wire(at, look, ''); looks['ABCDEF'[i]] = look
        return s.custom('Around', F3, '''float3 w = float3(0.3, 0.59, 0.11);
float g = (sqrt(dot(A, w)) + sqrt(dot(B, w)) + sqrt(dot(C, w)) + sqrt(dot(D, w)) + sqrt(dot(E, w)) + sqrt(dot(F, w))) / 6;   // one patch of sky must not decide
g = max(g * g, 0.02);
float3 c = (A + B + C + D + E + F) / 6;   // a little of the colour of the light: plain grey looks brown in the blue of the ice
return g * lerp(1, clamp(c / max(dot(c, w), 0.001), 0.5, 1.8), 0.5);''', 900, **looks)
    def done(s, opacity, colour, depth, usage=None):
        fade = s.node(unreal.MaterialExpressionDepthFade, -250, 100, fade_distance_default=depth)
        if not ME.connect_material_expressions(opacity, '', fade, 'InOpacity'): s.wire(opacity, fade, 'Opacity')
        s.ok += [ME.connect_material_property(fade, '', P.MP_OPACITY), ME.connect_material_property(colour, '', P.MP_EMISSIVE_COLOR)]
        if usage: ME.set_material_usage(s.m, usage)
        ME.recompile_material(s.m)
        unreal.log_warning('[PY] %s saved %s, wires %s' % (s.name, E.save_loaded_asset(s.m, False), all(s.ok)))

if not E.does_asset_exist(OUT + '/M_GunSmoke'):
    s = Sheet('M_GunSmoke'); uv = s.node(unreal.MaterialExpressionTextureCoordinate, -1500, 0); v = []
    for i in range(4): d = s.node(unreal.MaterialExpressionPerInstanceCustomData, -1500, 200 + i * 100, data_index=i); t = s.node(unreal.MaterialExpressionVertexInterpolator, -1300, 200 + i * 100); s.wire(d, t, ''); v.append(t)
    flame = s.node(unreal.MaterialExpressionTextureObject, -1100, 0, texture=unreal.load_asset('/Game/MilitaryWeapSilver/FX/Textures/T_Pistol_Smoke_2x2_A'))
    shape = s.custom('Ball', F1, NOISE + '''float r = length(UV - 0.5) * 2, edge = saturate(1 - r * r); edge = edge * edge * edge;
// The haze: soft from edge to edge, hardly uneven
float haze = edge * lerp(0.7, 1, S.Hill(UV * 2.2 + Seed * 40)) * Strength;
// The flame, only for a blink: torn
float n = pow(Texture2DSample(Flame, FlameSampler, UV * 0.42 + frac(Seed * float2(7.31, 3.77))).r, 0.4545);
float fire = saturate(1 - r); fire = saturate(fire * fire * 2.4) * saturate((n - 0.2) * 3 + 0.4 - r * 0.45);
return saturate(haze + fire * saturate(Glow * 0.9) * 0.9);''', 0, UV=uv, Flame=flame, Strength=v[0], Glow=v[2], Seed=v[3])
    c = s.custom('Light', F3, '''return Around * 2.9 * float3(1.0, 0.99, 0.98) + Glow * lerp(float3(1.0, 0.30, 0.05), float3(1.0, 0.72, 0.34), saturate(1 - length(UV - 0.5) * 3)) * max(dot(Around, float3(0.3, 0.59, 0.11)) * 9, 2);''', 500, UV=uv, Glow=v[2], Around=s.around())
    s.done(shape, c, 6., unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)

if not E.does_asset_exist(OUT + '/M_SmokeVeil'):
    s = Sheet('M_SmokeVeil'); uv, more, age = [s.node(unreal.MaterialExpressionTextureCoordinate, -1500, i * 150, coordinate_index=i) for i in range(3)]
    shape = s.custom('Veil', F1, NOISE + '''float u = UV.x, s = More.y, old = Age.x;
// Fine streaks that run with the smoke and sway a little: they belong to the point of the ribbon, so they climb with it
float sway = (S.Hill(float2(s, UV.y * 0.9)) - 0.5) * 0.5;
float a = S.Hill(float2((u + sway) * 3.1 + s * 3, UV.y * 0.55)), b = S.Hill(float2((u - sway * 0.6) * 7.3 + s * 5, UV.y * 0.8));
float streak = lerp(1, 0.35 + a * 0.85 + b * 0.35, 0.85 - old * 0.35);
float across = sin(saturate(u) * 3.14159); across = across * across * lerp(1, across, old);
return saturate(across * streak * More.x);''', 0, UV=uv, More=more, Age=age)
    c = s.custom('Light', F3, 'return Around * 3.3 * float3(0.98, 0.99, 1.0);', 500, Around=s.around())
    s.done(shape, c, 2.)
