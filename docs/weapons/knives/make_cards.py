# The pictures of the knives on the WEAPONS page. Saved/KnifeCards/T_Knife_<knife>_<finish>.png -> /Game/BluePrints/Weapon/Knives/Cards. Run in the editor's Python.
import os, unreal
here = os.path.join(unreal.SystemLibrary.get_project_directory(), 'Saved', 'KnifeCards'); to = '/Game/BluePrints/Weapon/Knives/Cards'
tasks = []
for f in sorted(x for x in os.listdir(here) if x.endswith('.png')):
    t = unreal.AssetImportTask(); t.filename = os.path.join(here, f); t.destination_path = to; t.automated = True; t.replace_existing = True; t.save = False; t.factory = unreal.TextureFactory(); tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for t in tasks:
    a = unreal.load_asset(to + '/' + os.path.basename(t.filename)[:-4])
    a.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI); a.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_SHARPEN2)
    a.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7); a.set_editor_property('srgb', True); a.set_editor_property('never_stream', True)
    unreal.EditorAssetLibrary.save_loaded_asset(a)
unreal.log('CARDS %d' % len(tasks))
