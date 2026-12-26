"""Brings the knives into the game: the models knife_models.py has written, their pictures of normals, and one material for each thing they are made of (metals.txt).
The materials are written like the camos and get the same light of a studio (make_camos.py). Run in the editor's Python: FROM=<folder of knife_models.py>, all or KNIVES=field,karambit; NOMATS=1 leaves the materials"""
import os, re, sys, json, unreal
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(HERE))
import make_camos as camos
L, T, E, X, P, log = camos.L, camos.T, camos.E, unreal, camos.P, camos.log
OUT, FROM = '/Game/BluePrints/Weapon/Knives', os.environ.get('FROM', '').replace('\\', '/')

def metals():
    for part in re.split(r'^== ', open(HERE + '/metals.txt', encoding='utf-8').read(), flags=re.M)[1:]:
        key, code = part.split('\n', 1); yield key.strip(), re.sub(r'#([0-9a-fA-F]{6})', camos.tone, code)

def finishes():
    for part in re.split(r'^== ', open(HERE + '/finishes.txt', encoding='utf-8').read(), flags=re.M)[1:]:
        head, code = part.split('\n', 1); yield head.split('|')[0].strip(), re.sub(r'#([0-9a-fA-F]{6})', camos.tone, code)

# What part of the knife this is (KnifeLook.cpp says so for every slot), how far along the blade, and what is carved into it.
# Way2: x cm along the blade from the guard, y cm above its middle, bent with the blade (karambit, kukri). Wrap: the handle unrolled, without a seam on any side
# Over: lets the pattern of the blade run on over its back and its edge, which would only show stripes; a shape that must stay true (a moon) takes it off again
PART = '''const float2 kn_ = float2(Frame.y - 5, Frame.z); float Blade = Kind.x, Edge = Kind.y, Bev = Kind.z, Fit = Kind.w; if (Blade > .5 && p.y < Guard) { Blade = Edge = Bev = 0; Fit = 1; }
const float up_ = sign(n.z) * smoothstep(.55, .98, abs(n.z)); if (Carved > .5) n = normalize(float3(n.x < 0 ? -Lean.z : Lean.z, Lean.x, -Lean.y)); const float Long = length(kn_), Run = saturate(length(p.yz - float2(5, 0)) / Long); l = 1.2;
const float2 arc_ = p.yz - float2(2.6, -8.6), Way2 = Frame.z < -7 ? float2(atan2(arc_.x, arc_.y) * 8.3 - 2.0, length(arc_) - 8.1) : float2(p.y - 5, p.z + .1 + (Frame.z < -5 ? 5.3 * pow(saturate((p.y - 9) / 16.3), 1.5) : 0));
const float2 Wrap = float2(p.y, p.z + up_ * (1.0 - abs(p.x))); const bool First = stI_ == 0; const float2 Over = float2(.35, .94) * (.2 - abs(p.x)); if (Blade > .5) p.yz += Over;
'''
# K0..K5 last from the first of the three samples to the others: what is soft (clouds) is worked out once a pixel, under if (First)
def start(): return (open(HERE + '/helpers.hlsl', encoding='utf-8').read() + 'Tools g;' + camos.START.split('Tools g;')[1].replace('[unroll] for (int stI_', 'g.Dust = Dust; g.DustS = DustSampler; g.Px = max(length(stAx_), length(stAy_)) * .7; float4 K0 = 0, K1 = 0, K2 = 0, K3 = 0, K4 = 0, K5 = 0;\n[unroll] for (int stI_', 1)).replace('SMALL', '1')

def material(key, code, carved, finish=False):
    name = 'M_Finish_' + key if finish else 'M_Knife_' + key + ('_t' if carved else ''); path = OUT + ('/Finishes/' if finish else '/Materials/') + name
    m = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, path.rsplit('/', 1)[0], unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m)
    def node(c, y, x=-900, **kw):
        e = L.create_material_expression(m, c, x, y)
        for k, v in kw.items(): e.set_editor_property(k, v)
        return e
    def link(a, b, pin='', out=''):
        if not L.connect_material_expressions(a, out, b, pin): log('NOT LINKED', name, type(a).__name__, pin)
    def num(n, y, *v): return node(X.MaterialExpressionVectorParameter, y, parameter_name=n, default_value=unreal.LinearColor(*v))
    def smooth(c, y): a = node(c, y, -1100); b = node(X.MaterialExpressionVertexInterpolator, y); link(a, b); return b
    def flat(y, *v): return node(X.MaterialExpressionConstant3Vector, y, constant=unreal.LinearColor(*v))
    if carved:
        sheet = node(X.MaterialExpressionTextureSampleParameter2D, 0, parameter_name='Sheet', texture=unreal.load_asset(OUT + '/Textures/T_Knife_Karambit_M'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        bumps = node(X.MaterialExpressionTextureSampleParameter2D, 1500, parameter_name='Bumps', texture=unreal.load_asset(OUT + '/Textures/T_Knife_Karambit_N'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    else: sheet = flat(0, .5, 0, 0); bumps = flat(1500, 0, 0, 1)
    if finish:   # one material for all slots: whether there is a sheet at all is a number
        there = node(X.MaterialExpressionScalarParameter, 1600, -1500, parameter_name='Carved', default_value=0.)
        def either(a, b, y): e = node(X.MaterialExpressionLinearInterpolate, y, -700); link(b, e, 'A'); link(a, e, 'B', 'RGB'); link(there, e, 'Alpha'); return e
        sheet = either(sheet, flat(60, .5, 0, 0), 30); bumps = either(bumps, flat(1560, 0, 0, 1), 1530); carved = False
    eye = node(X.MaterialExpressionCameraVectorWS, 500, -1300); near = node(X.MaterialExpressionTransform, 500, -1100, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL); link(eye, near)
    paint = node(X.MaterialExpressionVertexColor, 2150); four = node(X.MaterialExpressionAppendVector, 2150, -700); link(paint, four, 'A'); link(paint, four, 'B', 'A')
    pins = [('Sheet', flat(80, 1, 1, 1), ''), ('Cut', sheet, 'RGB' if carved else ''), ('Lean', bumps, 'RGB' if carved else ''), ('Wear', four, ''), ('At', smooth(X.MaterialExpressionPreSkinnedPosition, 200), ''), ('Way', smooth(X.MaterialExpressionPreSkinnedNormal, 350), ''), ('Eye', near, ''), ('Rim', node(X.MaterialExpressionFresnel, 620, exponent=1., base_reflect_fraction=0.), ''),
        ('Place', num('Place', 750, 0, 0, 0, 1), 'RGBA'), ('Frame', num('Frame', 900, -8, 25, -6, 3), 'RGBA'), ('Flat', num('Flat', 1050, 0, 0, 0, 0), 'RGBA'), ('Live', num('Live', 1200, 0, 0, 1, 1), 'RGBA'), ('More', num('More', 1350, 0, 0, 1, 0), 'RGBA'), ('Heart4', num('Heart', 1400, 0, 0, 0, 0), 'RGBA'),
        ('Size', node(X.MaterialExpressionScalarParameter, 1450, parameter_name='Size', default_value=1.), ''), ('Time', node(X.MaterialExpressionTime, 1650), ''), ('Face', node(X.MaterialExpressionPixelNormalWS, 1750), ''), ('See', eye, ''), ('Spot', node(X.MaterialExpressionWorldPosition, 1850, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), ''),
        ('Show', node(X.MaterialExpressionScalarParameter, 1950, parameter_name='Show', default_value=.4), ''), ('Even', node(X.MaterialExpressionEyeAdaptationInverse, 2050), '')]
    if finish: pins += [('Kind', num('Kind', 2250, 0, 0, 0, 0), 'RGBA'), ('Guard', node(X.MaterialExpressionScalarParameter, 2350, parameter_name='Guard', default_value=5.), ''), ('Carved', there, ''), ('Dust', node(X.MaterialExpressionTextureObjectParameter, 2450, parameter_name='Dust', texture=dust(), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), '')]
    lean = PART if finish else 'n = normalize(float3(n.x < 0 ? -Lean.z : Lean.z, Lean.x, -Lean.y)); ' if carved else ''
    c = node(X.MaterialExpressionCustom, 0, -400, code=(start() + lean + code if finish else camos.START.replace('SMALL', '1') + lean + 'l = 1.2; ' + code) + camos.END, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description=name); ins, outs = [], []
    for n, _, _ in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
    for n, kind in (('Rough', 'FLOAT1'), ('Metal', 'FLOAT1'), ('Shine', 'FLOAT1'), ('Glow', 'FLOAT3')): o = unreal.CustomOutput(); o.set_editor_property('output_name', n); o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_' + kind)); outs.append(o)
    c.set_editor_property('inputs', ins); c.set_editor_property('additional_outputs', outs)
    for n, a, out in pins: link(a, c, n, out)
    for out, to in (('return', P.MP_BASE_COLOR), ('Rough', P.MP_ROUGHNESS), ('Metal', P.MP_METALLIC), ('Shine', P.MP_SPECULAR), ('Glow', P.MP_EMISSIVE_COLOR)):
        if not L.connect_material_property(c, out, to): log('NO OUTPUT', name, out)
    L.connect_material_property(bumps, 'RGB' if carved else '', P.MP_NORMAL); L.recompile_material(m); E.save_loaded_asset(m, False); return m

# The picture chance comes from: four times 256 x 256 numbers, the second the first one moved by 37, 17 (so one look-up holds two floors of a soft noise). Made here, always the same
def dust():
    path = OUT + '/Textures/T_Knife_Dust'
    if E.does_asset_exist(path): return unreal.load_asset(path)
    import random, struct, zlib
    r = random.Random(20261225); n = 256; f = [[r.randrange(256) for _ in range(n * n)] for _ in range(3)]
    rows = b''.join(b'\0' + bytes(v for x in range(n) for v in (f[0][y * n + x], f[0][((y + 17) % n) * n + (x + 37) % n], f[1][y * n + x], f[2][y * n + x])) for y in range(n))
    c = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d)); file = os.path.join(unreal.SystemLibrary.get_project_directory(), 'Saved', 'T_Knife_Dust.png')
    open(file, 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', n, n, 8, 6, 0, 0, 0)) + c(b'IDAT', zlib.compress(rows, 9)) + c(b'IEND', b''))
    a = picture(file)
    for k, v in dict(compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, filter=unreal.TextureFilter.TF_NEAREST, lod_group=unreal.TextureGroup.TEXTUREGROUP_PIXELS2D, never_stream=True, srgb=False).items(): a.set_editor_property(k, v)
    E.save_loaded_asset(a, False); return a

def picture(file):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=file, destination_path=OUT + '/Textures', replace_existing=True, automated=True, save=False, factory=unreal.TextureFactory()).items(): t.set_editor_property(k, v)
    T.import_asset_tasks([t]); a = unreal.load_asset(OUT + '/Textures/' + os.path.basename(file)[:-4]); bumps = file.endswith('_N.png')
    for k, v in dict(srgb=False, compression_settings=unreal.TextureCompressionSettings.TC_NORMALMAP if bumps else unreal.TextureCompressionSettings.TC_MASKS, lod_group=unreal.TextureGroup.TEXTUREGROUP_WEAPON_NORMAL_MAP if bumps else unreal.TextureGroup.TEXTUREGROUP_WEAPON, flip_green_channel=False).items(): a.set_editor_property(k, v)
    E.save_loaded_asset(a, False); return a

def main():
    want = os.environ.get('FINISHES')   # all, or supernova,jade: only these paints, nothing else
    if want:
        made = 0
        for key, code in finishes():
            if want == 'all' or key in want.split(','): material(key, code, True, True); made += 1
        log('finishes', made); return
    only = [k for k in os.environ.get('KNIVES', '').split(',') if k]; files = sorted(f for f in os.listdir(FROM) if f.endswith('.mesh') and (not only or f.split('_')[2].lower() in only)); used = set(); knives = {}
    for f in sorted(os.listdir(FROM)):
        if f.startswith('T_Knife_') and f[-6:] in ('_N.png', '_M.png') and (not only or f.split('_')[2].lower() in only): picture(FROM + '/' + f)
    for f in files:
        name = f[:-5]; path = OUT + '/' + name; m = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, OUT, unreal.StaticMesh, None)
        slots = [str(s) for s in unreal.ShooterEditorUtils.fill_mesh(m, FROM + '/' + f)]; used |= set(slots); knives[name] = (m, slots)
        if not slots: log('NOT READ', f)
    mats = {}
    for key, code in metals():
        for carved in (False, True):
            slot = key + ('_t' if carved else '')
            if slot not in used: continue
            path = OUT + '/Materials/M_Knife_' + slot
            mats[slot] = unreal.load_asset(path) if os.environ.get('NOMATS') and E.does_asset_exist(path) else material(key, code, carved)
    for slot in used - set(mats): log('NO MATERIAL FOR', slot)
    for name, (m, slots) in knives.items():
        _, _, knife, piece = name.split('_'); sheet = OUT + '/Textures/T_Knife_' + knife + ('_' + piece[-1] if piece.startswith('Handle') else '')
        for i, slot in enumerate(slots):
            look = mats.get(slot)
            if slot.endswith('_t'):
                n = 'MI_%s_%s' % (os.path.basename(sheet)[2:], slot[:-2]); path = OUT + '/Materials/' + n; mi = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset(n, OUT + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); L.set_material_instance_parent(mi, look)
                for p, end in (('Sheet', '_M'), ('Bumps', '_N')): L.set_material_instance_texture_parameter_value(mi, p, unreal.load_asset(sheet + end))
                L.update_material_instance(mi); E.save_loaded_asset(mi, False); look = mi
            m.set_material(i, look)
        b = m.get_bounding_box(); E.save_loaded_asset(m, False); log(name, 'x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f' % (b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z), [m.get_num_triangles(i) for i in range(m.get_num_lods())], len(slots))
if __name__ == '__main__': main()
