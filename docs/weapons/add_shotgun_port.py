# The port the shells go in through: a dark opening in the belly of the shotgun, 13.4 to 20.6 cm along the gun (the model has only a shallow groove there). Safe to run again.
import math, unreal
V, U, E = unreal.Vector, unreal.ShooterEditorUtils, unreal.EditorAssetLibrary
W = '/Game/BluePrints/Weapon/Meshes/'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
mesh, black = unreal.load_asset(W + 'SK_M4'), unreal.load_asset(W + 'M_Glock_Frame')
log('old port off', U.mesh_pieces_in_box(mesh, unreal.Box(V(-1.3, 13., 5.7), V(1.3, 21., 6.36)), True))
def port(half, back, front, round_, z):
    p = []
    for cx, cy, a0 in ((half - round_, back + round_, -90), (half - round_, front - round_, 0), (-half + round_, front - round_, 90), (-half + round_, back + round_, 180)):
        for i in range(4): a = math.radians(a0 + 30 * i); p.append(V(cx + round_ * math.cos(a), cy + round_ * math.sin(a), z))
    return p
log('port', U.add_weapon_solid(mesh, 'Grip_Bone', 'Sight', black, port(1.1, 13.4, 20.6, .75, 5.965), port(1.1, 13.4, 20.6, .75, 6.3)))
log([(str(m.material_slot_name), m.material_interface.get_name()) for m in mesh.materials]); log('saved', E.save_loaded_asset(mesh, False))
