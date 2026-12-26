// parts.js: any gun with any set of attachments, put together from the engine's dump of the bare gun, our own models and the pack's, by the same sums as make_attachments.py
'use strict';
const fs=require('fs'),M=require('./hand_pose.js'),R=__dirname+'/../../';
const src=fs.readFileSync(R+'docs/weapons/attachments.js','utf8'),TAB=JSON.parse(src.slice(src.indexOf('module.exports =')+16).trim().replace(/;$/,'')),OWN=JSON.parse(fs.readFileSync(R+'docs/weapons/own_models.json')).models,PACK=JSON.parse(fs.readFileSync(R+'Saved/Grips/mods.json'));
const C=Math.SQRT1_2,AX={up:[[1,0,0],[0,1,0],[0,0,1]],turn:[[-1,0,0],[0,-1,0],[0,0,1]],down:[[-1,0,0],[0,1,0],[0,0,-1]],left:[[0,0,-1],[0,1,0],[1,0,0]],right:[[0,0,1],[0,1,0],[-1,0,0]],flat:[[0,0,1],[0,1,0],[-1,0,0]],tilt:[[C,0,C],[0,1,0],[-C,0,C]]};
const put=(way,at,s=1)=>p=>[0,1,2].map(k=>at[k]+s*(AX[way][0][k]*p[0]+AX[way][1][k]*p[1]+AX[way][2][k]*p[2]));
function mesh(n){ if(n.startsWith('UA_')){const g=OWN[n],T=[];if(!g)throw 'no '+n;const v=i=>g.v.slice(3*i,3*i+3);for(const f of g.f){const a=Array.isArray(f)?f:f.v||f.i;const c=a.slice(1);for(let i=1;i+1<c.length;i++)T.push([...v(c[0]),...v(c[i]),...v(c[i+1])]);}return T;}
 const a=n.split('/'),k=Object.keys(PACK).find(q=>q===a[0]+'_SM_Wep_Mod_'+a[a.length-1]);if(!k)throw 'no pack '+n;const P=PACK[k],T=[];for(let i=0;i<P.length;i+=3)T.push([...P[i],...P[i+1],...P[i+2]]);return T; }
const SETS=TAB.sets,fitsOf=m=>m.fits.flatMap(f=>SETS[f]||[f]);
function place(gun,item){ const m=TAB.guns[gun].mounts.find(m=>fitsOf(m).includes(item));if(!m)return null;const it=TAB.items[item],[x,y,z,k]=(m.tweak||{})[item]||[0,0,0,1],on=put(m.dir||'up',m.at,m.size),out=[];
 const tri=(T,f)=>T.map(t=>[0,3,6].flatMap(i=>f(t.slice(i,i+3))));
 for(const p of it.pieces){if(p.length>3&&p[3]==='front')continue;const own=put(p[1],p[2]);out.push({name:item,slot:m.slot,T:tri(mesh(p[0]),q=>on(own(q).map((c,i)=>k*c+k*[x,y,z][i])))});}
 for(const b of m.base||[])out.push({name:item+' base',slot:m.slot,T:tri(mesh(b[0]),put(b[1],b[2],b[3]))});return{mount:m,parts:out}; }
// the bare gun, or the gun with the grip (its bones: the arms of that hold), and the items on it
function assemble(gun,items){ const grip=items.find(i=>TAB.items[i].slot==='Grip'&&(TAB.items[i].hold||TAB.items[i].own));const file=R+'Saved/Grips/'+gun+(grip?'@DA_'+grip:'')+'.txt',g=M.readGrip(fs.existsSync(file)?file:R+'Saved/Grips/'+gun+'.txt');
 g.parts[0].slot='Gun';loose(gun,g);for(const p of g.parts.slice(1))p.slot='Part';const s=SCALE[gun]||1;
 for(const i of items){if(i===grip)continue;const p=place(gun,i);if(!p)throw gun+' takes no '+i;if(p.mount.replaces)g.parts=g.parts.filter(q=>!p.mount.replaces.includes(q.name));if(p.mount.hides&&CUT[gun]!==undefined)g.parts[0].T=g.parts[0].T.filter(t=>Math.max(t[1],t[4],t[7])>CUT[gun]*s);for(const q of p.parts){q.T=q.T.map(t=>t.map(c=>c*s));g.parts.push(q);}}return g; }
// the SMG's sling: cloth on physics, it swings about the hand
const loose=(gun,g)=>{if(gun==='BP_SMG')g.parts[0].T=g.parts[0].T.filter(t=>!(Math.min(t[1],t[4],t[7])>12.6&&Math.max(t[2],t[5],t[8])<6.2));};
const SCALE={},CUT={BP_SniperRifle:-9.6};
module.exports={loose,assemble,place,TAB,SETS,fitsOf,SCALE};
if(require.main===module){ const bb=T=>{const a=[9e9,9e9,9e9],b=[-9e9,-9e9,-9e9];for(const t of T)for(let i=0;i<9;i++){a[i%3]=Math.min(a[i%3],t[i]);b[i%3]=Math.max(b[i%3],t[i]);}return[a,b].map(q=>q.map(x=>x.toFixed(2)).join(' ')).join(' .. ')};
 console.log(Object.keys(OWN.UA_Laser_Green),JSON.stringify(OWN.UA_Laser_Green.f).slice(0,120));
 for(const [g,i] of [['BP_AK','Grip_Broom'],['BP_AssualtRifle','ForeGrip_01'],['BP_LMG','ForeGrip_01'],['BP_SMG','Grip_Stub'],['BP_shotgun','Grip_Stop']]){const d=M.readGrip(R+'Saved/Grips/'+g+'@DA_'+i+'.txt');console.log(g,i);for(const p of place(g,i).parts)console.log('  mine',p.T.length,bb(p.T));for(const p of d.parts.slice(1))console.log('  dump',p.T.length,bb(p.T));} }
