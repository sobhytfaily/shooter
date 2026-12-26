# The AK in the hands as big as it lies on the ground (0.9, 91 cm long like a real one) instead of 1.0. The hands: resize_hold.js, HandShapes.inl
import unreal
SIZE = .9; bp = unreal.load_asset('/Game/BluePrints/Weapon/BP_AK'); c = unreal.get_default_object(bp.generated_class())
was = c.get_editor_property('carried_size'); at = c.get_editor_property('first_person_sight'); k = SIZE / was
if abs(k - 1) > .001:
    c.set_editor_property('first_person_sight', unreal.Vector(at.x * k, at.y * k, at.z * k)); c.set_editor_property('carried_size', SIZE)
    unreal.log('[PY] saved %s' % unreal.EditorAssetLibrary.save_loaded_asset(bp, False))
unreal.log('[PY] size %s sight %s' % (c.get_editor_property('carried_size'), c.get_editor_property('first_person_sight')))
