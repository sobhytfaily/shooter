# Things one walks under or through: roofs on posts in OilTown (wood, cloth, gas station), the ruin with a doorway and the fallen ladder at the airfield. Only what is drawn stops a body.
# The pack gives each of them one hull around everything, which closes them like a tent. They get own copies whose collision is what is drawn, as the houses have.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/maps/walk_under.py -nullrhi    MAPS=OilTown,ShooterMap,Teams,CaptureTheFlag   Again after a map rebuild; solid_props.py leaves them alone.
# What needs it is found by climb.Open in the game (Source/Shooter/Dev/OpenTest.cpp)
import os
import unreal as U
KIT, E, F = '/Game/BluePrints/Maps/OilTown/Kit/', U.EditorAssetLibrary, U.CollisionTraceFlag
FIELD = ('SM_Bld_Ruins_03_2__', 'SM_Prop_Ladder_01')
KINDS = {'OilTown': ('SM_Bld_Village_ClothCover', 'SM_Prop_Gaspump_Cover_01'), 'ShooterMap': FIELD, 'Teams': FIELD, 'CaptureTheFlag': FIELD}
def log(*a): U.log_warning('[PY] ' + ' '.join(map(str, a)))
def exact(m):
    if m.get_editor_property('body_setup').get_editor_property('collision_trace_flag') == F.CTF_USE_COMPLEX_AS_SIMPLE: return m
    p = KIT + m.get_name().replace('_2__SM_Bld_Ruins_03', '_2').split('_SM_')[0]
    if not E.does_asset_exist(p): E.duplicate_asset(m.get_path_name().split('.')[0], p)
    o = U.load_asset(p); b = o.get_editor_property('body_setup')
    if b.get_editor_property('collision_trace_flag') != F.CTF_USE_COMPLEX_AS_SIMPLE: b.set_editor_property('collision_trace_flag', F.CTF_USE_COMPLEX_AS_SIMPLE)
    log(p, 'saved', E.save_loaded_asset(o, False)); return o
for name in os.environ.get('MAPS', 'OilTown').split(','):
    U.EditorLoadingAndSavingUtils.load_map('/Game/Maps/' + name)
    world, n = U.get_editor_subsystem(U.UnrealEditorSubsystem).get_editor_world(), 0
    for a in U.GameplayStatics.get_all_actors_of_class(world, U.StaticMeshActor):
        c = a.static_mesh_component; m = c.static_mesh
        if not m or not m.get_name().startswith(KINDS[name]): continue
        a.modify(); e, mats = exact(m), c.get_materials()
        if e != m:
            c.set_static_mesh(e)
            for i, x in enumerate(mats): c.set_material(i, x)
        c.set_collision_enabled(U.CollisionEnabled.QUERY_AND_PHYSICS); c.set_collision_response_to_channel(U.CollisionChannel.ECC_PAWN, U.CollisionResponseType.ECR_BLOCK); c.set_editor_property('can_ever_affect_navigation', True)
        n += 1; log(a.get_actor_label(), e.get_path_name())
    log(name, n, 'navigation', U.ShooterEditorUtils.build_navigation(), 'saved', U.EditorLoadingAndSavingUtils.save_current_level())
