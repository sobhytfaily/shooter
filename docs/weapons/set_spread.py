"""How far the rifles and the LMG scatter. The player, 2026-12-23: a little less bloom; the M16 clearly more accurate at long
range, the AK only a little (it is the wild one), the LMG more accurate than it was, but not too much. Degrees; bloom counts from the
hip, aimed_penalty_scale is the share of it that is left while aiming. Before: M16 .3 / 2.5 / .25, AK .5 / 5.5 / .32, LMG .26 / 6 / .3.
That is for the players. bot_aimed_spread_deg gives it back to the aiming bots, so they hit as they did (.93 for all three before)."""
import unreal
E = unreal.EditorAssetLibrary
SHOW = ['bloom_per_shot_deg', 'bloom_max_deg', 'bloom_recovery_deg_per_sec', 'bloom_recovery_delay', 'aimed_penalty_scale', 'move_spread_deg',
        'air_spread_deg', 'hip_fire_sphere_radius', 'hip_fire_distance_to_sphere', 'bot_aimed_spread_deg', 'fire_delay']
for gun, values in {'AssualtRifle': dict(bloom_per_shot_deg=.22, bloom_max_deg=1.8, aimed_penalty_scale=.2, bot_aimed_spread_deg=1.1),
                    'AK': dict(bloom_per_shot_deg=.44, bloom_max_deg=4.8, aimed_penalty_scale=.3, bot_aimed_spread_deg=1.05),
                    'LMG': dict(bloom_per_shot_deg=.21, bloom_max_deg=4.8, aimed_penalty_scale=.28, bot_aimed_spread_deg=1.05)}.items():
    path = '/Game/BluePrints/Weapon/BP_' + gun
    c = unreal.get_default_object(E.load_blueprint_class(path))
    was = {k: round(c.get_editor_property(k), 3) for k in SHOW}
    for k, v in values.items():
        c.set_editor_property(k, v)
    unreal.log_warning('[PY] %s was %s now %s saved %s' % (gun, was, {k: round(c.get_editor_property(k), 3) for k in values}, E.save_asset(path, False)))
