"""Brings the pictures of render.py into the game: /Game/BluePrints/HUD/Brass/T_Brass (one, as the sign of the currency) and T_Brass_1 to 4 (what the shop sells).
Editor's Python with -EnablePlugins=GeometryScripting; the folder with the PNGs is in the environment variable BRASS. Also MI_Pack_Brass, the trim of the finer cases"""
import glob, os, unreal
E, L, T = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
for path in sorted(glob.glob(os.path.join(os.environ['BRASS'], 'T_Brass*.png'))):
    task = unreal.AssetImportTask()
    for k, v in dict(filename=path, destination_path='/Game/BluePrints/HUD/Brass', automated=True, replace_existing=True, save=False, factory=unreal.TextureFactory()).items(): task.set_editor_property(k, v)
    T.import_asset_tasks([task]); t = unreal.load_asset('/Game/BluePrints/HUD/Brass/' + os.path.basename(path)[:-4])
    if t.get_name() == 'T_Brass_Stamp': t.set_editor_property('srgb', False)
    t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_GRAYSCALE if t.get_name() == 'T_Brass_Stamp' else unreal.TextureCompressionSettings.TC_BC7); t.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    t.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_SHARPEN2); t.set_editor_property('filter', unreal.TextureFilter.TF_TRILINEAR); t.set_editor_property('never_stream', True)   # drawn small: without the smaller sizes it would flicker
    E.save_loaded_asset(t, False); unreal.log_warning('[PY] %s %dx%d' % (t.get_name(), t.blueprint_get_size_x(), t.blueprint_get_size_y()))

F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3; OUT = '/Game/BluePrints/Weapon/Camos/Pack'; P = unreal.MaterialProperty
def fresh(name, cls, factory): return unreal.load_asset(OUT + '/' + name) if E.does_asset_exist(OUT + '/' + name) else T.create_asset(name, OUT, cls, factory)
brass = fresh('MI_Pack_Brass', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); L.set_material_instance_parent(brass, unreal.load_asset(OUT + '/M_Pack_Solid'))
L.set_material_instance_vector_parameter_value(brass, 'Tone', unreal.LinearColor(.78, .50, .20, 1))
for k, v in (('Metal', 1.), ('Rough', .20)): L.set_material_instance_scalar_parameter_value(brass, k, v)
E.save_loaded_asset(brass, False)
unreal.log_warning('[PY] materials')

if os.path.exists(unreal.Paths.project_content_dir() + 'BluePrints/HUD/Brass/SM_Brass.uasset'): raise SystemExit
# ---------------------------------------------------------------- the real ones: SM_Brass, a fired case, 9 cm long and standing on its base; M_Brass shines with the same studio round it as in the pictures
import math
BIG, HUD = 2.3, '/Game/BluePrints/HUD/Brass'
P2 = [(0, .03), (.205, .03), (.215, .055), (.235, .055), (.245, 0), (.455, 0), (.48, .025), (.48, .115), (.415, .16), (.415, .27), (.478, .37), (.455, 3.05), (.325, 3.45), (.32, 4.), (.285, 4.), (.285, 3.45), (.36, 3.1), (.36, 2.2), (0, 2.2)]
rings = []   # every edge with its own direction and a little short of the corners: between two of them it goes round
for (r0, z0), (r1, z1) in zip(P2, P2[1:]):
    l = math.hypot(r1 - r0, z1 - z0); e = ((r1 - r0) / l, (z1 - z0) / l); c = min(.012, l * .3); n = (e[1], -e[0])
    rings += [(r0 + e[0] * (c if r0 else 0), z0 + e[1] * c * bool(r0), n), (r1 - e[0] * (c if r1 else 0), z1 - e[1] * c * bool(r1), n)]
ROUND, at, normal, uv, tri = 48, [], [], [], []
for r, z, n in rings:
    for i in range(ROUND + 1):
        a = 2 * math.pi * i / ROUND; at.append(unreal.Vector(r * math.cos(a) * BIG, r * math.sin(a) * BIG, z * BIG)); normal.append(unreal.Vector(n[0] * math.cos(a), n[0] * math.sin(a), n[1])); uv.append(unreal.Vector2D(i / ROUND, z / 4))
for k in range(len(rings) - 1):
    for i in range(ROUND):
        a, b = k * (ROUND + 1) + i, (k + 1) * (ROUND + 1) + i
        if rings[k][0] > 1e-5: tri.append(unreal.IntVector(a, b + 1, a + 1))
        if rings[k + 1][0] > 1e-5: tri.append(unreal.IntVector(a, b, b + 1))
buffers = unreal.GeometryScriptSimpleMeshBuffers()
for k, v in (('vertices', at), ('normals', normal), ('uv0', uv), ('triangles', tri)): buffers.set_editor_property(k, v)
mesh = unreal.DynamicMesh(); unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, buffers, 0)

look = unreal.load_asset(HUD + '/M_Brass') if E.does_asset_exist(HUD + '/M_Brass') else T.create_asset('M_Brass', HUD, unreal.Material, unreal.MaterialFactoryNew())
L.delete_all_material_expressions(look); look.set_editor_property('tangent_space_normal', False)
def node(cls, x, y, **kw):
    e = L.create_material_expression(look, cls, x, y)
    for k, v in kw.items(): e.set_editor_property(k, v)
    return e
def over(cls, y): a, b = node(cls, -900, y), node(unreal.MaterialExpressionVertexInterpolator, -700, y); assert L.connect_material_expressions(a, '', b, ''); return b
pins = {'At': over(unreal.MaterialExpressionPreSkinnedPosition, 0), 'Way': over(unreal.MaterialExpressionPreSkinnedNormal, 150), 'Eye': node(unreal.MaterialExpressionCameraVectorWS, -700, 300),
        'Stamp': node(unreal.MaterialExpressionTextureObject, -700, 450, texture=unreal.load_asset(HUD + '/T_Brass_Stamp'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)}
SURFACE = """float3 Q = At / %g; float R = length(Q.xy); float3 N = normalize(Way), Tone = float3(.90, .53, .16); float Rough = .17, Deep = 0;
if (Q.z < .06 && Q.z > -.05 && R < .47)
{
	float2 U = float2(Q.x, -Q.y) / .96 + .5; float H = max(.0022, .6 * max(fwidth(U.x), fwidth(U.y)));
	Deep = Texture2DSample(Stamp, StampSampler, U).r;
	float2 G = float2(Texture2DSample(Stamp, StampSampler, U + float2(H, 0)).r - Texture2DSample(Stamp, StampSampler, U - float2(H, 0)).r, Texture2DSample(Stamp, StampSampler, U - float2(0, H)).r - Texture2DSample(Stamp, StampSampler, U + float2(0, H)).r);
	float Fine = saturate(1.5 - fwidth(R) * 420);
	if (R > .24) N.xy += Q.xy / max(R, 1e-3) * (sin(R * 900) * .5 + sin(R * 2311 + 1)) * .022 * Fine;
	else if (R < .2) { N.xy += Q.xy * .55; Tone = float3(.90, .62, .30); Rough = .12; }
	N.xy += G * .85; Tone *= 1 - .55 * Deep; Rough += .12 * Deep;
}
else { Tone = lerp(Tone, float3(.80, .40, .17), .45 * smoothstep(2.7, 3.6, Q.z)); Rough += .05 * smoothstep(2.9, 3.5, Q.z); }
bool Inside = dot(Way.xy, Q.xy) < -.001 || (Way.z < -.5 && Q.z > 1.) || (Way.z > .5 && Q.z < 3.5 && Q.z > 1.);
if (Inside) Tone *= .10;
N = normalize(TransformLocalVectorToWorld(Parameters, normalize(N)));
""" % BIG
STUDIO = """struct FStudio
{
	float Box(float3 R, float3 D, float3 Up, float2 Size, float Soft) { D = normalize(D); float F = dot(R, D); if (F <= 0) return 0; float3 X = normalize(cross(Up, D)), Y = cross(D, X); float2 Q = abs(float2(dot(R, X), dot(R, Y)) / F) - Size; return (1 - smoothstep(-Soft, Soft, Q.x)) * (1 - smoothstep(-Soft, Soft, Q.y)); }
	float3 Sky(float3 R, float S)
	{
		float3 C = lerp(float3(.030, .022, .015), float3(.10, .095, .09), smoothstep(-.5, .9, R.y));
		C += float3(1, .93, .82) * 3.4 * Box(R, float3(-.55, .75, -.55), float3(0, 1, 0), float2(.55, .16), .08 + S);
		C += float3(1, .90, .74) * .9 * Box(R, float3(-.95, .45, .25), float3(0, 1, 0), float2(.8, .45), .25 + S);
		C += float3(1, .95, .85) * .8 * Box(R, float3(.1, 1, .3), float3(0, 0, 1), float2(.35, 1.2), .2 + S);
		C += float3(1, .86, .66) * 1.7 * Box(R, float3(-.15, .10, -1), float3(0, 1, 0), float2(.9, .10), .10 + S * .6);
		C += float3(.62, .78, 1) * 3.0 * Box(R, float3(.95, .25, -.20), float3(0, 1, 0), float2(.12, .9), .06 + S * .5);
		C += float3(1, .62, .30) * .9 * Box(R, float3(.2, -.8, -.5), float3(0, 0, 1), float2(.8, .3), .3 + S); return C;
	}
} Studio;
"""
pins['Much'] = node(unreal.MaterialExpressionScalarParameter, -700, 600, parameter_name='Much', default_value=.8)
def make(code, kind, y):
    c = node(unreal.MaterialExpressionCustom, -300, y); ins = []
    for n in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
    c.set_editor_property('inputs', ins); c.set_editor_property('code', code); c.set_editor_property('output_type', kind)
    for n, e in pins.items(): assert L.connect_material_expressions(e, '', c, n)
    return c
L.connect_material_property(make(STUDIO + SURFACE + 'float3 V = normalize(Eye), R3 = reflect(-V, N); float3 F = lerp(Tone, 1, pow(1 - saturate(dot(V, N)), 5) * (Inside ? 0 : 1)); return F * Studio.Sky(float3(R3.y, R3.z, R3.x), Rough * 1.1) * Much;', F3, 0), '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
L.connect_material_property(make(SURFACE + 'return Tone * .34;', F3, 300), '', unreal.MaterialProperty.MP_BASE_COLOR)
L.connect_material_property(make(SURFACE + 'return N;', F3, 600), '', unreal.MaterialProperty.MP_NORMAL)
for v, p, y in ((1., unreal.MaterialProperty.MP_METALLIC, 900), (.30, unreal.MaterialProperty.MP_ROUGHNESS, 1000)): L.connect_material_property(node(unreal.MaterialExpressionConstant, -300, y, r=v), '', p)
L.recompile_material(look); E.save_loaded_asset(look, False)
if E.does_asset_exist(HUD + '/SM_Brass'): E.delete_asset(HUD + '/SM_Brass')
o = unreal.GeometryScriptCreateNewStaticMeshAssetOptions(); o.enable_recompute_normals = False; o.enable_recompute_tangents = True; o.enable_collision = False; o.enable_nanite = False
s = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, HUD + '/SM_Brass', o); s = next(x for x in (s if isinstance(s, tuple) else (s,)) if isinstance(x, unreal.StaticMesh))
one = unreal.StaticMaterial(); one.set_editor_property('material_interface', look); one.set_editor_property('material_slot_name', 'Brass'); s.set_editor_property('static_materials', [one]); E.save_loaded_asset(s, False)
unreal.log_warning('[PY] mesh %d corners %s' % (len(at), s.get_bounding_box().max))
