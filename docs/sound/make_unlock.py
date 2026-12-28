# What one hears when a part or camo is unlocked and a daily task is done (SourceAudio/Pro/unlock.py makes them; the user picked A, C, C, C, quiet and dark)
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/sound/make_unlock.py -nullrhi
import os, unreal
OUT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'SourceAudio/Pro/out/unlock/'; AT = '/Game/Sound/Interface'
for n in ('Part', 'Camo', 'Best', 'Task'):
    t = unreal.AssetImportTask()
    for key, v in dict(filename=OUT + 'SW_Unlock_%s.wav' % n, destination_path=AT, destination_name='SW_Unlock_' + n, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(key, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); s = unreal.load_asset(AT + '/SW_Unlock_' + n)
    s.set_editor_property('sound_class_object', unreal.load_asset('/Game/Sound/Mix/SCL_Interface')); s.set_editor_property('priority', 2.); s.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    unreal.log_warning('[PY] %s %.2f s %s' % (n, s.get_editor_property('duration'), unreal.EditorAssetLibrary.save_loaded_asset(s, False)))
