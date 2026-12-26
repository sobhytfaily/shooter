# Nobody gets onto the sheds, stalls, balconies, ledges and roofs of a map that are not meant to be walked on. Over each such place stands a barrier that stops bodies and
# nothing else: shots, grenades, the camera, sight, smoke and the navigation do not know it is there (the same kind as at the fence of OilTown).
#   1. climb.Spots in the game (Source/Shooter/Dev/ClimbTest.cpp) tries every jump and writes Saved/Climb/<map>.csv
#   2. UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=<full path of this file> -nullrhi       with MAP=OilTown; FRESH=1 takes the old barriers out first
#   3. climb.Spots again: what is still found is added by a second run. Done when this file says "to block: 0"
# After walls were moved or a map rebuild: FRESH=1 and an empty run (EMPTY=1), then from 1. Plain python only lists. Places with stairs or a ladder are never touched.
import collections, math, os, sys
try: import unreal as U
except ImportError: U = None

MAP, TAG, CELL, SKY = os.environ.get('MAP', 'OilTown'), 'NoClimb', 25, 2600
# On these one may stand: cover, and too low to get anywhere
STAY = ('SM_Prop_Crate', 'SM_Veh_', 'SM_Prop_Gastank', 'SM_Prop_Generator', 'SM_Prop_Gunrack')
STAY_NAMES = ('OT_Stair',)
# By hand, x0 x1 y0 y1 z0 z1: on the petrol pumps people crouched inside the hollow roof above, unseen, and shot out of it
MORE = {'OilTown': [(-2036, -1964, 1433, 1587, 240, SKY, 'pump'), (-2036, -1964, 1813, 1967, 240, SKY, 'pump'), (-2135, -1865, 1395, 2005, 306, SKY, 'pump_roof')]}
HIGH = 150                       # over the floor beside it
def log(*a): (U.log_warning if U else print)('[PY] ' + ' '.join(map(str, a)))

root = U.Paths.convert_relative_path_to_full(U.Paths.project_dir()) if U else os.path.dirname(os.path.abspath(__file__)) + '/../../'
class Spot: pass
def read():
    out = []
    for line in open(root + "Saved/Climb/%s.csv" % os.environ.get("CSV", MAP), encoding='utf-8-sig').read().splitlines()[1:]:
        p, s = line.split(','), Spot()
        s.x, s.y, s.z, s.foot, s.on, s.mesh = float(p[0]), float(p[1]), float(p[2]), p[3] == '1', p[7], p[8]
        s.i, s.j = math.floor(s.x / CELL), math.floor(s.y / CELL); out.append(s)
    return out

def bad(spots):
    foot, jump = collections.defaultdict(list), collections.defaultdict(list)
    for s in spots: (foot if s.foot else jump)[s.i, s.j].append(s)
    around = [(i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    todo = [s for s in spots if s.foot]
    while todo:                  # a step up or down from the floor is on foot too: stairs
        a = todo.pop()
        for i, j in around:
            k = a.i + i, a.j + j
            for b in [b for b in jump.get(k, ()) if abs(b.z - a.z) <= (35 if i and j else 28)]: jump[k].remove(b); b.foot = True; foot[k].append(b); todo.append(b)
    out = []
    for s in spots:
        if s.foot or s.mesh.startswith(STAY) or s.on.startswith(STAY_NAMES): continue
        floor = None
        for d in range(13):
            if d > 4 and floor is not None: break
            for i in range(-d, d + 1):
                for j in range(-d, d + 1):
                    if max(abs(i), abs(j)) == d:
                        for f in foot.get((s.i + i, s.j + j), ()):
                            if f.z <= s.z + 20 and (floor is None or f.z > floor): floor = f.z
        s.h = 999 if floor is None else s.z - floor
        if s.h < HIGH: continue
        # never where somebody walks: next to it and as high, or above it
        s.low, s.top, clear = s.z + 30, SKY, True
        for i in range(-2, 3):
            for j in range(-2, 3):
                for f in foot.get((s.i + i, s.j + j), ()):
                    if f.z + 175 > s.low: s.top = min(s.top, f.z - 15)
        if s.top - s.low < 60: log('left, too near a floor', s.on, round(s.x), round(s.y), round(s.z)); continue
        out.append(s)
    return out

def boxes(spots):
    """Rectangles of neighbours that lie about as high: begin over the highest, still under the knees of whoever would crouch on the lowest"""
    left, out = {}, []
    for s in spots: left.setdefault((s.i, s.j), []).append(s)
    for v in left.values(): v.sort(key=lambda s: s.z)
    def take(i, j, lo, hi, top):
        for s in left.get((i, j), ()):
            if max(hi, s.z) - min(lo, s.z) <= 45 and abs(s.top - top) < 1: return s
    while any(left.values()):
        best = None
        seeds = [s for v in left.values() for s in v]
        for seed in seeds[::max(1, len(seeds) // 40)]:
            i0 = i1 = seed.i; j0 = j1 = seed.j; lo = hi = seed.z; mine = [seed]; grow = True
            while grow:
                grow = False
                for side in range(4):
                    line = [(i1 + 1, j) for j in range(j0, j1 + 1)] if side == 0 else [(i0 - 1, j) for j in range(j0, j1 + 1)] if side == 1 else [(i, j1 + 1) for i in range(i0, i1 + 1)] if side == 2 else [(i, j0 - 1) for i in range(i0, i1 + 1)]
                    got, l, h = [], lo, hi
                    for i, j in line:
                        s = take(i, j, l, h, seed.top)
                        if s is None: break
                        l, h = min(l, s.z), max(h, s.z); got.append(s)
                    if len(got) == len(line): mine += got; lo, hi, grow = l, h, True; i0, i1, j0, j1 = min(i0, line[0][0]), max(i1, line[0][0]), min(j0, line[0][1]), max(j1, line[0][1])
            if best is None or len(mine) > len(best[0]): best = mine, (i0 * CELL, (i1 + 1) * CELL, j0 * CELL, (j1 + 1) * CELL, hi + 30, seed.top)
        for s in best[0]: left[s.i, s.j].remove(s)
        out.append(best[1] + (collections.Counter(s.on for s in best[0]).most_common(1)[0][0], len(best[0])))
    return out

every = [] if os.environ.get('EMPTY') else bad(read())
found = boxes(every)
kinds = collections.Counter(s.mesh[:26] for s in every)
log('to block:', len(every), 'places in', len(found), 'barriers', dict(kinds))
if U is None:
    if '-v' in sys.argv:
        for b in found: print('x %6d %6d  y %6d %6d  z %5d %5d  %s %d' % b)
else:
    LES, EAS, C, R = U.get_editor_subsystem(U.LevelEditorSubsystem), U.get_editor_subsystem(U.EditorActorSubsystem), U.CollisionChannel, U.CollisionResponseType
    LES.load_level('/Game/Maps/' + MAP)
    old = [a for a in EAS.get_all_level_actors() if a.get_actor_label().startswith(TAG)]
    if os.environ.get('FRESH'):
        for a in old: EAS.destroy_actor(a)
        old = []
    cube, n = U.load_asset('/Engine/BasicShapes/Cube'), len(old)
    have = {a.get_actor_label().split('_', 2)[2] for a in old}
    for x0, x1, y0, y1, z0, z1, on in [b[:7] for b in found] + [b[:6] + ('%s_%d' % (b[6], i),) for i, b in enumerate(MORE.get(MAP, ())) if '%s_%d' % (b[6], i) not in have]:
        a = EAS.spawn_actor_from_class(U.StaticMeshActor, U.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)); n += 1
        a.set_actor_label('%s_%03d_%s' % (TAG, n, on)); a.set_folder_path(TAG); a.set_actor_scale3d(U.Vector((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100)); a.set_actor_hidden_in_game(True)
        c = a.static_mesh_component
        c.set_static_mesh(cube)
        c.set_collision_profile_name('InvisibleWall')         # first of all: until then a mesh keeps its own answers and stops everything
        c.set_collision_enabled(U.CollisionEnabled.QUERY_AND_PHYSICS)
        c.set_collision_object_type(C.ECC_WORLD_DYNAMIC)
        c.set_collision_response_to_all_channels(R.ECR_IGNORE)
        c.set_collision_response_to_channel(C.ECC_PAWN, R.ECR_BLOCK)
        c.set_visibility(False)                               # not in the way when editing either
        for k, v in (('can_ever_affect_navigation', False), ('cast_shadow', False), ('affect_distance_field_lighting', False), ('affect_dynamic_indirect_lighting', False), ('visible_in_ray_tracing', False),
                     ('visible_in_reflection_captures', False), ('visible_in_real_time_sky_captures', False), ('hidden_in_game', True), ('generate_overlap_events', False), ('can_character_step_up_on', U.CanBeCharacterBase.ECB_NO)):
            c.set_editor_property(k, v)
    log(MAP, 'barriers now', n, 'saved', LES.save_current_level())
