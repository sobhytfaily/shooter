SEG=SEG[:5]+[('h_arsd',264,72,'ar',None,[]),('d_smg',300,72,'smg',None,[]),('d_aerial',10,108,None,('new_map_oil_town',0),[]),
('d_ar2',118,36,'pistol',None,[]),('i_fragsd',186,36,'ar',None,[]),('r_sd',278,108,'ar',None,[]),
('h_aktps',336,144,'ak',('team_deathmatch',6),[]),('h_ak',508,72,'ak',None,[]),('r_tdm',500,108,None,None,[516]),('i_frag',240,72,'ar',None,[272]),('e_tps',255,36,'pistol',None,[]),
('h_rocket',135,108,None,('free_for_all',0),[176]),('q_ffa',630,36,'ar',None,[]),('r_ffa',30,108,None,None,[]),('e_shotgun',165,72,'shotgun',None,[]),('q_snipesd',305,72,'sniper',None,[]),('e_smgads',285,36,'shotgun',None,[]),
('t_aerial',24,144,None,('online_or_bots',12),[63,118]),
('d_smg',52,36,'smg',None,[]),('i_fragsd',360,36,'ar',None,[]),('h_arsd',217,36,'ar',None,[]),('c3',310,36,'ar',None,[]),
('i_fragsd',735,18,'ar',None,[]),('e_arads',372,18,None,None,[374]),('c3',574,18,'ar',None,[]),('i_frag',448,18,None,None,[452]),('h_rocket',290,54,None,None,[299])]
def at(n,a,f):
    t=0
    for s in SEG:
        if s[0]==n and s[1]==a: return t+f-a
        t+=s[2]
EXTRA=[(at('i_frag',240,242),'pin',1),(at('i_frag',240,256),'throw',1),(at('r_sd',278,352),'body',1),(at('r_ffa',30,112),'body',1),(at('r_ffa',30,44),'kill',1),(at('q_ffa',630,655),'kill',1),(at('q_snipesd',305,361),'kill',1),
(at('r_ffa',30,64),'ak',.7),(at('r_ffa',30,78),'ak',.7),(at('r_ffa',30,84),'ak',.8),(at('r_ffa',30,96),'ak',.6),(at('r_tdm',500,562),'body',1)]
