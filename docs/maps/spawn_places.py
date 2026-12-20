# spawn_places.py : puts the player starts of both towns in their places (chosen 2026-12-20). Run again after a map is rebuilt or imported.
# Editor python: load the map first, then call place('Teams') or place('ShooterMap'); saving is up to the caller.
# Each place: x, y, height of the ground, direction. Open sky for the drop, level ground, cover close by, free view ahead,
# no narrow gaps, not inside the hangars, 5 m or more from weapons, reachable on foot.
import unreal
HALF = 96   # from the ground to the middle of the start
DEATHMATCH = [
    (-14000, -8500, -36, 90.0),
    (-7400, -6900, -39, 67.5),
    (-12600, -2900, -42, 90.0),
    (-3200, -1100, -14, 180.0),
    (-15400, 2100, -20, 292.5),
    (-11000, 2300, -20, 337.5),
    (-4000, 5700, -46, 225.0),
    (-11200, -6300, -43, 0.0),
    (-7400, 2100, -20, 225.0),
    (-5600, -3700, -46, 112.5),
    (-5400, 9500, -40, 202.5),
    (-9000, -1500, -24, 157.5),
    (-10800, 8500, -42, 270.0),
    (-13600, 5300, -38, 315.0),
    (-7600, 6700, -45, 292.5)]
GREEN = [   # the airfield, far north
    (-9000, 7900, -45, 270.0),
    (-10800, 8500, -42, 270.0),
    (-4000, 6100, -41, 247.5),
    (-8000, 8500, -41, 270.0),
    (-9800, 8700, -42, 270.0),
    (-6600, 9500, -41, 202.5),
    (-12000, 7500, -45, 292.5),
    (-4000, 7300, -45, 247.5),
    (-6600, 7300, -44, 247.5)]
GREY = [    # behind the market and the mosque yard, far south
    (-7400, -6900, -39, 67.5),
    (-10200, -7300, -41, 112.5),
    (-9200, -6300, -30, 90.0),
    (-8200, -6300, -28, 112.5),
    (-5000, -6500, -39, 135.0),
    (-13000, -6900, -40, 0.0),
    (-11800, -7300, -42, 22.5)]

def place(which):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    starts = [a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if 'PlayerStart' in a.get_class().get_name()]
    groups = [('GreenTeam', GREEN), ('GreyTeam', GREY)] if which == 'Teams' else [('PlayerStart', DEATHMATCH)]
    for name, places in groups:
        mine = sorted((a for a in starts if a.get_class().get_name().replace('BP_', '').startswith(name)), key=lambda a: a.get_name())
        assert len(mine) == len(places), '%s: %d starts, %d places' % (name, len(mine), len(places))
        for a, (x, y, z, yaw) in zip(mine, places):
            # the ground may have moved a little since
            hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, z + 100), unreal.Vector(x, y, z - 150), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            ground = hit.to_tuple()[4].z if hit else z
            assert abs(ground - z) < 60, 'ground at %d %d is now %d, was %d: look at this place again' % (x, y, ground, z)
            a.set_actor_location_and_rotation(unreal.Vector(x, y, ground + HALF), unreal.Rotator(0, 0, yaw), False, False)
    return len(starts)
