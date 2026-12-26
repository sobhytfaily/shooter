# The white knives: Saved/KnifeCards/icon/*.png -> /Game/BluePrints/HUD/WeaponIcons. T_Gun_Knife_Field is the one of the kill feed,
# T_WeaponIcon_Knife_<knife> those of the weapon block (made by make_silhouettes.js). Run in the editor's Python.
import os, unreal
FROM, TO = os.path.join(unreal.SystemLibrary.get_project_directory(), 'Saved', 'KnifeCards', 'icon'), '/Game/BluePrints/HUD/WeaponIcons'
for file in sorted(os.listdir(FROM)):
    if not file.endswith('.png'): continue
    name = file[:-4]
    t = unreal.AssetImportTask(); t.filename = os.path.join(FROM, file); t.destination_path = TO
    t.automated = True; t.replace_existing = True; t.save = False; t.factory = unreal.TextureFactory(); unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    a = unreal.load_asset('%s/%s' % (TO, name))
    a.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI); a.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_SHARPEN2); a.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7); a.set_editor_property('never_stream', True)
    unreal.EditorAssetLibrary.save_loaded_asset(a); unreal.log('ICON %s %s x %s' % (name, a.blueprint_get_size_x(), a.blueprint_get_size_y()))
