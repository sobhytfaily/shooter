"""The white pictures of the guns for the ammo display, the kill feed and the shop (T_WeaponIcon_<Name>), from Art/WeaponIcons (not in the repository). Editor's Python; ICONS=DesertEagle,Dragunov for some.
They are the outline of T_Gun_<gun> (cut_gun_pictures.ps1) in plain white: ffmpeg -i T_Gun_marksman.png -vf "format=rgba,geq=r=255:g=255:b=255:a='alpha(X,Y)'" T_WeaponIcon_Dragunov.png"""
import os, unreal
ROOT, OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Art', 'WeaponIcons'), '/Game/BluePrints/HUD/WeaponIcons'
full = lambda name: 'T_' + name if name.startswith('Mag_') else 'T_WeaponIcon_' + name
for name in os.environ['ICONS'].split(','):      # Dragunov: T_WeaponIcon_Dragunov; Mag_Dragunov: the magazine on the ammo display (draw_mag_picture.py)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.abspath(os.path.join(ROOT, full(name) + '.png')), destination_path=OUT, replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); icon = unreal.load_asset(OUT + '/' + full(name))
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True).items(): icon.set_editor_property(k, v)
    unreal.log_warning('[PY] icon %s %s' % (name, unreal.EditorAssetLibrary.save_loaded_asset(icon, False)))
