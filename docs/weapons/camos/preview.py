# gl3.py S looks.txt out.html [key,key] : camos side by side in WebGL: rest | active | close (active). looks in the format of looks.txt
import re,sys,json
S,src,out=sys.argv[1:4]; only=sys.argv[4].split(',') if len(sys.argv)>4 else None
def tone(m):
    v=[int(m.group(1)[i:i+2],16)/255 for i in(0,2,4)]
    return 'vec3(%s)'%', '.join('%.4f'%(c/12.92 if c<=.04045 else((c+.055)/1.055)**2.4) for c in v)
def conv(c):
    c=re.sub(r'#([0-9a-fA-F]{6})',tone,c); c=c.replace('[unroll]','').replace('[loop]','')
    c=re.sub(r'(?<!\de-)(?<![\w.])(\d+)(?![\w.])',r'\1.0',c); c=re.sub(r'\bfloat([23])\b',r'vec\1',c); c=re.sub(r'\bint (\w+) =',r'float \1 =',c)
    c=re.sub(r'\bint\(','floor(',c); return c.replace('g.','g_')
H=open('docs/weapons/camos/helpers.hlsl').read(); H=H[H.index('{')+1:H.rindex('};')]
names=re.findall(r'^\s*float\d? (\w+)\(',H,re.M); H=H.replace('near = 0, way = 0','near = float2(0,0), way = float2(0,0)').replace('way = 0, near = 0','way = float2(0,0), near = float2(0,0)').replace('float s, c; sincos(a, s, c);','float s = sin(a), c = cos(a);')
for n in names: H=re.sub(r'(?<![\w.])%s\('%n,'g_%s('%n,H)
H=conv(re.sub(r'//.*','',H))
L=[]
for part in re.split(r'^== ',open(src,encoding='utf-8').read(),flags=re.M)[1:]:
    head,code=part.split('\n',1); k=head.split('|')[0].strip()
    if not only or k in only: L.append((k,conv(code)))
F='''#version 300 es
precision highp float; out vec4 o; uniform float T; uniform vec4 Live,More;
#define frac fract
float lerp(float a,float b,float c){return mix(a,b,c);} vec2 lerp(vec2 a,vec2 b,float c){return mix(a,b,c);} vec3 lerp(vec3 a,vec3 b,float c){return mix(a,b,c);} vec3 lerp(vec3 a,vec3 b,vec3 c){return mix(a,b,c);}
vec2 lerp(float a,vec2 b,float c){return mix(vec2(a),b,c);} vec2 lerp(vec2 a,float b,float c){return mix(a,vec2(b),c);} vec3 lerp(float a,vec3 b,float c){return mix(vec3(a),b,c);} vec3 lerp(vec3 a,float b,float c){return mix(a,vec3(b),c);}
#define saturate(v) clamp(v,0.,1.)
#define atan2(a,b) atan(a,b)
#define DDX dFdx
#define DDY dFdy
#define ddx dFdx
#define ddy dFdy
float ppow(float a,float b){return exp2(b*log2(max(abs(a),1e-7)));} vec3 ppow(vec3 a,float b){return vec3(ppow(a.x,b),ppow(a.y,b),ppow(a.z,b));}
#define pow ppow
HELP
void main(){ vec2 z=gl_FragCoord.xy; float px=z.x<700.?13.:z.x<1400.?13.:44.; vec2 v0=vec2(mod(z.x,700.),z.y); vec2 q=v0/px+(px>20.?vec2(24.,5.):vec2(-14.,-5.)); bool act=z.x>=700.; 
vec4 Frame=vec4(-25,66,-7,19); vec2 Heart=vec2(10,8); float Size=1.,Big_=1.; float u=saturate((q.x+25.)/91.),w=saturate((q.y+7.)/26.),t=T; float cyl=(q.y-7.)/14.; vec3 n=normalize(vec3(1.,.10*sin(q.x*.35),cyl*.75)); vec3 p=vec3(2.6-cyl*cyl,q); vec3 look=normalize(vec3(1.,-.02*(q.x-8.),.25)); float f=1.-saturate(dot(n,look));
float Heat=act?Live.x:0.,Streak=act?Live.y:0.,Rounds=act?Live.z:1.,Health=act?Live.w:1.,Head=0.,Kill=0.,Frost=act?1.:.6,Beat=T; vec3 Plain=vec3(.12); float l=.85; vec3 C=Plain,E=vec3(0); float R=.6,M=0.,Hgt=0.,Gloss=0.,Veil=.25;
{
CODE
}
C*=l*mix(.58,.80,saturate(M)); C=max(mix(vec3(dot(C,vec3(.3,.59,.11))),C,1.14),0.); C=saturate(C); float Ro=clamp(R,mix(.36,.22,saturate(M)),1.); M=saturate(M);
vec3 N=normalize(vec3(n.y,n.z,n.x)); vec2 gr=vec2(dFdx(Hgt),dFdy(Hgt))*px; N=normalize(N-vec3(gr,0.)); vec3 r=reflect(vec3(0,0,-1),N);
float key=saturate(dot(N,normalize(vec3(-.42,.74,.52)))*.82+.16),so=mix(.03,.34,Ro); float lo=smoothstep(.44-so,.54+so,r.y)*(1.-smoothstep(.84-so,.96+so,r.y)); float si=smoothstep(.62-so,.74+so,-r.x)*smoothstep(-.55,.10,r.y)*.55; float ed=ppow(1.-saturate(N.z),3.5)*(.45+.55*saturate(N.y+.5));
float li=saturate(dot(C+E,vec3(.4,.6,.3))*3.); vec3 mi=mix(.012+.04*li+C*.22,C*.95+.04*li,M);
vec3 G=max(E,0.)*(.50+.78*key*key+.12*ed)+C*key*key*.55+mi*(lo+si)*1.6*(1.15-.7*Ro)+(C*.75+E*.25+.01+.022*li)*ed*.9; G=max(vec3(0),mix(vec3(dot(G,vec3(.3,.59,.11))),G,1.16)); G+=C*.30;
G*=1.25; G=(G*(2.51*G+.03))/(G*(2.43*G+.59)+.14); o=vec4(ppow(saturate(G),1./2.2),1.); if(abs(z.x-700.)<2.||abs(z.x-1400.)<2.)o=vec4(0,0,0,1);}'''.replace('HELP',H)
html='''<body style="margin:0;background:#111;color:#ccc;font:13px sans-serif"><script>
const LK=%s,F=%s;const T=+(location.hash.slice(1)||4);
for(const[k,code]of LK){const d=document.createElement('div');d.innerHTML='<b style="position:absolute;padding:2px 6px;background:#000a">'+k+'</b><canvas width=2100 height=H0 style="width:100%%;display:block"></canvas><pre style="color:#f66;margin:0"></pre>';document.body.append(d);
const c=d.querySelector('canvas'),e=d.querySelector('pre'),gl=c.getContext('webgl2',{preserveDrawingBuffer:true}),P=gl.createProgram();
for(const[ty,x]of[[gl.VERTEX_SHADER,`#version 300 es
void main(){gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}`],[gl.FRAGMENT_SHADER,F.replace('CODE',()=>code)]]){const h=gl.createShader(ty);gl.shaderSource(h,x);gl.compileShader(h);if(!gl.getShaderParameter(h,gl.COMPILE_STATUS))e.textContent+=gl.getShaderInfoLog(h).slice(0,700);gl.attachShader(P,h)}
gl.linkProgram(P);gl.useProgram(P);gl.uniform1f(gl.getUniformLocation(P,'T'),T);gl.uniform4f(gl.getUniformLocation(P,'Live'),1,.55*10,.45,.4);gl.drawArrays(gl.TRIANGLES,0,3)}</script>'''.replace('H0','330')%(json.dumps(L),json.dumps(F))
open(out,'w',encoding='utf-8').write(html); print(len(L))
