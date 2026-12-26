"""M_UnlockCamo: the picture of a gun (T_Gun_<gun>) wearing a camo (T_Camo_<key>), for the note in a match. Editor's Python."""
import unreal
E, L, OUT = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, '/Game/BluePrints/HUD/WeaponIcons'
m = unreal.load_asset(OUT + '/M_UnlockCamo') if E.does_asset_exist(OUT + '/M_UnlockCamo') else unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_UnlockCamo', OUT, unreal.Material, unreal.MaterialFactoryNew())
L.delete_all_material_expressions(m)
m.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI); m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
def new(kind, x, y, **what):
    e = L.create_material_expression(m, getattr(unreal, 'MaterialExpression' + kind), x, y)
    for k, v in what.items(): e.set_editor_property(k, v)
    return e
gun = new('TextureSampleParameter2D', -900, 0, parameter_name='Gun', texture=unreal.load_asset(OUT + '/T_Gun_ar'))
at = new('TextureCoordinate', -1300, 300); far = new('VectorParameter', -1300, 420, parameter_name='Tile', default_value=unreal.LinearColor(1.5, 1.2, 0, 0))
both = new('ComponentMask', -1120, 420, r=True, g=True, b=False, a=False); L.connect_material_expressions(far, '', both, '')
uv = new('Multiply', -1000, 320); L.connect_material_expressions(at, '', uv, 'A'); L.connect_material_expressions(both, '', uv, 'B')
camo = new('TextureSampleParameter2D', -800, 300, parameter_name='Camo', texture=unreal.load_asset('/Game/BluePrints/Weapon/Camos/T_Camo_ember')); L.connect_material_expressions(uv, '', camo, 'UVs')
tint = new('VertexColor', -900, 620)
look = new('Custom', -450, 100, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, code='''float Light = dot(Gun, float3(.3, .59, .11));
// the light on the steel is the light on the paint; its brightest edges stay a little white
return (Camo * (0.42 + 2.6 * Light) + pow(saturate(Light), 2) * 0.55) * Tint;''')
def pin(n):
    i = unreal.CustomInput(); i.set_editor_property('input_name', n); return i
look.set_editor_property('inputs', [pin('Gun'), pin('Camo'), pin('Tint')])
for a, b in ((gun, 'Gun'), (camo, 'Camo'), (tint, 'Tint')): L.connect_material_expressions(a, 'RGB' if a is not tint else '', look, b)
a = new('Multiply', -450, 500); L.connect_material_expressions(gun, 'A', a, 'A'); L.connect_material_expressions(tint, 'A', a, 'B')
L.connect_material_property(look, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR); L.connect_material_property(a, '', unreal.MaterialProperty.MP_OPACITY)
L.recompile_material(m); E.save_loaded_asset(m, False)
g = unreal.load_asset(OUT + '/T_Gun_ar'); c = unreal.load_asset('/Game/BluePrints/Weapon/Camos/T_Camo_ember')
unreal.log_warning('[PY] M_UnlockCamo, gun %dx%d srgb %s stream %s, camo %dx%d stream %s' % (g.blueprint_get_size_x(), g.blueprint_get_size_y(), g.get_editor_property('srgb'), not g.get_editor_property('never_stream'), c.blueprint_get_size_x(), c.blueprint_get_size_y(), not c.get_editor_property('never_stream')))
