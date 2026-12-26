// outro.js from to scale out.mp4|dir : the end card of the trailer, picture by picture, on the processor only
const fs=require('fs'),cp=require('child_process'),D=__dirname+'/';
const [,,A0,A1,R0,OUT,ONLY]=process.argv,R=+R0||1,W=Math.round(2560*R),H=Math.round(1440*R),FF='C:/Program Files/Topaz Labs LLC/Topaz Video/ffmpeg.exe';
const TW=2560,TH=1440,raw=fs.readFileSync(D+'logo.raw'),txt=fs.readFileSync(D+'text.raw');
const cl=(x,a=0,b=1)=>x<a?a:x>b?b:x,ss=(a,b,x)=>{x=cl((x-a)/(b-a));return x*x*(3-2*x)},mix=(a,b,t)=>a+(b-a)*t,ex=(f,t)=>f<0?0:Math.exp(-f/t);
const out3=x=>1-Math.pow(1-cl(x),3),expo=x=>x>=1?1:x<=0?0:1-Math.pow(2,-10*x);
function rng(s){return()=>{s|=0;s=s+0x6D2B79F5|0;let t=Math.imul(s^s>>>15,1|s);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296}}
// ---- the logo: letters and emblem as distance fields (in texture pixels, two to a unit)
const isText=(x,y)=>{x/=2;y/=2;return y<325?x<857:x<833};
const n=TW*TH,mT=new Float32Array(n),mE=new Float32Array(n);
for(let y=0;y<TH;y++)for(let x=0;x<TW;x++){const i=y*TW+x,a=raw[i*4+3]/255;if(isText(x,y)){if(x>88&&y>170)mT[i]=a}else mE[i]=a}
for(let y=180;y<250;y++)for(let x=330;x<372;x++)mT[y*TW+x]=0;   // a crumb beside the U
function edt(f,w,h){const g=new Float32Array(f.length),N=Math.max(w,h),v=new Int32Array(N),z=new Float64Array(N+1),d=new Float64Array(N),q=new Float64Array(N);
 const one=(len)=>{let k=0;v[0]=0;z[0]=-1e20;z[1]=1e20;for(let i=1;i<len;i++){let s;for(;;){const p=v[k];s=((q[i]+i*i)-(q[p]+p*p))/(2*i-2*p);if(s<=z[k])k--;else break}k++;v[k]=i;z[k]=s;z[k+1]=1e20}k=0;for(let i=0;i<len;i++){while(z[k+1]<i)k++;const p=v[k];d[i]=(i-p)*(i-p)+q[p]}};
 for(let x=0;x<w;x++){for(let y=0;y<h;y++)q[y]=f[y*w+x];one(h);for(let y=0;y<h;y++)g[y*w+x]=d[y]}
 for(let y=0;y<h;y++){for(let x=0;x<w;x++)q[x]=g[y*w+x];one(w);for(let x=0;x<w;x++)g[y*w+x]=Math.sqrt(d[x])}return g}
function sdf(m){const a=new Float32Array(n),b=new Float32Array(n);for(let i=0;i<n;i++){const v=m[i];a[i]=v>.5?1e10:v>0?(.5-v)*(.5-v):0;b[i]=v>.5?(v<1?(v-.5)*(v-.5):0):1e10;if(v<=0)b[i]=1e10;if(v>=1)b[i]=0}
 const i1=edt(a,TW,TH),o1=edt(b,TW,TH),s=new Float32Array(n);for(let i=0;i<n;i++)s[i]=(mT===m||1)?(m[i]>=.5?i1[i]:-o1[i]):0;
 // a little softer, so the bevels do not show the pixels of the old picture
 let t=s;for(let r=0;r<2;r++){const u=new Float32Array(n);for(let y=1;y<TH-1;y++)for(let x=1;x<TW-1;x++){const i=y*TW+x;u[i]=(t[i]*4+(t[i-1]+t[i+1]+t[i-TW]+t[i+TW])*2+t[i-TW-1]+t[i-TW+1]+t[i+TW-1]+t[i+TW+1])/16}for(let i=0;i<TW;i++){u[i]=t[i];u[n-1-i]=t[n-1-i]}for(let y=0;y<TH;y++){u[y*TW]=t[y*TW];u[y*TW+TW-1]=t[y*TW+TW-1]}t=u}return t}
const cacheT=D+'sT.bin',cacheE=D+'sE.bin';let sT,sE;
const rd=f=>{const b=fs.readFileSync(f);return new Float32Array(b.buffer.slice(b.byteOffset,b.byteOffset+b.length))};
if(fs.existsSync(cacheE)){sT=rd(cacheT);sE=rd(cacheE)}else{sT=sdf(mT);sE=sdf(mE);fs.writeFileSync(cacheT,Buffer.from(sT.buffer));fs.writeFileSync(cacheE,Buffer.from(sE.buffer))}
const at=(t,x,y)=>{if(x<1||y<1||x>=TW-2||y>=TH-2)return -99;const X=x|0,Y=y|0,a=x-X,b=y-Y,i=Y*TW+X;return (t[i]*(1-a)+t[i+1]*a)*(1-b)+(t[i+TW]*(1-a)+t[i+TW+1]*a)*b};
// ---- noise that repeats: smoke, brushed metal, scratches
const NS=512;function fbm(seed,oct,base){const r=rng(seed),o=new Float32Array(NS*NS);let amp=1,sum=0;for(let k=0,c=base;k<oct;k++,c*=2,amp*=.52){const g=new Float32Array(c*c).map(()=>r());sum+=amp;for(let y=0;y<NS;y++)for(let x=0;x<NS;x++){const u=x*c/NS,v=y*c/NS,X=u|0,Y=v|0,a=ss(0,1,u-X),b=ss(0,1,v-Y),X1=(X+1)%c,Y1=(Y+1)%c;o[y*NS+x]+=amp*mix(mix(g[Y*c+X],g[Y*c+X1],a),mix(g[Y1*c+X],g[Y1*c+X1],a),b)}}for(let i=0;i<o.length;i++)o[i]/=sum;return o}
const N1=fbm(3,6,4),N2=fbm(8,6,5);
const ns=(t,u,v)=>{u=(u%NS+NS)%NS;v=(v%NS+NS)%NS;const X=u|0,Y=v|0,a=u-X,b=v-Y,X1=(X+1)%NS,Y1=(Y+1)%NS;return mix(mix(t[Y*NS+X],t[Y*NS+X1],a),mix(t[Y1*NS+X],t[Y1*NS+X1],a),b)};
const scr=new Float32Array(n);{const r=rng(11);for(let i=0;i<230;i++){let x=(45+r()*830)*2,y=(95+r()*425)*2,l=(6+r()*r()*60)*2,w=.6+r()*1.3,a=.2+r()*.6,dx=.94,dy=-.33+(r()-.5)*.16;for(let s=0;s<l;s+=.5){const px=x+dx*s,py=y+dy*s,k=a*Math.sin(Math.PI*s/l);for(let oy=-2;oy<=2;oy++){const X=px|0,Y=(py+oy)|0;if(X<0||Y<0||X>=TW||Y>=TH)continue;const d=Math.abs(Y+.5-py);const v=k*Math.max(0,1-d/w);if(v>scr[Y*TW+X])scr[Y*TW+X]=v}}}}
const grad=[[0,1,.80,.47],[.42,.95,.61,.24],[.47,1,.74,.37],[.74,.90,.43,.095],[1,.62,.15,.022]];   // of the letters, top to bottom, linear light
const face=v=>{v=cl(v);for(let i=1;i<grad.length;i++)if(v<=grad[i][0]){const a=grad[i-1],b=grad[i],t=(v-a[0])/(b[0]-a[0]);return[mix(a[1],b[1],t),mix(a[2],b[2],t),mix(a[3],b[3],t)]}return grad[4].slice(1)};
const lin=v=>Math.pow(v/255,2.2);const LIN=new Float32Array(256).map((_,i)=>lin(i));
// ---- the words under it
const Y0=1125,Y1=1212,rows=Y1-Y0;let letters=[];{let on=-1;for(let x=700;x<1860;x++){let m=0;for(let y=Y0;y<Y1;y++)if(txt[y*TW+x]>150)m=1;if(m&&on<0)on=x;if(!m&&on>=0){letters.push([on-3,x+3]);on=-1}}}
// ---- what flies about
const CUT={x:1280,y:640,dx:Math.cos(-.44),dy:Math.sin(-.44)};
const emb=[];{const r=rng(21);for(let i=0;i<520;i++)emb.push({x:(r()-.5)*4600,y:r()*2600,z:-2000+r()*3500,v:90+r()*260,s:.7+r()*r()*r()*3.6,w:r()*6.28,f:1.5+r()*4,a:.35+r()*.9})}
const spk=[];{const r=rng(5);for(let i=0;i<620;i++){const s=(r()*2-1)*1500,side=r()<.5?-1:1,al=500+r()*r()*2600,pe=side*(60+Math.pow(r(),1.8)*1500);spk.push({t:1+(s+1500)/3000*4.5,x:CUT.x+CUT.dx*s,y:CUT.y+CUT.dy*s,vx:CUT.dx*al-CUT.dy*pe,vy:CUT.dy*al+CUT.dx*pe-120,l:14+r()*r()*62,b:.5+r()*1.6,w:.8+r()*1.3,k:2.2+r()*2.4})}}
function box(a,w,h,r,c=3){const t=new Float32Array(a.length),k=1/(2*r+1);for(let y=0;y<h;y++)for(let q=0;q<c;q++){let s=0;const o=y*w*c+q;for(let x=-r;x<=r;x++)s+=a[o+cl(x,0,w-1)*c];for(let x=0;x<w;x++){t[o+x*c]=s*k;s+=a[o+Math.min(w-1,x+r+1)*c]-a[o+Math.max(0,x-r)*c]}}
 for(let x=0;x<w*c;x++){let s=0;for(let y=-r;y<=r;y++)s+=t[cl(y,0,h-1)*w*c+x];for(let y=0;y<h;y++){a[y*w*c+x]=s*k;s+=t[Math.min(h-1,y+r+1)*w*c+x]-t[Math.max(0,y-r)*w*c+x]}}}
const blur=(a,w,h,r,c)=>{box(a,w,h,r,c);box(a,w,h,r,c);box(a,w,h,Math.max(1,r-1),c)};
function streak(B,x0,y0,x1,y1,w,c0,c1,c2,mask){w=Math.max(w,.7);const e=w*2.6,X0=Math.max(0,Math.floor(Math.min(x0,x1)-e)),X1=Math.min(W-1,Math.ceil(Math.max(x0,x1)+e)),Y0=Math.max(0,Math.floor(Math.min(y0,y1)-e)),Y1=Math.min(H-1,Math.ceil(Math.max(y0,y1)+e)),dx=x1-x0,dy=y1-y0,L=dx*dx+dy*dy||1e-6;
 for(let y=Y0;y<=Y1;y++)for(let x=X0;x<=X1;x++){const t=cl(((x-x0)*dx+(y-y0)*dy)/L),a=x-x0-dx*t,b=y-y0-dy*t,g=Math.exp(-(a*a+b*b)/(w*w));if(g<.004)continue;const i=(y*W+x),k=g*(.25+.75*t)*(mask?1-mask[i]:1);B[i*3]+=c0*k;B[i*3+1]+=c1*k;B[i*3+2]+=c2*k}}
function disc(B,x,y,r,c0,c1,c2,mask){const e=r+1,X0=Math.max(0,Math.floor(x-e)),X1=Math.min(W-1,Math.ceil(x+e)),Y0=Math.max(0,Math.floor(y-e)),Y1=Math.min(H-1,Math.ceil(y+e));for(let j=Y0;j<=Y1;j++)for(let i=X0;i<=X1;i++){const d=Math.hypot(i-x,j-y),g=cl(r+.5-d)*(.72+.28*d/r);if(g<=0)continue;const q=j*W+i,k=g*(mask?1-mask[q]:1);B[q*3]+=c0*k;B[q*3+1]+=c1*k;B[q*3+2]+=c2*k}}
const F0=1.5*2600,DEPTH=46,BEV=5.2,CX=646.5,CY=327;   // 1.5 pixels to a unit when it stands still
function frame(f){
 const t=f/60,B=new Float32Array(W*H*3),M=new Float32Array(W*H);
 // the camera
 const go=expo(f/74),yaw=mix(-.60,.0,go)+.060*Math.sin(t*.62+.2)*go,pit=mix(.20,0,go)+.018*Math.sin(t*.8),dist=mix(1500,2600,go)-t*26*go,mx=1280+mix(-150,0,go),my=mix(690,606,go);
 // the lights
 const hit=ex(f-3,9),back=(f<2?0:1)*(1.05+3.4*hit+.7*ex(f-36,10)+.12*Math.sin(t*5.1)*Math.sin(t*3.3)),front=.05+.95*ss(24,66,f),lx=mix(-520,360,ss(0,270,f)),ly=-30,eyes=f<36?.05:1.15+4.2*ex(f-36,8)+.18*Math.sin(t*17)*Math.sin(t*7.3);
 const sweep=f<150?mix(-1.5,1.75,ss(38,112,f)):mix(-1.5,1.75,ss(158,236,f)),swA=f<150?1:.75;
 const cy=Math.cos(yaw),sy=Math.sin(yaw),cp_=Math.cos(pit),sp=Math.sin(pit);
 const toL=(x,y,z)=>{const y1=y*cp_+z*sp,z1=-y*sp+z*cp_;return[x*cy-z1*sy,y1,x*sy+z1*cy]};   // from the camera's room to the logo's
 const o=toL(0,0,-dist),F=F0*R;
 const project=(x,y,z)=>{const x1=x*cy+z*sy,z1=-x*sy+z*cy,y2=y*cp_-z1*sp,z2=y*sp+z1*cp_+dist;return[mx*R+x1*F/z2,my*R+y2*F/z2,z2]};
 // where on the picture the logo can be
 let bx0=1e9,bx1=-1e9,by0=1e9,by1=-1e9;for(const x of[-620,620])for(const y of[-250,260])for(const z of[0,DEPTH]){const p=project(x,y,z);bx0=Math.min(bx0,p[0]);bx1=Math.max(bx1,p[0]);by0=Math.min(by0,p[1]);by1=Math.max(by1,p[1])}
 bx0=cl(Math.floor(bx0)-2,0,W);bx1=cl(Math.ceil(bx1)+2,0,W);by0=cl(Math.floor(by0)-2,0,H);by1=cl(Math.ceil(by1)+2,0,H);
 const G=new Float32Array(W*H*3);
 const lp=project(lx,ly,420);
 const SS=2,c=[0,0,0];
 for(let py=by0;py<by1;py++)for(let px=bx0;px<bx1;px++){let r=0,g=0,b=0,al=0;
  for(let q=0;q<SS*SS;q++){const sx=(px+((q&1)+.5)/SS-mx*R)/F,sy_=(py+((q>>1)+.5)/SS-my*R)/F,d=toL(sx,sy_,1),dl=Math.hypot(d[0],d[1],d[2]);
   const k0=-o[2]/d[2],X=o[0]+k0*d[0],Y=o[1]+k0*d[1];let u=(X+CX)*2,v=(Y+CY)*2;const st=at(sT,u,v),se=at(sE,u,v);
   if(se>0&&!(st>0)){   // the emblem, with light along its rim
    const i=(Math.min(TH-1,v|0)*TW+(u|0))*4,a=u-(u|0),bb=v-(v|0),L=(k)=>{const p=i+k;return mix(mix(LIN[raw[p]],LIN[raw[p+4]],a),mix(LIN[raw[p+TW*4]],LIN[raw[p+TW*4+4]],a),bb)};let e0=L(0),e1=L(1),e2=L(2);
    const ux=u/2,uy=v/2,eye=Math.max(1-Math.hypot((ux-990)/34,(uy-303)/22),1-Math.hypot((ux-1083)/34,(uy-302)/22)),lum=e0*.5+e1*.5,em=eye>0?ss(.10,.34,lum)*ss(0,.25,eye):0,off=1-em*(f<36?.86:.86*ex(f-36,3));e0*=off;e1*=off;e2*=off;
    const gx=at(sE,u+2,v)-at(sE,u-2,v),gy=at(sE,u,v+2)-at(sE,u,v-2),gl=Math.hypot(gx,gy)||1,wx=lx-X,wy=ly-Y,wl=Math.hypot(wx,wy)||1,rim=Math.exp(-se/3.6)*1.35*(.35+.65*cl(-(gx*wx+gy*wy)/(gl*wl)*.5+.5));
    const lit=front*(.95+.75*Math.exp(-Math.pow((X/520-sweep)*1.7,2))*swA)+.05;
    r+=e0*lit*1.42+rim*back*.85+em*eyes*3.4;g+=e1*lit*1.12+rim*back*.34+em*eyes*1.30;b+=e2*lit*1.05+rim*back*.09+em*eyes*.18;al++;continue}
   if(st>0){   // the front of a letter
    const gx=(at(sT,u+1.5,v)-at(sT,u-1.5,v))/3,gy=(at(sT,u,v+1.5)-at(sT,u,v-1.5))/3,dd=st/2,sl=dd<BEV?1-ss(BEV*.72,BEV,dd):0,sc=scr[(v|0)*TW+(u|0)],br=(ns(N1,u*.35,v*9)-.5)*.05;
    let nx=-gx*sl*.95+br*.35,ny=-gy*sl*.95+br+sc*.16,nz=-1;const nl=1/Math.hypot(nx,ny,nz);nx*=nl;ny*=nl;nz*=nl;
    const dx=d[0]/dl,dy=d[1]/dl,dz=d[2]/dl,dn=2*(dx*nx+dy*ny+dz*nz),rx=dx-dn*nx,ry=dy-dn*ny,rz=dz-dn*nz;
    const base=face((v/2-137)/372),az=X/640+rx*1.15,ab=Math.exp(-Math.pow((az-sweep+ry*.55)*3.4,2))*swA,top=Math.exp(-Math.pow((ry+.62)*3.2,2)),low=Math.exp(-Math.pow((ry-.60)*3.0,2)),rough=1-.55*sc;
    const flat=1-sl,dif=(.82+.46*cl(-ny*1.2-nz*.12)+.16*(ns(N2,u*.12,v*.12)-.5))*front;
    const wx=lx-X,wy=ly-Y,wl=Math.hypot(wx,wy),wrap=sl*cl((nx*wx+ny*wy)/wl)*Math.exp(-wl/420)*back;
    const sp0=(ab*(.95*flat+3.8*sl)+top*sl*1.5*front)*rough*Math.max(front,.16)+low*sl*.10;
    const dk=1-.42*sc;
    r+=(base[0]*dif*dk+(base[0]*.55+.45)*sp0+wrap*1.6);g+=(base[1]*dif*dk+(base[1]*.6+.36)*sp0+wrap*.72);b+=(base[2]*dif*dk+(base[2]*.6+.24)*sp0+wrap*.20);al++;continue}
   // behind the front: the sides of the letters
   let hitZ=-1,hu=0,hv=0,pv=st;const NZ=12;for(let z=1;z<=NZ;z++){const Z=DEPTH*z/NZ,k=(Z-o[2])/d[2],U=(o[0]+k*d[0]+CX)*2,V=(o[1]+k*d[1]+CY)*2,s=at(sT,U,V);if(s>0){const a=pv<0?-pv/(s-pv):0;hitZ=DEPTH*(z-1+a)/NZ;const k2=(hitZ-o[2])/d[2];hu=(o[0]+k2*d[0]+CX)*2;hv=(o[1]+k2*d[1]+CY)*2;break}pv=s}
   if(hitZ>=0){let gx=at(sT,hu+2,hv)-at(sT,hu-2,hv),gy=at(sT,hu,hv+2)-at(sT,hu,hv-2);const gl=Math.hypot(gx,gy)||1;gx/=-gl;gy/=-gl;const X2=hu/2-CX,Y2=hv/2-CY,wx=lx-X2,wy=ly-Y2,wl=Math.hypot(wx,wy)||1,za=hitZ/DEPTH,fac=.35+.65*cl((gx*wx+gy*wy)/wl*.6+.4),hot=Math.pow(za,1.6)*fac*Math.exp(-wl/560)*back,amb=front*(.10+.10*cl(-gy));
    r+=.30*amb+hot*1.7;g+=.105*amb+hot*.66;b+=.045*amb+hot*.16;al++;continue}
   if(se>-1&&se<=0){al+=0}
  }
  if(al){const i=py*W+px,k=1/(SS*SS);G[i*3]=r*k;G[i*3+1]=g*k;G[i*3+2]=b*k;M[i]=al*k}}
 // light in the smoke, and what the letters keep of it
 const q=4,w=Math.ceil(W/q),h=Math.ceil(H/q),src=new Float32Array(w*h),ray=new Float32Array(w*h),lxq=lp[0]/q,lyq=lp[1]/q,u1=1/(R/q*1)/1;
 const pu=q/R;   // pixels of the full picture to one of these
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){let m=0,k=0;for(let j=0;j<q;j+=2)for(let i=0;i<q;i+=2){const X=x*q+i,Y=y*q+j;if(X<W&&Y<H){m+=M[Y*W+X];k++}}m/=k||1;const dx=(x-lxq)*pu,dy=(y-lyq)*pu,r2=dx*dx*.55+dy*dy,g=Math.exp(-r2/(150*150))*1.6+Math.exp(-Math.sqrt(r2)/230)*1.0+Math.exp(-Math.sqrt(r2)/560)*.12;src[y*w+x]=g*(1-m)}
 const ST=56,far=.80;for(let y=0;y<h;y++)for(let x=0;x<w;x++){let s=0,k=1,tot=0;const dx=(lxq-x)*far/ST,dy=(lyq-y)*far/ST,j=((x*7+y*13)%8)/8;for(let i=0;i<ST;i++){const X=x+dx*(i+j)|0,Y=y+dy*(i+j)|0;if(X>=0&&Y>=0&&X<w&&Y<h)s+=src[Y*w+X]*k;tot+=k;k*=.975}ray[y*w+x]=s/tot}
 blur(ray,w,h,2,1);blur(src,w,h,3,1);
 const samp=(a,x,y)=>{x=cl(x/q-.375,0,w-1.001);y=cl(y/q-.375,0,h-1.001);const X=x|0,Y=y|0,p=x-X,s=y-Y,i=Y*w+X,x1=X<w-1?1:0,y1=Y<h-1?w:0;return mix(mix(a[i],a[i+x1],p),mix(a[i+y1],a[i+y1+x1],p),s)};
 const zoom=dist/2600;
 for(let y=0;y<H;y++)for(let x=0;x<W;x++){const i=y*W+x,X=(x/R-1280),Y=(y/R-720),m=M[i];
  const s1=ns(N1,(X*zoom*.115+t*9+yaw*210),(Y*zoom*.15-t*5)),s2=ns(N2,(X*zoom*.21-t*15+yaw*420),(Y*zoom*.26-t*11+90)),sm=ss(.40,.74,s1*.6+s2*.4),sk=ss(.30,.8,s2);
  const a=samp(ray,x,y),b=samp(src,x,y),L=(Math.pow(a*1.5,1.35)*1.5+b*.34)*back,vig=1-.55*ss(500,1500,Math.hypot(X,Y*1.25));
  const amb=(.0035+.030*sm)*vig*(.5+.5*ss(4,50,f));
  let r=amb*.20+L*(.30+.95*sm)*.72,g=amb*.95+L*(.30+.90*sm)*.262,bl=amb*1.35+L*(.30+.85*sm)*.060;
  const over=a*back*(.10+.16*sk);   // the smoke before the letters
  B[i*3]=r*(1-m)+G[i*3]+over*.75*m;B[i*3+1]=g*(1-m)+G[i*3+1]+over*.30*m;B[i*3+2]=bl*(1-m)+G[i*3+2]+over*.09*m}
 // embers
 for(const e of emb){const P=T=>project(e.x+Math.sin(T*1.1+e.w)*60+T*50,1400-((e.y+e.v*T)%2600),e.z),p=P(t),p0=P(t-.011);if(p[2]<330||Math.abs(p[1]-p0[1])>200*R)continue;const co=Math.abs(e.z)*.0048*R*(2600/p[2]),r=e.s*R*(1900/p[2])+co,k=e.a*(.62+.38*Math.sin(t*e.f*3+e.w))*ss(3,26,f),mk=e.z>0?M:null;
  if(r<4.2*R){const q=k*2.6/(1+Math.pow(r/(1.6*R),2));streak(B,p0[0],p0[1],p[0],p[1],Math.max(r*.72,.8*R),q*2.6,q*1.05,q*.26,mk)}else{const q=k*1.9/(1+r*r*.16/(R*R));disc(B,p[0],p[1],r,q*2.4,q*.80,q*.17,mk)}}
 // sparks of the cut
 for(const s of spk){const a=f-s.t;if(a<0||a>s.l)continue;const P=(T)=>{T/=60;const e=(1-Math.exp(-s.k*T))/s.k;return[(s.x+s.vx*e)*R,(s.y+s.vy*e+780*T*T*.5)*R]},p1=P(a),p0=P(Math.max(0,a-.9)),l=1-a/s.l,k=s.b*Math.pow(l,.8)*5.5;streak(B,p0[0],p0[1],p1[0],p1[1],s.w*R*1.1,k*1.5,k*(.35+.75*l),k*(.05+.55*l*l))}
 // the eyes throw a line of light
 if(f>=36){const k=(eyes-.6)*.36;for(const[ex_,ey]of[[990,303],[1083,302]]){const p=project(ex_-CX,ey-CY,-2),len=(170+240*ex(f-36,10))*R,hh=2.0*R,Y0=Math.max(0,p[1]-14*R|0),Y1=Math.min(H-1,p[1]+14*R|0);for(let y=Y0;y<=Y1;y++){const v=Math.exp(-Math.pow((y-p[1])/hh,2))+.16*Math.exp(-Math.abs(y-p[1])/(3.6*R));for(let x=0;x<W;x++){const g=Math.exp(-Math.abs(x-p[0])/len)*v*k;if(g<.002)continue;const i=(y*W+x)*3;B[i]+=g*1.5;B[i+1]+=g*.62;B[i+2]+=g*.16}}}}
 // the cut itself
 const pass=al=>(al+1750)/3500*3.4,open=al=>1900*Math.pow(cl((f-1.0-pass(al))/9.5),2.2),wide=open(0),off=f<2?0:92*ex(f-2,5.2)*R,O=f<15||off>.4?new Float32Array(B.length):null;
 if(O){const cx=CUT.x*R,cy_=CUT.y*R;for(let y=0;y<H;y++)for(let x=0;x<W;x++){const dx=x-cx,dy=y-cy_,al=dx*CUT.dx+dy*CUT.dy,pe=-dx*CUT.dy+dy*CUT.dx,ap=Math.abs(pe)/R,sg=pe<0?-1:1,i=(y*W+x)*3;
   const wd=open(al/R),vis=f>=15?1:wd<=0?0:ss(-10,10,wd-ap);let r=0,g=0,b=0;
   if(vis>0){let X=cl(x-CUT.dx*off*sg,0,W-1.01),Y=cl(y-CUT.dy*off*sg,0,H-1.01);const X0=X|0,Y0=Y|0,a=X-X0,c=Y-Y0,k=(Y0*W+X0)*3,x1=X0<W-1?3:0,y1=Y0<H-1?W*3:0;for(let z=0;z<3;z++){const v=mix(mix(B[k+z],B[k+x1+z],a),mix(B[k+y1+z],B[k+x1+y1+z],a),c);if(z==0)r=v*vis;else if(z==1)g=v*vis;else b=v*vis}}
   if(f<15&&wd>0){const e=Math.exp(-Math.abs(ap-wd)/(10+wd*.03))*2.2*(1-f/15);r+=e*1.5;g+=e*.62;b+=e*.16}
   O[i]=r;O[i+1]=g;O[i+2]=b}B.set(O)}
 if(f<34){const head=mix(-1750,1750,out3((f+.8)/5.2)),cx=CUT.x*R,cy_=CUT.y*R;for(let y=0;y<H;y++)for(let x=0;x<W;x++){const dx=(x-cx)/R,dy=(y-cy_)/R,al=dx*CUT.dx+dy*CUT.dy;if(al>head+260)continue;const tip=ss(260,-60,al-head);const pe=Math.abs(-dx*CUT.dy+dy*CUT.dx),since=Math.max(0,f-pass(al)),tp=1-Math.pow(cl(Math.abs(al)/1700),3),w0=6*tp*ex(since,4.5)+.5,k=ex(since,4.6)*tp*tip*ss(20,9,since),g=Math.exp(-pe*pe/(w0*w0))*13*k+Math.exp(-pe/(26*tp+2))*1.1*k+Math.exp(-pe/150)*.20*k;if(g<.0004)continue;const i=(y*W+x)*3,z=Math.exp(-pe/8);B[i]+=g*1.35;B[i+1]+=g*(.60+.65*z);B[i+2]+=g*(.20+1.0*z)}}
 // what is bright spreads
 const bl=new Float32Array(w*h*3);for(let y=0;y<h;y++)for(let x=0;x<w;x++){let r=0,g=0,b=0,k=0;for(let j=0;j<q;j++)for(let i=0;i<q;i++){const X=x*q+i,Y=y*q+j;if(X>=W||Y>=H)continue;const p=(Y*W+X)*3,l=Math.max(B[p],B[p+1],B[p+2]),s=Math.min(14,Math.max(0,l-.72))/(l+1e-6);r+=B[p]*s;g+=B[p+1]*s;b+=B[p+2]*s;k++}const i=(y*w+x)*3;bl[i]=r/k;bl[i+1]=g/k;bl[i+2]=b/k}
 const b2=bl.slice();blur(bl,w,h,Math.max(1,Math.round(3*R)),3);blur(b2,w,h,Math.max(2,Math.round(19*R)),3);
 // to the screen
 const buf=Buffer.alloc(W*H*3),rn=rng(f*977+3),fade=f<0?0:1,aces=x=>{x*=.80;return cl((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14))};
 const tx=f-70,line=out3((f-66)/26);
 for(let y=0;y<H;y++)for(let x=0;x<W;x++){const i=(y*W+x)*3,X=x/R,Y=y/R;const v=1-.30*ss(620,1560,Math.hypot(X-1280,(Y-690)*1.15));const g=(rn()+rn()-1)*.0075;for(let z=0;z<3;z++){let a=(B[i+z]+samp3(bl,x,y,z)*.40+samp3(b2,x,y,z)*.62)*v;a=Math.pow(aces(a),1/2.2)+g;buf[i+z]=cl(a)*255+.5}}
 function samp3(a,x,y,z){x=cl(x/q-.375,0,w-1.001);y=cl(y/q-.375,0,h-1.001);const X=x|0,Y=y|0,p=x-X,s=y-Y,i=(Y*w+X)*3+z,x1=X<w-1?3:0,y1=Y<h-1?w*3:0;return mix(mix(a[i],a[i+x1],p),mix(a[i+y1],a[i+y1+x1],p),s)}
 // the words
 const put=(x,y,k,c)=>{if(x<0||y<0||x>=W||y>=H||k<=0)return;const i=(y*W+x)*3;for(let z=0;z<3;z++)buf[i+z]=mix(buf[i+z],c[z],cl(k))};
 if(tx>0){const mid=1281,gl=mix(-700,900,ss(166,226,f));letters.forEach(([a,b])=>{const c=(a+b)/2-mid,dl=Math.abs(c)/600*9,e=out3((tx-dl)/30),k=ss(0,1,(tx-dl)/20);if(k<=0)return;const sh=c*(1+.30*(1-e))-c,yo=(1-e)*10;const x0=Math.floor((a+sh)*R),x1=Math.ceil((b+sh)*R);for(let y=Math.floor((Y0+yo)*R);y<(Y1+yo)*R;y++)for(let x=x0;x<=x1;x++){const u=x/R-sh,v=y/R-yo;if(u<a||u>=b||v<Y0||v>=Y1-1)continue;const X=u|0,Y=v|0,p=u-X,s=v-Y,j=Y*TW+X,m=mix(mix(txt[j],txt[j+1],p),mix(txt[j+TW],txt[j+TW+1],p),s)/255,s2=Math.exp(-Math.pow((x/R-mid-gl+(v-1168)*.4)/60,2))*(f>150?1:0);put(x,y,ss(.12,.92,m)*k,[mix(250,255,s2),mix(247,226,s2),mix(240,160,s2)])}})}
 if(line>0){const hw=86*line,y0=1074;for(let y=Math.floor((y0-1)*R);y<(y0+4)*R;y++)for(let x=Math.floor((1280-hw)*R);x<(1280+hw)*R;x++){const v=cl(2.2-Math.abs(y/R-y0-1));put(x,y,v*.95,[242,176,72])}}
 return buf}
if(ONLY){for(const f of ONLY.split(',')){const t0=Date.now(),b=frame(+f);cp.spawnSync(FF,['-y','-v','error','-f','rawvideo','-pix_fmt','rgb24','-s',`${W}x${H}`,'-i','-','-frames:v','1',`${OUT}/t_${f.padStart(3,'0')}.png`],{input:b,maxBuffer:1e9});console.log(f,Date.now()-t0,'ms')}}
else{(async()=>{const p=cp.spawn(FF,['-y','-v','error','-f','rawvideo','-pix_fmt','rgb24','-s',`${W}x${H}`,'-r','60','-i','-','-vf','scale=out_range=full:out_color_matrix=bt601,format=yuvj444p','-q:v','1','-qmin','1','-start_number',A0,OUT+'/%05d.jpg'],{stdio:['pipe','inherit','inherit']});for(let f=+A0;f<+A1;f++)if(!p.stdin.write(frame(f)))await new Promise(r=>p.stdin.once('drain',r));p.stdin.end();await new Promise(r=>p.on('close',r));console.log('done',A0,A1)})()}
