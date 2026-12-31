"""Brings the gloves of forge.cpp into the game: /Game/BluePrints/Characters/Gloves. Run in the editor's Python after `forge make Saved/Gloves/out`.
DO=models,stuff,skins,show,split (all of them without it); SKINS=cognac,volt limits the looks. split: once, gives the soldiers' own arms the slot Band (see docs/systems/gloves.md)."""
import json, os, unreal
L, T, E, X, P = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary, unreal, unreal.MaterialProperty
FROM = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/').replace('docs/characters/gloves', 'Saved/Gloves/out/'); TO = '/Game/BluePrints/Characters/Gloves'; ARMS = '/Game/BluePrints/Characters/Renovated/Arms/'
DO = [x for x in os.environ.get('DO', 'models,stuff,skins,show,split,body').split(',') if x]; ONLY = [x for x in os.environ.get('SKINS', '').split(',') if x]
def log(*a): unreal.log_warning('[PY] ' + ' '.join(map(str, a)))
def read(n): return json.load(open(FROM + n))

def picture(file, name, kind, most=0):
	t = unreal.AssetImportTask(); t.filename = FROM + file; t.destination_path = TO + '/Textures'; t.destination_name = name; t.automated = True; t.replace_existing = True; t.save = False; t.factory = unreal.TextureFactory(); T.import_asset_tasks([t]); x = unreal.load_asset(TO + '/Textures/' + name); C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
	for k, v in (('srgb', kind == 'colour'), ('compression_settings', C.TC_NORMALMAP if kind == 'bump' else C.TC_BC7), ('lod_group', G.TEXTUREGROUP_CHARACTER_NORMAL_MAP if kind == 'bump' else G.TEXTUREGROUP_CHARACTER), ('virtual_texture_streaming', False), ('max_texture_size', most)): x.set_editor_property(k, v)
	if kind == 'bump': x.set_editor_property('flip_green_channel', False)
	log(name, x.blueprint_get_size_x(), E.save_loaded_asset(x, False)); return x

LOOK = '''float3 m = Mask.rgb; float4 w = float4(saturate(1 - m.x - m.y - m.z), m); float thread = More.b, hard = More.g, soft = 1 - saturate(thread + hard);
float2 b = w.x * (S0.xy * 2 - 1) * K0.w + w.y * (S1.xy * 2 - 1) * K1.w + w.z * (S2.xy * 2 - 1) * K2.w + w.w * (S3.xy * 2 - 1) * K3.w; float tone = 1.5 * dot(w, float4(S0.z, S1.z, S2.z, S3.z)), r = dot(w, float4(K0.x + S0.w, K1.x + S1.w, K2.x + S2.w, K3.x + S3.w)) - .5, fuzz = dot(w, float4(K0.z, K1.z, K2.z, K3.z)) * soft;
Metal = saturate(dot(w, float4(K0.y, K1.y, K2.y, K3.y)) * soft + hard); tone = lerp(tone, 1, saturate(thread + hard)); r = lerp(lerp(r, .60, thread), .24, hard) + (Col.a - .5) * 2; Rough = clamp(r, .12, 1);
Bump = normalize(float3(N.xy + b * soft, N.z)); float edge = (More.a - .5) * 2, face = saturate(dot(Bump, See)), rim = pow(1 - face, 3);
float3 C = Col.rgb * tone * (1 + .35 * saturate(edge) - .35 * saturate(-edge)); C = lerp(C, saturate(C * 1.7 + .015), fuzz * rim); Open = More.r; Shine = lerp(.5, .22, saturate(fuzz * 1.8)) * lerp(.5, 1, Open);
// a little light of its own, as the guns have it: a soft lamp above on the left, a bright edge. Without it a hand is flat, and black with the sun behind it
float3 n = Face, v = mul(n, (float3x3)View); float key = saturate(dot(v, normalize(float3(-.35, .80, -.50))) * .6 + .4), up = saturate(v.y * .5 + .5); float3 e = -normalize(mul(normalize(Eye), (float3x3)View)), q = reflect(e, v); float lamp = smoothstep(.45, .95, dot(q, normalize(float3(-.30, .85, -.42)))); float sharp = saturate(1 - Rough); float3 F = lerp(float3(.045, .045, .045), C, Metal);
Glow = Show * Even * Open * (C * (1 - Metal * .8) * (.05 + .26 * key * key) + F * lamp * (.5 + 6 * sharp * sharp) + (C * .6 + .012) * pow(1 - saturate(dot(v, -e)), 3) * (.25 + .75 * up)); return C;'''
def shader():
	path = TO + '/M_Glove'; m = unreal.load_asset(path) if E.does_asset_exist(path) else T.create_asset('M_Glove', TO, unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m); y = [0]
	def node(c, x=-1200, **kw):
		e = L.create_material_expression(m, c, x, y[0]); y[0] += 130
		for k, v in kw.items(): e.set_editor_property(k, v)
		return e
	def link(a, b, pin='', out=''):
		if not L.connect_material_expressions(a, out, b, pin): log('NOT LINKED', type(a).__name__, pin, out)
	white, flat, S = unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture'), unreal.load_asset('/Engine/EngineMaterials/DefaultNormal'), unreal.MaterialSamplerType; anyone = read('Driver.json') and unreal.load_asset(TO + '/Textures/T_Stuff_nappa'); some = unreal.load_asset(TO + '/Textures/T_Glove_Driver_Mask')
	tex = lambda n, s, t: node(X.MaterialExpressionTextureSampleParameter2D, parameter_name=n, sampler_type=s, texture=t); LIN = S.SAMPLERTYPE_LINEAR_COLOR
	pins = [('Col', tex('Colour', S.SAMPLERTYPE_COLOR, white), 'RGBA'), ('Mask', tex('Mask', LIN, some), 'RGBA'), ('More', tex('More', LIN, some), 'RGBA'), ('N', tex('Bumps', S.SAMPLERTYPE_NORMAL, flat), 'RGB')]
	uv = node(X.MaterialExpressionTextureCoordinate, -2200); wide = node(X.MaterialExpressionScalarParameter, -2200, parameter_name='Wide', default_value=31.)
	for i in range(4):
		size = node(X.MaterialExpressionScalarParameter, -2200, parameter_name='Size%d' % i, default_value=3.); k = node(X.MaterialExpressionDivide, -1950); link(wide, k, 'A'); link(size, k, 'B'); at = node(X.MaterialExpressionMultiply, -1700); link(uv, at, 'A'); link(k, at, 'B'); s = tex('Stuff%d' % i, LIN, anyone); link(at, s, 'UVs'); pins += [('S%d' % i, s, 'RGBA'), ('K%d' % i, node(X.MaterialExpressionVectorParameter, parameter_name='Kind%d' % i, default_value=unreal.LinearColor(.5, 0, 0, 1)), 'RGBA')]
	pins += [('See', node(X.MaterialExpressionTransform, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT), ''), ('Face', node(X.MaterialExpressionVertexNormalWS), ''), ('Eye', node(X.MaterialExpressionCameraVectorWS), ''), ('Show', node(X.MaterialExpressionScalarParameter, parameter_name='Show', default_value=.30), ''), ('Even', node(X.MaterialExpressionEyeAdaptationInverse), '')]
	link(pins[-3][1], pins[-5][1], '')
	code = LOOK.replace('(float3x3)View', '(float3x3)ResolvedView.TranslatedWorldToView').replace('float3 n = Face,', 'float3 n = normalize(mul(Bump, Parameters.TangentToWorld)),')
	c = node(X.MaterialExpressionCustom, -500, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description='Glove'); ins, outs = [], []
	for n, _, _ in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
	for n, k in (('Bump', 3), ('Rough', 1), ('Metal', 1), ('Shine', 1), ('Open', 1), ('Glow', 3)): o = unreal.CustomOutput(); o.set_editor_property('output_name', n); o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_FLOAT%d' % k)); outs.append(o)
	c.set_editor_property('inputs', ins); c.set_editor_property('additional_outputs', outs)
	for n, a, out in pins: link(a, c, n, out)
	for out, to in (('return', P.MP_BASE_COLOR), ('Bump', P.MP_NORMAL), ('Rough', P.MP_ROUGHNESS), ('Metal', P.MP_METALLIC), ('Shine', P.MP_SPECULAR), ('Open', P.MP_AMBIENT_OCCLUSION), ('Glow', P.MP_EMISSIVE_COLOR)):
		if not L.connect_material_property(c, out, to): log('NO OUTPUT', out)
	L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH); L.recompile_material(m); log('M_Glove', E.save_loaded_asset(m, False)); return m
def instance(name, parent):
	p = TO + '/' + name; i = unreal.load_asset(p) if E.does_asset_exist(p) else T.create_asset(name, TO, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); L.set_material_instance_parent(i, parent); return i

skins = read('skins.json'); kinds = read('stuff.json'); models = list(dict.fromkeys(s['model'] for s in skins))
if 'stuff' in DO:
	for n in kinds: picture(n + '.png', 'T_Stuff_' + n, 'data')
if 'models' in DO:
	for M in models: picture(M + '_nrm.png', 'T_Glove_%s_Bumps' % M, 'bump'); picture(M + '_mask.png', 'T_Glove_%s_Mask' % M, 'data'); picture(M + '_more.png', 'T_Glove_%s_More' % M, 'data')
if 'models' in DO or 'shader' in DO: shader()
if 'models' in DO:
	for M in models:
		i = instance('MI_Shape_' + M, unreal.load_asset(TO + '/M_Glove')); L.set_material_instance_scalar_parameter_value(i, 'Wide', read(M + '.json')[M]['wide'])
		for k in ('Bumps', 'Mask', 'More'): L.set_material_instance_texture_parameter_value(i, k, unreal.load_asset(TO + '/Textures/T_Glove_%s_%s' % (M, k)))
		L.update_material_instance(i); E.save_loaded_asset(i, False); at = TO + '/SK_Glove_' + M
		if E.does_asset_exist(at): E.delete_asset(at)
		mesh = E.duplicate_asset(ARMS + 'SK_FP_Arms_Green', at); n = unreal.ShooterEditorUtils.fill_hands(mesh, unreal.load_asset(ARMS + 'SK_FP_Arms_Green'), FROM + M + '.hnd', ['clavicle_l', 'clavicle_r'], .5); slots = mesh.materials
		for k in range(len(slots)): s = slots[k]; s.set_editor_property('material_interface', i); slots[k] = s
		mesh.set_editor_property('materials', slots); log(M, n, 'triangles', [str(s.material_slot_name) for s in mesh.materials], 'saved', E.save_loaded_asset(mesh, False))
if 'skins' in DO:
	for s in skins:
		if ONLY and s['key'] not in ONLY: continue
		i = instance('MI_Glove_' + s['key'], unreal.load_asset(TO + '/MI_Shape_' + s['model'])); L.set_material_instance_texture_parameter_value(i, 'Colour', picture(s['key'] + '_col.png', 'T_Glove_%s' % s['key'], 'colour'))
		for k, n in enumerate(s['stuff']): q = kinds[n]; L.set_material_instance_texture_parameter_value(i, 'Stuff%d' % k, unreal.load_asset(TO + '/Textures/T_Stuff_' + n)); L.set_material_instance_scalar_parameter_value(i, 'Size%d' % k, q['size']); L.set_material_instance_vector_parameter_value(i, 'Kind%d' % k, unreal.LinearColor(q['rough'], q['metal'], q['sheen'], {'suede': 1.9, 'nappa': 1.25, 'knit': 1.2}.get(n, 1.)))
		L.update_material_instance(i); log(s['key'], E.save_loaded_asset(i, False))
if 'show' in DO:   # the pairs that stand in the menu: forge show out/<Model>.hnd out/<Model>.msh, and ../Hands/glove.hnd out/Issued.msh Hand
	p = TO + '/M_GloveInside'; m = unreal.load_asset(p) if E.does_asset_exist(p) else T.create_asset('M_GloveInside', TO, unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m)
	tone = L.create_material_expression(m, X.MaterialExpressionConstant3Vector, -600, 0); tone.set_editor_property('constant', unreal.LinearColor(.022, .020, .019)); deep = L.create_material_expression(m, X.MaterialExpressionVertexColor, -600, 200); by = L.create_material_expression(m, X.MaterialExpressionMultiply, -300, 0); rough = L.create_material_expression(m, X.MaterialExpressionConstant, -300, 200); rough.set_editor_property('r', .95)
	L.connect_material_expressions(tone, '', by, 'A'); L.connect_material_expressions(deep, 'R', by, 'B'); L.connect_material_property(by, '', P.MP_BASE_COLOR); L.connect_material_property(rough, '', P.MP_ROUGHNESS); L.connect_material_property(deep, 'R', P.MP_AMBIENT_OCCLUSION); L.recompile_material(m); E.save_loaded_asset(m, False)
	arms = unreal.load_asset(ARMS + 'SK_FP_Arms_Green'); issued = [s.material_interface for s in arms.materials if str(s.material_slot_name) == 'Hand'][0]
	for M in models + ['Issued']:
		at = TO + '/SM_Glove_' + M; mesh = unreal.load_asset(at) if E.does_asset_exist(at) else T.create_asset('SM_Glove_' + M, TO, unreal.StaticMesh, None)
		names = [str(n) for n in unreal.ShooterEditorUtils.fill_mesh(mesh, FROM + M + '.msh')]
		for k, n in enumerate(names): mesh.set_material(k, m if n == 'Inside' else issued if M == 'Issued' else unreal.load_asset(TO + '/MI_Shape_' + M))
		log('SM_Glove_' + M, names, mesh.get_num_triangles(0), 'saved', E.save_loaded_asset(mesh, False))
if 'split' in DO:
	for p in E.list_assets(ARMS, False):
		m = unreal.load_asset(p)
		if isinstance(m, unreal.SkeletalMesh): n = unreal.ShooterEditorUtils.split_hand(m); log(m.get_name(), 'moved', n, [str(s.material_slot_name) for s in m.materials], E.save_loaded_asset(m, False) if n > 0 else '')
if 'body' in DO:   # what others see: each soldier once more without his hands, and the gloves in his size (forge worn out/<Model>.hnd out/Soldier.hnd out/<Model>_body.hnd)
	SOLDIERS = '/Game/BluePrints/Characters/Renovated/'; U = unreal.ShooterEditorUtils; sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem); BEYOND = float(os.environ.get('BEYOND', 78.6)); SLEEVE = {'Grey1': 71.6, 'IceWhite': 73.2, 'IceOrange1': 73.2, 'Solo': 76.5, 'Pilot': 77.4, 'Grey2': 78.4, 'IceOrange2': 78.4}   # between where the sleeve's closing edge and where the glove begins: '[Trim] piece' lines in the log
	for p in [x.split('.')[0] for x in E.list_assets(SOLDIERS, False) if '/SK_Soldier_' in x]:
		name = p.split('/')[-1]; at = TO + '/Body/' + name + '_Bare'
		if ONLY and name not in ONLY: continue
		if E.does_asset_exist(at): E.delete_asset(at)
		m = E.duplicate_asset(p, at); n = U.trim_hands(m, SLEEVE.get(name[11:], BEYOND)); log(name, 'off', n, [sub.get_num_verts(m, i) for i in range(sub.get_lod_count(m))], E.save_loaded_asset(m, False))
	for M in models:
		if ONLY and M not in ONLY: continue
		at = TO + '/Body/SK_Glove_' + M + '_Body'
		if E.does_asset_exist(at): E.delete_asset(at)
		m = E.duplicate_asset(SOLDIERS + 'SK_Soldier_Green', at); U.set_lod_shares(m, [.4, .12, .035, .012]); n = U.fill_hands(m, unreal.load_asset(ARMS + 'SK_FP_Arms_Green'), FROM + M + '_body.hnd', ['clavicle_l', 'clavicle_r'], .5); slots = m.materials
		for k in range(len(slots)): s = slots[k]; s.set_editor_property('material_interface', unreal.load_asset(TO + '/MI_Shape_' + M)); slots[k] = s
		m.set_editor_property('materials', slots); log(M, n, [sub.get_num_verts(m, i) for i in range(sub.get_lod_count(m))], [str(s.material_slot_name) for s in m.materials], 'saved', E.save_loaded_asset(m, False))
