"""The case the packs come in, and the wall behind it: SM_Pack_Case, SM_Pack_Lid (hangs at its hinge), SM_Pack_Latch, M_Pack_* in /Game/BluePrints/Weapon/Camos/Pack. Used by Source/Shooter/Loadout/PackCase.
Editor's Python with -EnablePlugins=GeometryScripting. The game's class holds on to the materials: move the M_ files away before making them anew. The camera looks along X, so the front is at -X and the long side lies along Y."""
import math, unreal
OUT = '/Game/BluePrints/Weapon/Camos/Pack'
E, L, T, V = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.Vector
BODY, METAL, GLOW, CLOTH = 0, 1, 2, 3

# ---------------------------------------------------------------- materials
def fresh(name, cls, factory):
    path = OUT + '/' + name
    return unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, OUT, cls, factory)
def number(m, name, v, y):
    e = L.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, y); e.set_editor_property('parameter_name', name); e.set_editor_property('default_value', v); return e
def colour(m, name, v, y):
    e = L.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, y); e.set_editor_property('parameter_name', name); e.set_editor_property('default_value', unreal.LinearColor(*v)); return e
def custom(m, code, inputs, kind=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    c = L.create_material_expression(m, unreal.MaterialExpressionCustom, -300, 0); pins = []
    for n in inputs: p = unreal.CustomInput(); p.set_editor_property('input_name', n); pins.append(p)
    c.set_editor_property('inputs', pins); c.set_editor_property('code', code); c.set_editor_property('output_type', kind)
    for n, e in inputs.items(): L.connect_material_expressions(e, '', c, n)
    return c
P = unreal.MaterialProperty
import os
if not os.environ.get('ONLY_SHAPES'):   # the materials that were there first; with ONLY_SHAPES=1 they stay as they are
    solid = fresh('M_Pack_Solid', unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(solid)
    L.connect_material_property(colour(solid, 'Tone', (.0065, .007, .0085, 1), 0), '', P.MP_BASE_COLOR)
    L.connect_material_property(number(solid, 'Metal', .0, 200), '', P.MP_METALLIC); L.connect_material_property(number(solid, 'Rough', .42, 300), '', P.MP_ROUGHNESS)
    L.connect_material_property(number(solid, 'Shine', .10, 400), '', P.MP_SPECULAR)
    L.recompile_material(solid)
    metal = fresh('MI_Pack_Metal', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); L.set_material_instance_parent(metal, solid)
    L.set_material_instance_vector_parameter_value(metal, 'Tone', unreal.LinearColor(.040, .038, .036, 1))
    for k, v in (('Metal', 1.), ('Rough', .34)): L.set_material_instance_scalar_parameter_value(metal, k, v)
    glow = fresh('M_Pack_Glow', unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(glow)
    glow.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    c = custom(glow, 'return Tone.rgb * Power + pow(saturate(Power / 18), 2) * 4;', {'Tone': colour(glow, 'Tone', (1, .62, .15, 1), 0), 'Power': number(glow, 'Power', 1., 200)})
    L.connect_material_property(c, '', P.MP_EMISSIVE_COLOR); L.recompile_material(glow)

    # The wall: as in the weapons room, and behind the case the light goes round it in rays
    wall = fresh('M_Pack_Back', unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(wall)
    wall.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT); wall.set_editor_property('two_sided', True)
    uv = L.create_material_expression(wall, unreal.MaterialExpressionTextureCoordinate, -700, -200); time = L.create_material_expression(wall, unreal.MaterialExpressionTime, -700, 500)
    c = custom(wall, '''float2 P = (UV - 0.5) * 2;
    float Far = length(P), Oval = length(P * float2(1.0, 0.8));
    float3 C = float3(0.0016, 0.0017, 0.0021) + exp(-Oval * Oval * 5) * float3(0.0052, 0.0054, 0.0064) + exp(-Oval * Oval * 26) * float3(0.0150, 0.0125, 0.0110);
    float Way = atan2(P.y, P.x);
    float R = 0;
    // Three sets of rays, each at its own pace, so it never repeats
    R += pow(0.5 + 0.5 * sin(Way * 7 + Time * 0.21), 5) * 0.9;
    R += pow(0.5 + 0.5 * sin(Way * 11 - Time * 0.16 + 1.7), 7) * 0.7;
    R += pow(0.5 + 0.5 * sin(Way * 17 + Time * 0.09 + 4.1), 9) * 0.6;
    float Uneven = 0.55 + 0.45 * sin(Far * 46 - Time * 0.5 + sin(Way * 5) * 2.2) * sin(Way * 9 + Time * 0.13);
    float Fall = exp(-Far * 21) * smoothstep(0.004, 0.05, Far) * lerp(1, Uneven, 0.6) * 1.35;
    float Halo = exp(-Far * Far * 420);
    C += Tone.rgb * (Halo * 0.040 * Power + R * Fall * 0.13 * Rays + Fall * 0.012 * Power);
    float Grain = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));
    return C * (1 + (Grain - 0.5) * 0.10);''', {'UV': uv, 'Time': time, 'Tone': colour(wall, 'Tone', (1, .62, .15, 1), 0), 'Power': number(wall, 'Power', 0., 200), 'Rays': number(wall, 'Rays', 0., 300)})
    L.connect_material_property(c, '', P.MP_EMISSIVE_COLOR); L.recompile_material(wall)
    for m in (solid, metal, glow, wall): E.save_loaded_asset(m, False)

solid, metal, glow = (unreal.load_asset(OUT + '/' + n) for n in ('M_Pack_Solid', 'MI_Pack_Metal', 'M_Pack_Glow'))

# The finer kinds. All three are painted by where they are on the case, in cm, so no picture is stretched
TOOLS = """struct FTools
{
	float H(float3 P) { P = frac(P * float3(.1031, .1030, .0973)); P += dot(P, P.yxz + 33.33); return frac((P.x + P.y) * P.z); }
	float Noise(float3 P) { float3 I = floor(P), F = frac(P); F = F * F * F * (F * (F * 6 - 15) + 10);
		return lerp(lerp(lerp(H(I), H(I + float3(1,0,0)), F.x), lerp(H(I + float3(0,1,0)), H(I + float3(1,1,0)), F.x), F.y), lerp(lerp(H(I + float3(0,0,1)), H(I + float3(1,0,1)), F.x), lerp(H(I + float3(0,1,1)), H(I + 1), F.x), F.y), F.z); }
	// The layers of forged steel: how high in the stack this place was before it was folded and twisted
	float Fold(float3 P) { float3 W = float3(Noise(P * .16), Noise(P * .16 + 9.2), Noise(P * .16 + 4.7)) - .5; W += .45 * (float3(Noise(P * .41 + 2.2), Noise(P * .41 + 6.1), Noise(P * .41 + 1.4)) - .5);
		return P.z * .55 + P.x * .22 + P.y * .07 + W.x * 5.2 + W.y * 1.6; }
} T;
"""
def kind(name, colour, rough, normal, metallic=1., spec=.5):
    if E.does_asset_exist(OUT + '/' + name) and not os.environ.get('ANEW'): return unreal.load_asset(OUT + '/' + name)
    m = fresh(name, unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m); m.set_editor_property('tangent_space_normal', False)
    def carried(cls, y):
        a, b = L.create_material_expression(m, cls, -900, y), L.create_material_expression(m, unreal.MaterialExpressionVertexInterpolator, -700, y); assert L.connect_material_expressions(a, '', b, ''); return b
    pins = {'P': carried(unreal.MaterialExpressionPreSkinnedPosition, 0), 'N': carried(unreal.MaterialExpressionPreSkinnedNormal, 200), 'Eye': L.create_material_expression(m, unreal.MaterialExpressionCameraVectorWS, -700, 400)}
    for code, pin, out in ((colour, P.MP_BASE_COLOR, unreal.CustomMaterialOutputType.CMOT_FLOAT3), (rough, P.MP_ROUGHNESS, unreal.CustomMaterialOutputType.CMOT_FLOAT1), (normal, P.MP_NORMAL, unreal.CustomMaterialOutputType.CMOT_FLOAT3)):
        L.connect_material_property(custom(m, TOOLS + code, pins, out), '', pin)
    for v, pin, y in ((metallic, P.MP_METALLIC, 600), (spec, P.MP_SPECULAR, 700)):
        c = L.create_material_expression(m, unreal.MaterialExpressionConstant, -300, y); c.set_editor_property('r', v); L.connect_material_property(c, '', pin)
    L.recompile_material(m); E.save_loaded_asset(m, False); return m
WORLD = 'return normalize(TransformLocalVectorToWorld(Parameters, normalize(B)));'
# Match Grade: bronze, brushed along its length
BRUSH = 'float Fine = saturate(1.3 - fwidth(P.x + P.z) * 7); float S = (T.Noise(float3(P.x * 9, P.y * .22, P.z * 9)) - .5) + .6 * (T.Noise(float3(P.x * 23, P.y * .5, P.z * 23)) - .5) * Fine; '
bronze = kind('M_Pack_Bronze', BRUSH + 'return float3(.235, .122, .056) * (1 + S * .03);', BRUSH + 'return .31 + S * .035;', BRUSH + 'float3 B = N; float3 A = abs(N); if (A.z > A.x) B.x += S * .022; else B.z += S * .022; ' + WORLD)
# Custom Shop: steel folded many times and etched, nearly black, with light threads that run like water
STEEL = 'float V = T.Fold(float3(P.x * 1.15, P.y * .42, P.z * 1.15)) * 2.6, D = fwidth(V); float A = saturate(1.5 - D * 1.7); float Wave = abs(frac(V) - .5) * 2; float K = smoothstep(.60 - D, .74 + D, Wave) * A + .33 * (1 - A); float K2 = smoothstep(.80 - D, .92 + D, abs(frac(V * 2.7 + .3) - .5) * 2) * saturate(1.5 - D * 4.6) * .5; K = saturate(K + K2 * (1 - K)); '
damascus = kind('M_Pack_Damascus', STEEL + 'return lerp(float3(.010, .011, .014), float3(.058, .061, .070), K * .8);', STEEL + 'return lerp(.42, .33, K);', STEEL + 'float3 B = N; float3 G = float3(ddx(K), ddy(K), 0); B += (cross(ddy(P), N) * G.x + cross(N, ddx(P)) * G.y) / max(abs(dot(ddx(P), cross(ddy(P), N))), 1e-4) * -.018 * A; ' + WORLD)
# The lining: dark cloth, sewn in a diamond pattern. It is lighter where one looks along it
QUILT = 'float2 Q = float2(P.y, P.x) / 3.4; float2 R = float2(Q.x + Q.y, Q.x - Q.y); float2 C = abs(frac(R) - .5) * 2; float Seam = max(C.x, C.y); float Puff = 1 - pow(Seam, 5); float2 Dot = float2(length(frac(R + .5) - .5), 0); '
cloth = kind('M_Pack_Lining', QUILT + 'float3 W = normalize(TransformLocalVectorToWorld(Parameters, N)); float Edge = pow(1 - saturate(dot(normalize(Eye), W)), 2); return float3(.020, .0125, .0085) * (.45 + .75 * Puff) * (1 + 2.2 * Edge) * (1 + .25 * (T.Noise(P * 14) - .5)) + float3(.34, .20, .07) * smoothstep(.16, .10, Dot.x) * step(.5, abs(N.z));',
    QUILT + 'return lerp(.88, .30, smoothstep(.16, .10, Dot.x) * step(.5, abs(N.z)));', QUILT + 'float2 G = float2(pow(C.x, 5) * sign(frac(R.x) - .5) * step(C.y, C.x + .15), pow(C.y, 5) * sign(frac(R.y) - .5) * step(C.x, C.y + .15)); float3 B = N; if (abs(N.z) > .5) B.xy += float2(G.x - G.y, G.x + G.y) * .55; ' + WORLD, 0., .25)

# ---------------------------------------------------------------- shapes, every face for itself like the rest of the game
class Shape:
    kinds = None
    def __init__(self): self.faces = {BODY: [], METAL: [], GLOW: [], CLOTH: []}
    def face(self, points, what): self.faces[what].append(points)
    def turned(self, rings, what=BODY, at=(0, 0), first=None, last=None, caps=True):
        """Rings of (half depth, half length, cut corner, height), from the inside or below outwards and up; first and last: what the closed ends are made of"""
        def ring(r):
            x, y, c, z = r; c = max(c, .01)
            return [(at[0] + a, at[1] + b, z) for a, b in ((x, -y + c), (x, y - c), (x - c, y), (-x + c, y), (-x, y - c), (-x, -y + c), (-x + c, -y), (x - c, -y))]
        loops = [ring(r) for r in rings]
        for a, b in zip(loops, loops[1:]):
            for i in range(8): j = (i + 1) % 8; self.face([a[i], a[j], b[j], b[i]], what)
        if caps: self.face(loops[0][::-1], what if first is None else first); self.face(loops[-1], what if last is None else last)
    def save(self, name):
        mesh = unreal.DynamicMesh()
        for what, faces in self.faces.items():
            if not faces: continue
            b = unreal.GeometryScriptSimpleMeshBuffers(); at, up, tri, uvs = [], [], [], []
            for f in faces:
                a, q, r = (V(*f[0]), V(*f[1]), V(*f[2])); n = (q - a).cross(r - a); n.normalize(); k = len(at)
                at += [V(*p) for p in f]; up += [n] * len(f); uvs += [unreal.Vector2D(p[1] / 20, p[2] / 20) for p in f]
                tri += [unreal.IntVector(k, k + i + 1, k + i) for i in range(1, len(f) - 1)]
            b.set_editor_property('vertices', at); b.set_editor_property('normals', up); b.set_editor_property('uv0', uvs); b.set_editor_property('triangles', tri)
            unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(mesh, b, what)
        path = OUT + '/' + name
        if E.does_asset_exist(path): E.delete_asset(path)
        o = unreal.GeometryScriptCreateNewStaticMeshAssetOptions(); o.enable_recompute_normals = False; o.enable_recompute_tangents = True; o.enable_collision = False; o.enable_nanite = False
        s = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, o); s = next(x for x in (s if isinstance(s, tuple) else (s,)) if isinstance(x, unreal.StaticMesh))
        slots = []
        for m, n in ((solid, 'Body'), (metal, 'Metal'), (glow, 'Glow'), (cloth, 'Cloth')) if self.kinds is None else self.kinds:
            one = unreal.StaticMaterial(); one.set_editor_property('material_interface', m); one.set_editor_property('material_slot_name', n); slots.append(one)
        s.set_editor_property('static_materials', slots)
        b = s.get_bounding_box(); E.save_loaded_asset(s, False); unreal.log_warning('[PY] %s %s %s' % (name, b.min, b.max))

X, Y, C = 13., 34., 3.2      # half depth, half length, cut corners
case = Shape()
case.turned([(X - 1.4, Y - 1.4, C, -8.), (X, Y, C, -6.8), (X, Y, C, 0.), (X - .7, Y - .7, C, .8), (X - 2.6, Y - 2.6, C - .8, .8), (X - 3.2, Y - 3.2, C - .8, -3.5)], last=GLOW)
case.turned([(X - .9, Y - .9, C, .7), (X - .9, Y - .9, C, 1.5)], GLOW, caps=False)
lid = Shape()                # its hinge at the back edge, height 1.1
H = lambda rings: [(a, b, c, z - 1.1) for a, b, c, z in rings]
at = (-X, 0)
lid.turned(H([(X - 3.4, Y - 3.4, C - .8, 3.6), (X - 2.6, Y - 2.6, C - .8, 1.4), (X - .7, Y - .7, C, 1.4), (X, Y, C, 2.2), (X, Y, C, 5.6), (X - 2.6, Y - 2.6, C, 8.)]), at=at, first=CLOTH)
lid.turned(H([(X - 6.2, Y - 14.5, 2., 7.9), (X - 6.2, Y - 14.5, 2., 8.5), (X - 6.8, Y - 15.1, 2., 8.9)]), at=at)      # a raised field on top
for y in (-8.4, 8.4): lid.turned(H([(.3, 5.4, .1, 8.8), (.3, 5.4, .1, 9.05)]), GLOW, at=(at[0], y))                 # two thin lines of light on it
for y in (-22., 22.):        # straps
    case.turned([(X - 1., 2.4, .5, -8.5), (X - .1, 2.4, .5, -7.7), (X - .1, 2.4, .5, -7.2)], METAL, at=(0, y))          # under it
    for way in (-1, 1):                                                                                              # up its front and its back
        case.turned([(.8, 2.4, .3, -7.5), (.95, 2.4, .3, -7.), (.95, 2.4, .3, .1), (.5, 2.4, .3, .6)], METAL, at=(way * (X - .45), y))
        lid.turned(H([(.5, 2.4, .3, 1.6), (.95, 2.4, .3, 2.1), (.95, 2.4, .3, 5.7), (.5, 2.4, .3, 6.2)]), METAL, at=(at[0] + way * (X - .45), y))
    lid.turned(H([(X + .5, 2.4, .5, 5.5), (X + .5, 2.4, .5, 5.95), (X - 2.2, 2.4, .5, 8.5)]), METAL, at=(at[0], y))
case.turned([(.5, 7.5, .3, -4.6), (.9, 7.5, .3, -4.2), (.9, 7.5, .3, -2.6), (.5, 7.5, .3, -2.2)], METAL, at=(-X - 1.4, 0))   # the handle
for y in (-6.6, 6.6): case.turned([(1.2, .8, .2, -4.3), (1.2, .8, .2, -2.5)], METAL, at=(-X - .4, y))
latch = Shape()              # turns about its lower edge; the hook reaches over the lid
latch.turned([(.55, 1.7, .4, -.2), (.8, 1.9, .5, .2), (.8, 1.9, .5, 4.6), (.45, 1.5, .4, 5.2)], METAL, at=(-.8, 0))
latch.turned([(.2, .9, .2, 1.2), (.2, .9, .2, 3.4)], GLOW, at=(-1.55, 0))
lining = Shape(); lining.kinds = [(cloth, 'Cloth')]      # only there while it is paid: when it is opened the light comes from below
walls = [(X - 2.62, Y - 2.62, C - .8, .86), (X - 3.15, Y - 3.15, C - .8, -2.9), (X - 4., Y - 4., C - .8, -3.35), (.02, .02, .01, -3.35)]
lining.turned(walls, 0, caps=False); lining.save('SM_Pack_Lining')
case.save('SM_Pack_Case'); lid.save('SM_Pack_Lid'); latch.save('SM_Pack_Latch')
