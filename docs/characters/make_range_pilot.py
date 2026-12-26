# The player's look in the shooting range: the pack's pilot, plain black, no pattern. Makes the material, a helmet in one piece and the first-person sleeves in
# /Game/BluePrints/Characters/RangePilot; put on by ARangeGameMode. Nothing in the pack is changed.
# The game mode keeps these loaded, so what is there already is left alone: delete its file first to make it anew.
import unreal
E, L, P = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
TO, PACK = '/Game/BluePrints/Characters/RangePilot/', '/Game/MilitaryPolygon/'
say = lambda *a: unreal.log_warning('[PY] ' + ' '.join(str(x) for x in a))
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

def plain(name, tint, rough, spec=.5):
    if E.does_asset_exist(TO + name): return unreal.load_asset(TO + name)
    m = TOOLS.create_asset(name, TO[:-1], unreal.Material, unreal.MaterialFactoryNew())
    c = L.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0)
    c.set_editor_property('parameter_name', 'Tint')   # this name: ASpawnDrone::Dress takes it over when the body fades
    c.set_editor_property('default_value', unreal.LinearColor(tint[0], tint[1], tint[2], 1.)); L.connect_material_property(c, '', P.MP_BASE_COLOR)
    for value, y, what in ((rough, 200, P.MP_ROUGHNESS), (spec, 300, P.MP_SPECULAR)):
        n = L.create_material_expression(m, unreal.MaterialExpressionConstant, -400, y); n.set_editor_property('r', value); L.connect_material_property(n, '', what)
    m.set_editor_property('used_with_skeletal_mesh', True)
    L.recompile_material(m); say(name, E.save_loaded_asset(m, False))
    return m

cloth = plain('M_PilotBlack', (.0085, .0095, .012), .5, .2)   # little shine: the warm lamps would make it brown
glass = plain('M_PilotVisor', (.004, .004, .005), .07, .8)

# Shell, face mask and visor as one mesh: the soldier has room for one thing on the head
PART = PACK + 'Models/SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01'
if not E.does_asset_exist(TO + 'SM_PilotHelmet'):
    hat = E.duplicate_asset(PART, TO + 'SM_PilotHelmet')
    say('joined', unreal.ShooterEditorUtils.join_meshes(hat, [unreal.load_asset(PART + '_Face'), unreal.load_asset(PART + '_Visor')], [cloth, cloth, glass]))
    b = hat.get_bounding_box()
    say('helmet', [k.material_interface.get_name() for k in hat.static_materials], b.min, b.max, E.save_loaded_asset(hat, False))

# The sleeves seen in first person, cut as those of the other soldiers
if not E.does_asset_exist(TO + 'SK_FP_Arms_Pilot'):
    arms = E.duplicate_asset(PACK + 'Characters_Rigged_to_UE_Skeleton/SM_Chr_Pilot_Male_01', TO + 'SK_FP_Arms_Pilot')
    say('arms', unreal.ShooterEditorUtils.keep_only_bones(arms, ['lowerarm_l', 'lowerarm_r'], 9.), E.save_loaded_asset(arms, False))
