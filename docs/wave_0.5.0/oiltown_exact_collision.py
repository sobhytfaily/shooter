import unreal as U, collections
# OilTown: no more plain blocks inside the houses. What is drawn is what is solid, for shots and for walking
L=lambda m: U.log('[LK] '+str(m)); E=U.EditorAssetLibrary; Ch=U.CollisionChannel; Re=U.CollisionResponseType; LS=U.get_editor_subsystem(U.LevelEditorSubsystem); EA=U.get_editor_subsystem(U.EditorActorSubsystem)
KIT='/Game/BluePrints/Maps/OilTown/Kit/'; own={}; N=collections.Counter()
def exact(m):
    if m.get_editor_property('body_setup').get_editor_property('collision_trace_flag')==U.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE: return m
    n=m.get_name()
    if n not in own:
        p=KIT+n
        if not E.does_asset_exist(p):
            p=KIT+n.split('_SM_')[0]
            if not E.does_asset_exist(p): E.duplicate_asset(m.get_path_name().split('.')[0],p); N['own copies']+=1
        o=U.load_asset(p); b=o.get_editor_property('body_setup')
        if b.get_editor_property('collision_trace_flag')!=U.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE: b.set_editor_property('collision_trace_flag',U.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE); E.save_loaded_asset(o,False)
        own[n]=o
    return own[n]
LS.load_level('/Game/Maps/OilTown')
for a in list(EA.get_all_level_actors()):
    if a.get_class().get_name()!='StaticMeshActor': continue
    c=a.static_mesh_component; m=c.static_mesh
    if not m: continue
    f=str(a.get_folder_path()).replace('OilTown/',''); n=m.get_name()
    if n=='Cube' and f in ('Grey/bld','Grey/posts'): EA.destroy_actor(a); N['blocks removed']+=1; continue
    if n=='Cube' and f in ('Grey/edge','Grey/clip'):
        # The border of the map and the inside of wrecks: bodies only, out of sight, never a bullet
        a.modify(); c.set_collision_profile_name('InvisibleWall')
        for ch in (Ch.ECC_VISIBILITY,Ch.ECC_WORLD_DYNAMIC,Ch.ECC_CAMERA): c.set_collision_response_to_channel(ch,Re.ECR_IGNORE)
        if f=='Grey/edge' and not a.actor_has_tag('back'):
            p=a.get_actor_location(); s=a.get_actor_scale3d(); B=150.0; x=abs(p.x)>1; h=s.x if x else s.y; k=1 if (p.x if x else p.y)>0 else -1
            if x: p.x+=k*B/2; s.x=h-B/100
            else: p.y+=k*B/2; s.y=h-B/100
            a.set_actor_location(p,False,False); a.set_actor_scale3d(s); a.set_editor_property('tags',list(a.get_editor_property('tags'))+['back'])
        c.set_editor_property('visible',False); N['border for bodies only']+=1; continue
    if any(k in n for k in ('Grass','Flower','Wire_Lights','Papers','EnviroDome','Sphere','Wep_Mod','Mountain','SandDunes')): continue
    if 'NO_COLL' not in str(c.get_collision_enabled()): continue
    if f in ('Art/Houses','Art/Clad','Art/Doors','Art/Landmarks','Art/Fence','Grey/dark'):
        a.modify(); a.set_actor_enable_collision(True)
        if n!='Cube':
            e=exact(m)
            if e!=m:
                mats=c.get_materials(); c.set_static_mesh(e)
                for i,x in enumerate(mats): c.set_material(i,x)
        c.set_collision_profile_name('BlockAll'); c.set_collision_enabled(U.CollisionEnabled.QUERY_AND_PHYSICS); c.set_editor_property('can_ever_affect_navigation',True); N['solid '+f]+=1
        if f=='Art/Clad' and a.get_actor_label().startswith('OT_Clad_Stair'):
            # The stair boxes under this skin carry the walk; the skin's thin slabs, 4 cm proud of each step, stopped bodies dead on the steps. Shots still stop on the skin
            c.set_collision_response_to_channel(Ch.ECC_PAWN,Re.ECR_IGNORE); N['stair skin, shots only']+=1
    else:
        a.modify(); a.set_actor_enable_collision(True); c.set_collision_profile_name('BlockAll'); c.set_collision_enabled(U.CollisionEnabled.QUERY_ONLY); c.set_editor_property('can_ever_affect_navigation',False)
        for ch in (Ch.ECC_PAWN,Ch.ECC_VEHICLE,Ch.ECC_CAMERA,Ch.ECC_PHYSICS_BODY): c.set_collision_response_to_channel(ch,Re.ECR_IGNORE)
        N['small things, shots only']+=1
left=sum(1 for a in EA.get_all_level_actors() if a.get_class().get_name()=='StaticMeshActor' and a.static_mesh_component.static_mesh and 'NO_COLL' in str(a.static_mesh_component.get_collision_enabled()))
L(dict(N)); L('still without collision %d, saved %s'%(left,LS.save_current_level()))
