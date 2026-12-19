import unreal as U, collections
# Shots, grenades and sight meet exactly what is drawn; the invisible boxes of OilTown are only there to walk against
L=lambda m: U.log('[LK] '+str(m)); Ch=U.CollisionChannel; Re=U.CollisionResponseType; LS=U.get_editor_subsystem(U.LevelEditorSubsystem)
SOFT=('Grass','Flower','Wire_Lights','Rubbish_Papers','EnviroDome','Sphere','Wep_Mod','Mountain','SandDunes')
for mp in ('OilTown','ShooterMap','Teams'):
    LS.load_level('/Game/Maps/'+mp); N=collections.Counter()
    for a in U.get_editor_subsystem(U.EditorActorSubsystem).get_all_level_actors():
        if a.get_class().get_name()!='StaticMeshActor': continue
        c=a.static_mesh_component; m=c.static_mesh
        if not m: continue
        n=m.get_name(); seen=c.get_editor_property('visible') and not c.get_editor_property('hidden_in_game') and not a.get_editor_property('hidden'); on='NO_COLL' not in str(c.get_collision_enabled())
        if mp!='OilTown':
            if on and ('Grass' in n or 'Flower' in n): a.modify(); c.set_collision_profile_name('NoCollision'); N['plants off']+=1
            continue
        if seen and not on and not any(k in n for k in SOFT):
            a.modify(); c.set_editor_property('can_ever_affect_navigation',False); c.set_collision_profile_name('BlockAll'); c.set_collision_enabled(U.CollisionEnabled.QUERY_ONLY)
            for ch in (Ch.ECC_PAWN,Ch.ECC_VEHICLE,Ch.ECC_CAMERA,Ch.ECC_PHYSICS_BODY): c.set_collision_response_to_channel(ch,Re.ECR_IGNORE)
            N['exact for shots']+=1
        elif not seen and on:
            a.modify()
            for ch in (Ch.ECC_VISIBILITY,Ch.ECC_WORLD_DYNAMIC): c.set_collision_response_to_channel(ch,Re.ECR_IGNORE)
            N['box only to walk against']+=1
    L('%s %s saved %s'%(mp,dict(N),LS.save_current_level()))
