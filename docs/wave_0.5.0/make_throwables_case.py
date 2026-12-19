import unreal as U
E=U.EditorAssetLibrary; T=U.AssetToolsHelpers.get_asset_tools(); D='/Game/BluePrints/PickUps'; M='/Game/MilitaryPolygon/Models/'; X='/Game/MilitaryPolygon/Textures/'
L=lambda m:U.log('[LK] '+m)
band=U.load_asset(X+'PolygonMilitary_Texture_02_B_Mat'); steel=U.load_asset(X+'PolygonMilitary_Texture_01_B_Mat')
def wear(p,mat,mesh=None):
    b=U.load_asset(p); o=U.get_default_object(b.generated_class())
    for c in o.get_components_by_class(U.StaticMeshComponent):
        if mesh: c.set_editor_property('static_mesh',U.load_asset(mesh))
        c.set_editor_property('override_materials',[mat])
    U.BlueprintEditorLibrary.compile_blueprint(b); L('%s %s'%(p,E.save_loaded_asset(b,False)))
if not E.does_asset_exist(D+'/BP_PickUpFlash'): E.duplicate_asset(D+'/BP_PickUpSmoke',D+'/BP_PickUpFlash')
wear(D+'/BP_PickUpFlash',steel,M+'SM_Chr_Attach_Grenade_Flash_01_SM_Chr_Attach_Grenade_Flash_01')
wear(D+'/BP_PickUpSmoke',band); wear('/Game/BluePrints/Weapon/Projectile/BP_SmokeGrenade',band)
p=D+'/BP_ThrowablesBox'
if not E.does_asset_exist(p):
    f=U.BlueprintFactory(); f.set_editor_property('parent_class',U.load_class(None,'/Script/Shooter.ThrowablesBox')); T.create_asset('BP_ThrowablesBox',D,U.Blueprint,f)
b=U.load_asset(p); o=U.get_default_object(b.generated_class())
frag,smoke,flash=[U.load_class(None,D+'/%s.%s_C'%(n,n)) for n in ('BP_PickUpFrag','BP_PickUpSmoke','BP_PickUpFlash')]
o.set_editor_property('contents',[frag,frag,smoke,flash])
dark=U.load_asset(X+'PolygonMilitary_Texture_02_C_Mat'); s=0.8
for c in o.get_components_by_class(U.StaticMeshComponent):
    lid=c.get_name()=='Lid'
    c.set_editor_property('static_mesh',U.load_asset(M+'SM_Prop_Crate_Plastic_03_SM_Prop_Crate_Plastic_'+('Lid_03' if lid else '03')))
    c.set_editor_property('override_materials',[dark])
    if lid:
        # open on its hinge, at the back
        H=U.Vector(0,36,46); r=U.Rotator(roll=105,pitch=0,yaw=0); off=U.MathLibrary.greater_greater_vector_rotator(H,r)
        c.set_editor_property('relative_location',U.Vector(H.x-off.x,H.y-off.y,H.z-off.z)); c.set_editor_property('relative_rotation',r); c.set_editor_property('relative_scale3d',U.Vector(1,1,1)); c.set_collision_enabled(U.CollisionEnabled.NO_COLLISION)
    else: c.set_editor_property('relative_scale3d',U.Vector(s,s,s))
o.set_editor_property('height',20.0); o.set_editor_property('spacing',16.0)
U.BlueprintEditorLibrary.compile_blueprint(b); L('box %s'%E.save_loaded_asset(b,False))
