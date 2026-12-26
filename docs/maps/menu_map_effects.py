"""Menu map: takes out the effects that hang frozen in the air (they were made for a still loading picture) and
lets the helicopter's rotor turn at a real speed (its tail rotor and pilot: MenuStage.cpp). Safe to run again.
Run hidden in the editor, with no other copy of the project open."""
import unreal

MAP = '/Game/Maps/StartGameMap'
FROZEN = ('TracerLoadinScreen', 'ImpactLoadinScreenrocket', 'P_RocketLauncher_MuzzleFlash_Rear_01')
MAIN = 1300.0   # degrees a second. A faster one seems to turn backwards at low frame rates


def say(*a): unreal.log_warning('[GLOCK] ' + ' '.join(str(x) for x in a))


def mesh_of(a):
    m = a.static_mesh_component.static_mesh if isinstance(a, unreal.StaticMeshActor) else None
    return m.get_name() if m else ''


unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = sub.get_all_level_actors()
gone = 0
for a in actors:
    fx = a.particle_system_component.template if isinstance(a, unreal.Emitter) else None
    if (fx and fx.get_name() in FROZEN) or 'Rocket_Pod_01_Missle' in mesh_of(a):
        sub.destroy_actor(a)
        gone += 1
say('frozen things removed', gone)

actors = sub.get_all_level_actors()
main = next(a for a in actors if mesh_of(a).endswith('Attack_01_Blades_Main'))
main.get_component_by_class(unreal.RotatingMovementComponent).set_editor_property('rotation_rate', unreal.Rotator(roll=0, pitch=0, yaw=MAIN))

say('saved', unreal.EditorLoadingAndSavingUtils.save_map(unreal.EditorLevelLibrary.get_editor_world(), MAP))
