# The M1911's front sight: the pack's is a needle, lower than the rear sight, and could hardly be seen when aiming. A post that fills
# half of the notch, as high as the rear sight, with one glowing dot (materials: make_glock.py). Mesh only; clips, holds and values stay.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_m1911.py     . Safe to run again: starts from the pack's mesh each time
# Gun axes, cm: X left, Y barrel, Z up
import math
import unreal

V, E, U = unreal.Vector, unreal.EditorAssetLibrary, unreal.ShooterEditorUtils
W = '/Game/BluePrints/Weapon/'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
TOP, FRONT = 12.22, 19.35                                   # the tops of the rear sight; the face of the post towards the eye
NAME = W + 'Meshes/SK_M1911'
if E.does_asset_exist(NAME): mesh = unreal.load_asset(NAME); fresh = False
else: E.duplicate_asset('/Game/MilitaryWeapSilver/Weapons/Pistols_A', NAME); mesh = unreal.load_asset(NAME); fresh = True
if not fresh: log('there already: move SK_M1911 away to make it anew')
else:
    frame, dots = unreal.load_asset(W + 'Meshes/M_Glock_Frame'), unreal.load_asset(W + 'Meshes/M_Glock_Dots')
    def solid(slot, mat, a, b): log(slot, U.add_weapon_solid(mesh, 'Slide_Bone', slot, mat, [V(*p) for p in a], [V(*p) for p in b]))
    def disc(y, z, r, n=14): return [(r * math.cos(2 * math.pi * i / n), y, z + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    # Its foot stands in the slide, the back is upright, the front slopes like the real one
    solid('Sight', frame, [(-.26, FRONT, 10.9), (.26, FRONT, 10.9), (.24, FRONT, TOP), (-.24, FRONT, TOP)], [(-.26, FRONT + 1.75, 10.9), (.26, FRONT + 1.75, 10.9), (.22, FRONT + .75, TOP - .05), (-.22, FRONT + .75, TOP - .05)])
    solid('Dots', dots, disc(FRONT - .02, TOP - .30, .165), disc(FRONT + .05, TOP - .30, .165))
    log('mesh', E.save_loaded_asset(mesh, False), [(str(s.material_slot_name), s.material_interface.get_name()) for s in mesh.materials])
bp = unreal.load_asset(W + 'BP_Pistol'); sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); L = unreal.SubobjectDataBlueprintFunctionLibrary
for h in sub.k2_gather_subobject_data_for_blueprint(bp):
    o = L.get_object(L.get_data(h))
    if isinstance(o, unreal.SkeletalMeshComponent):
        log(o.get_name(), o.get_editor_property('skeletal_mesh_asset').get_name(), 'scale', o.get_editor_property('relative_scale3d'), 'over', [m.get_name() if m else None for m in o.get_editor_property('override_materials')])
        o.set_editor_property('skeletal_mesh_asset', mesh); size = o.get_editor_property('relative_scale3d').x
unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class())
log('sight was', c.get_editor_property('first_person_sight'), c.get_editor_property('first_person_aim_rotation'))
c.set_editor_property('first_person_sight', V(0, -1.2, TOP * size * .95)); c.set_editor_property('first_person_aim_rotation', unreal.Rotator(0, 0, 0))
log('gun', E.save_loaded_asset(bp, False), c.get_editor_property('first_person_sight'))
