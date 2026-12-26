"""The pictures of the guns on the packs page (T_Gun_<gun>), all in the same satin steel. Editor's Python.
1. without GUNS: makes M_GunClay, what they are made of for their picture
2. the game: on the weapons page the playtest line "gunpictures", twice (GunStage.cpp, TakePictures)
3. cut_gun_pictures.ps1 -To <folder>
4. again with GUNS=<folder>: brings them in"""
import glob, os, unreal
E, L, T, OUT = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), '/Game/BluePrints/HUD/WeaponIcons'
P = unreal.MaterialProperty
if not os.environ.get('GUNS'):
    m = unreal.load_asset(OUT + '/M_GunClay') if E.does_asset_exist(OUT + '/M_GunClay') else T.create_asset('M_GunClay', OUT, unreal.Material, unreal.MaterialFactoryNew())
    L.delete_all_material_expressions(m); m.set_editor_property('two_sided', True)
    tone = L.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0); tone.set_editor_property('parameter_name', 'Tone'); tone.set_editor_property('default_value', unreal.LinearColor(.5, .5, .5, 1)); L.connect_material_property(tone, '', P.MP_BASE_COLOR)
    for name, v, pin, y in (('Metal', .55, P.MP_METALLIC, 200), ('Rough', .42, P.MP_ROUGHNESS, 300)):
        s = L.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, y); s.set_editor_property('parameter_name', name); s.set_editor_property('default_value', v); L.connect_material_property(s, '', pin)
    shine = L.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 400); shine.set_editor_property('parameter_name', 'Shine'); L.connect_material_property(shine, '', P.MP_EMISSIVE_COLOR)   # for the cut-out
    L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH); L.recompile_material(m); E.save_loaded_asset(m, False); unreal.log_warning('[PY] clay')
for path in sorted(glob.glob(os.path.join(os.environ.get('GUNS') or '-', 'T_Gun_*.png'))):
    task = unreal.AssetImportTask()
    for k, v in dict(filename=path, destination_path=OUT, automated=True, replace_existing=True, save=False, factory=unreal.TextureFactory()).items(): task.set_editor_property(k, v)
    T.import_asset_tasks([task]); t = unreal.load_asset(OUT + '/' + os.path.basename(path)[:-4])
    t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON); t.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    t.set_editor_property('filter', unreal.TextureFilter.TF_TRILINEAR); t.set_editor_property('never_stream', True)
    E.save_loaded_asset(t, False); unreal.log_warning('[PY] %s %dx%d' % (t.get_name(), t.blueprint_get_size_x(), t.blueprint_get_size_y()))
