# The M4A1's magazine and bolt are the palest greys of the gun's colour sheet and looked white in the sun. They get slots of their own with the same sheet, darker.
# Shape, UVs and bones stay; under a camo nothing changes (GunPaint.cpp reads the same sheet). Run again after make_ar.py + split_stocks.py. Undo: Saved/Backups/20261227_m4mag/
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/dark_m4_mag.py -nullrhi     (current C++ editor build)
import unreal
W, E, U, L = '/Game/BluePrints/Weapon/Meshes/', unreal.EditorAssetLibrary, unreal.ShooterEditorUtils, unreal.MaterialEditingLibrary
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
sheet = unreal.load_asset('/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_09'); mesh = unreal.load_asset(W + 'SK_M4A1')
def look(name, r, g, b):
    if not E.does_asset_exist(W + name): unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, W[:-1], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m = unreal.load_asset(W + name); L.set_material_instance_parent(m, unreal.load_asset('/Game/Materials/CharacterMaterials/TeamSkins/M_TeamSkin'))
    L.set_material_instance_texture_parameter_value(m, 'Sheet', sheet); L.set_material_instance_vector_parameter_value(m, 'Tint', unreal.LinearColor(r, g, b, 1)); E.save_loaded_asset(m, False); return m
before = len(U.skeletal_triangles(mesh)) // 3
for slot, bone, m in (('OwnMag', 'Clip_Bone', look('MI_M4A1_Mag', .30, .30, .32)), ('OwnBolt', 'Slide_Bone', look('MI_M4A1_Bolt', .28, .28, .29))):
    if slot in [str(s.material_slot_name) for s in mesh.materials]: log(slot, 'is there already'); continue
    log(slot, 'triangles', U.give_bones_material(mesh, [bone], slot, m))
after = len(U.skeletal_triangles(mesh)) // 3; log('triangles', before, after, [(str(s.material_slot_name), s.material_interface.get_name()) for s in mesh.materials])
if before == after: log('saved', E.save_loaded_asset(mesh, False))
