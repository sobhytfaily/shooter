# Nobody gets on or over the walls and roofs of Black Ice. From the top of each one upwards stands a barrier that stops bodies and nothing else:
# shots, grenades, the camera, sight, smoke and the navigation do not know it is there (the same kind as at the fence of OilTown).
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=<full path of this file> -nullrhi     Safe to run again; run it after walls were moved or a map rebuild. CHECK=1 only lists, saves nothing
import os
import unreal as U

TAG, CUBE, SKY = 'BI_NoClimb', '/Engine/BasicShapes/Cube', 3400
C, R, V = U.CollisionChannel, U.CollisionResponseType, U.Vector
SOLID = ('BI_Building_', 'BI_Wall_', 'BI_Perimeter_', 'BI_Gate_', 'BI_Screen_', 'BI_Rim_Concrete_A_', 'BI_Roof_')
SLOPED = ('BI_Cliff_Rock_West', 'BI_Cliff_Rock_Dome', 'BI_Dome_Rock_White')     # no flat top: strips that follow the slope
def log(*a): U.log_warning('[PY] ' + ' '.join(map(str, a)))

U.EditorLoadingAndSavingUtils.load_map('/Game/Maps/BlackIce')
W = U.get_editor_subsystem(U.UnrealEditorSubsystem).get_editor_world()
EAS = U.get_editor_subsystem(U.EditorActorSubsystem)
every = [a for a in U.GameplayStatics.get_all_actors_of_class(W, U.StaticMeshActor) if a.static_mesh_component.static_mesh]
for a in every: a.static_mesh_component.static_mesh.get_num_triangles(0)      # waits until it has its collision
old = [a for a in every if a.get_actor_label().startswith(TAG)]
if not os.environ.get('CHECK'):
    for a in old: EAS.destroy_actor(a)
every = [a for a in every if a not in old and a.static_mesh_component.static_mesh.get_name().startswith('SM_BI_') and a.static_mesh_component.get_collision_enabled() != U.CollisionEnabled.NO_COLLISION]

def top_at(c, x, y, high, low):
    h = c.line_trace_component(V(x, y, high), V(x, y, low), True, False, False)
    return h[0].z if h else None

def bounds(a):
    o, e = a.get_actor_bounds(False)
    return [o.x - e.x, o.x + e.x, o.y - e.y, o.y + e.y, o.z - e.z, o.z + e.z]

def crown(a):
    """Where the top really is: the foot of a wall is wider, and a roof carries a chimney or a box or two"""
    c, b = a.static_mesh_component, bounds(a)
    nx, ny = [min(max(int((hi - lo) / 4), 8), 160) for lo, hi in (b[0:2], b[2:4])]
    line = lambda lo, hi, n: [lo + (hi - lo) * i / n for i in range(n + 1)]
    hits = [(x, y, top_at(c, x, y, b[5] + 20, b[4])) for x in line(b[0], b[1], nx) for y in line(b[2], b[3], 10)[1:-1]] + [(x, y, top_at(c, x, y, b[5] + 20, b[4])) for x in line(b[0], b[1], 10)[1:-1] for y in line(b[2], b[3], ny)]
    zs = sorted(h[2] for h in hits if h[2] is not None)
    roof = zs[len(zs) // 2]
    hits = [h for h in hits if h[2] is not None and h[2] > roof - 90]
    return [min(h[0] for h in hits), max(h[0] for h in hits), min(h[1] for h in hits), max(h[1] for h in hits), b[4], roof]

boxes, rest = [], []
kinds = [(a, a.static_mesh_component.static_mesh.get_name()[3:]) for a in every]
B = {a: bounds(a) for a, n in kinds}
for a, n in kinds:
    if n.startswith(SOLID):
        b = B[a]
        # something else goes on above it (the frame over a doorway, the deck over a low wall): that one carries the barrier
        above = [m for o, m in kinds if o is not a and not m.startswith(('BI_Lamp', 'BI_Mast', 'BI_Hall', 'BI_Ground')) and B[o][5] > b[5] + 40
                 and min(B[o][1], b[1]) - max(B[o][0], b[0]) > .6 * (b[1] - b[0]) and min(B[o][3], b[3]) - max(B[o][2], b[2]) > .6 * (b[3] - b[2])]
        if above: rest.append((n, above[0])); continue
        k = crown(a)
        boxes.append((n[3:], k[0] + 2, k[1] - 2, k[2] + 2, k[3] - 2, k[5] - 6))
    elif n in SLOPED:
        c, b, cell = a.static_mesh_component, B[a], 25.
        floor, runs = (0. if 'West' in n else 290.), []
        for j in range(int((b[3] - b[2]) / cell) + 1):
            y, row = b[2] + (j + .5) * cell, []
            for i in range(int((b[1] - b[0]) / cell) + 1):
                x = b[0] + (i + .5) * cell
                if 'West' in n and x > 4500: z = 9999.
                else: z = top_at(c, x, y, b[5] + 20, b[4])
                if z is not None and z > floor + 190.: row.append((x - cell / 2, x + cell / 2, z))
            if row and min(r[2] for r in row) < 3000:
                run = [min(r[0] for r in row), min(max(r[1] for r in row), 4600.), floor + 200.]     # begins inside the rock: a bump lower down held people up
                # the same as in the strip before: one piece
                if runs and abs(runs[-1][0] - run[0]) < 1 and abs(runs[-1][1] - run[1]) < 1 and abs(runs[-1][3] - (b[2] + j * cell)) < 1 and abs(runs[-1][4] - run[2]) < 60: runs[-1][3] += cell; runs[-1][4] = max(runs[-1][4], run[2])
                else: runs.append([run[0], run[1], b[2] + j * cell, b[2] + (j + 1) * cell, run[2]])
        boxes += [('%s_%d' % (n[3:], i), r[0], r[1], r[2], r[3], r[4]) for i, r in enumerate(runs)]

log('barriers', len(boxes), 'left to the piece above', rest)
for b in boxes: log('%-34s x %6d %6d  y %6d %6d  from %5d' % b)
if not os.environ.get('CHECK'):
    # Nor does anybody stand on a sill or a ledge: feet slide off
    left, slick = [n for n, above in rest if not any(above.startswith(k) for k in ('BI_Roof_',))], 0
    for a, n in kinds:
        if n in SLOPED or (n.startswith(SOLID) and n not in left and n != 'BI_Wall_Metal_H_W1b') or n in ('BI_Dish_Steel', 'BI_Mast_Steel', 'BI_Lamp_Steel_Heads', 'BI_Hall_Steel_Frames'):
            a.modify(); a.static_mesh_component.set_walkable_slope_override(U.WalkableSlopeOverride(U.WalkableSlopeBehavior.WALKABLE_SLOPE_UNWALKABLE, 0.)); slick += 1
    log('nobody stands on', slick)
    cube = U.load_asset(CUBE)
    for n, x0, x1, y0, y1, z in boxes:
        a = EAS.spawn_actor_from_class(U.StaticMeshActor, V((x0 + x1) / 2, (y0 + y1) / 2, (z + SKY) / 2))
        a.set_actor_label('%s_%s' % (TAG, n)); a.set_folder_path('BI/NoClimb'); a.set_actor_scale3d(V((x1 - x0) / 100, (y1 - y0) / 100, (SKY - z) / 100))
        a.set_actor_hidden_in_game(True)
        c = a.static_mesh_component
        c.set_static_mesh(cube)
        c.set_collision_profile_name('InvisibleWall')
        c.set_collision_enabled(U.CollisionEnabled.QUERY_AND_PHYSICS)
        c.set_collision_object_type(C.ECC_WORLD_DYNAMIC)
        c.set_collision_response_to_all_channels(R.ECR_IGNORE)
        c.set_collision_response_to_channel(C.ECC_PAWN, R.ECR_BLOCK)
        c.set_visibility(False)          # not in the way when editing either
        for k, v in (('can_ever_affect_navigation', False), ('cast_shadow', False), ('affect_distance_field_lighting', False), ('affect_dynamic_indirect_lighting', False), ('visible_in_ray_tracing', False),
                     ('visible_in_reflection_captures', False), ('visible_in_real_time_sky_captures', False), ('hidden_in_game', True), ('generate_overlap_events', False), ('can_character_step_up_on', U.CanBeCharacterBase.ECB_NO)):
            c.set_editor_property(k, v)
    log('saved', U.EditorLoadingAndSavingUtils.save_current_level())
