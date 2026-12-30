# The empty cases the guns throw out (Source/Shooter/Weapon/SpentShells.*), at their real size: open at the front, sooty inside, the primer struck.
# Run in the editor's Python. Writes /Game/BluePrints/Weapon/Shells. Safe to run again.
import math, os, struct, unreal
L, E, T, P = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialProperty
OUT = '/Game/BluePrints/Weapon/Shells'
TMP = os.path.join(unreal.SystemLibrary.get_project_directory(), 'Saved', 'Shell.mesh')
AROUND = 28
# colour, and how much of it is metal
BRASS, COPPER, NICKEL, SOOT, HULL, EDGE, BLACK = (.60, .33, .075, .9), (.50, .21, .075, .9), (.50, .46, .38, .9), (.035, .030, .026, .2), (.34, .008, .007, 0), (.42, .04, .03, 0), (.055, .055, .06, 1)

def log(*a): unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))

class Body:
    def __init__(s): s.v, s.t = [], []
    def band(s, a, b, n0, n1, tone, about=(0, 0)):
        """Between two rings (radius, height). n: their normals, outwards and up"""
        i = len(s.v)
        for (r, z), (nr, nz) in ((a, n0), (b, n1)):
            for k in range(AROUND + 1):
                w = 2 * math.pi * k / AROUND; c, d = math.cos(w), math.sin(w)
                s.v.append(((r * c + about[0], r * d + about[1], z), (nr * c, nr * d, nz), tone, (k / AROUND, z)))
        for k in range(AROUND):
            p, q = i + k, i + AROUND + 1 + k
            s.t += [(p, q, p + 1), (p + 1, q, q + 1)]
    def turned(s, line, about=(0, 0)):
        """A line of (radius, height, colour of the way to the next). Corners are hard where the way turns by more than 40 degrees"""
        n = []
        for (r0, z0, _), (r1, z1, _) in zip(line, line[1:]):
            l = math.hypot(r1 - r0, z1 - z0) or 1; n.append(((z1 - z0) / l, -(r1 - r0) / l))
        for i, ((r0, z0, tone), (r1, z1, _)) in enumerate(zip(line, line[1:])):
            def soft(a, b):
                if a[0] * b[0] + a[1] * b[1] < .766: return a
                m = (a[0] + b[0], a[1] + b[1]); l = math.hypot(*m); return (m[0] / l, m[1] / l)
            s.band((r0, z0), (r1, z1), soft(n[i], n[i - 1]) if i else n[i], soft(n[i], n[i + 1]) if i + 1 < len(n) else n[i], tone, about)
    def write(s):
        name = b'Case'
        with open(TMP, 'wb') as f:
            f.write(struct.pack('<III', 0x48534D4B, 1, len(name)) + name + struct.pack('<II', len(s.v), len(s.t)))
            for p, n, c, u in s.v: f.write(struct.pack('<6f4B2f', *p, *n, *(int(255 * min(1, max(0, x)) + .5) for x in c), *u))
            for t in s.t: f.write(struct.pack('<3I', *t))

def case(long, rim, body, shoulder=None, neck=None, tone=BRASS, wall=.035):
    """Everything in cm, widths across. shoulder: (where it begins, where it ends), only for rifles"""
    R, B, z = rim / 2, body / 2, -long / 2
    primer, g = min(.27, R * .5), .10 + .03 * rim
    line = [(.0, z + .055, NICKEL), (primer * .45, z + .045, NICKEL), (primer * .55, z + .008, NICKEL), (primer - .012, z + .004, NICKEL), (primer, z + .02, SOOT), (primer + .012, z, tone),
            (R - .03, z, tone), (R, z + .03, tone), (R, z + g, tone), (R - .075, z + g + .012, tone), (R - .075, z + g + .075, tone), (B, z + g + .17, tone)]
    M = B
    if shoulder: M = neck / 2; line += [(B * .955, z + shoulder[0], tone), (M, z + shoulder[1], tone)]
    else: M = B * .985
    top = z + long
    line += [(M, top - .012, tone), (M - .012, top, tone), (M - wall, top, SOOT), (M - wall - .004, top - .25, SOOT)]
    deep = z + (shoulder[1] - .02 if shoulder else long * .3)
    line += [(M - wall - .004, deep, SOOT), (.0, deep - .02, SOOT)]
    b = Body(); b.turned(line); return b

def hull():
    """12 gauge: a brass foot, a red hull that has opened at the front"""
    z, b = -3.3, Body()
    b.turned([(.0, z + .06, NICKEL), (.13, z + .05, NICKEL), (.16, z + .008, NICKEL), (.30, z + .004, NICKEL), (.315, z + .02, SOOT), (.33, z, BRASS), (1.10, z, BRASS), (1.125, z + .03, BRASS), (1.125, z + .15, BRASS), (1.03, z + .19, BRASS),
        (1.03, z + 1.45, BRASS), (1.045, z + 1.55, BRASS), (1.02, z + 1.62, HULL), (1.015, z + 5.7, HULL), (.99, z + 6.0, HULL), (1.03, z + 6.45, EDGE), (1.02, z + 6.6, EDGE), (.95, z + 6.58, SOOT), (.91, z + 6.0, SOOT), (.91, z + 1.9, SOOT), (.0, z + 1.8, SOOT)])
    return b

def link():
    """What holds the belt of the M249 together: two small loops of black steel side by side"""
    b = Body()
    for x, z in ((-.52, -.35), (.52, .35)): b.turned([(.52, z - .32, BLACK), (.55, z - .34, BLACK), (.57, z - .30, BLACK), (.57, z + .30, BLACK), (.55, z + .34, BLACK), (.52, z + .32, BLACK), (.52, z - .32, BLACK)], (x, 0))
    return b

ALL = dict(
    SM_Case_9mm=case(1.915, .996, .97), SM_Case_45=case(2.28, 1.22, 1.205), SM_Case_556=case(4.47, .96, .955, (3.65, 3.95), .643, BRASS, .03),
    SM_Case_762x39=case(3.87, 1.135, 1.12, (3.05, 3.32), .86, COPPER), SM_Case_308=case(5.12, 1.2, 1.19, (3.96, 4.34), .872), SM_Case_12=hull(), SM_Case_Link=link(),
    SM_Case_50=case(3.26, 1.30, 1.385), SM_Case_762x54=case(5.37, 1.44, 1.24, (3.85, 4.42), .86))

def look():
    path = OUT + '/M_Case'
    if E.does_asset_exist(path): return unreal.load_asset(path)   # to change it, delete the file first: emptying a loaded one stops the editor
    m = T.create_asset('M_Case', OUT, unreal.Material, unreal.MaterialFactoryNew())
    tone = L.create_material_expression(m, unreal.MaterialExpressionVertexColor, -600, 0)
    L.connect_material_property(tone, '', P.MP_BASE_COLOR); L.connect_material_property(tone, 'A', P.MP_METALLIC)
    mix = L.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, -300, 250)
    for k, v in (("const_a", .55), ("const_b", .40)): mix.set_editor_property(k, v)
    L.connect_material_expressions(tone, 'A', mix, 'Alpha'); L.connect_material_property(mix, '', P.MP_ROUGHNESS)
    L.recompile_material(m); E.save_loaded_asset(m, False); return m

m = look()
for name, body in ALL.items():
    body.write(); path = OUT + '/' + name
    mesh = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset(name, OUT, unreal.StaticMesh, None)
    slots = unreal.ShooterEditorUtils.fill_mesh(mesh, TMP); mesh.set_material(0, m); E.save_loaded_asset(mesh, False)
    b = mesh.get_bounding_box(); log(name, slots, [round(x, 2) for x in (b.max - b.min).to_tuple()], [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())])
os.remove(TMP)
