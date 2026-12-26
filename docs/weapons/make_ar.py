# The assault rifle's look: an M4 with a holographic sight, skin 2 of the pack. BP_AssualtRifle stays the blueprint, so every place on the maps keeps its gun,
# and damage, pace and sounds are untouched. Safe to run again. The gun it replaced: Saved/Backups/20261222_AR/
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_ar.py -nullrhi     (current C++ editor build)
# After changing the hold: docs/weapons/make_holds.py. Everything in gun axes, cm: X left, Y barrel, Z up
import os
import unreal
V, E, ML, U = unreal.Vector, unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.ShooterEditorUtils
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
W, PART, SHEETS = '/Game/BluePrints/Weapon/', '/Game/MilitaryPolygon/Models/SM_Wep_Preset_A_Rifle_01_SM_Wep_Preset_A_Rifle_01', '/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_'
SKIN = '02'
SIZE, AT = .88, V(0, 2.4, 3.2)                              # like the AK, from the same pack
tools = unreal.AssetToolsHelpers.get_asset_tools()
def log(*a): unreal.log_warning('[AR] ' + ' '.join(str(x) for x in a))
def g(x, y, z): return V(x * SIZE + AT.x, y * SIZE + AT.y, z * SIZE + AT.z)      # from the model's own numbers

# ---------------------------------------------------------------- mesh. The sight's glass stays out: one looks through a clear window
if not E.does_asset_exist(W + 'Meshes/MI_M4A1'): tools.create_asset('MI_M4A1', W + 'Meshes', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
skin = unreal.load_asset(W + 'Meshes/MI_M4A1')
ML.set_material_instance_parent(skin, unreal.load_asset('/Game/Materials/CharacterMaterials/TeamSkins/M_TeamSkin'))
ML.set_material_instance_texture_parameter_value(skin, 'Sheet', unreal.load_asset(SHEETS + SKIN)); E.save_loaded_asset(skin, False)
if not E.does_asset_exist(W + 'Meshes/SK_M4A1'): E.duplicate_asset(W + 'Meshes/SK_AK', W + 'Meshes/SK_M4A1')
mesh = unreal.load_asset(W + 'Meshes/SK_M4A1')
parts = {'': 'Grip_Bone', '_Charge': 'Slide_Bone', '_Slide': 'Slide_Bone', '_Mag': 'Clip_Bone', '_Trigger': 'Trigger_Bone'}
pieces = [unreal.load_asset(PART + p) for p in parts]
# The sight, a fifth larger on the same rail, is a part of its own (component Sight) so another one can take its place: make_attachments.py
log('triangles', U.build_weapon_mesh(mesh, pieces, list(parts.values()), unreal.Transform(location=AT, rotation=[0, 0, 0], scale=[SIZE] * 3), skin))
def sock(name, p, r=None): U.set_mesh_socket(mesh, name, 'Grip_Bone', V(p.y, -p.x, p.z), r or unreal.Rotator(0, 0, 0))
sock('MuzzleFlash', V(0, 66.4, 12.05)); sock('AmmoEject', V(-2.0, 15.4, 12.7), unreal.Rotator(pitch=20., yaw=90., roll=-90.))
slot = mesh.materials[0]; slot.material_interface = skin; mesh.set_editor_property('materials', [slot])
log('mesh', E.save_loaded_asset(mesh, False))

# ---------------------------------------------------------------- HUD picture (Art/WeaponIcons, not in the repository)
png = ROOT + 'Art/WeaponIcons/T_WeaponIcon_AR.png'
if os.path.exists(png):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=png, destination_path='/Game/BluePrints/HUD/WeaponIcons', replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
    tools.import_asset_tasks([t]); icon = unreal.load_asset('/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_AR')
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_EDITOR_ICON, lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS).items(): icon.set_editor_property(k, v)
    log('icon', E.save_loaded_asset(icon, False))

# ---------------------------------------------------------------- blueprint
bp = unreal.load_asset(W + 'BP_AssualtRifle'); sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib = unreal.SubobjectDataBlueprintFunctionLibrary
handles = sub.k2_gather_subobject_data_for_blueprint(bp)
for h in handles:
    o = lib.get_object(lib.get_data(h))
    if isinstance(o, unreal.SkeletalMeshComponent): o.set_editor_property('skeletal_mesh_asset', mesh)
    elif isinstance(o, unreal.StaticMeshComponent) and not str(o.get_name()).startswith('Sight'): log('old sight taken off', sub.delete_subobject(handles[0], h, bp))
unreal.BlueprintEditorLibrary.compile_blueprint(bp); c = unreal.get_default_object(bp.generated_class())
# The left hand round the thick handguard: palm under it, fingers up the right side but below the rail, so the sight stays free
Q = unreal.Vector4
HOLD = dict(first_person_sight=V(0, 0, 20.13),    # the window's middle is at 21.1 on the mesh, and in the hands everything is .954 as big
    first_person_grip_wrist=V(10.1, 31.3, 7.7), first_person_grip_fingers=V(-0.926, 0.09, -0.162), first_person_grip_thumb_side=V(0.112, 0.968, 0.194), first_person_finger_fit=Q(-49.2, -6.2, 11.7, 39.9),
    left_hand_offset=V(-1.4, 10.4, -1.5), left_hand_rotation=unreal.Rotator(pitch=-0.2, yaw=167.6, roll=99.0), left_finger_curl=Q(-30.8, 35.3, -27.2, 32.2))
for k, v in HOLD.items(): c.set_editor_property(k, v)
log('blueprint', E.save_loaded_asset(bp, False), [(k, c.get_editor_property(k)) for k in ('damage', 'head_shot_damage', 'fire_delay', 'mag_capacity')])
