# Cuts the fragile props into pieces and makes copies that physics can move. Everything lands in /Game/BluePrints/Props;
# the bought meshes stay as they are. Run it again after changing 'pieces' in prop_list.py (then setup_props.py):
#   UnrealEditor-Cmd Shooter.uproject -ExecutePythonScript=docs/props/cut_props.py -EnablePlugins=GeometryScripting
import unreal, random, sys, os
sys.path.insert(0, os.path.join(unreal.SystemLibrary.get_project_directory(), 'docs/props')); sys.dont_write_bytecode = True
from prop_list import PROPS, OUT, source
log = lambda *a: unreal.log('[LK] ' + ' '.join(map(str, a)))
A, NA, Q = unreal.GeometryScript_AssetUtils, unreal.GeometryScript_NewAssetUtils, unreal.GeometryScript_MeshQueries
BO, UV, MAT = unreal.GeometryScript_MeshBooleans, unreal.GeometryScript_UVs, unreal.GeometryScript_Materials
sm = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem); lib = unreal.EditorAssetLibrary
CUT = 77

def copy(mesh):
    m = unreal.DynamicMesh(); MAT.enable_material_i_ds(m)
    unreal.GeometryScript_MeshEdits.append_mesh(m, mesh, unreal.Transform()); return m

def triangles(m): return unreal.GeometryScript_List.convert_index_list_to_array(next(x for x in Q.get_all_triangle_i_ds(m) if isinstance(x, unreal.GeometryScriptIndexList)))

def size(m):
    b = Q.get_mesh_bounding_box(m); d = b.max - b.min; return max(d.x, 1) * max(d.y, 1) * max(d.z, 1), b

def colour(m):   # the prop is painted from one colour sheet: take the spot its biggest face uses
    best, at = -1, unreal.Vector2D(0.5, 0.5)
    for t in triangles(m):
        r = Q.get_triangle_positions(m, t); p = [v for v in r if isinstance(v, unreal.Vector)]
        if len(p) < 3: continue
        area = (p[1] - p[0]).cross(p[2] - p[0]).length()
        if area > best:
            u = [v for v in Q.get_triangle_u_vs(m, 0, t) if isinstance(v, unreal.Vector2D)]
            if len(u) == 3: best, at = area, unreal.Vector2D(sum(v.x for v in u) / 3, sum(v.y for v in u) / 3)
    return at

def halves(m, rnd):
    v, b = size(m); d = b.max - b.min; mid = (b.max + b.min) * 0.5
    n = unreal.Vector(rnd.gauss(0, 1) * d.x, rnd.gauss(0, 1) * d.y, rnd.gauss(0, 1) * d.z)   # mostly across the long side
    at = mid + unreal.Vector(rnd.uniform(-.14, .14) * d.x, rnd.uniform(-.14, .14) * d.y, rnd.uniform(-.14, .14) * d.z)
    out = []
    for flip in (False, True):
        h = copy(m); o = unreal.GeometryScriptMeshPlaneCutOptions(); o.fill_holes = True; o.hole_fill_material_id = CUT; o.fill_spans = False; o.flip_cut_side = flip
        BO.apply_mesh_plane_cut(h, unreal.Transform(at, unreal.MathLibrary.make_rot_from_z(n), unreal.Vector(1, 1, 1)), o); out.append(h)
    return out

def hull(asset, verts):
    b = asset.get_editor_property('body_setup'); b.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    sm.remove_collisions(asset); sm.set_convex_decomposition_collisions(asset, 1, verts, 100000)
    n = sm.get_simple_collision_count(asset) + sm.get_convex_collision_count(asset)
    if n == 0: sm.add_simple_collisions(asset, unreal.ScriptCollisionShapeType.BOX); n = -1
    return n

only = os.environ.get('PROPS_ONLY', '')
for name, p in PROPS.items():
    if only and only not in name: continue
    src = unreal.load_asset(source(name)); assert src, name
    loose = '%s/Loose/%s_Loose' % (OUT, name)
    if lib.does_asset_exist(loose): lib.delete_asset(loose)
    l = lib.duplicate_asset(source(name), loose); c = hull(l, 24); lib.save_loaded_asset(l)
    if not p['pieces']: log(name, 'loose copy, shape', c); continue
    rnd = random.Random(name); full = unreal.DynamicMesh()
    A.copy_mesh_from_static_mesh_v2(src, full, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD(), False)
    paint = colour(full); parts = [full]; tries = 0
    while len(parts) < p['pieces'] and tries < 60:
        tries += 1; parts.sort(key=lambda m: -size(m)[0]); two = halves(parts[0], rnd)
        if min(Q.get_num_triangle_i_ds(h) for h in two) < 4 or min(size(h)[0] for h in two) < size(parts[0])[0] * 0.12: continue
        parts = parts[1:] + two
    shapes = []; tris = 0
    for i, m in enumerate(parts):
        ids = list(triangles(m)); tris += len(ids)
        for t in ids:
            r = MAT.get_triangle_material_id(m, t); r = r[0] if isinstance(r, tuple) else r
            if r == CUT:
                UV.set_mesh_triangle_u_vs(m, 0, t, unreal.GeometryScriptUVTriangle(paint, paint, paint)); MAT.set_triangle_material_id(m, t, 0)
        path = '%s/Pieces/%s_%02d' % (OUT, name, i)
        if lib.does_asset_exist(path): lib.delete_asset(path)
        o = unreal.GeometryScriptCreateNewStaticMeshAssetOptions(); o.enable_recompute_normals = False; o.enable_recompute_tangents = True; o.enable_collision = False; o.enable_nanite = False
        r = NA.create_new_static_mesh_asset_from_mesh(m, path, o); a = r[0] if isinstance(r, tuple) else r
        for k in range(len(src.static_materials)): a.set_material(k, src.get_material(k)) if k < len(a.static_materials) else None
        shapes.append(hull(a, 12)); lib.save_loaded_asset(a)
    log(name, 'loose', c, 'pieces', len(parts), 'shapes', shapes, 'triangles', tris, 'was', src.get_num_triangles(0), 'slots', len(src.static_materials))
