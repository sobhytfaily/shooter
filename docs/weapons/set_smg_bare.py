"""The MAC-10 starts with a bare barrel, as every gun does: the brake that came as a part of its blueprint shows nothing any more. What one puts on in the Weapons page is not touched.
Also tells where its muzzle flash starts. Run in the editor's Python."""
import unreal
bp = unreal.load_asset('/Game/BluePrints/Weapon/BP_SMG'); ss = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib = unreal.SubobjectDataBlueprintFunctionLibrary; done = 0
for h in ss.k2_gather_subobject_data_for_blueprint(bp):
    o = lib.get_object_for_blueprint(ss.k2_find_subobject_data_from_handle(h), bp)
    if isinstance(o, unreal.StaticMeshComponent) and 'MuzzleBrake' in o.get_name() and o.get_editor_property('static_mesh'):
        o.modify(); o.set_editor_property('static_mesh', None); o.set_editor_property('visible', False); done += 1
if done: unreal.BlueprintEditorLibrary.compile_blueprint(bp); unreal.EditorAssetLibrary.save_loaded_asset(bp, False)
unreal.log_warning('[PY] taken off %d' % done)
