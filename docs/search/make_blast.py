"""What the bomb of Search and Destroy looks like when it goes off: five materials in /Game/BluePrints/Search/Blast, used by Source/Shooter/Search/BombBlast.
Editor's Python. The game holds them from its start: to repeat, delete the M_Blast*.uasset there first, with no game or editor open.
The pictures of fire and smoke come from the bought weapon pack and are only read. Fire is as bright as it says here in every map (divided by the exposure);
smoke and dust are lit by the sun of the map and by the fire."""
import unreal
OUT, FX = '/Game/BluePrints/Search/Blast', '/Game/MilitaryWeapSilver/FX/Textures/'
A, E, P, M, C = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.MaterialProperty, unreal, unreal.CustomMaterialOutputType
say = lambda t: unreal.log_warning('[PY] ' + t)

RAMP = '''float3 Fire = lerp(0, float3(0.55, 0.030, 0.003), smoothstep(0.02, 0.22, X));
Fire = lerp(Fire, float3(1.70, 0.26, 0.020), smoothstep(0.18, 0.45, X));
Fire = lerp(Fire, float3(3.00, 1.00, 0.140), smoothstep(0.42, 0.72, X));
Fire = lerp(Fire, float3(4.60, 2.90, 1.100), smoothstep(0.70, 1.00, X)) / max(ResolvedView.PreExposure, 1e-5);
'''
PUFF = '''float2 p = UV * 2 - 1; float r = length(p);
float Near = saturate((Depth - Parameters.ScreenPosition.w) / Soft) * saturate((Parameters.ScreenPosition.w - 25) / 170);
BRANCH if (Sheet > 1.5)                           // a flame that stands: tongues that climb, bend and tear off
{
	float h = 1 - UV.y, Slow = Worn.SampleLevel(WornSampler, float2(UV.x * 0.32 + Glow * 7.3, UV.y * 0.30 + Frame * 0.42), 1).r, Quick = Worn.SampleLevel(WornSampler, float2(UV.x * 0.75 + Glow * 3.1, UV.y * 0.55 + Frame * 0.95), 1).r;
	float x = p.x + (Slow - 0.5) * 1.5 * h, Wide = 0.60 * pow(saturate(1 - h), 0.7) * smoothstep(-0.10, 0.16, h) + 0.03;
	float V = saturate(1.15 - abs(x) / Wide) * 0.85 + (Quick - 0.52) * 1.5 * (0.30 + h) - h * 0.22;
	float X = saturate(V * 0.92), Alpha = smoothstep(0.06, 0.40, V) * saturate((1 - abs(p.x)) * 4) * saturate((1 - h) * 6) * saturate(h * 14) * Near * Solid;
	clip(Alpha - 0.004);
	RAMP
	return float4(Fire * Alpha, Alpha * 0.55);
}
float2 Dx = ddx(UV) / 8, Dy = ddy(UV) / 8, U = clamp(UV, 0.012, 0.988);
float High, Mask, Hot = 0, F = frac(Frame / 64) * 64;
if (Sheet > 0.5) F = abs(F - 32);                 // there and back: the later pictures of the smoke run into the edge
float F0 = floor(F), F1 = fmod(F0 + 1, 64), B = F - F0;
float2 U0 = (U + float2(fmod(F0, 8), floor(F0 / 8))) / 8, U1 = (U + float2(fmod(F1, 8), floor(F1 / 8))) / 8;
BRANCH if (Sheet > 0.5)
{
	float4 T = lerp(Smoke.SampleGrad(SmokeSampler, U0, Dx, Dy), Smoke.SampleGrad(SmokeSampler, U1, Dx, Dy), B);
	High = saturate(T.g * 0.75 + T.r * 0.35); Mask = T.a * smoothstep(1.0, 0.62, r);
}
else
{
	float4 T = lerp(Dense.SampleGrad(DenseSampler, U0, Dx, Dy), Dense.SampleGrad(DenseSampler, U1, Dx, Dy), B);
	High = T.r; Mask = T.a;
	BRANCH if (Heat > 0.01) Hot = lerp(Heats.SampleGrad(HeatsSampler, U0, Dx, Dy).r, Heats.SampleGrad(HeatsSampler, U1, Dx, Dy).r, B);
}
float Holes = Worn.Sample(WornSampler, UV * 0.55 + Glow * 7.3).r;
float Left = Holes * 0.75 + saturate(1 - r) * 0.45, Edge = Gone * 1.35 - 0.2;
Mask *= smoothstep(Edge, Edge + 0.28, Left);
Mask *= Near;
float Alpha = saturate(Mask * Solid);
clip(Alpha - 0.004);
float3 N = normalize(mul(float3(p * 0.95, sqrt(saturate(1.05 - r * r))), Parameters.TangentToWorld));
float SunL = dot(SunLight.rgb, float3(0.3, 0.59, 0.11)) * 0.3183;
float Crease = lerp(0.30, 1.35, Sheet > 0.5 ? High : smoothstep(0.15, 0.85, High));
float3 Light = SunLight.rgb * 0.3183 * (1.15 * pow(saturate(dot(N, ToSun.xyz) * 0.55 + 0.45), 1.5) * SunShare);
Light += SunL * float3(0.80, 0.86, 1.0) * (0.42 * (0.6 + 0.4 * N.z)) + SunL * 0.06;
float3 L = FireAt.xyz - WP; float Far = length(L);
Light += float3(1, 0.40, 0.10) * FirePower * pow(saturate(dot(N, L / max(Far, 1)) * 0.5 + 0.5), 1.6) / (1 + Far * Far / (750.0 * 750.0));
float3 Colour = float3(Red, Green, Blue) * Light * Crease;
float X = saturate(Heat * 1.75 - (1 - Hot) * 1.25 - (1 - High) * 0.25 - r * r * 0.25) * step(0.01, Heat);
RAMP
Colour += Fire * min(Glow, 1.3);
return float4(Colour * Alpha, Alpha * (1 - 0.30 * X));'''.replace('RAMP\n', RAMP)

SPARK = '''float2 p = UV * 2 - 1; float r = length(p), Soft = 4;
float3 Tone = float3(Red, Green, Blue) / max(ResolvedView.PreExposure, 1e-5); float V;
if (Shape < 0.5) V = exp(-r * r * 5) * saturate((1 - r) * 5);
else if (Shape < 1.5) { float a = smoothstep(-1, 0.8, p.x) * smoothstep(1, 0.86, p.x); V = a * a * exp(-p.y * p.y * 6) * saturate((1 - abs(p.y)) * 4); }
else
{
	// The first blink: a glare with uneven rays, as an eye or a lens sees it
	Soft = 1400; float a = atan2(p.y, p.x);
	float Rays = 0.75 + 0.25 * sin(a * 7 + 1.3) * sin(a * 11 + 0.4) + 0.12 * sin(a * 23);
	V = (exp(-r * r * 60) + 0.16 * exp(-r * 7.5 / Rays) + 0.012 * exp(-r * 2.6)) * saturate((1 - r) * 2);
}
return Tone * V * saturate((Depth - Parameters.ScreenPosition.w + Soft * 0.5) / Soft);'''

WAVE = '''float r = length(UV * 2 - 1);
float2 Way = float2(ddx(r), ddy(r)); Way /= max(length(Way), 1e-6);
float d = (r - 0.89) / 0.045, Ring = d < 0 ? exp(-d * d * 0.16) : exp(-d * d);
return Way * (Ring * 0.070 * Strength * saturate((Depth - Parameters.ScreenPosition.w + 600) / 600));'''
MIST = '''float r = length(UV * 2 - 1), d = (r - 0.89) / 0.03;
return exp(-d * d) * 0.22 * Strength * saturate((Depth - Parameters.ScreenPosition.w + 300) / 600);'''

GROUND = '''float3 D = WP - Middle.xyz; float Far = length(D), Flat = length(D.xy); float2 Way = D.xy / max(Flat, 1);
float Big = Worn.SampleLevel(WornSampler, D.xy / 900, 0).r, Fine = Worn.SampleLevel(WornSampler, D.yx / 260 + 0.3, 0).r;
float Rays = Worn.SampleLevel(WornSampler, Way * 0.33 + 0.5, 1).r;           // the same along each direction: streaks outwards
float Burnt = Flat * lerp(1.45, 0.62, Rays) + (Big - 0.5) * 260 + (Fine - 0.5) * 90 + max(0, abs(D.z) - 60) * 1.5;
float Black = smoothstep(900, 260, Burnt) * Scorch;
float Racing = smoothstep(Front - 750, Front - 90, Far) * smoothstep(Front + 60, Front - 50, Far) * Band * (0.35 + 0.65 * Fine);
float X = 0.5 * Embers * smoothstep(0.55, 0.90, Fine) * smoothstep(420, 60, Burnt) * Scorch;
RAMP
Rough = lerp(0.85, 0.95, Racing); Glows = Fire * 0.6;
float Whole = saturate(Black * 0.94 + Racing * 0.8);
return float4(lerp(float3(0.012, 0.011, 0.010), float3(0.42, 0.34, 0.25), saturate(Racing * 1.2)), Whole);'''.replace('RAMP\n', RAMP)

CHUNK = '''float2 q = Own.xy / 60 + Own.z / 47; float n = Worn.SampleLevel(WornSampler, q, 0).r;   // black crust, embers in the cracks
float X = Heat * (0.10 + 0.62 * smoothstep(0.42, 0.75, n));
RAMP
return Fire;'''.replace('RAMP\n', RAMP)

def opened(name, **values):
    if E.does_asset_exist(OUT + '/' + name): raise Exception('delete %s.uasset first, see above' % name)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
    for k, v in values.items(): m.set_editor_property(k, v)
    return m
rows = [0]
def node(m, kind, out='', **values):
    rows[0] += 70; e = A.create_material_expression(m, kind, -900, rows[0])
    for k, v in values.items(): e.set_editor_property(k, v)
    return e, out
own = lambda m, i: node(m, M.MaterialExpressionPerInstanceCustomData, data_index=i)
num = lambda m, n, v: node(m, M.MaterialExpressionScalarParameter, parameter_name=n, default_value=v)
vec = lambda m, n, v: node(m, M.MaterialExpressionVectorParameter, 'RGBA', parameter_name=n, default_value=unreal.LinearColor(*v))
def tex(m, name):
    t = unreal.load_asset(FX + name); s = str(t.get_editor_property('compression_settings')); T = M.MaterialSamplerType
    k = T.SAMPLERTYPE_MASKS if 'MASKS' in s else T.SAMPLERTYPE_COLOR if t.get_editor_property('srgb') else T.SAMPLERTYPE_LINEAR_COLOR
    return node(m, M.MaterialExpressionTextureObject, texture=t, sampler_type=k)
def code(m, text, kind, inputs, more=()):
    c = A.create_material_expression(m, M.MaterialExpressionCustom, -300, 0); pins = []
    for n in inputs: i = M.CustomInput(); i.set_editor_property('input_name', n); pins.append(i)
    outs = []
    for n, t in more: o = M.CustomOutput(); o.set_editor_property('output_name', n); o.set_editor_property('output_type', t); outs.append(o)
    for k, v in dict(inputs=pins, additional_outputs=outs, code=text, output_type=kind).items(): c.set_editor_property(k, v)
    for n, (e, out) in inputs.items():
        if not A.connect_material_expressions(e, out, c, n): unreal.log_error('[PY] not connected: ' + n)
    return c
def split(m, c, wires):
    for part, to in wires:
        k = A.create_material_expression(m, M.MaterialExpressionComponentMask, -50, 0)
        for ch in 'rgba': k.set_editor_property(ch, ch in part)
        A.connect_material_expressions(c, '', k, ''); A.connect_material_property(k, '', to)
def finish(m): A.recompile_material(m); say('%s saved %s' % (m.get_name(), E.save_loaded_asset(m, False)))
uv = lambda m: node(m, M.MaterialExpressionTextureCoordinate)
wp = lambda m: node(m, M.MaterialExpressionWorldPosition)
depth = lambda m: node(m, M.MaterialExpressionSceneDepth)
glass = dict(shading_model=M.MaterialShadingModel.MSM_UNLIT, two_sided=True, use_translucency_vertex_fog=False, translucency_pass=M.MaterialTranslucencyPass.MTP_AFTER_DOF)

m = opened('M_BlastPuff', blend_mode=M.BlendMode.BLEND_ALPHA_COMPOSITE, used_with_instanced_static_meshes=True, **{**glass, 'use_translucency_vertex_fog': True})
c = code(m, PUFF, C.CMOT_FLOAT4, dict(UV=uv(m), WP=wp(m), Depth=depth(m), Dense=tex(m, 'T_Explosion_8x8_Density_01'), Heats=tex(m, 'T_Explosion_8x8_Temperature_01'), Smoke=tex(m, 'T_Smoke_8x8_B_01'), Worn=tex(m, 'T_Explosion_8x8_Erode_01'),
    **{n: own(m, i) for i, n in enumerate(('Frame', 'Sheet', 'Red', 'Green', 'Blue', 'Solid', 'Heat', 'Gone', 'Glow', 'Soft'))},
    ToSun=vec(m, 'ToSun', (0, 0, 1, 0)), SunLight=vec(m, 'SunLight', (5, 5, 5, 1)), FireAt=vec(m, 'FireAt', (0, 0, 0, 0)), FirePower=num(m, 'FirePower', 0), SunShare=num(m, 'SunShare', .75)))
split(m, c, (('rgb', P.MP_EMISSIVE_COLOR), ('a', P.MP_OPACITY))); finish(m)

m = opened('M_BlastSpark', blend_mode=M.BlendMode.BLEND_ADDITIVE, used_with_instanced_static_meshes=True, disable_depth_test=True, enable_responsive_aa=True, **glass)
c = code(m, SPARK, C.CMOT_FLOAT3, dict(UV=uv(m), Depth=depth(m), **{n: own(m, i) for i, n in enumerate(('Red', 'Green', 'Blue', 'Shape'))}))
A.connect_material_property(c, '', P.MP_EMISSIVE_COLOR); finish(m)

m = opened('M_BlastWave', blend_mode=M.BlendMode.BLEND_TRANSLUCENT, disable_depth_test=True, refraction_method=M.RefractionMode.RM_2D_OFFSET, **glass)
s = num(m, 'Strength', 0)
A.connect_material_property(code(m, WAVE, C.CMOT_FLOAT2, dict(UV=uv(m), Depth=depth(m), Strength=s)), '', P.MP_REFRACTION)
A.connect_material_property(code(m, MIST, C.CMOT_FLOAT1, dict(UV=uv(m), Depth=depth(m), Strength=s)), '', P.MP_OPACITY)
A.connect_material_property(code(m, 'return float3(0.8, 0.75, 0.7) / max(ResolvedView.PreExposure, 1e-5);', C.CMOT_FLOAT3, dict(UV=uv(m))), '', P.MP_EMISSIVE_COLOR); finish(m)

m = opened('M_BlastGround', material_domain=M.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=M.BlendMode.BLEND_TRANSLUCENT)
c = code(m, GROUND, C.CMOT_FLOAT4, dict(WP=wp(m), Worn=tex(m, 'T_Explosion_8x8_Erode_01'), Middle=vec(m, 'Middle', (0, 0, 0, 0)), **{n: num(m, n, 0) for n in ('Scorch', 'Front', 'Band', 'Embers')}),
    (('Rough', C.CMOT_FLOAT1), ('Glows', C.CMOT_FLOAT3)))
split(m, c, (('rgb', P.MP_BASE_COLOR), ('a', P.MP_OPACITY)))
A.connect_material_property(c, 'Rough', P.MP_ROUGHNESS); A.connect_material_property(c, 'Glows', P.MP_EMISSIVE_COLOR); finish(m)

m = opened('M_BlastChunk', used_with_instanced_static_meshes=True)
A.connect_material_property(code(m, CHUNK, C.CMOT_FLOAT3, dict(Own=node(m, M.MaterialExpressionLocalPosition), Worn=tex(m, 'T_Explosion_8x8_Erode_01'), Heat=own(m, 0))), '', P.MP_EMISSIVE_COLOR)
A.connect_material_property(node(m, M.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(.025, .022, .02))[0], '', P.MP_BASE_COLOR)
A.connect_material_property(node(m, M.MaterialExpressionConstant, r=.9)[0], '', P.MP_ROUGHNESS); finish(m)
