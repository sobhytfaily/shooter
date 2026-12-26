# Gives the stock of a gun its own material slot, OwnStock (same material), so the code can hide it when another stock is on ("hides" in attachments.js).
# Shape, UVs and bones stay. Skips a gun that has it already: after make_ar.py, make_lmg.py or make_m4.py run this again.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/split_stocks.py -nullrhi     (current C++ editor build)
# The stock of these four is made of loose pieces that lie wholly behind `end`. The sniper is cut through by make_sniper.py itself.
import os, shutil
import unreal
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
W, E, U, V = '/Game/BluePrints/Weapon/', unreal.EditorAssetLibrary, unreal.ShooterEditorUtils, unreal.Vector
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); KEEP = ROOT + 'Saved/Backups/20261223_stocks/'; SLOT = 'OwnStock'
# gun: mesh, where the stock ends towards the muzzle, how many triangles it has, a bone to park it on
GUNS = dict(BP_AssualtRifle=('SK_M4A1', -5.45, 130, 'Ammo'), BP_AK=('SK_AK', -2.9, 214, 'Ammo'), BP_LMG=('SK_LMG', -7.4, 212, 'Ammo'), BP_shotgun=('SK_M4', 3., 174, 'Ammo'))
bad = 0
def body(gun):                                    # the mesh of the gun and what it is painted with (the blueprint may paint over the mesh's own material)
    w = unreal.get_default_object(unreal.load_object(None, W + gun + '.' + gun + '_C')).get_editor_property('weapon_mesh')
    m, over = w.get_skeletal_mesh_asset(), w.get_editor_property('override_materials'); return m, over[0] if len(over) and over[0] else m.materials[0].material_interface, len(over)
def slots(m): return [str(s.material_slot_name) for s in m.materials]
def keep(path):                                   # the file as it was
    src = ROOT + 'Content' + path[5:] + '.uasset'; os.makedirs(KEEP, exist_ok=True); to = KEEP + os.path.basename(src)
    if not os.path.exists(to): shutil.copy2(src, to)
def ready(gun, name):
    global bad
    m, look, over = body(gun); p = m.get_path_name().split('.')[0]
    if p != W + 'Meshes/' + name: log('OTHER MESH', gun, p); bad += 1; return None
    if SLOT in slots(m): log(gun, 'has it already', slots(m)); return None
    keep(p); return m, look, over
def done(gun, m, before, over):
    global bad
    after = len(U.skeletal_triangles(m)) // 3; s = slots(m); ok = s.count(SLOT) == 1 and after == before
    if not ok: log('WRONG', gun, before, after, s); bad += 1; return
    log(gun, 'saved', E.save_loaded_asset(m, False), 'slots', s, 'looks', [x.material_interface.get_name() for x in m.materials], 'triangles', before, after, 'overrides', over)
for gun, (name, end, count, park) in GUNS.items():
    r = ready(gun, name)
    if not r: continue
    m, look, over = r; a, b = V(-99, -99, -99), V(99, end, 99); before = len(U.skeletal_triangles(m)) // 3; own, had = str(m.materials[0].material_slot_name), len(m.materials)
    # parked on a bone of its own, that bone's triangles get the slot, then back; what lived on that bone gets its old slot again
    n = U.give_pieces_to_bone(m, a, b, park); t = U.give_bones_material(m, [park], SLOT, look); back = U.give_pieces_to_bone(m, a, b, 'Grip_Bone'); rest = U.give_bones_material(m, [park], own, m.materials[0].material_interface) if t != count else 0
    log(gun, look and look.get_name(), 'points', n, back, 'triangles', t, 'of them not the stock', rest)
    if n != back or t - rest != count or len(m.materials) != had + 1: log('NOT AS EXPECTED, not saved', gun, count, slots(m)); bad += 1; continue
    done(gun, m, before, over)
log('DONE, problems:', bad); import gc; m = look = r = None; gc.collect()
