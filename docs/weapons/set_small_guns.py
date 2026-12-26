# Both pistols and the MAC-10 in the hands 10 % smaller, as the AK and the M4 before them. The hands on them: resize_hold.js (FirstPersonHolds.inl), HandShapes.inl, InspectMoves.inl.
# Run once; a second run changes nothing. The Glock's own reload keys are worked out by make_glock.py: its part about the left hand is run again for the new size, nothing else of it.
import unreal, re
E = unreal.EditorAssetLibrary; W = '/Game/BluePrints/Weapon/'
def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
for gun, size in (('BP_SMG', .9), ('BP_Pistol', .9), ('BP_Glock', .792)):
    bp = unreal.load_asset(W + gun); c = unreal.get_default_object(bp.generated_class())
    was = c.get_editor_property('carried_size'); at = c.get_editor_property('first_person_sight'); k = size / was
    log(gun, 'was', round(was, 4), 'sight', at.to_tuple())
    if abs(k - 1) < .001: continue
    c.set_editor_property('first_person_sight', unreal.Vector(at.x * k, at.y * k, at.z * k)); c.set_editor_property('carried_size', size)
    if gun == 'BP_Glock':
        src = open(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'docs/weapons/make_glock.py', encoding='utf-8').read()
        old = list(c.get_editor_property('reload_hand'))
        g = {'unreal': unreal, 'E': E, 'W': W, 'log': log, 'copy': lambda a, b: unreal.load_asset(b), 'V': unreal.Vector, 'M': unreal.MathLibrary}
        exec('import math\n' + '\n'.join(l for l in src.split('\n') if l.startswith(('def step(', 'def rush(', 'def ring('))), g)
        g['SECONDS'] = float(re.search(r'^SECONDS, FINISH, FPS = ([\d.]+)', src, re.M).group(1))
        a = src.index('# ---------------------------------------------------------------- what moves when'); b = src.index('# ---------------------------------------------------------------- clips'); part = src[a:b]
        r = src.index('def rkey(t):'); part2 = src[r:src.index('def cue(', r)]
        test = dict(g); exec(part.replace('SIZE = .792', 'SIZE = .88'), test); exec(part2, test)
        far = max((o.get_editor_property('wrist') - test['rkey'](i / 200.).get_editor_property('wrist')).length() for i, o in enumerate(old)); log('tuned by hand since, up to cm', round(far, 3), len(old))
        exec(part, g); exec(part2, g); new = [g['rkey'](i / 200.) for i in range(201)]
        # they were tuned by hand after make_glock.py: each one moves by what the smaller gun makes of it, the tuning stays
        if len(old) != 201: log('STOP: other keys than expected', len(old)); continue
        for i, o in enumerate(old): o.set_editor_property('wrist', o.get_editor_property('wrist') + new[i].get_editor_property('wrist') - test['rkey'](i / 200.).get_editor_property('wrist'))
        c.set_editor_property('reload_hand', old)
    log(gun, 'saved', E.save_loaded_asset(bp, False), 'now', c.get_editor_property('carried_size'))
