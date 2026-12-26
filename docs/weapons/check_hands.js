// check.js <dir of fits> [out.json] [guns...]: does every hand lie on its gun, and does nothing go through anything, with everything that can be on it?
// A hold belongs to a gun and its grip (and to "+Side" where there is one of its own). Distances to several parts are the least of the single ones, so an item that is free alone is free in every pair.
'use strict';
const fs=require('fs'),M=require('./hand_pose.js'),P=require('./grip_parts.js'),{add,sub,mul,dot,qrot,qmul,unit}=M;
const NEAR=.3,DEEP=.15,ALONG=[[0,.55],[0,1],[1,.5],[1,1],[2,.5],[2,.85]];
function hand(side,grip,fit){ const H=M.makeSide(side,grip),b=fit.bones['hand_'+side];if(!b)return null;const at=M.handAt(H,b),ang=fit.angles[side==='r'?0:1],B=H.F.map((F,i)=>M.bend(F,ang[i])),pts=[];
 // every point of the glove but the sleeve: which part of the hand it is, whether it is the side that touches
 for(const v of H.verts){let b=0,w=0;for(const [q,x] of v.w)if(x>w){w=x;b=q;}if(b<1)continue;if(b===1){if(v.f[0]<.4)continue;pts.push({p:M.place(H,at,v.p),of:'palm',belly:v.f[2]>.8&&v.f[0]<9.4});continue;}
  if(w<.55)continue;const i=Math.floor((b-2)/3),k=(b-2)%3,F=H.F[i],q=sub(v.p,F.J[k]);pts.push({p:add(M.place(H,at,B[i].P[k]),qrot(qmul(at.q,B[i].Q[k]),q)),of:F.name,k,belly:dot(v.n,F.V[k])<-.3});}
 const T=B[4].P.map(p=>M.place(H,at,p)),R=k=>M.HAND.radius?M.HAND.radius[4][k]:[.99,.95,.88,.80][k]*1.22,line=ALONG.map(([k,f])=>({p:add(T[k],mul(sub(T[k+1],T[k]),f)),r:R(k)+(R(k+1)-R(k))*f}));
 const e=grip.bones['lowerarm_'+side].p,d=qrot(M.qinv(at.q),unit(sub(at.p,e))),ax=x=>unit(sub(H.spot(x),H.spot([0,0,0]))),F0=ax([1,0,0]),A0=ax([0,1,0]),N0=ax([0,0,1]);
 return{pts,line,mid:M.place(H,at,H.spot([6,0,1.5])),wrist:[Math.atan2(dot(d,N0),dot(d,F0)),Math.atan2(dot(d,A0),dot(d,F0))].map(x=>x*180/Math.PI)}; }
const fieldAt=(T,mid,band=3.4)=>M.field([{T}],mid.map(x=>x-13),mid.map(x=>x+13),.25,band);
const near=(T,mid)=>T.some(t=>[0,1,2].every(k=>Math.min(t[k],t[k+3],t[k+6])<mid[k]+12&&Math.max(t[k],t[k+3],t[k+6])>mid[k]-12));
function touch(h,Ds){ const D=p=>{let m=3.4;for(const f of Ds)m=Math.min(m,f(p));return m;},o={palm:9,thumb0:9,thumb:9,index:9,middle:9,ring:9,pinky:9},n=[0,0];
 for(const v of h.pts){v.d=D(v.p);const x=Math.max(0,v.d);if(v.of==='palm'){if(v.belly)o.palm=Math.min(o.palm,x);}else{o[v.of]=Math.min(o[v.of],x);if(v.of==='thumb'&&v.k===0)o.thumb0=Math.min(o.thumb0,x);}if(v.belly){n[1]++;if(v.d<.35)n[0]++;}}
 o.line=h.line.map(q=>Math.max(0,D(q.p)-q.r));o.on=100*n[0]/n[1];return o; }
const deepest=(h,f)=>{let m=0,w='';for(const v of h.pts){const d=f(v.p);if(d<m){m=d;w=v.of;}}return[-m,w];};
module.exports={hand,fieldAt,touch,deepest,near};
if(require.main===module){ const [dir,out,...guns]=process.argv.slice(2),rows=[],T=P.TAB;let cases=0,bad=0;const f1=x=>x.toFixed(1);
 for(const gun of guns.length?guns:Object.keys(T.guns)){ const mounts=T.guns[gun].mounts,of=s=>mounts.filter(m=>m.slot===s).flatMap(P.fitsOf),grips=[null,...of('Grip').filter(i=>T.items[i].hold||T.items[i].own)],items=['Side','Magazine','Bipod','Stock','Muzzle'].flatMap(of).filter(i=>T.items[i].pieces.length);
  for(const g of grips) for(const side of g?['l']:['l','r']) for(const plus of ['','+Side']){ const kind=gun+(g?'@DA_'+g:'')+(plus),file=dir+'/'+kind+'.json';if(!fs.existsSync(file))continue;const all=JSON.parse(fs.readFileSync(file)),fit=all[kind]||all[Object.keys(all)[0]];
   const twin=!plus&&fs.existsSync(dir+'/'+gun+(g?'@DA_'+g:'')+'+Side.json');const base=P.assemble(gun,g?[g]:[]),h=hand(side,base,fit);if(!h)continue;
   const Ds=base.parts.filter(p=>near(p.T,h.mid)).map(p=>({name:p.name,f:fieldAt(p.T,h.mid)}));
   let more=[];if(['BP_Pistol','BP_Glock','BP_SMG'].includes(gun)&&!g&&side==='l'){const r=M.makeSide('r',base),hr=fit.bones.hand_r;if(hr){const V=M.posed(r,M.handAt(r,hr),fit.angles[0],base.bones.lowerarm_r.p);more=[{name:'the other hand',f:fieldAt(M.HAND.T.map(t=>t.flatMap(i=>V[i][0])),h.mid)}];}}
   const o=touch(h,[...Ds,...more].map(q=>q.f)),fail=[];cases++;
   const fingers=['index','middle','ring','pinky'].filter(n=>o[n]<=NEAR).length;
   if(Math.min(o.palm)>NEAR&&o.thumb0>NEAR)fail.push('palm and thumb base off');if(side==='l'&&(o.thumb0>NEAR||Math.max(...o.line.slice(0,4))>1.2))fail.push('thumb base off '+f1(o.thumb0)+', line '+o.line.map(f1).join(' '));if(o.palm>NEAR)fail.push('palm off '+f1(o.palm));if(fingers<3)fail.push('only '+fingers+' fingers on');if(o.thumb>NEAR)fail.push('thumb off '+f1(o.thumb));
   for(const q of Ds){const [d,w]=deepest(h,q.f);if(d>DEEP)fail.push(w+' '+f1(d)+' in '+q.name);}
   if(Math.hypot(...h.wrist)>28)fail.push('wrist '+h.wrist.map(x=>x.toFixed(0)).join('/'));
   for(const it of items){const slot=T.items[it].slot;if(plus&&slot!=='Side'&&slot!=='Magazine'&&slot!=='Bipod')continue;if(slot==='Side'&&twin&&side==='l')continue;cases++;const parts=P.place(gun,it).parts,TT=parts.flatMap(p=>p.T);if(!near(TT,h.mid))continue;const [d,w]=deepest(h,fieldAt(TT,h.mid,1.3));if(d>DEEP)fail.push(w+' '+f1(d)+' in '+it);}
   rows.push({kind,side,...o,wrist:h.wrist,fail});if(fail.length)bad++;
   console.log(`${(kind.replace('BP_','').replace('DA_','')+' '+side).padEnd(32)} palm ${f1(o.palm)} on ${o.on.toFixed(0).padStart(2)}% thumb ${f1(o.thumb0)}/${f1(o.thumb)} [${o.line.map(f1).join(' ')}] fingers ${['index','middle','ring','pinky'].map(n=>f1(o[n])).join(' ')} wrist ${h.wrist.map(x=>x.toFixed(0)).join('/')}${fail.length?'  FAIL '+fail.join('; '):'  ok'}`); } }
 console.log(cases+' cases, holds with a fault: '+bad+' of '+rows.length);if(out)fs.writeFileSync(out,JSON.stringify(rows)); }
