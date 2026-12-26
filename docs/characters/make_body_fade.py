# /Game/BluePrints/Spawn/M_BodyFade: the soldiers' clothes (M_TeamSkin) with a soft fade, for the last second of a body on the ground (Source/Shooter/Spawn/FallenBody.cpp)
import unreal
E, L, TO = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, '/Game/BluePrints/Spawn/M_BodyFade'
if E.does_asset_exist(TO): E.delete_asset(TO)
m = E.duplicate_asset('/Game/Materials/CharacterMaterials/TeamSkins/M_TeamSkin', TO)
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED); m.set_editor_property('used_with_skeletal_mesh', True)
fade = L.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, 500); fade.set_editor_property('parameter_name', 'Fade'); fade.set_editor_property('default_value', 1.)
grain = L.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, -400, 500); grain.set_material_function(unreal.load_asset('/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA'))
ok = [L.connect_material_expressions(fade, '', grain, 'Alpha Threshold'), L.connect_material_property(grain, '', unreal.MaterialProperty.MP_OPACITY_MASK)]
L.recompile_material(m); unreal.log_warning('[PH] fade %s %s' % (ok, E.save_loaded_asset(m, False)))
