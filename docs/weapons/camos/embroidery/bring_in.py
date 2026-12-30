"""Brings the embroidered pictures from Saved/Embroidery into the game (editor Python). KEYS=redsilk,khokhloma. Then make_camos.py with CAMOS=<the same>"""
import os, unreal
P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); TO = '/Game/BluePrints/Weapon/Camos/Pictures'
for key in os.environ.get('KEYS', 'redsilk').split(','):
    for end in ('_colour', '_marks'):
        t = unreal.AssetImportTask(); t.filename = P + 'Saved/Embroidery/' + key + end + '.png'; t.destination_path = TO; t.destination_name = 'T_' + key + end; t.automated = True; t.replace_existing = True; t.save = False; t.factory = unreal.TextureFactory()
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); a = unreal.load_asset(TO + '/T_' + key + end)
        for k, v in dict(srgb=end == '_colour', never_stream=True, compression_settings=unreal.TextureCompressionSettings.TC_BC7, lod_group=unreal.TextureGroup.TEXTUREGROUP_WEAPON, address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP).items(): a.set_editor_property(k, v)
        unreal.EditorAssetLibrary.save_loaded_asset(a, False); unreal.log_warning('[PY] %s %d x %d' % (a.get_name(), a.blueprint_get_size_x(), a.blueprint_get_size_y()))
