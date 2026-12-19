import unreal as U
LS=U.get_editor_subsystem(U.LevelEditorSubsystem); AS=U.get_editor_subsystem(U.EditorActorSubsystem); L=lambda m:U.log('[LK] '+m)
B=U.load_class(None,'/Game/BluePrints/PickUps/BP_ThrowablesBox.BP_ThrowablesBox_C')
# name, x, y, start height, yaw (open side / front to the room)
P=[('House east',-9775,-2735,470,-90),('House west',-10225,-2790,470,90),('Barracks',-9888,812,200,-66),('Hangar',-9385,9462,20,0),('Mosque AKs',-4385,-4130,150,-90),('Crate stash',-6830,-4590,150,0)]
for m in ('ShooterMap','Teams'):
    LS.load_level('/Game/Maps/'+m); W=U.get_editor_subsystem(U.UnrealEditorSubsystem).get_editor_world()
    for a in AS.get_all_level_actors():
        if a.get_class().get_name()=='BP_ThrowablesBox_C': AS.destroy_actor(a)
    for n,x,y,z,yaw in P:
        zs=[]; names=set()
        for dx in (-40,0,40):
            for dy in (-40,0,40):
                h=U.SystemLibrary.line_trace_single(W,U.Vector(x+dx,y+dy,z),U.Vector(x+dx,y+dy,z-900),U.TraceTypeQuery.TRACE_TYPE_QUERY1,False,[],U.DrawDebugTrace.NONE,True)
                if h: t=h.to_tuple(); zs.append(t[4].z); names.add(str(t[9].get_actor_label()) if t[9] else '-')
        L('%s %s floor %s on %s'%(m,n,['%.0f'%v for v in zs],sorted(names)))
        if not zs: continue
        a=AS.spawn_actor_from_class(B,U.Vector(x,y,sorted(zs)[len(zs)//2]),U.Rotator(0,0,yaw)); a.set_actor_scale3d(U.Vector(.8,.8,.8)); a.set_actor_label('ThrowablesBox '+n); a.set_folder_path('ThrowablesBoxes')
    L('%s saved %s'%(m,LS.save_current_level()))
