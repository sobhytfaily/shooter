# The white-out for whoever looks into an enemy's flashlight (Weapon/GunLight.cpp). Drawn over everything, so the code decides who can see it.
import unreal
A,E,P=unreal.MaterialEditingLibrary,unreal.EditorAssetLibrary,unreal.MaterialProperty
PATH,NAME='/Game/BluePrints/Weapon/Attachments','M_Light_Dazzle'
CODE='''// Light that spills over the eye, not a sheet of fog: it adds, and only its heart hides what is behind
float2 D = (UV - .5) * 2.; float R = length(D), S = saturate(Strength);
float Edge = saturate(1. - R), Turn = atan2(D.y, D.x);
float Rays = .86 + .14 * sin(Turn * 7. + 1.3) * sin(Turn * 4. - .6);
float Core = exp(-pow(R / (.05 + .04 * S), 2.)), Halo = exp(-pow(R / .24, 1.35)) * smoothstep(1., .55, R) * Rays, Veil = pow(Edge, 1.6);
float3 Light = float3(1., .97, .92) * Core * .62 + float3(1., .93, .82) * Halo * .16 + float3(1., .92, .80) * Veil * .008;
return .7 * float4(Light * S, saturate(Core * .8 + Halo * .10) * S);'''
if E.does_asset_exist(PATH+'/'+NAME):
    # GunLight's class holds it, and such a material cannot be emptied (the engine stops): only its formula is new
    m=unreal.load_asset(PATH+'/'+NAME)
    c=A.get_inputs_for_material_expression(m,A.get_material_property_input_node(m,P.MP_OPACITY))[0]
    c.set_editor_property('code',CODE)
else:
    m=unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME,PATH,unreal.Material,unreal.MaterialFactoryNew())
    for k,v in dict(blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE,shading_model=unreal.MaterialShadingModel.MSM_UNLIT,disable_depth_test=True,enable_responsive_aa=True).items(): m.set_editor_property(k,v)
    c=A.create_material_expression(m,unreal.MaterialExpressionCustom,-300,0)
    c.set_editor_property('code',CODE); c.set_editor_property('output_type',unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins=[]
    for n in ('UV','Strength'): i=unreal.CustomInput(); i.set_editor_property('input_name',n); ins.append(i)
    c.set_editor_property('inputs',ins)
    u=A.create_material_expression(m,unreal.MaterialExpressionTextureCoordinate,-700,0)
    s=A.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-700,120)
    for k,v in dict(parameter_name='Strength',default_value=1.,use_custom_primitive_data=True,primitive_data_index=0).items(): s.set_editor_property(k,v)
    A.connect_material_expressions(u,'',c,'UV'); A.connect_material_expressions(s,'',c,'Strength')
    rgb=A.create_material_expression(m,unreal.MaterialExpressionComponentMask,-100,0)
    for ch in 'rgba': rgb.set_editor_property(ch,ch!='a')
    a=A.create_material_expression(m,unreal.MaterialExpressionComponentMask,-100,200)
    for ch in 'rgba': a.set_editor_property(ch,ch=='a')
    A.connect_material_expressions(c,'',rgb,''); A.connect_material_expressions(c,'',a,'')
    # The same white in a dark hall and in the sun, whatever the exposure is
    e=A.create_material_expression(m,unreal.MaterialExpressionEyeAdaptationInverse,50,0)
    names=[str(n) for n in A.get_material_expression_input_names(e)]
    ok=[A.connect_material_expressions(rgb,'',e,names[0]),A.connect_material_property(e,'',P.MP_EMISSIVE_COLOR),A.connect_material_property(a,'',P.MP_OPACITY)]
    unreal.log_warning('[PY] made %s'%ok)
A.recompile_material(m); unreal.log_warning('[PY] dazzle saved %s'%E.save_loaded_asset(m,False))
