"""The paints of the guns: one material for each look in camos/looks.txt, all of it drawn by formulas, no picture from anywhere.
They are laid over the gun by its own shape, so one paint fits all ten guns; Source/Shooter/Loadout/GunPaint.* puts them on and tells them what is going on in the match.
Run in the editor's Python: all of them, or CAMOS=forest,gold for some. docs/weapons/camos/README.md"""
import os, re, unreal
L, T, E, X = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary, unreal
HERE = os.path.dirname(os.path.abspath(__file__)) + '/camos/'
OUT = '/Game/BluePrints/Weapon/Camos'
P = unreal.MaterialProperty
def log(*a): unreal.log_warning('[PY] ' + ' '.join(map(str, a)))

def tone(m):                                     # #rrggbb as the renderer counts light
    v = [int(m.group(1)[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return 'float3(%s)' % ', '.join('%.4f' % (c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4) for c in v)
def looks():
    for part in re.split(r'^== ', open(HERE + 'looks.txt', encoding='utf-8').read(), flags=re.M)[1:]:
        head, code = part.split('\n', 1); key, name, group, small = ([x.strip() for x in head.split('|')] + ['1'])[:4]
        yield key, name, group, 'SMALL ' + small + '\n' + re.sub(r'#([0-9a-fA-F]{6})', tone, code)

START = open(HERE + 'helpers.hlsl').read() + '''
const float Small_ = SMALL, Big_ = Size * Small_;   // the fourth word of a look: 1.3 draws everything 1.3 times smaller
// Three times a pixel, each time a little beside it: the edges come out clean, and how the relief leans is known for every pixel.
// The card itself only knows slopes for four pixels at once (ddx): in the hand every raised edge was a row of beads
float3 stC_ = 0, stE_ = 0, stH_ = 0, stM_ = 0, stAx_ = ddx(At), stAy_ = ddy(At); const float2 stO_[3] = { float2(-.25, -.42), float2(.46, .02), float2(-.21, .40) };
float3 C, E; float R, M, l, Hgt, Gloss, Veil, stGl_ = 0;
[unroll] for (int stI_ = 0; stI_ < 3; stI_++) {
float3 p = (At + stAx_ * stO_[stI_].x + stAy_ * stO_[stI_].y) * Place.w + Place.xyz, n = normalize(Way + ddx(Way) * stO_[stI_].x + ddy(Way) * stO_[stI_].y + 1e-5), look = normalize(Eye);
float u = saturate((p.y - Frame.x) / (Frame.y - Frame.x)), w = saturate((p.z - Frame.z) / (Frame.w - Frame.z)), t = Time, f = Rim;
p *= Big_; float3 m_ = abs(n); float2 Heart = Heart4.xy * Small_;
// The picture lies on its side and is folded over the edges: up over the top and round the back it goes on where the side ended. In the hand one looks along the gun, and sees mostly those
float over_ = min(2 * Big_, .625 * abs(p.x) / max(abs(n.x), .001)) - abs(p.x); float2 q = m_.x >= max(m_.y, m_.z) * .8 ? p.yz : m_.z > m_.y ? float2(p.y, p.z + sign(n.z) * over_) : float2(p.y + sign(n.y) * over_, p.z);
float Heat = Live.x, Streak = Live.y, Rounds = Live.z, Health = Live.w, Head = More.x, Kill = More.y, Frost = More.z, Beat = More.w;
float3 Plain = lerp(Sheet, Flat.rgb, Flat.a); l = lerp(.5, 1.12, saturate(sqrt(dot(Plain, float3(.3, .59, .11))) * 1.9));
C = Plain; E = 0; R = .6; M = 0; Hgt = 0; Gloss = 0; Veil = .25;   // Hgt: how far this spot stands out, in centimetres
'''
# The lights of the game are strong: paint as bright as on a screen would be white in the sun, and a smooth flat side one single glare
END = '\nstC_ += C / 3; stE_ += max(E, 0) / 3; stM_ += float3(R, M, l) / 3; stGl_ += Gloss / 3; stH_[stI_] = Hgt; }\nC = stC_; E = stE_; R = stM_.x; M = stM_.y; l = stM_.z;\n\n// The gun\'s own fine surface shows through the paint: dark in the grooves, screws and letters, light on the edges. A look made of nothing but glow needs it most\nfloat stIn_ = lerp(1, lerp(DEEP, 1, smoothstep(.12, .92, Marks.r)), Fine), stOn_ = Marks.a * Fine; E *= stIn_; C *= stIn_; R = lerp(R, R * .7 + Marks.g * .3, Fine * (1 - stGl_));   // polished looks (Gloss) keep their own smoothness\n\nC *= l * lerp(.58, .80, saturate(M)); C = lerp(dot(C, float3(.3, .59, .11)).xxx, C, 1.14); Rough = clamp(R, lerp(lerp(.36, .22, saturate(M)), lerp(.18, .26, saturate(M * 2)), stGl_), 1); Metal = saturate(M); Glow = max(E, 0); C = saturate(C); Shine = .12 * saturate(dot(C, float3(1.2, 2.4, .5))) * saturate(1 - dot(Glow, float3(1.5, 2.5, .8)));'
# The light of a photographer's studio goes with the gun: a long soft lamp above, one from the side, a bright edge, and a dark underside. No map gives it that,
# and without it a painted gun is flat in the hand. Even takes the map's own brightness out, so it looks the same in the sun and in a cellar
STUDIO = '''
float3 stN_ = normalize(Face), stSee_ = normalize(See), stSx_ = ddx(Spot), stSy_ = ddy(Spot), stR1_ = cross(stSy_, stN_), stR2_ = cross(stN_, stSx_); float stDt_ = dot(stSx_, stR1_), stH1_ = (stH_.y - stH_.x) / Big_, stH2_ = (stH_.z - stH_.x) / Big_, stGx_ = (stH1_ * .82 - stH2_ * .44) / .5646, stGy_ = (stH2_ * .71 - stH1_ * .04) / .5646;
float near_by = saturate(1.6 - length(stSx_) * 7); stN_ = normalize(abs(stDt_) * stN_ - sign(stDt_) * (stGx_ * stR1_ + stGy_ * stR2_) * near_by + stN_ * 1e-7);
float3 stRt_ = ResolvedView.ViewRight, stUp_ = ResolvedView.ViewUp, stFw_ = ResolvedView.ViewForward, stF_ = reflect(-stSee_, stN_); float3 stV_ = float3(dot(stN_, stRt_), dot(stN_, stUp_), -dot(stN_, stFw_)), stG_ = float3(dot(stF_, stRt_), dot(stF_, stUp_), -dot(stF_, stFw_));
float3 stPure_ = Glow; float stKey_ = saturate(dot(stV_, normalize(float3(-.42, .74, .52))) * .82 + .16), stSoft_ = lerp(.03, .34, Rough); float stLong_ = smoothstep(.44 - stSoft_, .54 + stSoft_, stG_.y) * smoothstep(.96 + stSoft_, .84 - stSoft_, stG_.y); float stSide_ = smoothstep(.62 - stSoft_, .74 + stSoft_, -stG_.x) * smoothstep(-.55, .10, stG_.y) * .55; float stEdge_ = pow(1 - saturate(dot(stN_, stSee_)), 3.5) * (.45 + .55 * saturate(stV_.y + .5));
float stLight_ = saturate(dot(C + Glow, float3(.4, .6, .3)) * 3.0); float3 stMirror_ = lerp(.012 + .040 * stLight_ + C * .22, C * .95 + .04 * stLight_, Metal);   // black stays black, only its edges shine
Glow = (Glow * lerp(1, .50 + .78 * stKey_ * stKey_ + .12 * stEdge_, saturate(Show * 1.6)) + Show * (C * stKey_ * stKey_ * KEY + stMirror_ * (stLong_ + stSide_) * LONG * (1.15 - .7 * Rough) + (C * .75 + Glow * .25 + .010 + .022 * stLight_) * stEdge_ * EDGE)) * Even; Glow += stOn_ * lerp(.35, 1, Show) * (C * .9 + stPure_ * .55 + .05) * (.25 + stKey_) * RIM * Even; float stForm_ = lerp(1, lerp(FORMLOW, 1.22, smoothstep(-.35, .85, stV_.y + stV_.x * -.18 + stEdge_ * .2)), Fine * saturate(Show * 1.6)); stForm_ = lerp(stForm_, max(stForm_, .72), stGl_); Glow *= stForm_; C *= lerp(1, stForm_, .5); Glow = max(0, lerp(dot(Glow, float3(.3, .59, .11)).xxx, Glow, 1 + .16 * Show)); Shine *= lerp(1, .5, Show);
// Gloss: a layer of clear polish over the paint. Lamps with hard edges mirrored in every facet, white whatever the paint is, and a room full of small lights that stands still while one turns, so facets flash
float stBox_ = smoothstep(.40, .46, stG_.y) * smoothstep(.86, .80, stG_.y) * smoothstep(.75, .65, abs(stG_.x + .1)), stBar_ = smoothstep(.52, .57, -stG_.x) * smoothstep(.80, .75, -stG_.x) * smoothstep(-.35, -.2, stG_.y); float3 stWr_ = stF_ * float3(7.0, 7.0, 9.0) + float3(.3, 1.7, .9); float stTiny_ = smoothstep(.42, .70, sin(stWr_.x + 1.3 * sin(stWr_.z)) * sin(stWr_.y + 1.1 * sin(stWr_.x * .7)) * sin(stWr_.z));
stBox_ = lerp(smoothstep(.56, .60, stG_.y) * smoothstep(.74, .70, stG_.y) * smoothstep(.75, .65, abs(stG_.x + .1)), stBox_, Veil); stBar_ *= lerp(.35, 1, Veil);   // Veil 1: the whole lamp lies on it, as on cut stones; low: a thin line of light, and the colours stay
float stSkin_ = .15 + lerp(.40, .85, Veil) * pow(1 - saturate(dot(stN_, stSee_)), 4); Glow += Show * stGl_ * stIn_ * lerp(float3(1, 1, 1), saturate(C * 2.2), saturate(Metal * 2)) * (stBox_ * lerp(.38, .75, Veil) + stBar_ * .6 + stTiny_ * 2.2) * stSkin_ * LAC * Even; Shine = lerp(Shine, lerp(.24, .5, Veil), stGl_ * .67 * (1 - Metal)); return C;'''
for word, much in (('KEY', '.55'), ('LONG', '1.6'), ('EDGE', '.9'), ('RIM', '1.0'), ('FORMLOW', '.30'), ('LAC', '1.07')): STUDIO = STUDIO.replace(word, os.environ.get('ST_' + word, much))
END = END.replace('DEEP', os.environ.get('ST_DEEP', '.2')) + STUDIO   # black stays black and light stays light, from every side

def make(key, code):
    small, code = code.split('\n', 1); start = START.replace('SMALL', small[6:])
    path = OUT + '/M_Camo_' + key
    m = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset('M_Camo_' + key, OUT, unreal.Material, unreal.MaterialFactoryNew())
    L.delete_all_material_expressions(m)
    def node(c, y, x=-900, **kw):
        e = L.create_material_expression(m, c, x, y)
        for k, v in kw.items(): e.set_editor_property(k, v)
        return e
    def link(a, b, pin='', out=''):
        if not L.connect_material_expressions(a, out, b, pin): log('NOT LINKED', key, type(a).__name__, pin)
    def num(name, y, *v): return node(X.MaterialExpressionVectorParameter, y, parameter_name=name, default_value=unreal.LinearColor(*v))
    def smooth(c, y): a = node(c, y, -1100); b = node(X.MaterialExpressionVertexInterpolator, y); link(a, b); return b
    sheet = node(X.MaterialExpressionTextureSampleParameter2D, 0, parameter_name='Sheet', texture=unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
    bumps = node(X.MaterialExpressionTextureSampleParameter2D, 1500, parameter_name='Bumps', texture=unreal.load_asset('/Engine/EngineMaterials/FlatNormal'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    # The renovated guns have a second layer: their relief, and grooves / roughness / material / edges in one picture. GunPaint.cpp hands both over; Fine 0 = this part has none
    second = node(X.MaterialExpressionTextureCoordinate, 2200, -1300, coordinate_index=1)
    relief = node(X.MaterialExpressionTextureSampleParameter2D, 2200, parameter_name='Relief', texture=unreal.load_asset('/Engine/EngineMaterials/FlatNormal'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    marks = node(X.MaterialExpressionTextureSampleParameter2D, 2500, parameter_name='Marks', texture=unreal.load_asset('/Game/BluePrints/Weapon/Renovated/Textures/T_M4A1_Marks'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    fine = node(X.MaterialExpressionScalarParameter, 2800, parameter_name='Fine', default_value=0.); link(second, relief, 'UVs'); link(second, marks, 'UVs')
    eye = node(X.MaterialExpressionCameraVectorWS, 500, -1300); near = node(X.MaterialExpressionTransform, 500, -1100, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL); link(eye, near)
    rim = node(X.MaterialExpressionFresnel, 620, exponent=1., base_reflect_fraction=0.)
    pins = [('Sheet', sheet, 'RGB'), ('At', smooth(X.MaterialExpressionPreSkinnedPosition, 200), ''), ('Way', smooth(X.MaterialExpressionPreSkinnedNormal, 350), ''), ('Eye', near, ''), ('Rim', rim, ''),
        ('Place', num('Place', 750, 0, 0, 0, 1), 'RGBA'), ('Frame', num('Frame', 900, -25, 66, -7, 19), 'RGBA'), ('Flat', num('Flat', 1050, 0, 0, 0, 0), 'RGBA'),
        ('Live', num('Live', 1200, 0, 0, 1, 1), 'RGBA'), ('More', num('More', 1350, 0, 0, 1, 0), 'RGBA'), ('Heart4', num('Heart', 1400, 10, 8, 0, 0), 'RGBA'), ('Size', node(X.MaterialExpressionScalarParameter, 1450, parameter_name='Size', default_value=1.), ''), ('Time', node(X.MaterialExpressionTime, 1650), ''),
        ('Face', node(X.MaterialExpressionPixelNormalWS, 1750), ''), ('See', eye, ''), ('Spot', node(X.MaterialExpressionWorldPosition, 1850, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ''),
        ('Show', node(X.MaterialExpressionScalarParameter, 1950, parameter_name='Show', default_value=.4), ''), ('Even', node(X.MaterialExpressionEyeAdaptationInverse, 2050), ''), ('Marks', marks, 'RGBA'), ('Fine', fine, '')]
    # A look that asks for Pic has a picture of its own, drawn by camos/embroidery: colour and relief, and what is gold, what is fire, where along it one is
    if 'Pic.' in code:
        for pin, end, kind, y in (('Pic', '_colour', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 3000), ('Note', '_marks', unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, 3300)):
            pins.append((pin, node(X.MaterialExpressionTextureObjectParameter, y, parameter_name=pin, texture=unreal.load_asset(OUT + '/Pictures/T_' + key + end), sampler_type=kind), ''))
    c = node(X.MaterialExpressionCustom, 0, -400, code=start + code + END, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description='Camo ' + key)
    ins = []
    for name, _, _ in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', name); ins.append(i)
    outs = []
    for name, kind in (('Rough', 'FLOAT1'), ('Metal', 'FLOAT1'), ('Shine', 'FLOAT1'), ('Glow', 'FLOAT3')): o = unreal.CustomOutput(); o.set_editor_property('output_name', name); o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_' + kind)); outs.append(o)
    c.set_editor_property('inputs', ins); c.set_editor_property('additional_outputs', outs)
    for name, a, out in pins: link(a, c, name, out)
    for out, to in (('return', P.MP_BASE_COLOR), ('Rough', P.MP_ROUGHNESS), ('Metal', P.MP_METALLIC), ('Shine', P.MP_SPECULAR), ('Glow', P.MP_EMISSIVE_COLOR)):
        if not L.connect_material_property(c, out, to): log('NO OUTPUT', key, out)
    both = node(X.MaterialExpressionCustom, 1500, -400, code='return normalize(float3(Bumps.xy + Relief.xy * Fine, Bumps.z));', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description='Relief')
    ins = []
    for name in ('Bumps', 'Relief', 'Fine'): i = unreal.CustomInput(); i.set_editor_property('input_name', name); ins.append(i)
    both.set_editor_property('inputs', ins); link(bumps, both, 'Bumps', 'RGB'); link(relief, both, 'Relief', 'RGB'); link(fine, both, 'Fine')
    if not L.connect_material_property(both, '', P.MP_NORMAL): log('NO NORMAL', key)

    m.set_editor_property('two_sided', True)
    L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    L.recompile_material(m); E.save_loaded_asset(m, False)
    return m

# What the guns are made of, so their parts can still be told apart under the paint: own material, its sheet, its bumps
PACK, SILVER, BUNDLE, OWN = '/Game/MilitaryPolygon/Textures/', '/Game/MilitaryWeapSilver/Weapons/', '/Game/FPS_Weapon_Bundle/Weapons/', '/Game/BluePrints/Weapon/Meshes/'
BASES = [(PACK + 'Weapons/PolygonMilitary_Weapons_%02d_Mat' % i, PACK + 'Weapons/PolygonMilitary_Weapons_%02d' % i, None) for i in range(1, 11)] + [
    (OWN + 'MI_LMG', PACK + 'Weapons/PolygonMilitary_Weapons_09', None),          # its own sheet is a camo already
    (PACK + 'PolygonMilitary_Camo_Netting_02_Mat', BUNDLE + 'Textures/SMG11/T_SMG11_ALB', BUNDLE + 'Textures/SMG11/T_SMG11_NRM')] + [
    (SILVER + 'Materials/M_%s' % m, SILVER + 'Textures/%s_Diff' % s, SILVER + 'Textures/%s_Norm' % s) for m, s in (('Pistol_01', 'Pistols_A'), ('RocketLauncher_01', 'Rocket_launcher_A'), ('GrenadeLauncher_01', 'Grenade_Launcher_A'))]
FLATS = [(OWN + 'M_Glock_Frame', .05), (OWN + 'M_Glock_Slide', .14), (OWN + 'M_L96_Steel', .20), (OWN + 'M_L96_Black', .05)]
def table():
    path = OUT + '/DA_GunPaint'
    if E.does_asset_exist(path): d = unreal.load_asset(path)
    else:
        how = unreal.DataAssetFactory(); how.set_editor_property('data_asset_class', unreal.GunPaintTable)
        d = T.create_asset('DA_GunPaint', OUT, unreal.GunPaintTable, how)
    rows = []
    for own, sheet, bumps in BASES:
        if not E.does_asset_exist(own): log('no such material', own); continue
        g = unreal.GunBase(); g.set_editor_property('own', unreal.load_asset(own)); g.set_editor_property('sheet', unreal.load_asset(sheet))
        if bumps: g.set_editor_property('bumps', unreal.load_asset(bumps))
        if not g.get_editor_property('sheet') or (bumps and not g.get_editor_property('bumps')): log('no sheet or bumps', own)
        rows.append(g)
    for own, v in FLATS:
        g = unreal.GunBase(); g.set_editor_property('own', unreal.load_asset(own)); g.set_editor_property('flat', unreal.LinearColor(v, v, v, 1)); rows.append(g)
    d.set_editor_property('bases', rows)
    d.set_editor_property('bare', ['Dots', 'Lens', 'Sight', 'M_9mm', 'M_SMG11_Rem', 'Rail'])
    d.set_editor_property('living', [k for k, _, _, code in looks() if re.search(r'\b(Heat|Streak|Rounds|Health|Head|Kill|Frost|Beat)\b', code)])
    E.save_loaded_asset(d, False); log('table', len(rows), len(d.get_editor_property('living')))

if __name__ == '__main__':
    only = [x for x in os.environ.get('CAMOS', '').split(',') if x]; n = 0
    for key, name, group, code in looks():
        if not only or key in only: make(key, code); n += 1
    if not os.environ.get('NOTABLE'): table()            # several may run side by side, one of them writes the table
    log('made', n)
