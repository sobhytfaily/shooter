const{fs,V,Q,F,J,L,load,toGun,near,grid,bend}=require('./lib.js');
const TH=[[1.09,1.0,.86],[1.08,1.02,.92],[1.05,.98,.9],[.95,.89,.84]];const out={};let rep0;
for(const g of process.argv.slice(2)){const G=load(g),H=G.B.hand_r;const T=grid(G.T,[-7,-7,-11],[7,12,6]);
 // the grip is a block: its right and left side, front and back at every height; a point in it is inside
 const box=[];for(let k=0;k<48;++k){const z=-9+k*.25;let a=[99,-99,99,-99];const s=grid(T,[-3,-7,z-.15],[3,12,z+.15]);for(const t of s)for(let i=0;i<3;++i){const p=t[i],q=t[(i+1)%3];for(let u=0;u<=1;u+=.25){const m=V.a(V.m(p,1-u),V.m(q,u));if(Math.abs(m[2]-z)<.3&&m[1]>-6){a[0]=Math.min(a[0],m[0]);a[1]=Math.max(a[1],m[0]);a[2]=Math.min(a[2],m[1]);a[3]=Math.max(a[3],m[1])}}}box.push(a)}
 let base=box[24][3],guard=9;for(let k=20;k<48;++k){if(box[k][1]>box[k][0]&&box[k][3]<base+.8&&box[k][3]>base-1.5)base=Math.max(base,box[k][3]);if(k<46&&box[k][3]>base+1.2){guard=-9+k*.25;break}}guard={w_BP_GranadeLuncher:1.5,h_BP_SMG:.5,w_BP_Glock:1,w_BP_SniperRifle:2.3,w_BP_Pistol:2,w_BP_RocketLuncher:2.25,w_BP_DesertEagle:2}[g]??9;const H0=H.p;rep0=`guard from ${guard}, front ${base.toFixed(1)}; `;
 // field of distances, 2.5 mm, worked out where it is asked for
 const E=.25,mem=new Map(),cell=(i,j,k)=>{const key=i*1e6+j*1e3+k;let v=mem.get(key);if(v===undefined){const p=[i*E-9,j*E-8,k*E-12];v=6;for(const t of T){const d=near(p,t);if(d<v)v=d}
   const b=box[Math.round((p[2]+9)/.25)];
   if(b&&b[1]>b[0]&&p[0]>b[0]&&p[0]<b[1]&&p[1]>b[2]&&p[1]<b[3]){let c=0,c2=0;for(const t of T){const[a,q,r]=t;const f=(u,v,w)=>(v[1]-u[1])*(p[2]-u[2])-(v[2]-u[2])*(p[1]-u[1]);const A=f(a,q),B=f(q,r),C=f(r,a);if((A>0&&B>0&&C>0)||(A<0&&B<0&&C<0)){const s=A+B+C,x=(B*a[0]+C*q[0]+A*r[0])/s;x>p[0]?c++:c2++}}if(c%2||c2%2)v=-v}
   mem.set(key,v)}return v};
 const D=p=>{const x=(p[0]+9)/E,y=(p[1]+8)/E,z=(p[2]+12)/E,i=Math.floor(x),j=Math.floor(y),k=Math.floor(z),a=x-i,b=y-j,c=z-k;let s=0;for(let n=0;n<8;++n)s+=cell(i+(n&1),j+(n>>1&1),k+(n>>2))*((n&1)?a:1-a)*((n>>1&1)?b:1-b)*((n>>2)?c:1-c);return s};
 // the thumb pressed on: degrees about its root, towards the middle of what is held, until it lies on the gun
 const thumb=(mv,res)=>{const t=[1,2,3].map(j=>V.a(G.B['thumb_0'+j+'_r'].p,mv));const m2=toGun(H,bend(1,res[0],res[0][3])[1]);const mid=V.m(V.a(m2,t[1]),.5),ax=V.n(V.x(V.n(V.s(t[2],t[0])),V.s(t[2],mid)));const e3=V.a(t[2],V.m(V.n(V.s(t[2],t[1])),1.5));const gap=d=>{const q=Q.ax(ax,-d);let m=9;const r=v=>V.a(t[0],Q.r(q,V.s(v,t[0])));const A=r(t[1]),B=r(t[2]),C=r(e3);for(let u=0;u<=1.001;u+=.25)m=Math.min(m,D(V.a(V.m(A,1-u),V.m(B,u)))-1.15,D(V.a(V.m(B,1-u),V.m(C,u)))-1.05);return m};let d=0;if(gap(0)<0)while(d>-25&&gap(d)<-.03)d-=.5;else while(d<35&&gap(d+.5)>-.03)d+=.5;return[d,gap(0).toFixed(2),gap(d).toFixed(2)]};
 const seg=(a,b,c,d)=>{let m=9;for(let u=0;u<=1.001;u+=.2)for(let v=0;v<=1.001;v+=.2)m=Math.min(m,V.l(V.s(V.a(V.m(a,1-u),V.m(b,u)),V.a(V.m(c,1-v),V.m(d,v)))));return m};
 if(base<-50)base=99;for(const DN of(process.env.DOWN||'0 .4 .8 1.2').split(' ').map(Number))for(const DX of(process.env.LEFT||'0 .4 .8').split(' ').map(Number))for(const DY of[0,.5,1]){const mv=V.a(V.m([0,-.33,-.944],DN),[DX,DY,0]);H.p=V.a(H0,mv);const res=[];let total=0;
 // the palm must not go into the gun
 {const w=H.p;for(let f=0;f<4;++f){const k=toGun(H,J[f][0]);for(const u of[.45,.65,.85,1]){const e=D(V.a(V.m(w,1-u),V.m(k,u)))-1.15;if(e<0)total+=e*e*25}}
  const a=V.a(G.B.thumb_01_r.p,mv),b=V.a(G.B.thumb_02_r.p,mv);for(const u of[0,.3,.6]){const e=D(V.a(V.m(a,1-u),V.m(b,u)))-1.1;if(e<0)total+=e*e*25}}
 const palm=total;let prev=null;const rep=[];
 // the first finger as it is: it lies beside the trigger in a look, so nobody but the middle finger's guard matters
 for(const f of[1,2,3]){
  const at=p=>bend(f,p,p[3]).map(v=>toGun(H,v));
  const cost=p=>{const P=at(p);let c=0;for(let j=0;j<3;++j)for(let u=j?0.2:.55;u<=1.001;u+=.2){const e=D(V.a(V.m(P[j],1-u),V.m(P[j+1],u)))-TH[f][j];c+=e<0?e*e*40:(j==0?.25:j==1?1:2.2)*Math.min(e*e,4)}
   if(prev)for(let i=0;i<3;++i)for(let j=0;j<3;++j){if(!i&&!j)continue;const e=seg(prev[i],prev[i+1],P[j],P[j+1])-TH[f-1][i]-TH[f][j]+.12;if(e<0)c+=e*e*30}
   if(prev){const e=V.l(V.s(P[3],prev[3]))-TH[f-1][2]-TH[f][2];if(e>.25)c+=(e-.25)**2*2}
   for(const j of[2,3]){const e=P[j][2]-(guard-TH[f][1]*.9);if(e>0)c+=e*e*12}
   for(const[k,a,b]of[[0,-6,88],[1,8,105],[2,6,68]]){if(p[k]<a)c+=(a-p[k])**2*.05;if(p[k]>b)c+=(p[k]-b)**2*.05}
   {const e=P[3][1]-(base-.4);if(e>0)c+=e*e*1.2;const y=P[3][1]-(base-1.2);if(y>0&&f<3)c+=y*y*.35;const x=1.6-P[3][0];if(x>0&&f<3)c+=x*x*1.5}
   c+=((p[2]-.6*p[1])/30)**2*.35+(p[3]/14)**2*.4+Math.max(Math.abs(p[3])-20,0)**2*.05;return c};
  let best=null;for(const a of[25,45,65])for(const b of[30,60,90])for(const d of[-24,-12,0]){let p=[a,b,b*.6,d],c=cost(p),st=[12,12,10,5];while(st[0]>.4){let ok=false;for(let k=0;k<4;++k)for(const s of[1,-1]){const q=p.slice();q[k]+=s*st[k];const e=cost(q);if(e<c-1e-6){p=q;c=e;ok=true}}if(!ok)st=st.map(x=>x*.55)}if(!best||c<best.c)best={p,c}}
  const P=at(best.p);prev=P;res.push(best.p);total+=best.c;
  const gap=[1,2].map(j=>{let m=9;for(let u=.2;u<=1.001;u+=.2)m=Math.min(m,D(V.a(V.m(P[j],1-u),V.m(P[j+1],u)))-TH[f][j]);return m.toFixed(2)});
  rep.push(`${F[f]} ${best.p.map(x=>x.toFixed(0)).join(' ')} cost ${best.c.toFixed(2)} gaps ${gap} tip ${P[3].map(x=>x.toFixed(1))}`)}
 if(!out[g]||total+DN*1.4+DX*.2+DY*.3<out[g].t)out[g]={t:total+DN*1.4+DX*.2+DY*.3,DN,DX,DY,res,rep,palm,th:thumb(mv,res)};}{const o=out[g];console.log(`${g} down ${o.DN} left ${o.DX} ahead ${o.DY} total ${o.t.toFixed(2)} palm ${o.palm.toFixed(2)} thumb ${o.th}\n  `+o.rep.join('\n  '))}}
fs.writeFileSync(__dirname+'/fit_'+process.pid+'.json',JSON.stringify(out));
