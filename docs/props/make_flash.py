# The rifle's flash as the shooter sees it: a copy whose light does not paint whole walls yellow (the bought one shines 40 times as bright as the pistol's)
import unreal
BRIGHT = 90.0
src, out = '/Game/MilitaryWeapSilver/FX/P_AssaultRifle_MuzzleFlash', '/Game/BluePrints/Weapon/Marks/P_Rifle_MuzzleFlash_Own'
lib = unreal.EditorAssetLibrary
if lib.does_asset_exist(out): lib.delete_asset(out)
a = lib.duplicate_asset(src, out)
for o in unreal.ObjectIterator(unreal.ParticleModuleLight):
    if 'P_Rifle_MuzzleFlash_Own' not in o.get_path_name(): continue
    d = unreal.find_object(None, o.get_path_name() + '.DistributionBrightnessOverLife'); d.set_editor_property('constant', BRIGHT)
    s = o.get_editor_property('brightness_over_life'); s.import_text(s.export_text().replace('1000.000000', '%f' % BRIGHT)); o.set_editor_property('brightness_over_life', s)
    unreal.log('[LK] light now ' + o.get_editor_property('brightness_over_life').export_text()[:60] + ' ' + str(d.get_editor_property('constant')))
unreal.log('[LK] saved %s' % lib.save_asset(out, only_if_is_dirty=False))
