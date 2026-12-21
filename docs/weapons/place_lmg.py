# Puts the light machine guns in the maps. Safe to run again (after a map rebuild): old ones with the same label go first.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/place_lmg.py -nullrhi
import unreal

# x, y, height of the ground, direction it points
AIRFIELD = {'BP_LMG_Forest': (-8600, 1300, -21, 35), 'BP_LMG_Street': (-9388, -4426, -14, 150), 'BP_LMG_Hangar': (-9500, 7600, 2, 70)}
PLACES = {'ShooterMap': AIRFIELD, 'Teams': AIRFIELD, 'OilTown': {'BP_LMG_Mid': (0, 900, 0, 60)}}
LYING = 7.5   # how far the middle line of the gun is off the ground when it lies on its side

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
gun = unreal.EditorAssetLibrary.load_blueprint_class('/Game/BluePrints/Weapon/BP_LMG')
for name, places in PLACES.items():
    levels.load_level('/Game/Maps/' + name)
    for old in actors.get_all_level_actors():
        if old.get_actor_label() in places:
            actors.destroy_actor(old)
    for label, (x, y, ground, yaw) in places.items():
        new = actors.spawn_actor_from_class(gun, unreal.Vector(x, y, ground + LYING), unreal.Rotator(roll=-88, pitch=0, yaw=yaw))
        new.set_actor_label(label)
        new.set_folder_path('Weapons')
    unreal.log('[LMG] %s saved %s' % (name, levels.save_current_level()))
