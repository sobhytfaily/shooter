# Brings in the end of a round: SourceAudio/Pro/ends.py makes the files out of bought recordings, so neither they nor the results go into the repository.
# WON=A to F takes another one. D is the user's choice, and quiet: "subtle, not too loud"
import os, unreal
OUT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + 'SourceAudio/Pro/out/ends/SW_'; AT = '/Game/Sound/Interface'
ts = []
for f, n in (('Round_Won_' + os.environ.get('WON', 'D'), 'SW_Round_Won'), ('Bomb_Defused', 'SW_Bomb_Defused')):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=OUT + f + '.wav', destination_path=AT, destination_name=n, replace_existing=True, automated=True, save=False, factory=unreal.SoundFactory()).items(): t.set_editor_property(k, v)
    ts.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(ts)
for t in ts:
    s = unreal.load_asset(AT + '/' + t.destination_name)
    s.set_editor_property('sound_class_object', unreal.load_asset('/Game/Sound/Mix/SCL_Interface')); s.set_editor_property('priority', 2.); s.set_editor_property('volume', .5 if 'Won' in t.destination_name else 1.); s.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
    unreal.log_warning('[PY] %s %.2f s %s' % (t.destination_name, s.get_editor_property('duration'), unreal.EditorAssetLibrary.save_loaded_asset(s, False)))
