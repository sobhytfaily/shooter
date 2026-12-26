# Where a shell of the M1014 is once it is in: straight above the loading port, not ahead of it under the forend
import unreal
bp = unreal.load_asset('/Game/BluePrints/Weapon/BP_shotgun'); c = unreal.get_default_object(bp.generated_class())
c.set_editor_property('reload_shell_home', unreal.Vector(0, 20.5, 8.5))
unreal.log('[PY] saved %s %s' % (unreal.EditorAssetLibrary.save_loaded_asset(bp, False), c.get_editor_property('reload_shell_home')))
