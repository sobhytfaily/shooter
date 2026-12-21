# The sniper rifle's bolt. Makes our own copy of the rifle whose bolt handle hangs on the unused bone "Ammo",
# and a fire animation in which the bolt is lifted, pulled, pushed home and lowered after the shot.
# The hand follows the bolt by itself (FirstPersonRigComponent). The times are used there too: change both.
# Run: bash docs/props/run.sh make_bolt.py   (the editor must have the current C++ build)
import unreal

M = unreal.MathLibrary
SRC = "/Game/MilitaryWeapSilver/Weapons/Sniper_Rifle_A"
MESH = "/Game/BluePrints/Weapon/Meshes/SK_Sniper_Bolt"
CLIP_SRC = "/Game/BluePrints/Weapon/Animations/Fire_Sniper_Silent_W"
CLIP = "/Game/BluePrints/Weapon/Animations/Fire_Sniper_Bolt_W"
SOUND = "/Game/MilitaryWeapSilver/Sound/SniperRifle/Cues/SniperRifle_Reload_Cue"   # 0.45 s: back, and home again
GUN = "/Game/BluePrints/Weapon/BP_SniperRifle"
AXIS_Z = 14.4      # middle of the bolt, mesh space: X left, Y barrel, Z up
LIFT = 58.0        # degrees
BACK = 8.0         # cm
FPS, SECONDS = 30, 1.2

def log(*a): unreal.log_warning("[LK] " + " ".join(str(x) for x in a))
def ease(a, b, t):
    x = min(1.0, max(0.0, (t - a) / (b - a)))
    return x * x * (3 - 2 * x)

lib = unreal.EditorAssetLibrary
for path in (CLIP, MESH):
    if lib.does_asset_exist(path): log("exists already:", path)
if not lib.does_asset_exist(MESH): lib.duplicate_asset(SRC, MESH)
mesh = lib.load_asset(MESH)
log("points on the bolt:", unreal.ShooterEditorUtils.give_pieces_to_bone(mesh, unreal.Vector(-6.2, 0.9, 10.0), unreal.Vector(-1.4, 4.4, 13.6), "Ammo"))
lib.save_asset(MESH, False)

if not lib.does_asset_exist(CLIP): lib.duplicate_asset(CLIP_SRC, CLIP)
clip = lib.load_asset(CLIP)
bones = unreal.SkeletonModifier(); bones.set_skeletal_mesh(mesh)
rest = {b: bones.get_bone_transform(b, True) for b in ("Root_Bone1", "Grip_Bone", "Ammo", "Slide_Bone")}
old = {b: [unreal.AnimationLibrary.get_bone_pose_for_frame(clip, b, 0, False)] for b in ("Trigger_Bone",)}
trigger = [unreal.AnimationLibrary.get_bone_pose_for_frame(clip, "Trigger_Bone", i, False) for i in range(8)]

def moved(bone, parent, back, lift):
    turn = unreal.Transform(unreal.Vector(0, 0, 0), M.rotator_from_axis_and_angle(unreal.Vector(0, 1, 0), lift), unreal.Vector(1, 1, 1))
    about = M.compose_transforms(M.compose_transforms(unreal.Transform(unreal.Vector(0, 0, -AXIS_Z), unreal.Rotator(), unreal.Vector(1, 1, 1)), turn),
                                 unreal.Transform(unreal.Vector(0, -back, AXIS_Z), unreal.Rotator(), unreal.Vector(1, 1, 1)))
    return M.make_relative_transform(M.compose_transforms(rest[bone], about), rest[parent])

frames = int(round(FPS * SECONDS))
keys = {"Ammo": [], "Slide_Bone": [], "Trigger_Bone": []}
for i in range(frames + 1):
    t = i / float(FPS)
    lift = LIFT * ease(0.45, 0.56, t) * (1 - ease(0.97, 1.08, t))
    back = BACK * ease(0.57, 0.73, t) * (1 - ease(0.81, 0.96, t))
    keys["Ammo"].append(moved("Ammo", "Root_Bone1", back, lift))
    keys["Slide_Bone"].append(moved("Slide_Bone", "Grip_Bone", back, 0.0))
    keys["Trigger_Bone"].append(trigger[min(i, 7)])
c = clip.get_editor_property("controller")
c.open_bracket("Bolt")
c.set_frame_rate(unreal.FrameRate(FPS, 1)) if hasattr(c, "set_frame_rate") else None
c.set_number_of_frames(unreal.FrameNumber(frames))
for bone, k in keys.items():
    log(bone, c.set_bone_track_keys(bone, [x.translation for x in k], [x.rotation for x in k], [x.scale3d for x in k]))
c.close_bracket()
lib.save_asset(CLIP, False)
log("clip", clip.get_play_length(), [(i, str(unreal.AnimationLibrary.get_bone_pose_for_frame(clip, "Ammo", i, False).translation)) for i in (0, 17, 23, 36)])

bp = lib.load_asset(GUN)
gun = unreal.get_default_object(bp.generated_class())
gun.set_editor_property("fire_animation", clip)
gun.set_editor_property("bolt_sound", lib.load_asset(SOUND))
for part in gun.get_components_by_class(unreal.SkeletalMeshComponent):
    if part.get_skeletal_mesh_asset() and part.get_skeletal_mesh_asset().get_name() == "Sniper_Rifle_A": part.set_skeletal_mesh_asset(mesh)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
lib.save_asset(GUN, False)
gun = unreal.get_default_object(bp.generated_class())
log(gun.get_editor_property("fire_animation").get_name(), gun.get_editor_property("bolt_sound").get_name(), [p.get_skeletal_mesh_asset().get_name() for p in gun.get_components_by_class(unreal.SkeletalMeshComponent) if p.get_skeletal_mesh_asset()])
