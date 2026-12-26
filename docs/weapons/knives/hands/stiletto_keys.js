// the stiletto's inspect, fourth version: the forearm rocks over and back in one flow, three quarters of the way (SWING), with a quarter of the first version's knocks (KNOCK). Times are seconds in the move
const D=__dirname+'/',C=require(D+'core.js'),Pa=require(D+'hand_path.js'),Mk=require(D+'make.js'),{fs,add,sub,mul,dot,cross,unit,Q}=C;
const H=Mk.holdOf('stiletto'),T=JSON.parse(process.env.ST || '{"shut":[0.4833,1.1667,1.85,4.0],"open":[0.8333,1.5167,2.2333,4.2667]}'),L=5,shut=T.shut,open=T.open,K=+(process.env.KNOCK||.25),SWING=+(process.env.SWING||.75),ARC=+(process.env.ARC||.5),JAB=+(process.env.JAB||.4),LEAD=+(process.env.LEAD||.10),LATE=+(process.env.LATE||.13);
const HOLD=[...H.h.fingers,...H.h.thumbs],qf=k=>Q.fromXY(unit(k.slice(0,3)),unit(k.slice(3))),e=x=>{x=Math.max(0,Math.min(1,x));return x*x*x*(10-15*x+6*x*x)};
const slerp=(a,b,u)=>{const v=Q.vec(Q.mul(b,Q.inv(a))),n=C.len(v);return n<1e-6?a:Q.mul(Q.axis(mul(v,1/n),n*u),a)},ang=(a,b)=>C.len(Q.vec(Q.mul(b,Q.inv(a))));
const BACK=[.67,-.3,.68,-.2,-.93,-.2],BACK2=[.655,-.32,.685,-.16,-.94,-.17],PALM=[.76,-.29,.58,-.22,.73,.64],PALM2=[.745,-.31,.59,-.19,.75,.63],MID=[.81,-.29,.51,-.48,.18,.86];
const L1=[.70,-.38,.6,-.16,.73,.66],L2=[.655,-.47,.58,-.12,.70,.70],L3=[.62,-.53,.58,-.12,.67,.73],L4=[.61,-.54,.58,-.17,.62,.77],HOME=[.8,-.2,.56,-.45,-.72,.5];
// [from, to, pose, through]: the turns begin before the blade shuts and are nearly over when it fires
const over=(i,lead=LEAD,late=LATE)=>[shut[i]-lead,open[i]+late];
const less=(p,m)=>{const q=slerp(qf(m),qf(p),SWING);return [...Q.rot(q,[1,0,0]),...Q.rot(q,[0,1,0])]};
const moves=[[0,.36,BACK],[...over(0),less(PALM,MID),MID],[...over(1),less(BACK2,MID),MID],[...over(2,LEAD,.02),less(PALM2,MID),MID],[2.42,2.86,L1],[2.72,3.18,L2],[3.05,3.5,L3],[3.4,3.8,L4],[3.88,4.42,HOME,MID],[4.24,4.72,HOLD]];
// poses follow each other; overlapping turns are added one on the other, so nothing stops in between
const aimQ=t=>{let q=qf(HOLD),at=q;for(const [a,b,p,m] of moves){const g=qf(p),u=e((t-a)/(b-a));let r;if(m){const M=qf(m),x=ang(at,M),y=ang(M,g),s=u*(x+y);r=s<x?Q.mul(slerp(at,M,s/x),Q.inv(at)):Q.mul(slerp(M,g,(s-x)/y),Q.inv(at));}else r=Q.mul(slerp(at,g,u),Q.inv(at));q=Q.mul(r,q);at=g;}return q};
// knocks about the axis the blade folds on: degrees
const fl=[[0,0]];for(const t of shut)fl.push([t-.07,0],[t-.015,-4*K],[t+.045,13*K],[t+.13,-1.5*K],[t+.21,0]);open.forEach((t,i)=>{const j=i===2;fl.push([t-(j?.11:.06),0],[t-.005,-(j?9:5)*K],[t+.055,(j?13:9)*K],[t+.14,-1.5*K],[t+.23,0])});fl.push([L,0]);fl.sort((a,b)=>a[0]-b[0]);
const deg=t=>{let i=0;while(i<fl.length-2&&t>fl[i+1][0])i++;const u=Math.max(0,Math.min(1,(t-fl[i][0])/(fl[i+1][0]-fl[i][0])));return fl[i][1]+(fl[i+1][1]-fl[i][1])*u*u*(3-2*u)};
const pose=t=>{const q=aimQ(t),k=Q.mul(q,H.place.q),r=Q.axis(unit(cross(Q.rot(k,[0,1,0]),Q.rot(k,[0,0,1]))),deg(t)*Math.PI/180);return Q.mul(r,q)};
// the way of the hand: few keys, and an arc through each turn, as the elbow leads
const way=[[0,0,0,0],[.16,.1,-1.3,-1.6],[.42,.6,-5.6,4.6],[.8,.3,-6.6,5.7],[1.2,.3,-6.7,5.9],[1.55,.4,-6.5,5.7],[1.95,-.6,-7,5.8],[open[2]-.1,-.6-1.3*JAB,-7.4,6.2],[open[2]+.07,-.8+2.3*JAB,-7.5,6.7],[open[2]+.27,-.7+JAB,-8,6.6],[2.62,-2.8,-9.4,6.9],[3,-6.2,-10.8,7.5],[3.4,-7,-11,7.6],[3.68,-6.1,-10.2,7.5],[3.92,-4,-8.1,6.6],[4.2,-1.8,-4.8,4.4],[4.42,-.6,-1.9,1.3],[4.6,-.1,-.4,-.7],[4.78,0,.05,-.25],[L,0,0,0]];
const wy=[1,2,3].map(i=>Pa.spline(way.map(k=>k[0]),way.map(k=>k[i]))),arc=[[0,1,[-.25,.5,-.9]],[1,1,[-.2,-.3,-.7]],[2,1,[-.1,.4,-.8]],[3,1,[0,.2,-.4]]];
const place=t=>{let p=wy.map(f=>f(t));for(const [i,k,v] of arc){const [a,b]=over(i),u=(t-a)/(b-a);if(u>0&&u<1)p=add(p,mul(v,Math.sin(Math.PI*u)**2*k*ARC))}return p};
const n=(x,d)=>{const s=String(+x.toFixed(d)).replace(/^(-?)0\./,'$1.');return s==='-0'?'0':s},steps=[];for(let i=0;i*.05<L-.2;i++)steps.push(i*.05);for(const k of fl)if(k[0]>.02&&k[0]<L-.2)steps.push(k[0]);
let ts=[...new Set(steps.map(x=>+x.toFixed(3)))].sort((a,b)=>a-b);ts=ts.filter((t,i)=>i===0||fl.some(k=>Math.abs(k[0]-t)<.0006)||(!ts.some(o=>o!==t&&Math.abs(o-t)<.024&&fl.some(k=>Math.abs(k[0]-o)<.0006))));
const aim=['0 hold',...ts.slice(1).map(t=>{const q=pose(t);return [n(t,3),...Q.rot(q,[1,0,0]).map(x=>n(x,3)),...Q.rot(q,[0,1,0]).map(x=>n(x,3))].join(' ')}),L+' hold'];
const pt=[];for(let i=0;i*.08<L-.02;i++)pt.push(i*.08);const at=[...pt.map(t=>[n(t,2),...place(t).map(x=>n(x,2))].join(' ')),L+' 0 0 0'];
const s=[[.06,'Knife_Cloth',.35]];shut.forEach((t,i)=>{s.push([t+.063,'Knife_Click',i===3?.7:.75]);if(i<3)s.push([t+.14,'Knife_Cloth',.2])});open.forEach((t,i)=>s.push([t-.014,'Knife_Click',i===2?.4:.3],[t+.045,'Knife_Snap',i===2?.95:.8]));
for(const [t,v] of [[2.42,.35],[2.86,.2],[3.42,.2],[4.44,.4]])s.push([t,'Knife_Grip',v]);s.push([3.1,'Knife_Shine',.4],[3.64,'Knife_Shine',.3]);s.sort((a,b)=>a[0]-b[0]);
const out=['move inspect '+L,'weight '+(process.env.W||'10 7.5'),'smooth','at '+at.join(' | '),'aim '+aim.join(' | '),'left 0 0 0 0 | .2 -8 -8 -20 | .58 -9 -9 -24 | 4.18 -9 -9 -24 | 4.62 -.8 -.6 -1.6 | 4.8 .3 .2 .4 | 5 0 0 0','sound '+s.map(([t,k,v])=>`${n(t,3)} ${k} ${v}`).join(' | ')];
let f=fs.readFileSync(process.argv[3]||D+'../../../../Source/Shooter/Knife/KnifeMoves.inl','utf8'),nl=f.includes('\r\n')?'\r\n':'\n',i=f.indexOf('move inspect',f.indexOf('knife stiletto'+nl)),j=f.indexOf('move slash_left',i);
f=f.slice(0,i)+out.join(nl)+nl+f.slice(j);fs.writeFileSync(process.argv[2],f);console.log('keys at',at.length,'aim',aim.length,'chars',out.join('').length);
