# The two looks of the laser (Source/Shooter/Weapon/LaserBeam.cpp): the beam and the dot. Light that also dims what is behind it a
# little: plain added light vanished on bright sand.
# The game holds both once they exist: to change them, delete the two files in Content/BluePrints/Weapon/Meshes first, then
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_laser.py -nullrhi
import unreal
A, E, P = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.MaterialProperty
PATH, RED = '/Game/BluePrints/Weapon/Meshes', (1, .004, .012)      # the colour comes from the gun (AWeapon::LaserTone); red if nobody says
BEAM = '''float D = (Place.z + 50) * .01 * Length;
float Fade = exp(-D / 1200.) * smoothstep(3000., 1200., D);   // 3000 = LaserBeam::Reach
float3 Along = normalize(Axis), Side = Eye - Along * dot(Eye, Along);   // seen from behind, the whole beam faces nearly past the eye
float Edge = saturate(dot(Normal, Side / max(length(Side), .0001))); Edge *= Edge;
float Dust = .74 + .26 * sin(D * .11 - Now * 2.3) * sin(D * .037 + Now * 1.1);
float Shine = Strength * Fade * Edge * Dust;
return float4(Tone * (Shine * 1.0), saturate(Shine * 1.6) * .9);'''
DOT = '''float R = length(UV - .5) * 2.;
float Core = smoothstep(.34, .20, R), Halo = pow(saturate(1. - R), 2.6);
return float4((Tone * (Halo * 1.6 + Core * 3.) + Core * (Tone * 2.4 + 2.6 * max(Tone.r, max(Tone.g, Tone.b)))) * Strength, saturate(Halo * 1.6 + Core) * Strength);'''
def make(name, code, inputs):
    if E.does_asset_exist(PATH + '/' + name): unreal.log_warning('[GLOCK] %s is there already' % name); return
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PATH, unreal.Material, unreal.MaterialFactoryNew())
    for k, v in dict(blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, enable_responsive_aa=True).items(): m.set_editor_property(k, v)
    c = A.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0)
    c.set_editor_property('code', code); c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in inputs: i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
    c.set_editor_property('inputs', ins)
    kinds = dict(Place=unreal.MaterialExpressionLocalPosition, Normal=unreal.MaterialExpressionPixelNormalWS, Eye=unreal.MaterialExpressionCameraVectorWS, Now=unreal.MaterialExpressionTime, UV=unreal.MaterialExpressionTextureCoordinate)
    for y, n in enumerate(inputs):
        if n == 'Axis':
            up = A.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -950, y * 120); up.set_editor_property('constant', unreal.LinearColor(0, 0, 1, 1))
            x = A.create_material_expression(m, unreal.MaterialExpressionTransform, -700, y * 120)
            x.set_editor_property('transform_source_type', unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL); x.set_editor_property('transform_type', unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
            A.connect_material_expressions(up, '', x, ''); A.connect_material_expressions(x, '', c, n); continue
        if n == 'Tone':
            x = A.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, y * 120)
            for k, v in dict(parameter_name=n, default_value=unreal.LinearColor(*RED, 1), use_custom_primitive_data=True, primitive_data_index=2).items(): x.set_editor_property(k, v)
        elif n in kinds: x = A.create_material_expression(m, kinds[n], -700, y * 120)
        else:
            x = A.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, y * 120)
            for k, v in dict(parameter_name=n, default_value=1. if n == 'Strength' else 1000., use_custom_primitive_data=True, primitive_data_index=0 if n == 'Strength' else 1).items(): x.set_editor_property(k, v)
        if not A.connect_material_expressions(x, '', c, n): unreal.log_error('[GLOCK] not connected ' + n)
    for part, to in (('RGB', P.MP_EMISSIVE_COLOR), ('A', P.MP_OPACITY)):
        k = A.create_material_expression(m, unreal.MaterialExpressionComponentMask, -100, 0 if part == 'RGB' else 200)
        for ch in 'rgba': k.set_editor_property(ch, ch.upper() in part)
        A.connect_material_expressions(c, '', k, ''); A.connect_material_property(k, '', to)
    A.recompile_material(m); unreal.log_warning('[GLOCK] %s saved %s' % (name, E.save_loaded_asset(m, False)))
make('M_Laser_Beam', BEAM, ['Place', 'Normal', 'Eye', 'Axis', 'Now', 'Length', 'Strength', 'Tone'])
make('M_Laser_Dot', DOT, ['UV', 'Strength', 'Tone'])
