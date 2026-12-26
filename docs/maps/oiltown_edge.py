# The invisible barrier at the fence of OilTown. Players climbed the wrecked truck and jumped over the fence, out of the map.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/maps/oiltown_edge.py -nullrhi     Safe to run again; run it after a map rebuild. CHECK=1 only lists what is there, saves nothing
# It stops bodies and nothing else: shots, grenades, the camera, sight, smoke and the navigation do not know it is there.
import os
import unreal as U

NAME, CUBE = 'OT_Barrier_Fence', '/Engine/BasicShapes/Cube'
# From the fence to the old end of the map (OT_Edge_W starts at 3850), so nobody can stand behind the fence either. y: from house to house. z: above the derrick
LOW, HIGH = U.Vector(3697, -4700, 0), U.Vector(3860, 4300, 2500)
C, R = U.CollisionChannel, U.CollisionResponseType
def log(*a): U.log_warning('[PY] ' + ' '.join(map(str, a)))

LES, EAS = U.get_editor_subsystem(U.LevelEditorSubsystem), U.get_editor_subsystem(U.EditorActorSubsystem)
LES.load_level('/Game/Maps/OilTown')
def ours(): return [a for a in EAS.get_all_level_actors() if a.get_actor_label() == NAME]
if not os.environ.get('CHECK'):
    for a in ours(): EAS.destroy_actor(a)
    a = EAS.spawn_actor_from_class(U.StaticMeshActor, (LOW + HIGH) * .5)
    a.set_actor_label(NAME); a.set_folder_path('OT/Edge'); a.set_actor_scale3d((HIGH - LOW) * .01)
    a.set_actor_hidden_in_game(True)
    c = a.static_mesh_component
    c.set_static_mesh(U.load_asset(CUBE))
    c.set_collision_profile_name('InvisibleWall')         # first of all: until then a mesh keeps its own answers and stops everything
    c.set_collision_enabled(U.CollisionEnabled.QUERY_AND_PHYSICS)
    c.set_collision_object_type(C.ECC_WORLD_DYNAMIC)      # rain, smoke and the size of the room in the sound ask for WORLD_STATIC
    c.set_collision_response_to_all_channels(R.ECR_IGNORE)
    c.set_collision_response_to_channel(C.ECC_PAWN, R.ECR_BLOCK)
    for k, v in (('can_ever_affect_navigation', False), ('cast_shadow', False), ('affect_distance_field_lighting', False), ('affect_dynamic_indirect_lighting', False), ('visible_in_ray_tracing', False),
                 ('visible_in_reflection_captures', False), ('visible_in_real_time_sky_captures', False), ('hidden_in_game', True), ('generate_overlap_events', False), ('can_character_step_up_on', U.CanBeCharacterBase.ECB_NO)):
        try: c.set_editor_property(k, v)
        except Exception as e: log('not set', k, e)
    log('saved', LES.save_current_level())
for a in ours():
    c, (o, e) = a.static_mesh_component, a.get_actor_bounds(False, False)
    log(NAME, [round(v) for v in (o.x - e.x, o.y - e.y, o.z - e.z, o.x + e.x, o.y + e.y, o.z + e.z)], 'hidden', a.get_editor_property('hidden'), 'nav', c.get_editor_property('can_ever_affect_navigation'), c.get_collision_object_type(),
        {str(getattr(C, n))[22:].split(':')[0]: str(c.get_collision_response_to_channel(getattr(C, n)))[27:].split(':')[0] for n in ('ECC_PAWN', 'ECC_VISIBILITY', 'ECC_CAMERA', 'ECC_WORLD_DYNAMIC', 'ECC_WORLD_STATIC', 'ECC_PHYSICS_BODY')})
W, SL, T = U.EditorLevelLibrary.get_editor_world(), U.SystemLibrary, U.DrawDebugTrace.NONE
def hit(h): t = h.to_tuple() if h else None; return '%s at x %d' % (t[9].get_actor_label(), round(t[5].x)) if t and t[9] else 'nothing'
bad = 0      # only right after saving: a map that was just loaded without a window answers every trace with nothing
for y in () if os.environ.get('CHECK') else range(-4300, 4100, 100):
    for z in (100, 380, 700, 1100, 2000):
        a, b = U.Vector(3600, y, z), U.Vector(4000, y, z)
        body = SL.capsule_trace_single_by_profile(W, a, b, 32, 79, 'Pawn', False, [], T, True)
        others = [SL.line_trace_single(W, a, b, U.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], T, True), SL.sphere_trace_single(W, a, b, 12, U.TraceTypeQuery.TRACE_TYPE_QUERY2, False, [], T, True),
                  SL.sphere_trace_single_by_profile(W, a, b, 5, 'BlockAllDynamic', False, [], T, True), SL.line_trace_single_for_objects(W, a, b, [U.ObjectTypeQuery.OBJECT_TYPE_QUERY1], False, [], T, True)]
        ok = hit(body) != 'nothing' and not any(NAME in hit(o) for o in others)
        bad += not ok
        if not ok or (y in (-2300, 0, 3900) and z in (100, 380)): log('ok' if ok else 'BAD', 'y', y, 'z', z, 'body:', hit(body), '| sight, camera, shot, world:', ', '.join(map(hit, others)))
if not os.environ.get('CHECK'): log('places where a body gets through or something else is stopped:', bad)
