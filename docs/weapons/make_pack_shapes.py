"""The wall behind the packs' case, with room for the shadows of knives in front of its light: M_Pack_Wall, and M_Pack_Shape, the plain white they are caught in.
Used by Source/Shooter/Loadout/PackCase and PackShapes. Editor's Python. The first part of the wall is that of make_pack_case.py."""
import unreal   # move the two files away before making them anew: the game's class holds on to them and the editor crashes
OUT = '/Game/BluePrints/Weapon/Camos/Pack'
E, L, T, P = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialProperty
def fresh(name):
    p = OUT + '/' + name; m = unreal.load_asset(p) if E.does_asset_exist(p) else T.create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m)
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT); m.set_editor_property('two_sided', True); return m
def node(m, cls, y, **k):
    e = L.create_material_expression(m, cls, -700, y)
    for a, b in k.items(): e.set_editor_property(a, b)
    return e
white = fresh('M_Pack_Shape'); c = node(white, unreal.MaterialExpressionConstant3Vector, 0, constant=unreal.LinearColor(1, 1, 1, 1)); L.connect_material_property(c, '', P.MP_EMISSIVE_COLOR); L.recompile_material(white)
wall = fresh('M_Pack_Wall'); num = lambda n, v, y: node(wall, unreal.MaterialExpressionScalarParameter, y, parameter_name=n, default_value=v)
CODE = '''float2 P = (UV - 0.5) * 2;
float Far = length(P), Oval = length(P * float2(1.0, 0.8));
float3 C = float3(0.0016, 0.0017, 0.0021) + exp(-Oval * Oval * 5) * float3(0.0052, 0.0054, 0.0064) + exp(-Oval * Oval * 26) * float3(0.0150, 0.0125, 0.0110);
float Way = atan2(P.y, P.x);
float R = 0;
R += pow(0.5 + 0.5 * sin(Way * 7 + Time * 0.21), 5) * 0.9;
R += pow(0.5 + 0.5 * sin(Way * 11 - Time * 0.16 + 1.7), 7) * 0.7;
R += pow(0.5 + 0.5 * sin(Way * 17 + Time * 0.09 + 4.1), 9) * 0.6;
float Uneven = 0.55 + 0.45 * sin(Far * 46 - Time * 0.5 + sin(Way * 5) * 2.2) * sin(Way * 9 + Time * 0.13);
float Fall = exp(-Far * 21) * smoothstep(0.004, 0.05, Far) * lerp(1, Uneven, 0.6) * 1.35;
float Halo = exp(-Far * Far * 420);
float3 Light = Tone.rgb * (Halo * 0.040 * Power + R * Fall * 0.13 * Rays + Fall * 0.012 * Power);
float Grain = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + 5.588238 * (View.StateFrameIndexMod8), float2(0.06711056, 0.00583715))));
// Smoke with a light behind it, for the shadows to stand in front of
float2 W = P * 9 + float2(Time * 0.05, -Time * 0.11);
float Smoke = 0.5 + 0.5 * sin(W.x * 1.7 + sin(W.y * 2.3 + Time * 0.17) * 1.4) * sin(W.y * 1.9 + sin(W.x * 1.3 - Time * 0.13) * 1.7);
Light += Tone.rgb * Fog * exp(-dot(P * float2(1, 1.25), P * float2(1, 1.25)) * 62) * (0.62 + 0.38 * Smoke) * (0.75 + 0.5 * R);
if (ShapeA + ShapeB > 0.001)
{
    float Shade = 0, Sum = 0, Solid = 0, Near = 0;
    // From here towards the light: what stands in between throws its shadow into the smoke
    for (int i = 0; i < 26; ++i)
    {
        float S = (i + Grain) / 26; float2 Q = (P * (1 - 0.62 * S) - float2(Up, 0)) / Size + 0.5; float In = all(abs(Q - 0.5) < 0.495) ? 1 : 0;
        float M = In * max(ShapeA * saturate(Texture2DSampleLevel(Shapes, ShapesSampler, float2(Q.x * 0.5, Q.y), 0).r * 4), ShapeB * saturate(Texture2DSampleLevel(Shapes, ShapesSampler, float2(Q.x * 0.5 + 0.5, Q.y), 0).r * 4));
        float Much = (1 - S) * (1 - S); Shade += M * Much; Sum += Much;
    }
    for (int k = 0; k < 16; ++k)   // its own edge, a little soft, and the light that comes round it
    {
        float A = k * 2.39996; float2 D = float2(cos(A), sin(A)) * sqrt((k + 0.5) / 16);
        for (int n = 0; n < 2; ++n)
        {
            float2 Q = (P + D * (n ? 0.0085 : 0.0030) - float2(Up, 0)) / Size + 0.5; float In = all(abs(Q - 0.5) < 0.495) ? 1 : 0;
            float M = In * max(ShapeA * saturate(Texture2DSampleLevel(Shapes, ShapesSampler, float2(Q.x * 0.5, Q.y), 0).r * 4), ShapeB * saturate(Texture2DSampleLevel(Shapes, ShapesSampler, float2(Q.x * 0.5 + 0.5, Q.y), 0).r * 4));
            if (n) Near += M / 16; else Solid += M / 16;
        }
    }
    Light *= 1 - 0.12 * saturate(Shade / Sum * 1.5);
    Light += Tone.rgb * Fog * 0.10 * Near * (1 - Solid) * exp(-Far * Far * 40);
    Light *= 1 - 0.34 * Solid; C *= 1 - 0.2 * Solid;   // only a hint: the user wants them faint, small and above the case
}
return (C + Light) * (1 + (Grain - 0.5) * 0.10);'''
pins = {'UV': node(wall, unreal.MaterialExpressionTextureCoordinate, -200), 'Time': node(wall, unreal.MaterialExpressionTime, 500), 'Tone': node(wall, unreal.MaterialExpressionVectorParameter, 0, parameter_name='Tone', default_value=unreal.LinearColor(1, .62, .15, 1)),
    'Power': num('Power', 0., 200), 'Rays': num('Rays', 0., 300), 'Fog': num('Fog', 0., 350), 'ShapeA': num('ShapeA', 0., 400), 'ShapeB': num('ShapeB', 0., 450), 'Size': num('Size', .098, 600), 'Up': num('Up', .078, 650),
    'Shapes': node(wall, unreal.MaterialExpressionTextureObjectParameter, 700, parameter_name='Shapes', texture=unreal.load_asset('/Engine/EngineResources/Black'))}
c = L.create_material_expression(wall, unreal.MaterialExpressionCustom, -300, 0); ins = []
for n in pins: p = unreal.CustomInput(); p.set_editor_property('input_name', n); ins.append(p)
c.set_editor_property('inputs', ins); c.set_editor_property('code', CODE); c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
ok = [L.connect_material_expressions(e, '', c, n) for n, e in pins.items()]
L.connect_material_property(c, '', P.MP_EMISSIVE_COLOR); L.recompile_material(wall)
for m in (white, wall): E.save_loaded_asset(m, False)
unreal.log_warning('[PY] wall %s' % all(ok))
