"""The small pictures of the camos on the weapons page and on the packs page: T_Camo_<key> beside the paints.
Each is a piece of the slide of the M1911 as it looks on the weapons page (playtest commands `camo <key> hot` and `shot`) at 3840 x 2160: 448 x 224 pixels from 1835, 506 (gun without attachments; since the page has tabs, 2026-12-28, from 1690, 782), made 512 x 256 and saved as T_Camo_<key>.png in the folder SWATCHES. T_Camo_gold.png must be in that folder too, every picture goes in as gold first.
Editor's Python; CAMOS=gold,ember for some."""
import os, unreal
OUT, FROM = '/Game/BluePrints/Weapon/Camos', os.environ['SWATCHES']
keys = [f[7:-4] for f in sorted(os.listdir(FROM)) if f.startswith('T_Camo_') and f.endswith('.png')]
keys = [k for k in keys if not os.environ.get('CAMOS') or k in os.environ['CAMOS'].split(',')]
ICON = unreal.TextureCompressionSettings.TC_EDITOR_ICON
# Blue pictures are taken for bump maps by the importer and come out green. What is there already keeps its settings: so the gold one goes in first under every name, then the right one over it
def bring(names):
    tasks = []
    for name, source in names:
        t = unreal.AssetImportTask()
        for a, b in dict(filename='%s/T_Camo_%s.png' % (FROM, source), destination_path=OUT, destination_name='T_Camo_' + name, replace_existing=True, replace_existing_settings=False, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(a, b)   # the newer importer needs a window
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
def settle():
    for key in keys:
        t = unreal.load_asset(OUT + '/T_Camo_' + key)
        for a, b in dict(compression_settings=ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, srgb=True, never_stream=True).items(): t.set_editor_property(a, b)
for key in keys:
    if unreal.EditorAssetLibrary.does_asset_exist(OUT + '/T_Camo_' + key): unreal.EditorAssetLibrary.delete_asset(OUT + '/T_Camo_' + key)
bring([(k, 'gold') for k in keys]); settle(); bring([(k, k) for k in keys]); settle()
wrong = []
for key in keys:
    t = unreal.load_asset(OUT + '/T_Camo_' + key); unreal.EditorAssetLibrary.save_loaded_asset(t, False)
    if t.get_editor_property('compression_settings') != ICON or not t.get_editor_property('srgb'): wrong.append(key)
unreal.log_warning('[PY] swatches %d, wrong: %s' % (len(keys), ' '.join(wrong) or 'none'))
