"""Plain white paint for the gun silhouettes of the pickup card (Source/Shooter/Loadout/GunSetups.cpp). They are drawn from the base colour, which only a lit material has. Run in the editor's Python."""
import unreal
L, E = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
old = unreal.load_asset('/Game/BluePrints/HUD/WeaponIcons/M_IconWhite')
unreal.log_warning('[PY] M_IconWhite %s' % old.get_editor_property('shading_model'))
P = '/Game/BluePrints/HUD/WeaponIcons/M_GunWhite'
m = unreal.load_asset(P) if E.does_asset_exist(P) else unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_GunWhite', '/Game/BluePrints/HUD/WeaponIcons', unreal.Material, unreal.MaterialFactoryNew())
L.delete_all_material_expressions(m)
c = L.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -300, 0); c.set_editor_property('constant', unreal.LinearColor(1, 1, 1, 1))
L.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
m.set_editor_property('two_sided', True)
L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
L.recompile_material(m); E.save_loaded_asset(m)
unreal.log_warning('[PY] done')
