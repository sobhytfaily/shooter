# The round, detailed models (2026-12-28) in place of the old blocky ones: every attachment and every gun's rails point to
# Renovated/Smooth when a model of the same name is there. Changes nothing else, and running it again changes nothing.
# Back: set SMOOTH_BACK=1. The old models stay in Attachments/Own and Attachments/Models. make_attachments.py ends with this too.
import unreal, os
W = '/Game/BluePrints/Weapon/'; NEW = W + 'Renovated/Smooth/'; E = unreal.EditorAssetLibrary; back = os.environ.get('SMOOTH_BACK') == '1'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
old = {str(p).split('/')[-1].split('.')[0]: str(p).split('.')[0] for f in ('Own', 'Models') for p in E.list_assets(W + 'Attachments/' + f, False)}
new = {n: NEW + n for n in old if n.startswith('SM_') and E.does_asset_exist(NEW + n)}; seen = set()
def turn(pieces):                                # the pieces again, those with a newer model on that one
    out, k = [], 0
    for p in pieces:
        m = p.get_editor_property('mesh'); n = m.get_name() if m else ''
        if n in new and not p.get_editor_property('glass'):
            want = unreal.load_asset(old[n] if back else new[n]); seen.add(n)
            if want != m: p.set_editor_property('mesh', want); k += 1
        out.append(p)
    return out, k
assets = parts = 0
for a in E.list_assets(W + 'Attachments', False):
    if '/DA_' not in str(a): continue
    d = unreal.load_asset(str(a).split('.')[0]); ps, k = turn(list(d.get_editor_property('pieces')))
    if k: d.set_editor_property('pieces', ps); assets += E.save_loaded_asset(d, False); parts += k
log('attachments changed', assets, 'pieces', parts)
for gun in ('AK', 'AssualtRifle', 'Glock', 'GranadeLuncher', 'LMG', 'Pistol', 'RocketLuncher', 'shotgun', 'SMG', 'SniperRifle', 'DesertEagle', 'Dragunov'):
    bp = unreal.load_asset(W + 'BP_' + gun); c = unreal.get_default_object(bp.generated_class()); ms = list(c.get_editor_property('mounts')); k = 0
    for m in ms:
        fs = list(m.get_editor_property('fits'))
        for f in fs:
            b, n = turn(list(f.get_editor_property('base')))
            if n: f.set_editor_property('base', b); k += n
        m.set_editor_property('fits', fs)
    if k: c.set_editor_property('mounts', ms); log(gun, 'rails', k, 'saved', E.save_loaded_asset(bp, False))
log('new models', len(new), 'never used:', sorted(set(new) - seen))
