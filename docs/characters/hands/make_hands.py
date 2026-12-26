"""Puts the sculpted hands (hand.js) on all the arms seen in first person, with their material. Run in the editor's Python.
HANDS=<folder with plain.hnd, or glove.hnd for GLOVE=detailed>; the bought sleeves with the old gloves stay in FirstPerson/Old and are where the sleeves come from each time."""
import os, unreal
L, T, E, X, P = unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.EditorAssetLibrary, unreal, unreal.MaterialProperty
HERE = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/') + '/'
FROM = os.environ.get('HANDS') or HERE.replace('docs/characters/hands/', 'Saved/Hands/')
TO, OLD = '/Game/BluePrints/Characters/FirstPerson/', '/Game/BluePrints/Characters/FirstPerson/Old/'
# Who wears what: cloth, knit and ribs, leather, shell, thread
WEAR = {'Ghillie': ((.095, .085, .050), (.045, .052, .026), (.020, .019, .017), (.013, .013, .014), (.19, .16, .095)), 'Soldier01': ((.150, .115, .070), (.070, .066, .040), (.030, .024, .018), (.014, .014, .014), (.27, .21, .13)),
	'Insurgent02': ((.030, .031, .033), (.018, .019, .020), (.050, .033, .020), (.012, .012, .013), (.085, .080, .070)), 'Insurgent04': ((.072, .060, .044), (.030, .028, .024), (.045, .028, .017), (.013, .013, .013), (.17, .14, .10)), 'Pilot': ((.022, .023, .025), (.013, .013, .014), (.024, .023, .022), (.010, .010, .011), (.070, .070, .072))}
NAMES = ('Cloth', 'Rib', 'Leather', 'Shell', 'Thread')
def log(*a): unreal.log_warning('[PY] ' + ' '.join(map(str, a)))

def material():
	path = TO + 'M_Glove'
	if E.does_asset_exist(path): return unreal.load_asset(path)
	m = T.create_asset('M_Glove', TO[:-1], unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m)
	def node(c, x, y, **kw):
		e = L.create_material_expression(m, c, x, y)
		for k, v in kw.items(): e.set_editor_property(k, v)
		return e
	def link(a, b, pin='', out=''):
		if not L.connect_material_expressions(a, out, b, pin): log('NOT LINKED', type(a).__name__, pin)
	def smooth(c, y): a = node(c, -1300, y); b = node(X.MaterialExpressionVertexInterpolator, -1100, y); link(a, b); return b
	def pair(i, y): a, b, j = node(X.MaterialExpressionTextureCoordinate, -1300, y, coordinate_index=i), node(X.MaterialExpressionTextureCoordinate, -1300, y + 80, coordinate_index=i + 1), node(X.MaterialExpressionAppendVector, -1100, y); link(a, j, 'A'); link(b, j, 'B'); return j
	pins = [('At', smooth(X.MaterialExpressionPreSkinnedPosition, 0), ''), ('Way', smooth(X.MaterialExpressionPreSkinnedNormal, 150), ''), ('A', pair(0, 300), ''), ('B', pair(2, 500), ''), ('Tint', node(X.MaterialExpressionVertexColor, -1100, 700), ''),
		('Face', node(X.MaterialExpressionVertexNormalWS, -1100, 850), ''), ('Spot', node(X.MaterialExpressionWorldPosition, -1100, 950, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_CAMERA_RELATIVE), '')]
	pins += [(n, node(X.MaterialExpressionVectorParameter, -1100, 1100 + 150 * i, parameter_name=n, default_value=unreal.LinearColor(*WEAR['Soldier01'][i])), 'RGBA') for i, n in enumerate(NAMES)]
	c = node(X.MaterialExpressionCustom, -500, 0, code=open(HERE + 'glove.hlsl').read(), output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description='Glove'); ins, outs = [], []
	for name, _, _ in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', name); ins.append(i)
	for name, kind in (('Bump', 'FLOAT3'), ('Rough', 'FLOAT1'), ('Shine', 'FLOAT1'), ('Hollow', 'FLOAT1')): o = unreal.CustomOutput(); o.set_editor_property('output_name', name); o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_' + kind)); outs.append(o)
	c.set_editor_property('inputs', ins); c.set_editor_property('additional_outputs', outs)
	for name, a, out in pins: link(a, c, name, out)
	for out, to in (('return', P.MP_BASE_COLOR), ('Bump', P.MP_NORMAL), ('Rough', P.MP_ROUGHNESS), ('Shine', P.MP_SPECULAR), ('Hollow', P.MP_AMBIENT_OCCLUSION)):
		if not L.connect_material_property(c, out, to): log('NO OUTPUT', out)
	m.set_editor_property('tangent_space_normal', False); L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH); L.recompile_material(m); E.save_loaded_asset(m, False); return m

def plain():                                     # flat colours, like everything the characters wear
	path = TO + 'M_GlovePlain'
	if E.does_asset_exist(path): return unreal.load_asset(path)   # emptying a finished one brings the editor down: delete it to have it made anew
	m = T.create_asset('M_GlovePlain', TO[:-1], unreal.Material, unreal.MaterialFactoryNew()); L.delete_all_material_expressions(m)
	c = L.create_material_expression(m, X.MaterialExpressionCustom, -400, 0); c.set_editor_property('code', 'int k = (int)(Kind.x + .5); return k == 0 ? Dark : k == 1 ? Frame : k == 2 ? Pad : k == 3 ? Palm : Cap;'); c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
	pins = [('Kind', L.create_material_expression(m, X.MaterialExpressionTextureCoordinate, -800, -200))]
	for i, n in enumerate(('Dark', 'Frame', 'Pad', 'Palm', 'Cap')): p = L.create_material_expression(m, X.MaterialExpressionVectorParameter, -800, i * 200); p.set_editor_property('parameter_name', n); pins.append((n, p))
	ins = []
	for n, _ in pins: i = unreal.CustomInput(); i.set_editor_property('input_name', n); ins.append(i)
	c.set_editor_property('inputs', ins)
	for n, p in pins: L.connect_material_expressions(p, '', c, n)
	L.connect_material_property(c, '', P.MP_BASE_COLOR)
	for code, to, y in (('return Kind.x > 3.5 ? .40 : Kind.x > 1.5 ? .68 : .82;', P.MP_ROUGHNESS, 400), ('return Kind.x > 3.5 ? .45 : .20;', P.MP_SPECULAR, 600)):   # the caps are hard, the pads leather
		e = L.create_material_expression(m, X.MaterialExpressionCustom, -400, y); i = unreal.CustomInput(); i.set_editor_property('input_name', 'Kind'); e.set_editor_property('inputs', [i]); e.set_editor_property('code', code); e.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1); L.connect_material_expressions(pins[0][1], '', e, 'Kind'); L.connect_material_property(e, '', to)
	L.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH); L.recompile_material(m); E.save_loaded_asset(m, False); return m
# Fingers and underside, the straps between the pads, the pads, the palm
PLAIN = {'Ghillie': ((.026, .021, .015), (.120, .098, .036), (.055, .043, .025), (.040, .032, .021), (.017, .017, .018)), 'Soldier01': ((.030, .024, .018), (.165, .125, .062), (.070, .052, .032), (.048, .037, .026), (.017, .017, .018)),
	'Insurgent02': ((.014, .014, .015), (.050, .050, .052), (.026, .026, .028), (.021, .020, .020), (.017, .017, .018)), 'Insurgent04': ((.026, .020, .015), (.110, .080, .045), (.055, .040, .026), (.040, .030, .021), (.017, .017, .018)), 'Pilot': ((.010, .010, .011), (.036, .037, .040), (.018, .018, .020), (.015, .015, .016), (.017, .017, .018)),
	# the two of Black Ice: cold weather gloves, pale backs on dark fingers
	'Soldier02': ((.085, .092, .105), (.420, .450, .490), (.190, .205, .230), (.130, .140, .158), (.045, .048, .053)), 'Contractor02': ((.052, .058, .070), (.185, .205, .240), (.100, .112, .134), (.075, .084, .100), (.040, .043, .050))}
HOME = {'Pilot': '/Game/BluePrints/Characters/RangePilot/', 'Soldier02': '/Game/BluePrints/Characters/Arctic/', 'Contractor02': '/Game/BluePrints/Characters/Arctic/'}   # the others: TO
ONLY = [w for w in os.environ.get('WHO', '').split(',') if w]
DETAILED = os.environ.get('GLOVE') == 'detailed'

def run():
	global NAMES
	if not DETAILED: NAMES = ('Dark', 'Frame', 'Pad', 'Palm', 'Cap')
	m = material() if DETAILED else plain(); OFF = ['hand_l', 'hand_r']
	for who, tones in (WEAR if DETAILED else PLAIN).items():
		if ONLY and who not in ONLY: continue
		at = HOME.get(who, TO) + 'SK_FP_Arms_' + who; keep = OLD + 'SK_FP_Arms_' + who
		if not E.does_asset_exist(keep): E.duplicate_asset(at, keep); E.save_asset(keep, False)
		name = ('MI_Glove_' if DETAILED else 'MI_GlovePlain_') + who; g = unreal.load_asset(TO + name) if E.does_asset_exist(TO + name) else T.create_asset(name, TO[:-1], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
		L.set_material_instance_parent(g, m)
		for n, v in zip(NAMES, tones): L.set_material_instance_vector_parameter_value(g, n, unreal.LinearColor(*v))
		E.save_loaded_asset(g, False)
		mesh = unreal.load_asset(at); n = unreal.ShooterEditorUtils.fill_hands(mesh, unreal.load_asset(keep), FROM + ('glove.hnd' if DETAILED else 'plain.hnd'), OFF, .5)
		slots = mesh.materials
		for i in range(len(slots)):
			if str(slots[i].material_slot_name) == 'Hand': s = slots[i]; s.set_editor_property('material_interface', g); slots[i] = s
		mesh.set_editor_property('materials', slots); log(who, n, 'triangles', [str(s.material_slot_name) for s in mesh.materials], 'saved', E.save_loaded_asset(mesh, False))
run()
