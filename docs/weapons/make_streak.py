# The streak of light behind a rifle bullet: a thin soft line, bright in the middle. Colour and strength come from the code (AShotMarks::Streak). Run again it only sets the settings: AShotMarks holds the material for good, and
# throwing its nodes away then stops the editor. To draw it anew, delete M_Streak first.
# UnrealEditor-Cmd Shooter.uproject -run=pythonscript -script=docs/weapons/make_streak.py -nullrhi     (nothing of the game may be running: the asset is written anew)
import unreal
OUT, NAME, GLOW = '/Game/BluePrints/Weapon/Marks', 'M_Streak', 6.
E, ME, P = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
old = E.does_asset_exist(OUT + '/' + NAME)
m = unreal.load_asset(OUT + '/' + NAME) if old else unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, OUT, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property('two_sided', True)
m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT); m.set_editor_property('enable_responsive_aa', True)   # or it leaves faint copies of itself behind
ok = []
def node(kind, x, y, **values):
    n = ME.create_material_expression(m, kind, x, y)
    for k, v in values.items(): n.set_editor_property(k, v)
    return n
def join(a, b, pin=''): ok.append(ME.connect_material_expressions(a, '', b, pin))
def number(i, y):
    v = node(unreal.MaterialExpressionVertexInterpolator, -900, y); join(node(unreal.MaterialExpressionPerInstanceCustomData, -1100, y, data_index=i), v); return v
def times(a, b, x, y):
    n = node(unreal.MaterialExpressionMultiply, x, y); join(a, n, 'A'); join(b, n, 'B'); return n
if not old:
    # An ellipse over the whole plane: pointed at both ends, soft at the sides
    ball = node(unreal.MaterialExpressionSphereMask, -700, 400, attenuation_radius=.5, hardness_percent=15.)
    join(node(unreal.MaterialExpressionTextureCoordinate, -900, 400), ball, 'A'); join(node(unreal.MaterialExpressionConstant2Vector, -900, 500, r=.5, g=.5), ball, 'B')
    ok.append(ME.connect_material_property(times(ball, number(0, 600), -400, 400), '', P.MP_OPACITY))
    rg = node(unreal.MaterialExpressionAppendVector, -700, 0); join(number(1, 0), rg, 'A'); join(number(2, 100), rg, 'B')
    rgb = node(unreal.MaterialExpressionAppendVector, -500, 0); join(rg, rgb, 'A'); join(number(3, 200), rgb, 'B')
    ok.append(ME.connect_material_property(times(rgb, node(unreal.MaterialExpressionConstant, -500, 200, r=GLOW), -300, 0), '', P.MP_EMISSIVE_COLOR))
ME.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES); ME.recompile_material(m)
unreal.log_warning('[PY] streak saved %s, wired %s' % (E.save_loaded_asset(m, False), all(ok)))
