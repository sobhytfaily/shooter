const fs=require('fs');const P=require('path').join(__dirname,'../../../Saved/');
const V={a:(p,q)=>[p[0]+q[0],p[1]+q[1],p[2]+q[2]],s:(p,q)=>[p[0]-q[0],p[1]-q[1],p[2]-q[2]],m:(p,k)=>[p[0]*k,p[1]*k,p[2]*k],d:(p,q)=>p[0]*q[0]+p[1]*q[1]+p[2]*q[2],x:(p,q)=>[p[1]*q[2]-p[2]*q[1],p[2]*q[0]-p[0]*q[2],p[0]*q[1]-p[1]*q[0]],l:p=>Math.hypot(...p),n:p=>{const l=Math.hypot(...p)||1;return[p[0]/l,p[1]/l,p[2]/l]}};
const Q={r:(q,v)=>{const u=[q[0],q[1],q[2]],t=V.m(V.x(u,v),2);return V.a(V.a(v,V.m(t,q[3])),V.x(u,t))},c:q=>[-q[0],-q[1],-q[2],q[3]],ax:(a,deg)=>{const h=deg*Math.PI/360,s=Math.sin(h);return[a[0]*s,a[1]*s,a[2]*s,Math.cos(h)]},m:(a,b)=>[a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]]};
const F=['index','middle','ring','pinky','thumb'];
// rest pose of the arms
const R={};for(const l of fs.readFileSync(P+'Playtest/hp.txt','utf8').split('\n')){const w=l.split(' ');if(w[0]=='M')R[w[2]]={p:w.slice(4,7).map(Number),q:w.slice(7,11).map(Number)}}
const W=R.hand_r.p,fx=V.n(V.s(R.middle_01_r.p,W)),yy=V.s(R.index_01_r.p,R.pinky_01_r.p),fz=V.n(V.x(fx,yy)),fy=V.x(fz,fx);
const inF=v=>[V.d(v,fx),V.d(v,fy),V.d(v,fz)];           // hand frame: fingers, thumb side, out of the palm (right hand)
const inH=v=>Q.r(Q.c(R.hand_r.q),v);                     // component -> hand bone
const J=F.map(f=>[1,2,3].map(j=>inF(V.s(R[f+'_0'+j+'_r'].p,W))));
const L=F.map((f,i)=>[V.l(V.s(J[i][1],J[i][0])),V.l(V.s(J[i][2],J[i][1])),i==4?2.2:1.55]);
// the skeleton's hand frame axes in the hand bone's axes
const HX=inH(fx),HY=inH(fy),HZ=inH(fz);
const toH=v=>V.a(V.a(V.m(HX,v[0]),V.m(HY,v[1])),V.m(HZ,v[2]));
function load(g){const T=[],B={};let C=null;for(const l of fs.readFileSync(P+'Grips/'+g+'.txt','utf8').split('\n')){if(l[0]=='T'){const n=l.split(' ');T.push([[+n[1],+n[2],+n[3]],[+n[4],+n[5],+n[6]],[+n[7],+n[8],+n[9]]])}else if(l[0]=='B'){const w=l.split(' ');B[w[1]]={p:w.slice(3,6).map(Number),q:w.slice(6,10).map(Number)}}else if(l[0]=='C')C=l.split(' ').slice(1).map(Number)}return{T,B,C}}
// finger f (0..3) as four points in the hand frame: curls in degrees, fan in degrees about the palm's normal
function bend(f,c,fan){const p=[J[f][0],J[f][1],J[f][2],null];p[3]=V.a(p[2],V.m(V.n(V.s(p[2],p[1])),L[f][2]));const ax=V.n(V.x(V.n(V.s(p[1],p[0])),[0,0,1]));let q=p.slice(),sum=0;const out=[p[0]];for(let j=0;j<3;++j){sum+=c[j];out.push(V.a(out[j],Q.r(Q.ax(ax,sum),V.s(p[j+1],p[j]))))}const fq=Q.ax([0,0,1],fan);return out.map(v=>V.a(p[0],Q.r(fq,V.s(v,p[0]))))}
const toGun=(H,v)=>V.a(H.p,Q.r(H.q,toH(v)));
// nearest distance from a point to a triangle
function near(p,t){const[a,b,c]=t,ab=V.s(b,a),ac=V.s(c,a),ap=V.s(p,a),d1=V.d(ab,ap),d2=V.d(ac,ap);if(d1<=0&&d2<=0)return V.l(ap);const bp=V.s(p,b),d3=V.d(ab,bp),d4=V.d(ac,bp);if(d3>=0&&d4<=d3)return V.l(bp);const vc=d1*d4-d3*d2;if(vc<=0&&d1>=0&&d3<=0)return V.l(V.s(ap,V.m(ab,d1/(d1-d3))));const cp=V.s(p,c),d5=V.d(ab,cp),d6=V.d(ac,cp);if(d6>=0&&d5<=d6)return V.l(cp);const vb=d5*d2-d1*d6;if(vb<=0&&d2>=0&&d6<=0)return V.l(V.s(ap,V.m(ac,d2/(d2-d6))));const va=d3*d6-d5*d4;if(va<=0&&d4-d3>=0&&d5-d6>=0){const w=(d4-d3)/((d4-d3)+(d5-d6));return V.l(V.s(p,V.a(b,V.m(V.s(c,b),w))))}const n=V.n(V.x(ab,ac));return Math.abs(V.d(ap,n))}
// inside: odd crossings along +X and along -X
function grid(T,lo,hi){return T.filter(t=>{for(let k=0;k<3;++k){if(Math.min(t[0][k],t[1][k],t[2][k])>hi[k]||Math.max(t[0][k],t[1][k],t[2][k])<lo[k])return false}return true})}
module.exports={fs,P,V,Q,F,J,L,load,bend,toGun,near,grid,toH};
