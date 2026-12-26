# The two materials of the bullet dust: a soft puff and a solid chip. Colour and strength come from the code, for each bit
import unreal   # move M_Dust and M_Chip away before making them anew: the game's class holds on to them and the editor crashes
OUT = '/Game/BluePrints/Weapon/Marks'; lib = unreal.EditorAssetLibrary; T = unreal.AssetToolsHelpers.get_asset_tools(); ME = unreal.MaterialEditingLibrary; P = unreal.MaterialProperty
def new(name):
    if lib.does_asset_exist(OUT + '/' + name): lib.delete_asset(OUT + '/' + name)
    return T.create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
def number(m, i, y):
    d = ME.create_material_expression(m, unreal.MaterialExpressionPerInstanceCustomData, -1100, y); d.set_editor_property('data_index', i)
    v = ME.create_material_expression(m, unreal.MaterialExpressionVertexInterpolator, -900, y); ok.append(ME.connect_material_expressions(d, '', v, '')); return v
def colour(m):
    a = ME.create_material_expression(m, unreal.MaterialExpressionAppendVector, -700, 0); b = ME.create_material_expression(m, unreal.MaterialExpressionAppendVector, -500, 0)
    ok.extend([ME.connect_material_expressions(number(m, 1, 0), '', a, 'A'), ME.connect_material_expressions(number(m, 2, 100), '', a, 'B'), ME.connect_material_expressions(a, '', b, 'A'), ME.connect_material_expressions(number(m, 3, 200), '', b, 'B')])
    return b
ok = []
m = new('M_Dust')
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property('two_sided', True)
m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
uv = ME.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, 400)
mid = ME.create_material_expression(m, unreal.MaterialExpressionConstant2Vector, -900, 500); mid.set_editor_property('r', 0.5); mid.set_editor_property('g', 0.5)
ball = ME.create_material_expression(m, unreal.MaterialExpressionSphereMask, -700, 400); ball.set_editor_property('attenuation_radius', 0.5); ball.set_editor_property('hardness_percent', 35.0)
mul = ME.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, 400)
fade = ME.create_material_expression(m, unreal.MaterialExpressionDepthFade, -300, 400); fade.set_editor_property('fade_distance_default', 2.0)
ok += [ME.connect_material_expressions(uv, '', ball, 'A'), ME.connect_material_expressions(mid, '', ball, 'B'), ME.connect_material_expressions(ball, '', mul, 'A'), ME.connect_material_expressions(number(m, 0, 600), '', mul, 'B'),
       ME.connect_material_expressions(mul, '', fade, 'InOpacity') or ME.connect_material_expressions(mul, '', fade, 'Opacity'), ME.connect_material_property(fade, '', P.MP_OPACITY)]
# Paler than the wall, in the sun and in a dark room: the brightness of the wall around it (four looks beside the hole), times PALE, in the colour of the dust
# Every point of a puff looks at the same four places, around the middle of the puff. When each looked beside itself, the dust carried four pale copies of whatever stood before it: the own gun
middle = ME.create_material_expression(m, unreal.MaterialExpressionCustom, -2100, 900)
middle.set_editor_property('description', 'WayToTheMiddle'); middle.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT2)
one = unreal.CustomInput(); one.set_editor_property('input_name', 'UV'); middle.set_editor_property('inputs', [one])
middle.set_editor_property('code', '''float2 a = ddx(UV), b = ddy(UV), d = 0.5 - UV;
float det = a.x * b.y - a.y * b.x;
det = abs(det) < 1e-10 ? 1e-10 : det;
return clamp(float2(d.x * b.y - d.y * b.x, a.x * d.y - a.y * d.x) / det * View.ViewSizeAndInvSize.zw, -0.6, 0.6);''')
ok.append(ME.connect_material_expressions(uv, '', middle, 'UV'))
PALE = 5.2
wall = None
for i, (x, y) in enumerate(((0.03, 0.04), (-0.03, 0.04), (0.03, -0.04), (-0.03, -0.04))):
    look = ME.create_material_expression(m, unreal.MaterialExpressionSceneColor, -1500, 800 + i * 100)
    look.set_editor_property('input_mode', unreal.MaterialSceneAttributeInputMode.OFFSET_FRACTION)
    aside = ME.create_material_expression(m, unreal.MaterialExpressionConstant2Vector, -1950, 800 + i * 100); aside.set_editor_property('r', x); aside.set_editor_property('g', y)
    there = ME.create_material_expression(m, unreal.MaterialExpressionAdd, -1750, 800 + i * 100)
    ok += [ME.connect_material_expressions(middle, '', there, 'A'), ME.connect_material_expressions(aside, '', there, 'B'), ME.connect_material_expressions(there, '', look, '')]
    if wall is None: wall = look; continue
    add = ME.create_material_expression(m, unreal.MaterialExpressionAdd, -1300, 800 + i * 100); ok += [ME.connect_material_expressions(wall, '', add, 'A'), ME.connect_material_expressions(look, '', add, 'B')]; wall = add
grey = ME.create_material_expression(m, unreal.MaterialExpressionDesaturation, -700, 800)
full = ME.create_material_expression(m, unreal.MaterialExpressionConstant, -900, 900); full.set_editor_property('r', 0.75)
pale = ME.create_material_expression(m, unreal.MaterialExpressionConstant, -700, 900); pale.set_editor_property('r', PALE / 4)
a1 = ME.create_material_expression(m, unreal.MaterialExpressionMultiply, -500, 800); a2 = ME.create_material_expression(m, unreal.MaterialExpressionMultiply, -300, 800)
ok += [ME.connect_material_expressions(wall, '', grey, ''), ME.connect_material_expressions(full, '', grey, 'Fraction'), ME.connect_material_expressions(grey, '', a1, 'A'), ME.connect_material_expressions(pale, '', a1, 'B'),
       ME.connect_material_expressions(a1, '', a2, 'A'), ME.connect_material_expressions(colour(m), '', a2, 'B'), ME.connect_material_property(a2, '', P.MP_EMISSIVE_COLOR)]
ME.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES); ME.recompile_material(m); lib.save_loaded_asset(m)
m = new('M_Chip')
r = ME.create_material_expression(m, unreal.MaterialExpressionConstant, -500, 300); r.set_editor_property('r', 0.9)
ok += [ME.connect_material_property(colour(m), '', P.MP_BASE_COLOR), ME.connect_material_property(r, '', P.MP_ROUGHNESS)]
ME.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES); ME.recompile_material(m); lib.save_loaded_asset(m)
unreal.log('[LK] dust made, wired %s' % ok)
