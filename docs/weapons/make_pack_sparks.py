"""The light in the air when a pack is opened: M_Pack_Spark in /Game/BluePrints/Weapon/Camos/Pack, all shapes in one. Used by Source/Shooter/Loadout/PackSparks.
Editor's Python. Every card has five numbers of its own: red, green, blue (far above 1: the bloom does the glow), which shape, one more for the shape."""
import unreal
OUT = '/Game/BluePrints/Weapon/Camos/Pack'
E, L, T = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
path = OUT + '/M_Pack_Spark'
m = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset('M_Pack_Spark', OUT, unreal.Material, unreal.MaterialFactoryNew())
L.delete_all_material_expressions(m)
for k, v in (('shading_model', unreal.MaterialShadingModel.MSM_UNLIT), ('blend_mode', unreal.BlendMode.BLEND_ADDITIVE), ('two_sided', True), ('used_with_instanced_static_meshes', True), ('use_translucency_vertex_fog', False), ('enable_responsive_aa', True)): m.set_editor_property(k, v)
code = '''struct FAir
{
	float Dot(int2 p)                                           // whole numbers only: with sin() the edges of the cells show
	{
		uint n = uint(p.x + 4096) * 1597334677u ^ uint(p.y + 4096) * 3812015801u;
		n = (n ^ (n >> 15)) * 2246822519u; n ^= n >> 13;
		return float(n & 0xffffffu) / 16777215.0;
	}
	float Cloud(float2 p)
	{
		int2 i = int2(floor(p)); float2 f = frac(p); f = f * f * (3 - 2 * f);
		return lerp(lerp(Dot(i), Dot(i + int2(1, 0)), f.x), lerp(Dot(i + int2(0, 1)), Dot(i + int2(1, 1)), f.x), f.y);
	}
	float Fold(float2 p) { float n = 0, a = 0.5; for (int i = 0; i < 4; i++) { n += a * Cloud(p); p = float2(p.x * 1.6 - p.y * 1.2, p.x * 1.2 + p.y * 1.6) + 7.3; a *= 0.5; } return n; }
} Air;
float2 p = (UV - 0.5) * 2;
float r = length(p), k = round(Shape);
float3 Tone = float3(Red, Green, Blue);
if (k < 0.5)                                                    // a grain: a point of light, out of focus a soft disc with a slightly brighter rim
{
	float Point = exp(-r * r * 4.84) * saturate((1 - r) * 5);
	float Disc = smoothstep(0.70, 0.40, r) * (0.72 + 0.28 * smoothstep(0.10, 0.48, r)) * 0.62;
	return Tone * lerp(Point, Disc, More);
}
if (k < 1.5)                                                    // a spark while the shutter is open: the front is where it is now
{
	float u = p.x, v = p.y;
	float Along = smoothstep(-1, 0.80, u) * smoothstep(1, 0.86, u);
	return Tone * Along * Along * Along * exp(-v * v * 7) * saturate((1 - abs(v)) * 4);
}
if (k < 2.5)                                                    // light through a gap: narrow where it comes out, wide and thin further on, with finer rays in it
{
	float x = UV.x, w = lerp(0.10, 0.92, pow(x, 0.8)), y = p.y / w;
	float Fine = 0.55 + 0.45 * Air.Cloud(float2(y * 3.2 + More * 60, More * 17 + Now * 0.35));
	return Tone * exp(-y * y * 3.6) * pow(1 - x, 2.1) * smoothstep(0, 0.05, x) * Fine * Fine * 1.6 / (0.35 + w) * saturate((1 - abs(p.y)) * 5);
}
if (k < 3.5)                                                    // haze that is lit from inside
{
	float2 q = p * 1.35 + More * 41;
	float2 Bent = q + 1.5 * float2(Air.Fold(q + Now * 0.05), Air.Fold(q + 5.2 - Now * 0.04));
	float n = smoothstep(0.30, 0.86, Air.Fold(Bent));
	return Tone * n * exp(-r * r * 3.4) * saturate((1 - r) * 2.5);
}
// a flash: as light falls off, and a thin line across it as a film lens draws it
float Core = max(0, 1 / (1 + 190 * r * r) - 1.0 / 191) + max(0, 1 / (1 + 20 * r * r) - 1.0 / 21) * 0.022;
float Line = exp(-abs(p.y) * 150) * pow(saturate(1 - abs(p.x)), 2.6) * 0.30 * More;
return Tone * (Core * saturate((1 - r) * 2) + Line);'''
c = L.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
uv = L.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -700, -200)
def own(i): e = L.create_material_expression(m, unreal.MaterialExpressionPerInstanceCustomData, -700, 100 * i); e.set_editor_property('data_index', i); return e
wires = {'UV': uv, 'Now': L.create_material_expression(m, unreal.MaterialExpressionTime, -700, -100), **{n: own(i) for i, n in enumerate(('Red', 'Green', 'Blue', 'Shape', 'More'))}}; pins = []
for n in wires: q = unreal.CustomInput(); q.set_editor_property('input_name', n); pins.append(q)
c.set_editor_property('inputs', pins); c.set_editor_property('code', code); c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
for n, e in wires.items(): L.connect_material_expressions(e, '', c, n)
L.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR); L.recompile_material(m)
E.save_loaded_asset(m, False); unreal.log_warning('[PY] made ' + m.get_name())
