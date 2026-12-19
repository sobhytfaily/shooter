import unreal as U
E=U.EditorAssetLibrary; T=U.AssetToolsHelpers.get_asset_tools(); ML=U.MaterialEditingLibrary; P='/Game/FX/Granades'; N='M_SmokeCloud'; L=lambda m:U.log('[LK] '+m)
if E.does_asset_exist(P+'/'+N): m=U.load_asset(P+'/'+N); ML.delete_all_material_expressions(m)
else: m=T.create_asset(N,P,U.Material,U.MaterialFactoryNew())
for k,v in dict(blend_mode=U.BlendMode.BLEND_ALPHA_COMPOSITE,shading_model=U.MaterialShadingModel.MSM_UNLIT,two_sided=True,disable_depth_test=True,translucency_pass=U.MaterialTranslucencyPass.MTP_BEFORE_DOF).items(): m.set_editor_property(k,v)
G=10
code='''
if (Parameters.TwoSidedSign > 0) return 0;
const float CellSize = 40; const float3 Num = float3(34,34,18);
float3 Dir = normalize(WP - Cam);
float3 Inv = 1.0 / (abs(Dir) < 1e-5 ? 1e-5 : Dir);
float3 A0 = (Corner.xyz - Cam) * Inv, B0 = (Corner.xyz + Num * CellSize - Cam) * Inv;
float3 Lo = min(A0,B0), Hi = max(A0,B0);
float T0 = max(max(Lo.x,max(Lo.y,Lo.z)), 4.0), T1 = min(Hi.x,min(Hi.y,Hi.z));
T1 = min(T1, Depth / max(dot(Dir, ResolvedView.ViewForward), 0.05));
if (T1 <= T0) return 0;
float Full = max(15.0, (T1 - T0) / 63.0), Dt = Full;
float T = T0 - Full * InterleavedGradientNoise(Parameters.SvPosition.xy, ResolvedView.StateFrameIndexMod8);
float Age = State.x, Thin = State.y, Glow1 = State.z, PerMetre = State.w;
float CosS = dot(Dir, ToSun.xyz);
float Phase = 0.72 + 0.9 * pow(saturate(CosS), 6.0) + 0.18 * saturate(-CosS);
float3 SunRaw = SunLight.rgb * 0.3183 * 0.8 * Tune.x; float SunL = dot(SunRaw, float3(0.3,0.59,0.11)); float3 SunC = lerp(SunRaw, SunL.xxx, 0.38); const float NoiseLo = Tune.y, NoiseHi = Tune.z;
float3 Sum = 0; float Through = 1;
float4 GA[10] = { GapA0,GapA1,GapA2,GapA3,GapA4,GapA5,GapA6,GapA7,GapA8,GapA9 };
float4 GB[10] = { GapB0,GapB1,GapB2,GapB3,GapB4,GapB5,GapB6,GapB7,GapB8,GapB9 };
LOOP for (int i = 0; i < 64; ++i)
{
	if (T >= T1 || Through < 0.012) break;
	float Ta = max(T, T0), Tb = min(T + Full, T1); T += Full; Dt = Tb - Ta;
	float3 P = Cam + Dir * ((Ta + Tb) * 0.5);
	float3 Rel = P - Corner.xyz;
	if (any(Rel < 0) || any(Rel > Num * CellSize)) continue;
	float3 Mid = Corner.xyz + float3(17.5, 17.5, 5.5) * CellSize;
	float3 Away = (P - Mid) / max(length(P - Mid), 1);
	// While it is pushed out the pattern grows with it; afterwards the layers slide through each other, so it keeps boiling
	float3 Q = Mid + (P - Mid) * (1 + 1.6 * exp(-Age * 1.9)) - float3(0, 0, Age * 11);
	float3 Slide = float3(6, -4, 5) * Age;
	float B1 = Erosion.SampleLevel(ErosionSampler, Q / 430.0, 0).r;
	float B2 = Erosion.SampleLevel(ErosionSampler, (Q + Slide) / 190.0 + 0.37, 0).r;
	float B3 = Shape.SampleLevel(ShapeSampler, (Q - Slide) / 210.0, 0).g;
	float Lump = B1 * 0.55 + B2 * 0.3 + B3 * 0.15;
	Lump = saturate((Lump - NoiseLo) / (NoiseHi - NoiseLo));
	float3 Qs = Q + ToSun.xyz * 38;
	float LumpS = Erosion.SampleLevel(ErosionSampler, Qs / 430.0, 0).r * 0.6 + Erosion.SampleLevel(ErosionSampler, (Qs + Slide) / 190.0 + 0.37, 0).r * 0.4;
	float Facing = saturate(0.5 + (B1 * 0.6 + B2 * 0.4 - LumpS) * Tune.w);
	// The lumps push the edge of the cloud in and out instead of only thinning it
	float3 W = P + Away * (0.62 - Lump) * 165 + float3(B2 - 0.5, B3 - 0.5, B1 - 0.5) * 110;
	float3 C = clamp((W - Corner.xyz) / CellSize, 0.5, Num - 0.5);
	float Zf = C.z - 0.5, Z0 = floor(Zf), Z1 = min(Z0 + 1, Num.z - 1);
	float2 UvA = float2((Z0 * Num.x + C.x) / (Num.x * Num.z), C.y / Num.y), UvB = float2((Z1 * Num.x + C.x) / (Num.x * Num.z), UvA.y);
	float4 V = lerp(Cells.SampleLevel(CellsSampler, UvA, 0), Cells.SampleLevel(CellsSampler, UvB, 0), Zf - Z0);
	// Never outside the real cells, or it would come through walls
	float3 C2 = clamp(Rel / CellSize, 0.5, Num - 0.5);
	float Yf = C2.z - 0.5, Y0 = floor(Yf), Y1 = min(Y0 + 1, Num.z - 1);
	float2 UvC = float2((Y0 * Num.x + C2.x) / (Num.x * Num.z), C2.y / Num.y), UvD = float2((Y1 * Num.x + C2.x) / (Num.x * Num.z), UvC.y);
	float4 Own = lerp(Cells.SampleLevel(CellsSampler, UvC, 0), Cells.SampleLevel(CellsSampler, UvD, 0), Yf - Y0);
	float Fill = min(V.r, Own.r * 2.2);
	if (Fill < 0.02) continue;
	float Open = 0;
	UNROLL for (int g = 0; g < 10; ++g)
	{
		float3 AB = GB[g].xyz - GA[g].xyz, AP = P - GA[g].xyz;
		float H = saturate(dot(AP,AB) / max(dot(AB,AB), 1.0));
		float R = GA[g].w * (0.75 + 0.5 * Lump);
		Open = max(Open, GB[g].w * (1 - smoothstep(R * 0.5, R, length(AP - AB * H))));
	}
	Fill = saturate(Fill - Open) - Thin * (0.35 + 0.65 * (1 - Lump));
	float D = smoothstep(0.2, 0.42, Fill) * (1 - Thin * Thin) * lerp(0.55, 1.15, Lump);
	if (D < 0.004) continue;
	float Crease = lerp(0.4, 1.1, Lump) * lerp(0.35, 1.25, Facing);
	float Rim = saturate(1.15 - Fill);
	float3 Light = SunC * (lerp(Own.g, V.g, 0.6) * Phase * Crease * lerp(0.8, 1.0, Rim)) + SunL * SkyTint.rgb * (lerp(Own.b, V.b, 0.6) * SkyTint.a * lerp(0.45, 1.1, Lump)) + SunL * Floor.rgb * Floor.a + Lamp.rgb * (0.3183 * 0.6 * Tune.x * (Own.a * Own.a * lerp(0.55, 1.15, Lump) + 0.04));
	float Gd = length(P - Glow.xyz) / 130.0;
	Light += SunC * float3(1.0,0.55,0.2) * (Glow1 * 2.0 / (1 + Gd * Gd * 2));
	float A = 1 - exp(-D * PerMetre * Dt * 0.01);
	Sum += Light * A * Through; Through *= 1 - A;
}
return float4(Sum, 1 - Through);
'''
c=ML.create_material_expression(m,U.MaterialExpressionCustom,-300,0); ins=[]; src={}
def add(name,e,out=''):
    ci=U.CustomInput(); ci.set_editor_property('input_name',name); ins.append(ci); src[name]=(e,out)
def ex(cls,y,**kw):
    e=ML.create_material_expression(m,cls,-900,y)
    for k,v in kw.items(): e.set_editor_property(k,v)
    return e
add('WP',ex(U.MaterialExpressionWorldPosition,-400)); add('Cam',ex(U.MaterialExpressionCameraPositionWS,-300)); add('Depth',ex(U.MaterialExpressionSceneDepth,-200))
def st(t): return U.MaterialSamplerType.SAMPLERTYPE_COLOR if t.get_editor_property('srgb') else U.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
for n,p in (('Shape','/Engine/EngineSky/VolumetricClouds/VT_PerlinWorley_Balanced'),('Erosion','/Engine/EngineSky/VolumetricClouds/T_VolumeNoiseErosion32')):
    t=U.load_asset(p); e=ex(U.MaterialExpressionTextureObject,-100); e.set_editor_property('texture',t)
    ct=str(t.get_editor_property('compression_settings')); e.set_editor_property('sampler_type',U.MaterialSamplerType.SAMPLERTYPE_MASKS if 'MASKS' in ct else st(t)); add(n,e); L('%s %s %s'%(n,ct,t.get_editor_property('srgb')))
t=None
for p in ('/Engine/EngineMaterials/Good64x64TilingNoiseHighFreq','/Engine/EngineResources/WhiteSquareTexture','/Engine/EngineResources/Black'):
    t=U.load_asset(p)
    if t: break
e=ex(U.MaterialExpressionTextureObjectParameter,100,parameter_name='Cells'); e.set_editor_property('texture',t); ct=str(t.get_editor_property('compression_settings')); L('cells default %s %s %s'%(t.get_name(),ct,t.get_editor_property('srgb')))
e.set_editor_property('sampler_type',U.MaterialSamplerType.SAMPLERTYPE_MASKS if 'MASKS' in ct else st(t)); add('Cells',e)
pars=[('Corner',(0,0,0,0)),('State',(5,0,0,4.2)),('Glow',(0,0,0,0)),('Lamp',(0,0,0,0)),('ToSun',(0,0,1,0)),('SunLight',(10,10,10,1)),('SkyTint',(.72,.8,1,.5)),('Floor',(1,.9,.8,.075)),('Tune',(.5,.3,.62,6))]+[('Gap%s%d'%(k,i),(0,0,0,0)) for k in 'AB' for i in range(G)]
for i,(n,v) in enumerate(pars): add(n,ex(U.MaterialExpressionVectorParameter,200+i*60,parameter_name=n,default_value=U.LinearColor(*v)),'RGBA')
c.set_editor_property('inputs',ins); c.set_editor_property('code',code); c.set_editor_property('output_type',U.CustomMaterialOutputType.CMOT_FLOAT4); c.set_editor_property('description','Smoke')
for n,(e,o) in src.items():
    if not ML.connect_material_expressions(e,o,c,n):
        if not ML.connect_material_expressions(e,'',c,n): L('not connected '+n)
        else: L('rgb only '+n)
def mask(y,**k):
    q=ML.create_material_expression(m,U.MaterialExpressionComponentMask,-50,y)
    for a in 'rgba': q.set_editor_property(a,k.get(a,False))
    ML.connect_material_expressions(c,'',q,''); return q
ML.connect_material_property(mask(0,r=True,g=True,b=True),'',U.MaterialProperty.MP_EMISSIVE_COLOR); ML.connect_material_property(mask(120,a=True),'',U.MaterialProperty.MP_OPACITY)
ML.recompile_material(m); 
import os
for n,p in (('E','/Engine/EngineSky/VolumetricClouds/T_VolumeNoiseErosion32'),): pass
L('stats %s'%ML.get_statistics(m)); L('saved %s'%E.save_loaded_asset(m,False))
