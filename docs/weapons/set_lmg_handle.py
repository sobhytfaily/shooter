# The handle of the machine gun in its reload: pulled a little more slowly, held a moment, let go: it flies home by itself. Only this track and its sounds; the curve is the one of make_lmg.py
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/set_lmg_handle.py -nullrhi
import unreal
W, E = '/Game/BluePrints/Weapon/', unreal.EditorAssetLibrary
def step(a, b, t): x = min(1., max(0., (t - a) / (b - a))); return x * x * x * (10 + x * (6 * x - 15))
def rush(a, b, t, power): return min(1., max(0., (t - a) / (b - a))) ** power
def handle(t): return 7. * step(.880, .915, t) * (1 - rush(.924, .9375, t, 1.5))
clip = unreal.load_asset(W + 'Animations/Reload_LMG_W')
P, o = unreal.AnimPoseExtensions, unreal.AnimPoseEvaluationOptions()
rest = P.get_bone_pose(P.get_anim_pose_at_time(clip, 0., o), 'Slide_Bone', unreal.AnimPoseSpaces.LOCAL)
full = P.get_bone_pose(P.get_anim_pose_at_time(clip, .92 * clip.get_play_length(), o), 'Slide_Bone', unreal.AnimPoseSpaces.LOCAL)
way = (full.translation - rest.translation); way = way * (1. / way.length())
k = clip.get_editor_property('controller'); n = int(round(clip.get_play_length() * 60))
at = [rest.translation + way * handle(i / float(n)) for i in range(n + 1)]
k.open_bracket('handle'); ok = k.set_bone_track_keys('Slide_Bone', at, [rest.rotation] * (n + 1), [rest.scale3d] * (n + 1)); k.close_bracket()
bp = unreal.load_asset(W + 'BP_LMG'); c = unreal.get_default_object(bp.generated_class()); cues = c.get_editor_property('reload_cues')
for q in cues:
    s = q.get_editor_property('sound')
    if s and s.get_name() == 'SW_LMG_Charge': q.set_editor_property('at', .876)
    if q.get_editor_property('volume') == 0.: q.set_editor_property('at', .9375)   # only the jolt, as it hits home
c.set_editor_property('reload_cues', cues)
unreal.log_warning('[PY] %s %s %s %s' % (ok, len(at), E.save_loaded_asset(clip, False), E.save_loaded_asset(bp, False)))
