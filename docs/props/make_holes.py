# Bullet hole materials in /Game/BluePrints/Weapon/Marks, from the hole pictures of the military pack
import unreal
OUT = '/Game/BluePrints/Weapon/Marks'; lib = unreal.EditorAssetLibrary; T = unreal.AssetToolsHelpers.get_asset_tools(); ME = unreal.MaterialEditingLibrary
pic = lambda kind, i, n: unreal.load_asset('/Game/MilitaryPolygon/Textures/Decals/Bullet_Decal_%s_%02d_%s' % (kind, i, n))
if lib.does_asset_exist(OUT + '/M_BulletHole'): lib.delete_asset(OUT + '/M_BulletHole')
m = T.create_asset('M_BulletHole', OUT, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL); m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
d = ME.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0); d.set_editor_property('parameter_name', 'Hole'); d.set_editor_property('texture', pic('Concrete', 1, 'D'))
n = ME.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 320); n.set_editor_property('parameter_name', 'Bumps'); n.set_editor_property('texture', pic('Concrete', 1, 'N')); n.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
r = ME.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -600, 600); r.set_editor_property('parameter_name', 'Rough'); r.set_editor_property('default_value', 0.95)
P = unreal.MaterialProperty
ok = [ME.connect_material_property(d, 'RGB', P.MP_BASE_COLOR), ME.connect_material_property(d, 'A', P.MP_OPACITY), ME.connect_material_property(n, 'RGB', P.MP_NORMAL), ME.connect_material_property(r, '', P.MP_ROUGHNESS)]
ME.recompile_material(m); lib.save_loaded_asset(m)
for kind in ('Concrete', 'Metal', 'Wood', 'Glass'):
    for i in (1, 2, 3):
        p = '%s/MI_Hole_%s_%d' % (OUT, kind, i)
        if lib.does_asset_exist(p): lib.delete_asset(p)
        mi = T.create_asset(p.split('/')[-1], OUT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); ME.set_material_instance_parent(mi, m)
        ME.set_material_instance_texture_parameter_value(mi, 'Hole', pic(kind, i, 'D')); ME.set_material_instance_texture_parameter_value(mi, 'Bumps', pic(kind, i, 'N'))
        ME.set_material_instance_scalar_parameter_value(mi, 'Rough', {'Metal': 0.45, 'Glass': 0.3}.get(kind, 0.95)); ME.update_material_instance(mi); lib.save_loaded_asset(mi)
unreal.log('[LK] holes made, wired %s' % ok)
