import os,re,sys,wave,array,subprocess,shutil
FF=r"C:\Program Files\Topaz Labs LLC\Topaz Video\ffmpeg.exe"; D="C:/Unreal Projects/Shooter - Copy 5.7/Saved/Trailer"
out=sys.argv[1] if len(sys.argv)>1 else 'cut1.mp4'
# take, first picture, length, gun, title, explosions (picture numbers of the take)
SEG=[('d_derrick',0,144,None,None,[]),('h_squadback',150,144,None,None,[]),('h_grey',64,72,None,None,[]),('e_plant',72,72,None,None,[]),
('e_boom',55,144,None,('search_and_destroy',30),[56]),('h_arsd',264,72,'ar',None,[]),('d_smg',440,72,'smg',None,[]),('d_aerial',10,108,None,('new_map_oil_town',0),[]),
('d_ar2',97,72,'pistol',None,[]),('c3',300,72,'ar',None,[]),('h_arsd',512,36,'ar',None,[521]),
('h_aktps',336,144,'ak',('team_deathmatch',6),[]),('h_ak',508,72,'ak',None,[]),('h_akfront',300,72,'akslow',None,[]),('e_frag',140,108,'ar',None,[204]),('e_tpsfront',255,36,'pistol',None,[]),
('h_rocket',0,108,None,('free_for_all',0),[12,60]),('h_rocket',135,72,None,None,[176]),('e_shotgun',165,108,'shotgun',None,[]),('h_sniper',480,72,'sniper',None,[]),('e_smgads',270,72,'shotgun',None,[]),
('t_aerial',24,144,None,('online_or_bots',12),[63,118]),
('d_smg',52,36,'smg',None,[]),('e_shotgun',290,36,'shotgun',None,[]),('h_arsd',217,36,'ar',None,[]),('h_rocket',378,36,None,None,[386]),
('d_smg',320,18,'smg',None,[]),('e_arads',372,18,None,None,[374]),('c3',574,18,'ar',None,[]),('e_frag',352,18,None,None,[359]),('h_rocket',290,54,None,None,[299])]
exec(open('override.py').read()) if os.path.exists('override.py') else None
os.makedirs('tl',exist_ok=True)
for f in os.listdir('tl'): os.remove('tl/'+f)
t=0; ev=[]; titles=[]; marks=[]
def load(p): return [float(x) for x in re.findall(r'YAVG=([\d.]+)',open(p).read())] if os.path.exists(p) else []
for n,a,c,gun,title,booms in SEG:
    for i in range(c): os.link(f'{D}/{n}/{a+i:05d}.png',f'tl/{t+i:05d}.png')
    marks.append((t,n,a,c))
    if title: titles.append((title[0],t+title[1]))
    for b in booms: ev.append((t+max(0,b-a),'boom',1.0))
    if gun:
        y=load(f'lum_{n}.txt'); last=-99; gap={'shotgun':30,'sniper':50,'ak':6,'ar':5,'smg':4}.get(gun,5)
        for i in range(a+1,a+c):
            if i<len(y) and y[i]-y[i-1]>(5 if gun not in('shotgun',) else 3) and i-last>=gap and not any(abs(i-b)<14 for b in booms): ev.append((t+i-a,gun,1.0)); last=i
        if last<0 and gun in('shotgun','sniper','akslow'): ev.append((t+{'akslow':25}.get(gun,12),gun.replace('slow',''),1.0))
    t+=c
assert t==2286,t
print('pictures',t,'sounds',len(ev)); open('marks.txt','w').write('\n'.join(f'{m[0]/60:.2f}s {m}' for m in marks))
# ---- sound effects track
SRC={'ar':['raw/SW_AR_Shot'],'ak':['raw/RifleA_Fire01','raw/RifleA_Fire02','raw/RifleA_Fire03'],'smg':['raw/SW_SMG_Shot_1'],'pistol':['raw/SW_Pistol_Shot'],'shotgun':['raw/ShotgunA_Fire01','raw/ShotgunA_Fire02'],'sniper':['raw/SW_Sniper_Shot'],
'boom':['raw/RocketLauncher_Explosion01','raw/RocketLauncher_Explosion03','raw/GrenadeLauncher_Explosion02'],'beep':['sfx/bomb_beep'],'pin':['sfx/grenade_pin'],'throw':['sfx/grenade_throw'],'deep':['sfx/impact_deep_2'],'war':['sfx/war_ambience'],'plant':['sfx/bomb_plant'],'hit':['sfx/hitmarker'],'kill':['sfx/headshot_kill'],'reload':['sfx/reload_rifle_mag'],'body':['sfx/body_impact']}
VOL={'ar':.34,'ak':.36,'smg':.30,'pistol':.34,'shotgun':.5,'sniper':.6,'boom':.75,'beep':.5,'pin':.5,'throw':.5,'deep':.6,'war':.22,'plant':.5,'hit':.4,'kill':.4,'reload':.4,'body':.6}
ev+=[(0,'war',1),(330,'war',0.0),(372,'beep',.8),(396,'beep',.9),(414,'beep',1),(432,'deep',1)]
ev+=[(e[0],e[1],e[2]) for e in globals().get('EXTRA',[])]
os.makedirs('wv',exist_ok=True); snd={}
for k,l in SRC.items():
    snd[k]=[]
    for p in l:
        o='wv/'+os.path.basename(p)+'.wav'
        if not os.path.exists(o): subprocess.run([FF,'-y','-v','error','-i',f'audio/{p}.wav','-ar','48000','-ac','2','-af','silenceremove=start_periods=1:start_threshold=-45dB' if k!='war' else 'anull','-c:a','pcm_s16le',o],check=True)
        w=wave.open(o); d=array.array('h',w.readframes(w.getnframes())); m=max(1,max(abs(x) for x in d)); snd[k].append((d,30000/m))
N=44*48000*2; mix=array.array('f',bytes(4*N)); cnt={}
for f,k,v in sorted(ev):
    if v<=0: continue
    cnt[k]=cnt.get(k,-1)+1; d,g=snd[k][cnt[k]%len(snd[k])]; g*=VOL[k]*v; s=f*800*2; L=min(len(d),N-s)
    if k=='war': L=min(L,432*800*2)
    if s+L>2286*1600 and k not in('deep',): L=max(0,2286*1600-s)
    F=min(L,9600)
    for i in range(L): mix[s+i]+=d[i]*g*(1 if i<L-F else (L-i)/F)
w=wave.open('sfx_mix.wav','wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
w.writeframes(array.array('h',[int(32767*(x/32767)/(1+abs(x/32767)**3)**(1/3)) for x in mix]).tobytes()); w.close()
# ---- picture
inp=['-framerate','60','-i','tl/%05d.png']; fc="[0:v]format=gbrp,curves=all='0/0 0.12/0.155 0.3/0.375 0.55/0.63 0.8/0.86 1/1',vibrance=intensity=0.18,fade=in:0:24,tpad=stop_duration=6:color=black,format=gbrp[v0];"; last='v0'; i=1
for n,s in titles:
    inp+=['-framerate','60','-i',f'titles/{n}/%04d.png']; fc+=f"[{i}:v]setpts=PTS+{s}/60/TB[t{i}];[{last}][t{i}]overlay=eof_action=pass:format=gbrp[v{i}];"; last=f'v{i}'; i+=1
inp+=['-loop','1','-framerate','60','-t','5.6','-i','titles/endcard_bg.png','-framerate','60','-i','titles/endcard/%04d.png']
fc+=f"[{i}:v]format=rgba,fade=in:0:10:alpha=1,setpts=PTS+2304/60/TB[bg];[{last}][bg]overlay=eof_action=pass:format=gbrp[vb];[{i+1}:v]tpad=stop_mode=clone:stop_duration=1,setpts=PTS+2304/60/TB[ec];[vb][ec]overlay=eof_action=pass:format=gbrp,fade=out:2610:30,scale=out_color_matrix=bt709:out_range=tv,format=yuv420p[v];"
a=i+2; inp+=['-i','audio/music_bed.wav','-i','sfx_mix.wav']
fc+=f"[{a+1}:a]asplit[s1][s2];[{a}:a][s1]sidechaincompress=threshold=0.08:ratio=2.5:attack=5:release=180[m];[m][s2]amix=inputs=2:normalize=0,volume='if(lt(t,7.15),0.8,1)':eval=frame,volume=-2.3dB,aresample=192000,alimiter=limit=0.8:attack=2:release=60:level=0,aresample=48000[a]"
subprocess.run([FF,'-y','-v','error','-stats',*inp,'-filter_complex',fc,'-map','[v]','-map','[a]','-t','44','-r','60','-c:v','h264_nvenc','-preset','p7','-tune','hq','-rc','vbr','-cq','15','-b:v','28M','-maxrate','45M','-bufsize','60M','-profile:v','high','-g','60','-bf','2','-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709','-c:a','aac','-b:a','320k','-movflags','+faststart',out],check=True)
