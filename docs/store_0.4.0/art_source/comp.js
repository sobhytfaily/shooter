// comp(cfg) -> canvas. All positions are fractions of W/H; soldier size is a fraction of H
const IM={};const load=n=>new Promise((r,j)=>{if(IM[n])return r();const i=new Image;i.onload=()=>{IM[n]=i;r()};i.onerror=()=>j(n);i.src=n});
const mk=(w,h)=>{const c=document.createElement('canvas');c.width=Math.ceil(w);c.height=Math.ceil(h);return c};
function rng(s){return()=>{s|=0;s=s+0x6D2B79F5|0;let t=Math.imul(s^s>>>15,1|s);t=t+Math.imul(t^t>>>7,61|t)^t;return((t^t>>>14)>>>0)/4294967296}}
function glow(g,x,y,r,stops,op='screen',a=1){g.save();g.globalCompositeOperation=op;g.globalAlpha=a;const q=g.createRadialGradient(x,y,0,x,y,r);stops.forEach(([p,c])=>q.addColorStop(p,c));g.fillStyle=q;g.fillRect(x-r,y-r,2*r,2*r);g.restore()}
function puff(g,x,y,r,col,n,seed,a){const R=rng(seed);for(let i=0;i<n;i++){const an=R()*6.28,d=Math.sqrt(R())*r,s=r*(.22+R()*.4);glow(g,x+Math.cos(an)*d,y+Math.sin(an)*d*.55,s,[[0,col+a+')'],[.5,col+a*.55+')'],[1,col+'0)']],'source-over')}}
function sparks(g,W,H,x,y,n,seed,sz,spread){const R=rng(seed);g.save();g.globalCompositeOperation='screen';g.lineCap='round';for(let i=0;i<n;i++){const an=R()*6.28,d=Math.pow(R(),.75)*spread,px=x+Math.cos(an)*d,py=y+Math.sin(an)*d*.75-R()*H*.06,l=sz*(1+R()*6),w=sz*(.35+R()*.75);g.strokeStyle=`rgba(255,${120+R()*110|0},${30+R()*60|0},${.45+R()*.55})`;g.shadowColor='#ff7a18';g.shadowBlur=w*5;g.lineWidth=w;const a2=an+(R()-.5)*.8;g.beginPath();g.moveTo(px,py);g.lineTo(px+Math.cos(a2)*l,py+Math.sin(a2)*l);g.stroke()}g.restore()}
function logoParts(w){ // returns {text,emblem,h} canvases at lockup width w (ink box 45..1248 x 95..560)
 const L=IM['logo_old.png'],k=w/1203,h=465*k,ss=1;const T=mk(w,h),E=mk(w,h);
 const dr=(c,poly)=>{const g=c.getContext('2d',{willReadFrequently:true});g.imageSmoothingQuality='high';g.save();g.beginPath();poly.forEach(([x,y],i)=>g[i?'lineTo':'moveTo']((x-45)*k,(y-95)*k));g.closePath();g.clip();g.drawImage(L,-45*k,-95*k,1280*k,720*k);g.restore()};
 dr(T,[[0,0],[857,0],[857,325],[833,326],[833,720],[0,720]]);dr(E,[[857,0],[1280,0],[1280,720],[833,720],[833,326],[857,325]]);return{T,E,h,k}}
function logo(g,x,y,w,light,only){ // light: {x,y} source position in canvas px
 const{T,E,h,k}=logoParts(w),P=40*k;if(only){const z=only=='T'?E:T;z.getContext('2d',{willReadFrequently:true}).clearRect(0,0,w,h)}const C=mk(w,h),c=C.getContext('2d',{willReadFrequently:true});
 c.drawImage(T,0,0);c.globalCompositeOperation='source-in';let q=c.createLinearGradient(0,50*k,0,425*k);q.addColorStop(0,'#fff6df');q.addColorStop(.42,'#f7d9a0');q.addColorStop(.46,'#ffeec4');q.addColorStop(.72,'#f1b65e');q.addColorStop(1,'#c9651d');c.fillStyle=q;c.fillRect(0,0,w,h);
 // light falling on the letters from the flash
 c.globalCompositeOperation='source-atop';glowOn(c,light.x-x,light.y-y,w*.55,'rgba(255,255,235,.95)');
 // bevel: bright upper-left edge, dark lower-right edge, cut from shifted copies
 const edge=(dx,dy,col)=>{const e=mk(w,h),q=e.getContext('2d',{willReadFrequently:true});q.drawImage(T,0,0);q.globalCompositeOperation='destination-out';q.drawImage(T,dx,dy);q.globalCompositeOperation='source-in';q.fillStyle=col;q.fillRect(0,0,w,h);c.drawImage(e,0,0)};
 edge(-3.2*k,-3.6*k,'rgba(92,34,12,.75)');edge(2.4*k,2.8*k,'rgba(255,255,245,.9)');
 // scratches worn into the paint
 const R=rng(11);c.globalCompositeOperation='source-atop';for(let i=0;i<90;i++){const a=R()*w*.68,b=60*k+R()*370*k,l=(8+R()*42)*k;c.strokeStyle=`rgba(70,30,20,${.12+R()*.3})`;c.lineWidth=(.5+R()*1.6)*k;c.beginPath();c.moveTo(a,b);c.lineTo(a+l,b-l*.35);c.stroke()}
 // dark body + glow behind, then 3D side, then face
 g.save();for(const[b,col]of[[60*k,'rgba(20,6,16,.85)'],[26*k,'rgba(20,6,16,.95)']]){g.shadowColor=col;g.shadowBlur=b;g.drawImage(T,x,y);g.drawImage(E,x,y)}g.restore();
 const Sd=mk(w,h),s=Sd.getContext('2d',{willReadFrequently:true});s.drawImage(T,0,0);s.globalCompositeOperation='source-in';s.fillStyle='#3a1410';s.fillRect(0,0,w,h);
 const n=Math.max(3,Math.round(11*k));for(let i=n;i>0;i--)g.drawImage(Sd,x+i*.45,y+i);
 for(const[a,b]of[[-1,0],[1,0],[0,-1]])g.drawImage(Sd,x+a*Math.max(1,3*k),y+b*Math.max(1,3*k));
 g.drawImage(C,x,y);
 // emblem, warm light on its lit side
 const E2=mk(w,h),e=E2.getContext('2d',{willReadFrequently:true});e.filter='brightness(1.28) saturate(1.15)';e.drawImage(E,0,0);e.filter='none';e.globalCompositeOperation='source-atop';const u=e.createLinearGradient(780*k,0,1203*k,0);u.addColorStop(0,'rgba(255,170,60,.42)');u.addColorStop(.5,'rgba(255,120,30,0)');e.fillStyle=u;e.fillRect(0,0,w,h);g.drawImage(E2,x,y);
 return h}
function glowOn(c,x,y,r,col){const q=c.createRadialGradient(x,y,0,x,y,r);q.addColorStop(0,col);q.addColorStop(1,'rgba(255,240,200,0)');c.fillStyle=q;c.fillRect(0,0,c.canvas.width,c.canvas.height)}
function flash(g,x,y,s,ang){g.save();g.translate(x,y);g.rotate(ang);g.globalCompositeOperation='screen';g.shadowColor='#ff8a20';g.shadowBlur=s*.25;for(const[a,l,w]of[[0,1.5,.2],[.5,.75,.13],[-.5,.75,.13],[1.25,.5,.1],[-1.25,.5,.1],[2.6,.3,.1],[-2.6,.3,.1]]){g.save();g.rotate(a);const q=g.createLinearGradient(0,0,l*s,0);q.addColorStop(0,'#fffbe0');q.addColorStop(.35,'#ffd45a');q.addColorStop(1,'rgba(255,90,10,0)');g.fillStyle=q;g.beginPath();g.moveTo(-s*.08,0);g.quadraticCurveTo(l*s*.3,-w*s,l*s,0);g.quadraticCurveTo(l*s*.3,w*s,-s*.08,0);g.fill();g.restore()}g.restore();glow(g,x,y,s*1.7,[[0,'rgba(255,225,140,.95)'],[.25,'rgba(255,150,40,.5)'],[1,'rgba(255,80,0,0)']])}
async function comp(o){const{W,H}=o,c=mk(W,H),g=c.getContext('2d',{willReadFrequently:true});g.imageSmoothingQuality='high';await Promise.all(['logo_old.png',o.bg.n,...o.men.map(m=>`cut/${m.n}.png`)].map(load));
 const b=IM[o.bg.n],bs=Math.max(W/b.width,H/b.height)*(o.bg.z||1),bw=b.width*bs,bh=b.height*bs;g.filter=`saturate(1.35) contrast(1.12) brightness(.82) blur(${H*.0016}px)`;g.drawImage(b,(W-bw)*(o.bg.x??.5),(H-bh)*(o.bg.y??.5),bw,bh);g.filter='none';
 const U=Math.min(W,H*1.6),f=o.fire,fx=f.x*W,fy=f.y*H,fr=f.r*U;
 // fire light and smoke behind the men
 glow(g,fx,fy,fr*1.7,[[0,'rgba(255,170,60,.95)'],[.3,'rgba(255,105,20,.6)'],[1,'rgba(200,30,0,0)']]);
 puff(g,fx,fy+fr*.35,fr*1.05,'rgba(70,32,48,',26,o.seed||5,.34);puff(g,fx,fy+fr*.25,fr*.7,'rgba(255,120,28,',22,(o.seed||5)+1,.30);puff(g,fx,fy+fr*.25,fr*.38,'rgba(255,214,110,',18,(o.seed||5)+2,.4);glow(g,fx,fy+fr*.2,fr*.55,[[0,'rgba(255,244,190,.85)'],[.4,'rgba(255,180,60,.4)'],[1,'rgba(255,100,0,0)']]);
 for(const m of o.men){const i=IM[`cut/${m.n}.png`],s=m.s*H,x=m.x*W,y=m.y*H;g.save();g.translate(x,y);if(m.flip)g.scale(-1,1);g.filter=`brightness(${m.b??1.05}) saturate(${m.sat??.95}) contrast(1.06) hue-rotate(-13deg)`+(m.blur?` blur(${m.blur*H}px)`:'');g.shadowColor='rgba(255,120,20,.55)';g.shadowBlur=s*.03;g.drawImage(i,-s/2,0,s,s);g.restore();if(m.face){const f=mk(s,s),q=f.getContext('2d',{willReadFrequently:true});q.drawImage(i,0,0,s,s);q.globalCompositeOperation='source-atop';q.globalCompositeOperation='source-in';const z=q.createRadialGradient(s*.36,s*.25,0,s*.36,s*.25,s*.3);z.addColorStop(0,'rgba(255,150,60,1)');z.addColorStop(1,'rgba(255,120,40,0)');const i2=mk(s,s),p=i2.getContext('2d',{willReadFrequently:true});p.filter='brightness(3.2) saturate(.8) hue-rotate(-13deg)';p.drawImage(i,0,0,s,s);p.filter='none';p.globalCompositeOperation='destination-in';p.fillStyle=z;p.fillRect(0,0,s,s);g.save();g.globalCompositeOperation='screen';g.globalAlpha=m.face;g.drawImage(i2,x-s/2,y);g.restore()}
  if(m.haze){g.save();puff(g,x,y+s*.6,s*.45,'rgba(150,72,66,',14,9,m.haze);g.restore()}
  if(m.flash){const t=m.tip;flash(g,x+(m.flip?-1:1)*(t[0]-.5)*s,y+t[1]*s,m.flash*s,(m.flip?Math.PI+.0:0)+(m.ang||0)*(m.flip?-1:1))}}
 // ground smoke and dark floor for the logo
 if(o.dark){for(const d of o.dark){g.save();g.translate(d.x*W,d.y*H);g.scale(1,d.ry*H/(d.rx*W));glow(g,0,0,d.rx*W,[[0,`rgba(24,9,24,${d.a})`],[.55,`rgba(30,11,24,${d.a*.75})`],[1,'rgba(30,10,24,0)']],'source-over');g.restore()}}
 const V=g.createRadialGradient(W/2,H*.45,Math.min(W,H)*.35,W/2,H/2,Math.hypot(W,H)*.56);V.addColorStop(0,'rgba(20,4,20,0)');V.addColorStop(1,'rgba(20,4,24,.78)');g.fillStyle=V;g.fillRect(0,0,W,H);
 sparks(g,W,H,fx,fy,o.sp||90,3,U*.0022,U*.75);
 if(o.logo){const l=o.logo,x=l.x*W,y=l.y*H,w=l.w*W;if(l.ew){const ew=l.ew*W*1203/414;logo(g,l.ex*W-ew*789/1203,l.ey*H,ew,{x:l.lx*W,y:l.ly*H},'E')}const h=logo(g,x,y,w,{x:l.lx*W,y:l.ly*H},l.ew?'T':0);
  // smoke licking the foot of the letters and embers passing in front
  if(!l.clean){g.save();g.globalCompositeOperation='screen';puff(g,x+w*.36,y+h*1.05,w*.34,'rgba(190,74,30,',16,21,.16);g.restore();sparks(g,W,H,x+w*.35,y+h*.65,Math.round((o.sp||90)*.28),8,U*.0024,w*.5)}}
 // warm/cool grade
 g.save();g.globalCompositeOperation='soft-light';const q=g.createLinearGradient(0,0,W,H);q.addColorStop(0,'rgba(90,70,255,.22)');q.addColorStop(1,'rgba(255,140,30,.25)');g.fillStyle=q;g.fillRect(0,0,W,H);g.restore();return c}
const CFG={
header_capsule:{W:920,H:430,bg:{n:'bg01.png',x:.5,y:.25},fire:{x:.66,y:.36,r:.36},men:[{n:'p0_sr',s:1.75,x:.365,y:-.14,flash:.085,tip:[.715,.252],face:.6,b:1.18,sat:.9}],dark:[{x:.68,y:.8,rx:.5,ry:.42,a:.82}],logo:{x:.335,y:.435,w:.655,lx:.68,ly:.28},sp:110},
main_capsule:{W:1232,H:706,bg:{n:'bg01.png',x:.5,y:.25},fire:{x:.6,y:.4,r:.36},men:[{n:'p0_sr',s:1.55,x:.355,y:-.1,flash:.085,tip:[.715,.252],face:.6,b:1.18,sat:.9}],dark:[{x:.66,y:.82,rx:.52,ry:.38,a:.82}],logo:{x:.275,y:.495,w:.715,lx:.64,ly:.29},sp:130},
small_capsule:{W:462,H:174,bg:{n:'bg01.png',x:.5,y:.3},fire:{x:.42,y:.45,r:.6},men:[{n:'p0_sr',s:2.5,x:.2,y:-.27,b:1.18,sat:.9,face:.6}],dark:[{x:.66,y:.55,rx:.55,ry:.75,a:.85}],logo:{x:.215,y:.06,w:.775,lx:.45,ly:.1,clean:1},sp:40},
vertical_capsule:{W:748,H:896,bg:{n:'bg13.png',x:.42,y:.2},fire:{x:.66,y:.34,r:.5},men:[{n:'p0_sr',s:1.05,x:.5,y:-.08,flash:.085,tip:[.715,.252],face:.6,b:1.18,sat:.9}],dark:[{x:.5,y:.9,rx:.85,ry:.36,a:.95}],logo:{x:.05,y:.59,w:1.333,ew:.36,ex:.6,ey:.31,lx:.5,ly:.6},sp:130},
library_capsule:{W:600,H:900,bg:{n:'bg13.png',x:.42,y:.2},fire:{x:.66,y:.36,r:.5},men:[{n:'p0_sr',s:.98,x:.55,y:-.02,flash:.085,tip:[.715,.252],face:.6,b:1.18,sat:.9}],dark:[{x:.5,y:.9,rx:.95,ry:.34,a:.95}],logo:{x:.05,y:.64,w:1.333,ew:.42,ex:.54,ey:.36,lx:.5,ly:.64},sp:130},
library_hero:{W:3840,H:1240,bg:{n:'bg13.png',x:.5,y:.42},fire:{x:.62,y:.5,r:.5},men:[{n:'p5_sr',s:1.0,x:.89,y:.2,flip:1,b:.75,haze:.16},{n:'p3_sr',s:.95,x:.4,y:.3,b:.8,haze:.16},{n:'p0_sr',s:1.5,x:.62,y:-.06,flash:.085,tip:[.715,.252],face:.6,b:1.18,sat:.9}],dark:[{x:.1,y:.8,rx:.4,ry:.6,a:.6}],sp:260}};
