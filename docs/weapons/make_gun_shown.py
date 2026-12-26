"""The guns in the shop of Search and Destroy as they really look (UGunSetups::Painted): colours, surfaces and glow come as pictures, the lamps are in here. Run in the editor's Python.
The game holds on to it: move M_GunShown.uasset away before making it anew."""
import unreal
L, T, E = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary
F = '/Game/BluePrints/HUD/WeaponIcons'
m = unreal.load_asset(F + '/M_GunShown') if E.does_asset_exist(F + '/M_GunShown') else T.create_asset('M_GunShown', F, unreal.Material, unreal.MaterialFactoryNew())
L.delete_all_material_expressions(m)
m.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
blank = unreal.load_asset(F + '/RT_GunBlank')
names = ['Shape', 'Colour', 'Normal', 'Glow']
films = {}
for i, n in enumerate(names):
    t = L.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -800, i * 260 - 400)
    t.set_editor_property('parameter_name', n); t.set_editor_property('texture', blank); t.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    films[n] = t
tint = L.create_material_expression(m, unreal.MaterialExpressionVertexColor, -800, 700)
def custom(code, pins, kind, y):
    c = L.create_material_expression(m, unreal.MaterialExpressionCustom, -300, y)
    ins = []
    for n in pins:
        p = unreal.CustomInput(); p.set_editor_property('input_name', n); ins.append(p)
    c.set_editor_property('inputs', ins); c.set_editor_property('code', code); c.set_editor_property('output_type', kind)
    return c
# Seen from -X: right is Y, up is Z. Divided by the shape, or the edges would be mixed with the black round the gun
c = custom('''float A = max(Shape, 0.02);
float3 B = saturate(Colour.rgb / A);
float3 N = Normal.rgb / A; float Len = length(N); N = Len > 0.05 ? N / Len : float3(-1, 0, 0);
float3 Key = normalize(float3(-0.62, -0.38, 0.72)), Fill = normalize(float3(-0.55, 0.75, -0.25));
float3 View = float3(-1, 0, 0);
float K = saturate(dot(N, Key)), F = saturate(dot(N, Fill)), Up = saturate(N.z * 0.5 + 0.5);
float S = pow(saturate(dot(N, normalize(Key + View))), 24);
float Rim = pow(1 - saturate(dot(N, View)), 2.5) * Up;
float3 Paint = pow(B, 0.86) * 0.96 + 0.036;   // dark guns on dark glass
float3 Lit = Paint * (0.26 + 0.20 * Up + 1.75 * K * float3(1.05, 1.0, 0.93) + 0.42 * F * float3(0.80, 0.90, 1.10));
Lit += (0.10 + 0.55 * B) * S * 0.55 + (0.06 + 0.4 * B) * Rim * 0.5;
Lit += min(max(Glow.rgb / A, 0), 3.0) * 0.8;
Lit *= 1.55; Lit = Lit * (1 + Lit * 0.10) / (1 + Lit * 0.42);
return Lit * Tint.rgb;''', ['Shape', 'Colour', 'Normal', 'Glow', 'Tint'], unreal.CustomMaterialOutputType.CMOT_FLOAT3, 0)
o = custom('return saturate(Shape) * Tint;', ['Shape', 'Tint'], unreal.CustomMaterialOutputType.CMOT_FLOAT1, 400)
for n in names: L.connect_material_expressions(films[n], 'R' if n == 'Shape' else 'RGB', c, n)
L.connect_material_expressions(films['Shape'], 'R', o, 'Shape')
L.connect_material_expressions(tint, '', c, 'Tint'); L.connect_material_expressions(tint, 'A', o, 'Tint')
L.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
L.connect_material_property(o, '', unreal.MaterialProperty.MP_OPACITY)
L.recompile_material(m); unreal.log_warning('[PY] saved %s' % E.save_loaded_asset(m))
