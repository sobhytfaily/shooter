# Single values on the guns' blueprints that no other script sets. Safe to run again.
import unreal
def put(name, **values):
    o = unreal.load_asset('/Game/BluePrints/Weapon/' + name); c = unreal.get_default_object(o.generated_class())
    for k, v in values.items(): c.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(o)
    unreal.log_warning('[GLOCK] %s %s %s' % (name, values, unreal.EditorAssetLibrary.save_loaded_asset(o, False)))
put('BP_AK', inspect_magazine=True, fire_delay=.125)   # 480 a minute, was 520: a little slower, the user's word. Four hits in .38 s
put('BP_LMG', damage=24.)   # was 27: four hits in .28 s beat every other gun, now five in .37 s
# Pistols: two head shots kill now, a head shot and two in the body too; quicker, steadier, good for a few metres more (was 25 / 45 / .19 / 12 to 35 m down to .5 / .7 / 1.5)
for gun in ('BP_Pistol', 'BP_Glock'):
    put(gun, damage=28., head_shot_damage=52., fire_delay=.16, min_damage_distance=1600., max_damage_distance=4500., min_damage_multiplier=.6, bloom_per_shot_deg=.55, move_spread_deg=1.2)
# The thump of the red mark for being hit was nearly the same sound as the player's own hit marker: silent, the soldier's voice says it
thump = unreal.load_asset('/Game/Sound/SoundEffects/BodyImpact'); thump.set_editor_property('volume', 0.)
unreal.log_warning('[GLOCK] being hit is silent %s' % unreal.EditorAssetLibrary.save_loaded_asset(thump, False))
