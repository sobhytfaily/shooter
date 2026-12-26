"""How large a gun looks when aimed. Most guns take the default in Weapon.h (72); these have their own. The sniper is not touched."""
import unreal
E = unreal.EditorAssetLibrary
for gun, values in {'shotgun': dict(first_person_aim_distance=12., first_person_aim_fov=74.),   # near: its thick stock stays out of the view
                    'AK': dict(first_person_aim_fov=65.), 'AssualtRifle': dict(first_person_aim_fov=65.),   # the user wants these two a little closer than the rest
                    'Glock': dict(first_person_aim_fov=74.), 'LMG': dict(first_person_aim_fov=13.)}.items():
    path = '/Game/BluePrints/Weapon/BP_' + gun
    c = unreal.get_default_object(E.load_blueprint_class(path))
    for k, v in values.items():
        c.set_editor_property(k, v)
    ok = E.save_asset(path, False)
    unreal.log_warning('[PY] %s saved %s %s' % (gun, ok, {k: c.get_editor_property(k) for k in values}))
