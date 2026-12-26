"""M_CardLocked: the picture of a skin that is still locked (weapons page): hardly any colour, flatter. Editor's Python."""
import unreal
E, L, OUT = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, '/Game/BluePrints/HUD/WeaponIcons'
m = unreal.load_asset(OUT + '/M_CardLocked') if E.does_asset_exist(OUT + '/M_CardLocked') else unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_CardLocked', OUT, unreal.Material, unreal.MaterialFactoryNew())
L.delete_all_material_expressions(m)
m.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI); m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
def new(kind, x, y, **what):
    e = L.create_material_expression(m, getattr(unreal, 'MaterialExpression' + kind), x, y)
    for k, v in what.items(): e.set_editor_property(k, v)
    return e
pic = new('TextureSampleParameter2D', -800, 0, parameter_name='Picture', texture=unreal.load_asset('/Game/BluePrints/Weapon/Camos/T_Camo_ember'))
look = new('Custom', -400, 0, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, code='''float Grey = dot(Pic, float3(.3, .59, .11));
return lerp(Grey.xxx * float3(.93, .97, 1.06), Pic, .10) * .62 + .006;''')
inp = unreal.CustomInput(); inp.set_editor_property('input_name', 'Pic'); look.set_editor_property('inputs', [inp])
L.connect_material_expressions(pic, 'RGB', look, 'Pic')
L.connect_material_property(look, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR); L.connect_material_property(pic, 'A', unreal.MaterialProperty.MP_OPACITY)
L.recompile_material(m); L.layout_material_expressions(m)
E.save_loaded_asset(m, False)
unreal.log_warning('[PY] M_CardLocked %s' % ('ok' if L.get_material_property_input_node(m, unreal.MaterialProperty.MP_EMISSIVE_COLOR) else 'NOT LINKED'))
