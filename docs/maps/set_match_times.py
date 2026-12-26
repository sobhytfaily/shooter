# How long a match lasts. Only Free for All is set here; the other modes are blueprints of their own and are only printed, to see that they stay.
# (Search and Destroy ignores the value: its rounds decide.) Run in the editor's python; safe to run again. Backs the blueprint up first.
import os
import shutil
import unreal

FREE_FOR_ALL = 600.   # ten minutes
FOLDER = '/Game/BluePrints/GameModes/'
BACKUP = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'Backups', '20261222_swarm', 'D')


def defaults(name):
    blueprint = unreal.load_asset(FOLDER + name)
    return blueprint, unreal.get_default_object(blueprint.generated_class())


def report(when):
    for name in ('BP_ShooterGameMode', 'BP_TeamsGameMode', 'BP_SearchGameMode', 'BP_CTFGameMode'):
        mode = defaults(name)[1]
        unreal.log_warning('[PY] %s %s: match %.0f s, warm-up %.0f s, pause %.0f s' % (when, name, mode.get_editor_property('match_time'), mode.get_editor_property('warm_up_time'), mode.get_editor_property('cooldown_time')))


report('before')
source = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), 'BluePrints', 'GameModes', 'BP_ShooterGameMode.uasset')
target = os.path.join(BACKUP, 'Content', 'BluePrints', 'GameModes', 'BP_ShooterGameMode.uasset')
if not os.path.exists(target):
    os.makedirs(os.path.dirname(target), exist_ok=True)
    shutil.copy2(source, target)
blueprint, mode = defaults('BP_ShooterGameMode')
mode.set_editor_property('match_time', FREE_FOR_ALL)
unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
unreal.log_warning('[PY] saved %s' % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))
report('after')
