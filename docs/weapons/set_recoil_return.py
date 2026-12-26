"""The share of the recoil that comes back by itself, for the guns that carry their own value (the rest: AWeapon::TakeRecoil).
What is fired in a row climbs and stays up there; only the big single kick of the shotgun settles half of the way."""
import unreal
E = unreal.EditorAssetLibrary
for gun, back in {'AK': 0., 'LMG': 0., 'shotgun': .5}.items():
    path = '/Game/BluePrints/Weapon/BP_' + gun
    c = unreal.get_default_object(E.load_blueprint_class(path))
    was = c.get_editor_property('recoil_return')
    c.set_editor_property('recoil_return', back)
    unreal.log_warning('[PY] %s recoil return %.2f -> %.2f saved %s' % (gun, was, c.get_editor_property('recoil_return'), E.save_asset(path, False)))
