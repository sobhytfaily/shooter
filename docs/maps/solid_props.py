# Props that shots stop on but bodies walked through: now they stop bodies as well. Then the navigation is rebuilt.
# Never a roof on posts or anything else one walks under: its hull closes the gap (walk_under.py does those). Check with climb.Open in the game.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/maps/solid_props.py -nullrhi     MAPS=BlackIce,OilTown   Run it again after a map rebuild. CHECK=1 only counts
import os
import unreal as U

KINDS = {'BlackIce': ('SM_Prop_Gunrack_01',),
         'OilTown': ('SM_Prop_Basket_03', 'SM_Prop_Cardboard_Box_06', 'SM_Prop_Pot_03', 'SM_Prop_Sack_0', 'SM_Prop_PowerBox_0', 'SM_Prop_Rubbish_Bag_01', 'SM_Prop_Rubble_Pile_04', 'SM_Prop_Rubble_Pile_06',
                     'SM_Prop_Pipeline_Pipe_Large', 'SM_Prop_Pipeline_Tank_01')}
C, R = U.CollisionChannel, U.CollisionResponseType
def log(*a): U.log_warning('[PY] ' + ' '.join(map(str, a)))

for name in os.environ.get('MAPS', 'BlackIce,OilTown').split(','):
    U.EditorLoadingAndSavingUtils.load_map('/Game/Maps/' + name)
    world, done = U.get_editor_subsystem(U.UnrealEditorSubsystem).get_editor_world(), {}
    for a in U.GameplayStatics.get_all_actors_of_class(world, U.StaticMeshActor):
        c = a.static_mesh_component
        m = c.static_mesh.get_name() if c.static_mesh else ''
        if not m.startswith(KINDS[name]) or c.get_collision_enabled() == U.CollisionEnabled.NO_COLLISION: continue
        if c.get_collision_response_to_channel(C.ECC_PAWN) == R.ECR_BLOCK: continue
        done[m] = done.get(m, 0) + 1
        if os.environ.get('CHECK'): continue
        a.modify()
        c.set_collision_enabled(U.CollisionEnabled.QUERY_AND_PHYSICS)
        c.set_collision_response_to_channel(C.ECC_PAWN, R.ECR_BLOCK)
        c.set_editor_property('can_ever_affect_navigation', True)
    log(name, sum(done.values()), 'made solid', done)
    if not os.environ.get('CHECK') and done:
        log(name, 'navigation', U.ShooterEditorUtils.build_navigation(), 'saved', U.EditorLoadingAndSavingUtils.save_current_level())
