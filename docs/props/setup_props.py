# Writes the list the game reads: /Game/BluePrints/Props/DA_SmashProps, from prop_list.py.
# Sounds and the three general settings somebody set by hand in it are kept.
import unreal, sys, os
sys.path.insert(0, os.path.join(unreal.SystemLibrary.get_project_directory(), 'docs/props')); sys.dont_write_bytecode = True
from prop_list import PROPS, OUT, source
lib = unreal.EditorAssetLibrary; path = OUT + '/DA_SmashProps'
if lib.does_asset_exist(path): data = unreal.load_asset(path)
else:
    f = unreal.DataAssetFactory(); f.set_editor_property('data_asset_class', unreal.SmashSet)
    data = unreal.AssetToolsHelpers.get_asset_tools().create_asset('DA_SmashProps', OUT, unreal.SmashSet, f)
old = {k.get_editor_property('mesh').get_name(): k for k in data.get_editor_property('kinds') if k.get_editor_property('mesh')}
kinds = []
for name, p in PROPS.items():
    k = unreal.SmashKind(); mesh = unreal.load_asset(source(name)); assert mesh, name
    k.set_editor_property('mesh', mesh); k.set_editor_property('loose', unreal.load_asset('%s/Loose/%s_Loose' % (OUT, name)))
    k.set_editor_property('pieces', [unreal.load_asset('%s/Pieces/%s_%02d' % (OUT, name, i)) for i in range(p['pieces'])])
    k.set_editor_property('hits', max(1, p['hits'])); k.set_editor_property('light', p['light']); k.set_editor_property('kick', p['kick'])
    if mesh.get_name() in old:
        for s in ('break_sound', 'knock_sound'): k.set_editor_property(s, old[mesh.get_name()].get_editor_property(s))
    kinds.append(k)
data.set_editor_property('kinds', kinds); lib.save_loaded_asset(data)
unreal.log('[LK] %d kinds, %d break, missing: %s' % (len(kinds), sum(len(k.get_editor_property('pieces')) > 0 for k in kinds), [k.get_editor_property('mesh').get_name() for k in kinds if not k.get_editor_property('loose') or None in list(k.get_editor_property('pieces'))]))
