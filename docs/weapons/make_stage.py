"""The two materials of the weapons page: the dark wall behind the gun, and the silhouette in two colours (Source/Shooter/Loadout). Run in the editor's Python.
The game's classes hold on to both, so a changed one is only made anew: move the two .uasset files away first."""
import unreal
L, T, E = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary

def make(folder, name):
    path = folder + '/' + name
    m = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    L.delete_all_material_expressions(m)
    return m

def custom(m, code, inputs, kind):
    c = L.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
    pins = []
    for n in inputs:
        p = unreal.CustomInput(); p.set_editor_property('input_name', n); pins.append(p)
    c.set_editor_property('inputs', pins); c.set_editor_property('code', code); c.set_editor_property('output_type', kind)
    return c

# The wall: nearly black, with a breath of warm light behind the gun; the fine grain keeps the fade free of steps
m = make('/Game/BluePrints/HUD/Menu', 'M_StageBack')
m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property('two_sided', True)
uv = L.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -600, 0)
c = custom(m, '''float2 P = (UV - 0.5) * 2;
float Far = length(P * float2(1.0, 0.8));
float Glow = exp(-Far * Far * 26);
float Wide = exp(-Far * Far * 5);
float3 Colour = float3(0.0016, 0.0017, 0.0021) + Wide * float3(0.0052, 0.0054, 0.0064) + Glow * float3(0.0150, 0.0125, 0.0110);
float Grain = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));
return Colour * (1 + (Grain - 0.5) * 0.10);''', ['UV'], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
L.connect_material_expressions(uv, '', c, 'UV')
L.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
L.recompile_material(m); E.save_loaded_asset(m)

# The silhouette: the gun white, what is put on it amber
# A film of the same kind as the game's own stands in for the pictures: a normal texture would be read as colours, and then this does not compile
FILM = '/Game/BluePrints/HUD/WeaponIcons/RT_GunBlank'
blank = unreal.load_asset(FILM) if E.does_asset_exist(FILM) else T.create_asset('RT_GunBlank', '/Game/BluePrints/HUD/WeaponIcons', unreal.TextureRenderTarget2D, unreal.TextureRenderTargetFactoryNew())
blank.set_editor_property('size_x', 4); blank.set_editor_property('size_y', 4); blank.set_editor_property('render_target_format', unreal.TextureRenderTargetFormat.RTF_RGBA8); E.save_loaded_asset(blank, False)
m = make('/Game/BluePrints/HUD/WeaponIcons', 'M_GunPicture')
m.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
def film(name, y):
    t = L.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, y)
    t.set_editor_property('parameter_name', name); t.set_editor_property('texture', blank)
    t.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    return t
def tone(name, y, v):
    t = L.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, y)
    t.set_editor_property('parameter_name', name); t.set_editor_property('default_value', unreal.LinearColor(*v)); return t
b, p = film('Body', -300), film('Parts', 0)
w, a = tone('White', 300, (1, .97, .92, 1)), tone('Amber', 500, (1, .62, .15, 1))
c = custom(m, 'return lerp(W.rgb, A.rgb, saturate(P / max(max(B, P), 0.001)));', ['B', 'P', 'W', 'A'], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
o = custom(m, 'return saturate(max(B, P));', ['B', 'P'], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
for to in (c, o):
    L.connect_material_expressions(b, 'R', to, 'B'); L.connect_material_expressions(p, 'R', to, 'P')
L.connect_material_expressions(w, '', c, 'W'); L.connect_material_expressions(a, '', c, 'A')
L.connect_material_property(c, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
L.connect_material_property(o, '', unreal.MaterialProperty.MP_OPACITY)
L.recompile_material(m); E.save_loaded_asset(m)
unreal.log_warning('[PY] done')
