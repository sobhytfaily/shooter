"""The metal of the attachments: one material for everything that is put on a gun, drawn by formulas over the colour sheets the parts already have.
MI_Attachment (parts of the pack) and MI_UA (our own) are pointed at it, so every sight, silencer, grip, laser, magazine and stock changes at once. A camo still covers what it covered before.
What a spot is made of comes from its colour: greys are gunmetal, a near black is polymer or rubber and stays duller, a clear colour (a charm, a lens, tan and wood) stays what it is.
Run in the editor's Python. METAL_ONLY=1 makes the material and points nothing at it."""
import os, unreal
L, T, E = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary
OUT = '/Game/BluePrints/Weapon/Attachments/'; P = unreal.MaterialProperty; X = unreal
def log(*a): unreal.log_warning('[PY] ' + ' '.join(map(str, a)))

CODE = r'''
struct FMetal {
 float hash(float3 p) { p = frac(p * .1031); p += dot(p, p.zyx + 31.32); return frac((p.x + p.y) * p.z); }
 float noise(float3 p) { float3 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
  return lerp(lerp(lerp(hash(i), hash(i + float3(1,0,0)), f.x), lerp(hash(i + float3(0,1,0)), hash(i + float3(1,1,0)), f.x), f.y),
              lerp(lerp(hash(i + float3(0,0,1)), hash(i + float3(1,0,1)), f.x), lerp(hash(i + float3(0,1,1)), hash(i + 1), f.x), f.y), f.z); }
} m;
float3 p = At; float3 n = normalize(Way + 1e-5);
float lum = dot(Sheet, float3(.3, .59, .11)), top = max(Sheet.r, max(Sheet.g, Sheet.b)), low = min(Sheet.r, min(Sheet.g, Sheet.b));
float hue = smoothstep(.22, .48, (top - low) / max(top, .004)) * smoothstep(.012, .04, top);   // a clear colour of its own
float poly = (1 - smoothstep(.007, .015, lum)) * (1 - hue);                                     // near black: polymer, rubber
float steel = (1 - hue) * (1 - poly);
// how large a pixel is on the part: fine marks fade before they flicker
float px = length(fwidth(p)); float fine = saturate(1.4 - px * 22), mid = saturate(1.4 - px * 6);
// brushed along the barrel, a soft cloud of handling, a few hair scratches
float brush = m.noise(float3(p.x * 26, p.y * 1.6, p.z * 26)) - .5, cloud = m.noise(p * .9 + 7) * .6 + m.noise(p * 2.3) * .4;
float3 s1 = float3(p.y * .55 + p.z * 1.9, p.z * .5 - p.y * .32, p.x * .8); float hair = smoothstep(.988, .999, 1 - abs(m.noise(float3(s1.x * .7, s1.y * 9, s1.z)) - .5) * 1.0) * smoothstep(.55, .75, m.noise(p * .7 + 3));
// worn where the surface turns: the edges of low models are sharp, so the turn of the normal between pixels finds them
float turn = length(fwidth(normalize(Face))); float edge = smoothstep(.12, .7, turn) * saturate(1.5 - px * 9);
float wear = saturate(edge * (.55 + .7 * cloud) + hair * .5 * fine);
// gunmetal: what was pale grey is dark steel now, still lighter than what was dark
float v = lerp(.014, .046, saturate(pow(saturate(lum * 1.35), .7)));
float3 gun = v * float3(.93, .98, 1.06) * (1 + .5 * brush * fine + .5 * (cloud - .5) * mid);
float3 C = lerp(gun, lerp(Sheet * .85, .018, poly) * (1 + .10 * (cloud - .5)), 1 - steel);
C = lerp(C, float3(.16, .168, .18), wear * steel * .65);
Metal = steel * 1.0 + (1 - steel) * hue * smoothstep(.10, .5, (top - low)) * step(Sheet.b, Sheet.r) * step(Sheet.b * 1.9, Sheet.g) * .85;   // brass and gold are metal as well
Rough = clamp(lerp(lerp(.64, .72, saturate(v * 20)) + .20 * (cloud - .5) + .16 * brush * fine, .62, 1 - steel) - wear * .10 * steel, .2, 1); Rough = lerp(Rough, .38, saturate(Metal - steel));
Shine = lerp(.42, .3, steel);
// The lamp above and the one beside, that go with the gun: no map has anything for metal to mirror, and without it steel is a black hole
float3 N = normalize(Face), S = normalize(See), rt = ResolvedView.ViewRight, up = ResolvedView.ViewUp, fw = ResolvedView.ViewForward, F = reflect(-S, N);
float3 G = float3(dot(F, rt), dot(F, up), -dot(F, fw)), V = float3(dot(N, rt), dot(N, up), -dot(N, fw)); float soft = lerp(.04, .36, Rough);
float key = saturate(dot(V, normalize(float3(-.42, .74, .52))) * .82 + .16), lon = smoothstep(.40 - soft, .56 + soft, G.y) * smoothstep(1.0 + soft, .84 - soft, G.y), sid = smoothstep(.60 - soft, .76 + soft, -G.x) * smoothstep(-.55, .1, G.y) * .5, rim = pow(1 - saturate(dot(N, S)), 4) * (.4 + .6 * saturate(V.y + .5));
float3 mir = lerp(.022 + C * .12, C * .9 + .015, Metal);
float near_ = lerp(.2, 1, saturate(1.35 - length(Spot) / 420));   // on somebody else's gun far away it must not give them away
Glow = Show * near_ * (C * key * key * .22 + mir * (lon + sid) * .95 * (1.15 - .7 * Rough) + (C * .6 + .012) * rim * .7) * Even;
return C;'''

def make():
    path = OUT + 'M_Attach_Metal'
    if E.does_asset_exist(path):   # only the code is new: the editor falls over when all nodes of a loaded material are thrown out. New pins: delete the asset first
        m = unreal.load_asset(path); old = [c for c in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if c.get_outer() == m]
        for c in old: c.modify(); c.set_editor_property('code', CODE)
        log('new code in %d' % len(old)); L.recompile_material(m); E.save_loaded_asset(m, False); return m
    m = T.create_asset('M_Attach_Metal', OUT[:-1], unreal.Material, unreal.MaterialFactoryNew())
    def node(c, y, x=-900, **kw):
        e = L.create_material_expression(m, c, x, y)
        for k, v in kw.items(): e.set_editor_property(k, v)
        return e
    def link(a, b, pin='', out=''):
        if not L.connect_material_expressions(a, out, b, pin): log('NOT LINKED', type(a).__name__, pin)
    def smooth(c, y): a = node(c, y, -1100); b = node(X.MaterialExpressionVertexInterpolator, y); link(a, b); return b
    pins = [('Sheet', node(X.MaterialExpressionTextureSampleParameter2D, 0, parameter_name='Sheet', texture=unreal.load_asset('/Game/MilitaryPolygon/Textures/Weapons/PolygonMilitary_Weapons_07')), 'RGB'),
        ('At', smooth(X.MaterialExpressionPreSkinnedPosition, 200), ''), ('Way', smooth(X.MaterialExpressionPreSkinnedNormal, 350), ''), ('Face', node(X.MaterialExpressionPixelNormalWS, 500), ''), ('See', node(X.MaterialExpressionCameraVectorWS, 600), ''),
        ('Spot', node(X.MaterialExpressionWorldPosition, 650, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ''),
        ('Show', node(X.MaterialExpressionScalarParameter, 700, parameter_name='Show', default_value=.5), ''), ('Even', node(X.MaterialExpressionEyeAdaptationInverse, 800), '')]
    c = node(X.MaterialExpressionCustom, 0, -400, code=CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description='Metal'); ins, outs = [], []
    for name, _, _ in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', name); ins.append(i)
    for name, kind in (('Rough', 'FLOAT1'), ('Metal', 'FLOAT1'), ('Shine', 'FLOAT1'), ('Glow', 'FLOAT3')):
        o = unreal.CustomOutput(); o.set_editor_property('output_name', name); o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_' + kind)); outs.append(o)
    c.set_editor_property('inputs', ins); c.set_editor_property('additional_outputs', outs)
    for name, a, out in pins: link(a, c, name, out)
    for out, to in (('return', P.MP_BASE_COLOR), ('Rough', P.MP_ROUGHNESS), ('Metal', P.MP_METALLIC), ('Shine', P.MP_SPECULAR), ('Glow', P.MP_EMISSIVE_COLOR)):
        if not L.connect_material_property(c, out, to): log('NO OUTPUT', out)
    L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    L.recompile_material(m); E.save_loaded_asset(m, False); return m

metal = make(); log('made', metal.get_path_name())
if not os.environ.get('METAL_ONLY'):
    for path in (OUT + 'MI_Attachment', OUT + 'Own/MI_UA'):
        mi = unreal.load_asset(path); sheet = L.get_material_instance_texture_parameter_value(mi, 'Sheet')
        L.set_material_instance_parent(mi, metal); L.set_material_instance_texture_parameter_value(mi, 'Sheet', sheet); L.update_material_instance(mi); E.save_loaded_asset(mi, False)
        log(path, 'sheet', sheet.get_name(), 'parent', mi.get_editor_property('parent').get_name())
