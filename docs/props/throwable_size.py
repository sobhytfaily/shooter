# How big the grenades are: in the hand, in the air (the same blueprint gives both) and lying about to pick up.
#   bash docs/props/run.sh throwable_size.py
import unreal
E = unreal.EditorAssetLibrary
SIZE = {"Frag": 1.3, "Flash": 0.9, "Smoke": 0.8}
FILES = {"Weapon/Projectile/BP_ThrowGernade": "Frag", "Weapon/Projectile/BP_FlashGrenade": "Flash", "Weapon/Projectile/BP_SmokeGrenade": "Smoke",
         "PickUps/BP_PickUpFrag": "Frag", "PickUps/BP_PickUpFlash": "Flash", "PickUps/BP_PickUpSmoke": "Smoke"}
PICKUP = 1.1   # a little bigger on the ground, to be seen
for path, kind in FILES.items():
    path = "/Game/BluePrints/" + path
    cls = E.load_blueprint_class(path)
    for mesh in unreal.get_default_object(cls).get_components_by_class(unreal.StaticMeshComponent):
        if not mesh.static_mesh:
            continue
        s = SIZE[kind] * (PICKUP if "PickUp" in path else 1.0)
        mesh.set_editor_property("relative_scale3d", unreal.Vector(s, s, s))
        d = mesh.static_mesh.get_bounding_box()
        unreal.log("[LK] %s %s %.1f cm tall" % (path.split("/")[-1], mesh.get_name(), (d.max.z - d.min.z) * s))
    E.save_asset(path, only_if_is_dirty=False)
