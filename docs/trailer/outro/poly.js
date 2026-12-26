// the letters as clean outlines: the edge of the old picture, made of straight lines again, and the distance to them
const fs=require('fs'),D=__dirname+'/',TW=2560,TH=1440,raw=fs.readFileSync(D+'logo.raw'),n=TW*TH;let m=new Float32Array(n);
for(let y=0;y<TH;y++)for(let x=0;x<TW;x++){const i=y*TW+x,X=x/2,Y=y/2;if((Y<325?X<857:X<833)&&x>88&&y>170)m[i]=raw[i*4+3]/255}
for(let y=180;y<250;y++)for(let x=330;x<372;x++)m[y*TW+x]=0;
for(let r=0;r<3;r++){const u=new Float32Array(n);for(let y=1;y<TH-1;y++)for(let x=1;x<TW-1;x++){const i=y*TW+x;u[i]=(m[i]*4+(m[i-1]+m[i+1]+m[i-TW]+m[i+TW])*2+m[i-TW-1]+m[i-TW+1]+m[i+TW-1]+m[i+TW+1])/16}m=u}
// marching squares: edges keyed by where they start
const next=new Map(),key=(x,y)=>x.toFixed(3)+','+y.toFixed(3),pt=new Map();
const add=(a,b)=>{const k=key(...a);pt.set(k,a);pt.set(key(...b),b);next.set(k,key(...b))};
for(let y=0;y<TH-1;y++)for(let x=0;x<TW-1;x++){const i=y*TW+x,a=m[i],b=m[i+1],c=m[i+TW+1],d=m[i+TW],k=(a>.5)|(b>.5)<<1|(c>.5)<<2|(d>.5)<<3;if(!k||k==15)continue;const f=(p,q)=>(.5-p)/(q-p),T=[x+f(a,b),y],R=[x+1,y+f(b,c)],B=[x+f(d,c),y+1],L=[x,y+f(a,d)];
 ({1:()=>add(L,T),2:()=>add(T,R),3:()=>add(L,R),4:()=>add(R,B),5:()=>{add(L,T);add(R,B)},6:()=>add(T,B),7:()=>add(L,B),8:()=>add(B,L),9:()=>add(B,T),10:()=>{add(T,R);add(B,L)},11:()=>add(B,R),12:()=>add(R,L),13:()=>add(R,T),14:()=>add(T,L)})[k]()}
const loops=[],seen=new Set();for(const k0 of next.keys()){if(seen.has(k0))continue;const l=[];let k=k0;while(k&&!seen.has(k)){seen.add(k);l.push(pt.get(k));k=next.get(k)}if(l.length>60)loops.push(l)}
const dist=(p,a,b)=>{const dx=b[0]-a[0],dy=b[1]-a[1],L=dx*dx+dy*dy;if(!L)return Math.hypot(p[0]-a[0],p[1]-a[1]);const t=Math.max(0,Math.min(1,((p[0]-a[0])*dx+(p[1]-a[1])*dy)/L));return Math.hypot(p[0]-a[0]-dx*t,p[1]-a[1]-dy*t)};
const EPS=+process.argv[2]||2.2;
function dp(l,a,b,out){let w=0,j=-1;for(let i=a+1;i<b;i++){const d=dist(l[i],l[a],l[b]);if(d>w){w=d;j=i}}if(w>EPS){dp(l,a,j,out);out.push(j);dp(l,j,b,out)}}
const polys=loops.map(l=>{ // start in a corner: the point farthest from the middle
 let cx=0,cy=0;l.forEach(p=>{cx+=p[0];cy+=p[1]});cx/=l.length;cy/=l.length;let s=0,w=0;l.forEach((p,i)=>{const d=Math.hypot(p[0]-cx,p[1]-cy);if(d>w){w=d;s=i}});l=l.slice(s).concat(l.slice(0,s));l.push(l[0]);
 let far=0;w=0;l.forEach((p,i)=>{const d=Math.hypot(p[0]-l[0][0],p[1]-l[0][1]);if(d>w){w=d;far=i}});const ix=[0];dp(l,0,far,ix);ix.push(far);dp(l,far,l.length-1,ix);ix.push(l.length-1);
 // a line through all points between two corners, then the corners are where the lines meet
 const ln=[];for(let i=0;i<ix.length-1;i++){let a=ix[i],b=ix[i+1];const cut=Math.min(5,Math.floor((b-a)/4));a+=cut;b-=cut;let mx=0,my=0,c=0;for(let j=a;j<=b;j++){mx+=l[j][0];my+=l[j][1];c++}mx/=c;my/=c;let xx=0,xy=0,yy=0;for(let j=a;j<=b;j++){const u=l[j][0]-mx,v=l[j][1]-my;xx+=u*u;xy+=u*v;yy+=v*v}let t=.5*Math.atan2(2*xy,xx-yy);if(b-a<4)t=Math.atan2(l[ix[i+1]][1]-l[ix[i]][1],l[ix[i+1]][0]-l[ix[i]][0]);
  for(const s of[0,Math.PI/2])for(const g of[0,Math.PI,-Math.PI])if(Math.abs(t-s-g)<.012||Math.abs(t+s-g)<.012)t=Math.abs(t-s-g)<.012?s+g:g-s;   // nearly level or upright: exactly so
  ln.push([mx,my,Math.cos(t),Math.sin(t)])}
 const P=[];for(let i=0;i<ln.length;i++){const A=ln[(i+ln.length-1)%ln.length],B=ln[i],old=l[ix[i]],de=A[2]*B[3]-A[3]*B[2];if(Math.abs(de)<.05){P.push(old);continue}const t=((B[0]-A[0])*B[3]-(B[1]-A[1])*B[2])/de,q=[A[0]+A[2]*t,A[1]+A[3]*t];P.push(Math.hypot(q[0]-old[0],q[1]-old[1])<12?q:old)}return P});
console.log('outlines',polys.length,'corners',polys.map(p=>p.length).join(' '));
const seg=[];polys.forEach(p=>p.forEach((a,i)=>{const b=p[(i+1)%p.length];seg.push([a[0],a[1],b[0]-a[0],b[1]-a[1]])}));
const s=new Float32Array(n).fill(-99),far=new Float32Array(n).fill(1e9);const RAD=70;
for(const[ax,ay,dx,dy]of seg){const L=dx*dx+dy*dy||1e-9,x0=Math.max(0,Math.floor(Math.min(ax,ax+dx)-RAD)),x1=Math.min(TW-1,Math.ceil(Math.max(ax,ax+dx)+RAD)),y0=Math.max(0,Math.floor(Math.min(ay,ay+dy)-RAD)),y1=Math.min(TH-1,Math.ceil(Math.max(ay,ay+dy)+RAD));for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){const u=x-ax,v=y-ay;let t=(u*dx+v*dy)/L;t=t<0?0:t>1?1:t;const a=u-dx*t,b=v-dy*t,q=a*a+b*b,i=y*TW+x;if(q<far[i])far[i]=q}}
for(let y=0;y<TH;y++){const xs=[];for(const[ax,ay,dx,dy]of seg){const y2=ay+dy;if((ay<=y)!==(y2<=y))xs.push(ax+dx*(y-ay)/dy)}xs.sort((a,b)=>a-b);let k=0;for(let x=0;x<TW;x++){while(k<xs.length&&xs[k]<=x)k++;const d=Math.min(70,Math.sqrt(far[y*TW+x]));s[y*TW+x]=k&1?d:-d}}
fs.writeFileSync(D+'sT.bin',Buffer.from(s.buffer));
