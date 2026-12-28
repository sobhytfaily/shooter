# The smooth gun models (2026-12-28) in place of the boxier ones: every gun blueprint shows the model of the same name in Renovated/Smooth.
# Changes nothing else, and running it again changes nothing. Back: set SMOOTH_BACK=1 (the earlier models stay in Renovated).
# Only a look, nothing saved: SMOOTH_LOOK=1
import unreal, os
W = '/Game/BluePrints/Weapon/'; OLD = W + 'Renovated/'; NEW = OLD + 'Smooth/'; E = unreal.EditorAssetLibrary
back, look = os.environ.get('SMOOTH_BACK') == '1', os.environ.get('SMOOTH_LOOK') == '1'
sub = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); L = unreal.SubobjectDataBlueprintFunctionLibrary
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
for gun in ('AK', 'AssualtRifle', 'Glock', 'GranadeLuncher', 'LMG', 'Pistol', 'RocketLuncher', 'shotgun', 'SMG', 'SniperRifle'):
    bp = unreal.load_asset(W + 'BP_' + gun); done = set(); turned = 0
    for h in sub.k2_gather_subobject_data_for_blueprint(bp):
        o = L.get_object(L.get_data(h))
        what = 'skeletal_mesh_asset' if isinstance(o, unreal.SkeletalMeshComponent) else 'static_mesh' if isinstance(o, unreal.StaticMeshComponent) else None
        if not what or o.get_path_name() in done: continue
        done.add(o.get_path_name()); m = o.get_editor_property(what); over = [x.get_name() if x else None for x in o.get_editor_property('override_materials')]
        if not m: continue
        want = (OLD if back else NEW) + m.get_name(); here = m.get_path_name().split('.')[0]
        if not here.startswith(OLD) or here == want or not E.does_asset_exist(want): log(gun, o.get_name(), 'stays', here, 'overrides', over); continue
        to = unreal.load_asset(want); a, b = [[str(s.material_slot_name) for s in (x.materials if what[1] == 'k' else x.static_materials)] for x in (m, to)]
        log(gun, o.get_name(), here.replace(W, ''), '->', want.replace(W, ''), 'slots', 'same' if a == b else '%s / %s' % (a, b), 'overrides', over)
        if look: continue
        o.set_editor_property(what, to); o.set_editor_property('override_materials', []); turned += 1
    if turned: log(gun, 'saved', E.save_loaded_asset(bp, False))
# The camos' list named the earlier models' materials (they had no colour sheet of their own). The smooth ones have one, so those lines only
# kept the earlier models' big pictures in the package. Going back needs the list from Saved/Backups/20261228_guns_normal.
if not back:
    d = unreal.load_asset(W + 'Camos/DA_GunPaint'); lines = list(d.get_editor_property('bases')); keep = []
    for x in lines:
        o = x.get_editor_property('own'); p = o.get_path_name() if o else ''
        if p.startswith(OLD) and not p.startswith(NEW): log('camo list: out', o.get_name())
        else: keep.append(x)
    if len(keep) < len(lines) and not look: d.set_editor_property('bases', keep); log('camo list', len(lines), '->', len(keep), 'saved', E.save_loaded_asset(d, False))
