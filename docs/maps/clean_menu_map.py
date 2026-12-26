# Takes everything out of the main menu's map that its camera never sees.
# 1. Start StartGameMap in a development build with -MenuSurvey for 20 seconds: the camera jumps to the ends of its movement
#    with a wider view than any screen has, and the log then holds a line "[Seen] on-screen drawn name class" for each actor.
# 2. Run this in the editor with MENU_SEEN set to that log. MENU_DRY=1 only counts.
import math, os, unreal

MAP = '/Game/Maps/StartGameMap'
CAMERA, YAW, HALF = (-13652.0, -2417.0, 110.0), -91.0, 60.0
KINDS = ('StaticMeshActor', 'Emitter', 'NiagaraActor', 'SkeletalMeshActor')
log = lambda s: unreal.log('[GLOCK] ' + s)

seen = {}
for line in open(os.environ['MENU_SEEN'], encoding='utf-8', errors='replace'):
    if '[Seen] ' in line:
        on, drawn, name, kind = line.split('[Seen] ')[1].split()
        seen[name] = on == '1' or drawn == '1'
assert len(seen) > 500, 'no survey in the log'

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

def reaches(light):
    # A lamp matters when its light can touch something inside the view
    c = light.get_editor_property('point_light_component') if light.get_class().get_name() == 'PointLight' else light.light_component
    p, r = light.get_actor_location(), c.get_editor_property('attenuation_radius')
    dx, dy = p.x - CAMERA[0], p.y - CAMERA[1]
    far = math.hypot(dx, dy)
    if far < r: return True
    off = abs((math.degrees(math.atan2(dy, dx)) - YAW + 180) % 360 - 180)
    return off < HALF + math.degrees(math.asin(min(1.0, r / far)))

gone = {}
kept = 0
for a in actors.get_all_level_actors():
    kind, name = a.get_class().get_name(), a.get_name()
    if kind in KINDS or kind.startswith('BP_') and kind != 'BP_WindSystem_C': out = seen.get(name) is False
    elif kind in ('PointLight', 'SpotLight'): out = not reaches(a)
    else: out = False
    if not out: kept += 1; continue
    gone[kind] = gone.get(kind, 0) + 1
    if os.environ.get('MENU_DRY') != '1': actors.destroy_actor(a)
log('out: %d, stay: %d' % (sum(gone.values()), kept))
for k, n in sorted(gone.items(), key=lambda x: -x[1]): log('%5d %s' % (n, k))
if os.environ.get('MENU_DRY') != '1':
    log('saved %s' % unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), MAP))
