# Editor python: the picture of docs/maps/minimap_airfield.py becomes MI_Minimap_Airfield, used by ShooterMap and Teams (HUD/MatchHudTop.cpp)
import unreal
E, D = unreal.EditorAssetLibrary, '/Game/BluePrints/HUD/Minimap'
t = unreal.AssetImportTask()
t.filename = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'docs/maps/T_Minimap_Airfield.png'
t.destination_path = D; t.destination_name = 'T_Minimap_Airfield'; t.automated = True; t.replace_existing = True; t.save = False
t.factory = unreal.TextureFactory()   # the newer importer needs a window
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
a, o = unreal.load_asset(D + '/T_Minimap_Airfield'), unreal.load_asset(D + '/T_Minimap_Town')
for p in ('compression_settings', 'lod_group', 'srgb', 'never_stream', 'mip_gen_settings', 'address_x', 'address_y'): a.set_editor_property(p, o.get_editor_property(p))
E.save_loaded_asset(a, False)
own = D + '/MI_Minimap_Airfield'
m = unreal.load_asset(own) if E.does_asset_exist(own) else unreal.AssetToolsHelpers.get_asset_tools().create_asset('MI_Minimap_Airfield', D, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
unreal.MaterialEditingLibrary.set_material_instance_parent(m, unreal.load_asset(D + '/M_Minimap'))
unreal.log('[GLOCK] picture set %s' % unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(m, 'Map', a))
unreal.log('[GLOCK] saved %s' % E.save_loaded_asset(m, False))
