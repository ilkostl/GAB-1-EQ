/* GAB-SoundCrate sound engine. Plain JavaScript with no browser calls, so the same code runs in the audio thread,
   in the page (for drawing EQ curves), in tests, and can be carried over to C++ for the plugin later. */
function soundEngine(){
const BLK=128, TAU=2*Math.PI, clamp=(x,a,b)=>x<a?a:x>b?b:x;

/* ---- GAB-1 EQ filters, carried over from EqMath.h: trapezoidal SVF, matched bell, SVF shelves ---- */
const prewarp=(f,sr)=>Math.tan(Math.PI*clamp(f,1,sr*.4999)/sr);
const makeSvf=(g,k,m0,m1,m2)=>{const a1=1/(1+g*(g+k)),a2=g*a1;return {g,k,a1,a2,a3:g*a2,m0,m1,m2}};
function svfFromBiquad(b0,b1,b2,a1,a2,sumA){
 const diffA=1-a1+a2,g=Math.sqrt(sumA/diffA),a0=4/diffA,k=2*(1-a2)/(diffA*g);
 const n2=(b0-b1+b2)*a0*.25,n1=(b0-b2)*a0/(2*g),n0=(b0+b1+b2)/sumA;
 return makeSvf(g,k,n2,n1-n2*k,n0-n2);
}
function bell(freq,gainDb,q,sr){
 const f=clamp(freq,1,sr*.49),w0=TAU*f/sr,A=10**(gainDb/40),R=A*A*A*A,zeta=1/(2*q*A),e=Math.exp(-zeta*w0);
 let a1,sumA;
 if(zeta<=1){const wd=w0*Math.sqrt(1-zeta*zeta),s=Math.sin(.5*wd);a1=-2*e*Math.cos(wd);sumA=(1-e)*(1-e)+4*e*s*s}
 else{a1=-2*e*Math.cosh(w0*Math.sqrt(zeta*zeta-1));sumA=1+a1+e*e}
 const a2=e*e,diffA=1-a1+a2,uN=Math.PI/w0,xN=(1-uN*uN)**2,HN2=(xN+(A*uN/q)**2)/(xN+(uN/(A*q))**2);
 const phi1=Math.sin(.5*w0)**2,phi0=1-phi1,A0=sumA*sumA,A1=diffA*diffA,A2=-4*a2;
 const B2=(R-1)*A0/(4*phi1)+(R-HN2)*A1/(4*phi0)+R*A2,sB0=sumA,sB1=diffA*Math.sqrt(HN2),W=.5*(sB0+sB1);
 const b0=.5*(W+Math.sqrt(Math.max(0,W*W+B2)));
 return svfFromBiquad(b0,.5*(sB0-sB1),-B2/(4*b0),a1,a2,sumA);
}
const lowShelf=(f,db,q,sr)=>{const A=10**(db/40),k=1/q;return makeSvf(prewarp(f,sr)/Math.sqrt(A),k,1,k*(A-1),A*A-1)};
const highShelf=(f,db,q,sr)=>{const A=10**(db/40),k=1/q;return makeSvf(prewarp(f,sr)*Math.sqrt(A),k,A*A,k*(1-A)*A,1-A*A)};
const lowPass=(f,q,sr)=>makeSvf(prewarp(f,sr),1/q,0,0,1), highPass=(f,q,sr)=>makeSvf(prewarp(f,sr),1/q,1,-1/q,-1);
/* filters and EQ bands that belong to one sample, as SFZ files set them (see zoneFx) */
const onePole=(f,hi,sr)=>makeSvf(prewarp(f,sr),2,hi?1:0,hi?-1:1,hi?-1:1);
const bandPass=(f,q,sr)=>makeSvf(prewarp(f,sr),1/q,0,1/q,0), bandStop=(f,q,sr)=>makeSvf(prewarp(f,sr),1/q,1,-1/q,0);
const STEEP={4:[.5412,1.3066],6:[.5176,.7071,1.9319]};
/* a zone's own filters and EQ for one note, as a list of SVF settings. Velocity and key move the cutoff evenly in cents:
   velocity 127 by the full vel amount, half velocity by half of it. x = a random number 0..1 */
function zoneFx(z,key,vel,x,sr,T){
 const o=[],top=Math.min(20000,sr*.45),v=vel/127;
 if(z.fc&&z.fc<sr*.45)o.push(lowPass(z.fc,.7071*10**((z.fq||0)/20),sr));
 (z.fi||[]).forEach((f,i)=>{const j=f.i||i+1,c=f.c*2**(((f.v||0)*v+(f.k||0)*(key-(f.kc??60))+(f.x||0)*x+(T?.['c'+j]||0))/1200),h=clamp(c,10,top),r=10**(clamp((f.r||0)+(T?.['r'+j]||0),0,40)/20),q=.7071*r;
  if(f.g!=null){o.push(f.t=='lsh'?lowShelf(h,f.g,.7071,sr):f.t=='hsh'?highShelf(h,f.g,.7071,sr):bell(h,f.g,Math.max(.1,q),sr));return}
  const [,t,n]=f.t.match(/^(lpf|hpf|bpf|brf)_(\d)p/)||[];if(!t)return;
  /* wide open filters are left out, unless they move (T): then the list has to stay the same */
  if(T);else if(t=='lpf'&&c>=top||t=='hpf'&&c<=10)return;
  if(n==1&&t!='bpf'&&t!='brf')o.push(onePole(h,t=='hpf',sr));
  else if(t=='bpf')o.push(bandPass(h,q,sr));else if(t=='brf')o.push(bandStop(h,q,sr));
  else{const l=STEEP[n]||[.7071];l.forEach((k,i)=>o.push((t=='lpf'?lowPass:highPass)(h,i==l.length-1?k*r:k,sr)))}});
 for(const b of z.pe||[]){const e='e'+b.i,f=clamp(b.f+(b.vf||0)*v+(T?.[e+'f']||0),10,top),g=clamp(b.g+(b.vg||0)*v+(T?.[e+'g']||0),-96,24);if(!T&&Math.abs(g)<.01)continue;
  /* bandwidth in octaves, between the points of half the gain */
  o.push(b.t=='lshelf'?lowShelf(f,g,.7071,sr):b.t=='hshelf'?highShelf(f,g,.7071,sr):bell(f,g,1/(2*Math.sinh(Math.LN2/2*clamp(b.w+(T?.[e+'w']||0),.001,4))),sr))}
 return o}
/* band 0 = low shelf, 1 and 2 = bells, 3 = high shelf */
const eqCoeffs=(i,f,db,q,sr)=>(i==0?lowShelf:i==3?highShelf:bell)(f,db,q,sr);
function svfDb(c,f,sr){
 const w=prewarp(f,sr)/c.g,dr=1-w*w,di=c.k*w,nr=c.m0*dr+c.m2,ni=c.m0*di+c.m1*w;
 return 10*Math.log10(Math.max((nr*nr+ni*ni)/Math.max(dr*dr+di*di,1e-30),1e-18));
}

/* ---- four-band stereo EQ with GAB-1's two-stage 8 ms smoothing ----
   Version 30: a band can be off (v.off: its gain goes to 0, smoothed like every other change) and the outer two can be bells (v.b).
   Between shelf and bell the sound goes over within 32 ms: the old filter runs on beside the new one and fades out, so it does not click */
const STEP=16,OVER=.032;
class Eq{
 constructor(sr){this.sr=sr;this.k=1-Math.exp(-STEP/(.008*sr));this.b=[0,1,2,3].map(i=>({i,w:i,t:[Math.log(1000),0,0],x:null,y:null,c:null,flat:true,mv:false,s:new Float64Array(4),o:null,mix:null,n:0}))}
 set(on,bands){bands.forEach((v,i)=>{const b=this.b[i];b.w=v.b?1:i;b.t=[Math.log(v.f),on&&!v.off?v.g:0,Math.log(v.q)];if(!b.x){b.x=[...b.t];b.y=[...b.t];b.mv=true;b.i=b.w}
   if(b.t.some((t,n)=>t!=b.y[n])){b.mv=true;if(b.flat&&b.t[1]){b.flat=false;b.i=b.w;b.o=null;b.s.fill(0);b.x=[b.t[0],0,b.t[2]];b.y=[...b.x]}}})}
 run(L,R,n){for(const b of this.b){b.mix=null;if(!b.x||(b.flat&&!b.mv))continue;
   if(b.i!=b.w&&!b.o){if(b.flat||!b.c)b.i=b.w;else{b.o={i:b.i,s:b.s,c:null,at:0};b.s=new Float64Array(4);b.i=b.w;b.n++}b.mv=true}
   if(b.o)this.over(b,L,R,n);else for(let o=0;o<n;o+=STEP)this.part(b,L,R,o,Math.min(n,o+STEP))}}
 part(b,L,R,o,e){
  if(b.mv){let near=true;for(let j=0;j<3;j++){b.x[j]+=(b.t[j]-b.x[j])*this.k;b.y[j]+=(b.x[j]-b.y[j])*this.k;if(Math.abs(b.t[j]-b.y[j])>1e-4)near=false}
   if(near){b.x=[...b.t];b.y=[...b.t];b.mv=false}
   if(!b.mv&&b.y[1]==0){b.flat=true;return}
   b.flat=false;b.c=eqCoeffs(b.i,Math.exp(b.y[0]),b.y[1],Math.exp(b.y[2]),this.sr)}
  if(b.flat||!b.c)return;
  svfRun(b.c,b.s,L,R,o,e);
 }
 over(b,L,R,n){const q=b.o,l=L.slice(0,n),r=R.slice(0,n),len=OVER*this.sr;q.c=eqCoeffs(q.i,Math.exp(b.y[0]),b.y[1],Math.exp(b.y[2]),this.sr);
  /* the new one must have its settings before its first part, also when nothing else moves */
  b.c=eqCoeffs(b.i,Math.exp(b.y[0]),b.y[1],Math.exp(b.y[2]),this.sr);
  for(let o=0;o<n;o+=STEP)this.part(b,L,R,o,Math.min(n,o+STEP));svfRun(q.c,q.s,l,r,0,n);
  const m0=Math.min(1,q.at/len),m1=Math.min(1,(q.at+n)/len);mixIn(L,R,l,r,n,m0,m1);b.mix=[m0,m1,q.c];q.at+=n;if(q.at>=len)b.o=null}
 clear(){this.b.forEach(b=>{b.s.fill(0);b.o=null})}
}
/* from l, r over to what is in L, R; m0, m1: how far it is at the start and at the end */
function mixIn(L,R,l,r,n,m0,m1){for(let i=0;i<n;i++){const m=m0+(m1-m0)*(i+1)/n;L[i]=l[i]+(L[i]-l[i])*m;R[i]=r[i]+(R[i]-r[i])*m}}
function svfRun(c,s,L,R,o,e){
 const {a1,a2,a3,m0,m1,m2}=c;let p=s[0],q=s[1],r=s[2],t=s[3];
 for(let i=o;i<e;i++){
  let v0=L[i],v3=v0-q,v1=a1*p+a2*v3,v2=q+a2*p+a3*v3;p=2*v1-p;q=2*v2-q;L[i]=m0*v0+m1*v1+m2*v2;
  v0=R[i];v3=v0-t;v1=a1*r+a2*v3;v2=t+a2*r+a3*v3;r=2*v1-r;t=2*v2-t;R[i]=m0*v0+m1*v1+m2*v2}
 s[0]=p;s[1]=q;s[2]=r;s[3]=t;
}

/* ---- drum compressor, carried over from GAB-1 COMP (CompMath.h): stereo-linked peak detector, soft knee,
   and an envelope that works on the gain reduction itself. Ratio 4:1 and knee 6 dB are GAB-1 COMP's defaults. ---- */
const RATIO=4,KNEE=6;
function reductionDb(level,thr,ratio=RATIO,knee=KNEE){
 const over=level-thr,slope=1-1/ratio;if(2*over<=-knee)return 0;
 if(2*over<knee){const t=over+.5*knee;return slope*t*t/(2*knee)}
 return slope*over;
}
const timeCoeff=(t,sr)=>Math.exp(-1/(Math.max(t,1e-6)*sr));
/* there is no output knob, so half of what a full-scale hit would lose is given back */
const makeupDb=thr=>.5*reductionDb(0,thr);
class Comp{
 constructor(sr){this.sr=sr;this.k=1-Math.exp(-1/(.008*sr));this.env=0;this.w=null;this.top=0}
 set(p){this.p=p;this.ac=timeCoeff(p.att,this.sr);this.rc=timeCoeff(p.rel,this.sr);if(this.w==null){this.w=p.on?p.mix:0;this.thr=p.thr;this.mk=makeupDb(p.thr)}}
 run(L,R,n){
  const p=this.p;if(!p)return;const to=p.on?p.mix:0;if(!p.on&&this.w<1e-5){this.w=0;this.env=0;this.thr=p.thr;this.mk=makeupDb(p.thr);return}
  const k=this.k,c=Math.LN10/20,mt=makeupDb(p.thr),{ac,rc}=this;let {env,w,thr,mk}=this,top=0;
  for(let i=0;i<n;i++){
   thr+=(p.thr-thr)*k;mk+=(mt-mk)*k;w+=(to-w)*k;
   const pk=Math.max(Math.abs(L[i]),Math.abs(R[i])),t=pk>1e-6?reductionDb(8.685889638*Math.log(pk),thr):0;
   env=t+(t>env?ac:rc)*(env-t);if(env>top)top=env;
   const g=1+w*(Math.exp((mk-env)*c)-1);L[i]*=g;R[i]*=g}
  this.env=env;this.w=w;this.thr=thr;this.mk=mk;this.top=Math.max(top,this.top*.9);
 }
}

/* ---- effects: room, hall and plate reverb (an 8-line feedback network) and a stereo delay ---- */
const REV={
 room:{l:[11.3,13.7,16.9,19.1,23.3,27.1,29.9,34.3],s:[.35,1.1],pre:[1,9],ap:[2.3,3.7,5.3,7.9],ag:.55,damp:6500,cut:60,er:.55,mod:0,gain:.46},
 hall:{l:[37.1,43.7,51.1,58.9,66.3,73.7,82.1,89.9],s:[.45,.95],pre:[8,38],ap:[5.1,8.3,12.7,17.9],ag:.62,damp:5200,cut:70,er:.12,mod:.22,gain:.62},
 plate:{l:[14.3,18.1,21.7,26.3,30.1,35.9,40.7,46.3],s:[.5,.9],pre:[0,1],ap:[3.1,4.9,7.3,10.7],ag:.7,damp:12000,cut:130,er:0,mod:.12,gain:.5}
};
const ER=[[4.3,.8,.2],[7.9,.15,.75],[12.7,.6,.35],[18.1,.3,.55],[24.9,.45,.2],[31.7,.15,.4]];
const isDelay=t=>t=='delay'||t=='sdelay';
const XF=.05;/* seconds a delay or a reverb takes to cross over to a new time or size */
const DELAY_CUT=15400/300;/* the delays' HIGH CUT runs from 300 Hz to 15.4 kHz, then it is open */
class Fx{
 constructor(sr){this.sr=sr;this.lc=0;this.ls=new Float64Array(4);this.type='';this.g=0;this.idle=true;this.quiet=0;this.want=null}
 set(p){this.want=p;if(!this.type)this.load(p.type)}
 load(type){const sr=this.sr;this.mode=this.want.mode;this.type=type;this.g=0;this.idle=true;this.lp=[0,0];this.hp=[0,0];this.first=true;
  if(isDelay(type)){this.near=this.far=undefined;const n=2**Math.ceil(Math.log2(sr*4.1));this.bl=new Float32Array(n);this.br=new Float32Array(n);this.mask=n-1;this.w=0;return}
  if(type=='mod'){const n=2**Math.ceil(Math.log2(sr*.06));this.bl=new Float32Array(n);this.br=new Float32Array(n);this.mask=n-1;this.w=0;this.ph=0;this.ap=new Float64Array(12);this.fl=this.fr=0;return}
  const n=2**Math.ceil(Math.log2(sr*.16));this.mask=n-1;this.w=0;this.line=Array.from({length:8},()=>new Float32Array(n));this.len=new Float64Array(8);this.le2=new Float64Array(8);this.xf=0;this.fb=new Float64Array(8);this.d=new Float64Array(8);
  this.ap=Array.from({length:8},()=>new Float32Array(n));const o=2**Math.ceil(Math.log2(sr*.45));this.pm=o-1;this.pl=new Float32Array(o);this.pr=new Float32Array(o);this.ph=0;this.pre=0}
 /* low cut in front of the effect, 12 dB per octave; f = 0 is off */
 lowCut(f,L,R,n){
  const to=Math.log(f||10);if(!f&&(!this.lc||this.lc<Math.log(11))){this.lc=0;return}
  if(!this.lc)this.ls.fill(0);this.lc=this.lc?this.lc+(to-this.lc)*(1-Math.exp(-n/(.02*this.sr))):to;svfRun(highPass(Math.exp(this.lc),.7071,this.sr),this.ls,L,R,0,n)}
 run(L,R,outL,outR,n){
  const p=this.want;if(!p)return;
  let pk=0;for(let i=0;i<n;i++){const a=Math.abs(L[i])+Math.abs(R[i]);if(a>pk)pk=a}
  if(this.idle)this.mode=p.mode;
  if(pk>1e-6){this.idle=false;this.quiet=0}
  if(this.type!=p.type&&(this.idle||this.g<.001))this.load(p.type),this.idle=pk<=1e-6;
  if(this.idle){this.lc=0;this.ls.fill(0);return}
  this.lowCut(p.low||0,L,R,n);
  const to=this.type==p.type&&this.mode===p.mode?p.level??1:0,g0=this.g;this.g+=(to-this.g)*(1-Math.exp(-n/(.012*this.sr)));if(Math.abs(to-this.g)<.001)this.g=to;
  const o=isDelay(this.type)?this.delay(L,R,outL,outR,n,g0):this.type=='mod'?this.modul(L,R,outL,outR,n,g0):this.reverb(L,R,outL,outR,n,g0);
  if(o<1e-6&&pk<=1e-6){this.quiet+=n;if(this.quiet>this.sr*4.2)this.idle=true}else this.quiet=0;
 }
 /* one delay in mono whose repeats go left, right, left ... : spread 0 keeps them all in the middle, 1 puts them hard left and right.
    The stereo delay keeps both sides apart, and spread makes the left repeat earlier and the right one later, by up to 12 % each.
    'right' gives the right side a time of its own (tempo sync). A new time comes in by a short crossfade (version 27): gliding to it, as before,
    bent the pitch of all repeats for a moment, also when only the tempo changed */
 delay(L,R,oL,oR,n,g0){
  const p=this.want.type==this.type?this.want:this.last||this.want,sr=this.sr,m=this.mask,wide=this.type=='sdelay',sp=p.spread||0;this.last=p;
  const T=clamp(p.time*sr*(wide?1-.12*sp:1),32,m-8),U=clamp((wide&&p.right||p.time)*sr*(wide?1+.12*sp:1),32,m-8),bl=this.bl,br=this.br,fb=p.fb,tone=p.tone;if(this.first){this.T=this.T2=T;this.U=this.U2=U;this.xf=0;this.sp=sp;this.first=false}
  /* tone only darkens: 1 leaves the repeats as they are */
  const kl=1-Math.exp(-TAU*Math.min(.45*sr,tone<1?300*DELAY_CUT**tone:16000)/sr),kh=1-Math.exp(-TAU*30/sr);
  this.sp+=(sp-this.sp)*(1-Math.exp(-n/(.03*sr)));const an=(1+(wide?0:this.sp))*Math.PI/4,near=Math.SQRT2*Math.sin(an),far=Math.max(0,Math.SQRT2*Math.cos(an));
  const dn=(near-(this.near??near))/n,df=(far-(this.far??far))/n;let ne=this.near??near,fa=this.far??far;this.near=near;this.far=far;
  let w=this.w,[lpl,lpr]=this.lp,[hl,hr]=this.hp,t=this.T,u=this.U,t2=this.T2,u2=this.U2,x2=this.xf,pk=0;const xs=1/(XF*sr),rd=(b,q)=>{const i=Math.floor(q),f=q-i;return b[i&m]*(1-f)+b[(i+1)&m]*f},dg=(this.g-g0)/n;let g=g0;
  for(let i=0;i<n;i++){
   let a=rd(bl,w-t),b=rd(br,w-u);if(x2>0){a+=(rd(bl,w-t2)-a)*x2;b+=(rd(br,w-u2)-b)*x2;x2+=xs;if(x2>=1){x2=0;t=t2;u=u2}}else if(t!=T||u!=U){t2=T;u2=U;x2=xs}
   lpl+=(a-lpl)*kl;lpr+=(b-lpr)*kl;hl+=(lpl-hl)*kh;hr+=(lpr-hr)*kh;a=lpl-hl;b=lpr-hr;
   if(wide){bl[w&m]=L[i]+a*fb;br[w&m]=R[i]+b*fb}else{bl[w&m]=(L[i]+R[i])*.5+b*fb;br[w&m]=a*fb}
   w++;g+=dg;let x=a,y=b;if(!wide){ne+=dn;fa+=df;x=a*ne+b*fa;y=a*fa+b*ne}
   oL[i]+=x*g;oR[i]+=y*g;const q=Math.abs(a)+Math.abs(b);if(q>pk)pk=q}
  this.w=w;this.lp=[lpl,lpr];this.hp=[hl,hr];this.T=t;this.U=u;this.T2=t2;this.U2=u2;this.xf=x2;return pk;
 }
 /* chorus, phaser or flanger. The strip itself stays in the mix, so what comes back here is only the moving part.
    Chorus: three voices, left, middle and right, a third of a turn apart. Flanger: one short delay per side. Phaser: six stages per side */
 modul(L,R,oL,oR,n,g0){
  const p=this.want.type==this.type?this.want:this.last||this.want,sr=this.sr,m=this.mask,bl=this.bl,br=this.br,ap=this.ap;this.last=p;
  /* a new mode comes in once the old one and its feedback have faded out */
  if(this.mode!==p.mode&&this.g<.001){this.mode=p.mode;ap.fill(0);this.dep=null;this.fb=0}
  const mode=this.mode,rate=p.rate,D=p.depth*(mode==0?Math.min(.0045,.03/(TAU*rate)):Math.min(1,1.5/rate)),F=mode===p.mode?p.fb*[.5,.85,.92][mode]:0;
  if(this.first){this.dep=null;this.fb=F;this.first=false}this.dep??=D;
  const kt=1-Math.exp(-1/(.03*sr)),kl=p.tone<1?1-Math.exp(-TAU*Math.min(.45*sr,500*36**p.tone)/sr):1,kh=1-Math.exp(-TAU*80/sr),dp=rate/sr,dg=(this.g-g0)/n;
  /* 4-point interpolation: a straight line between two samples would dull the sound as the delay moves */
  const at=(b,r)=>{const i=Math.floor(r),f=r-i,A=b[(i-1)&m],B=b[i&m],C=b[(i+1)&m],E=b[(i+2)&m];return ((.5*(E-A)+1.5*(B-C))*f+(A-2.5*B+2*C-.5*E))*f*f+.5*(C-A)*f+B};
  let w=this.w,ph=this.ph,dep=this.dep,fb=this.fb,g=g0,pk=0,{fl,fr}=this,[lpl,lpr]=this.lp,[hl,hr]=this.hp;
  for(let i=0;i<n;i++){
   dep+=(D-dep)*kt;fb+=(F-fb)*kt;ph+=dp;g+=dg;hl+=(fl-hl)*kh;hr+=(fr-hr)*kh;const x=L[i]+(fl-hl)*fb,y=R[i]+(fr-hr)*fb;let a,b;bl[w&m]=x;br[w&m]=y;
   if(mode==1){const f=s=>{const q=Math.tan(Math.PI*Math.min(.4,750*4.5**(dep*Math.sin(TAU*(ph+s)))/sr));return (q-1)/(q+1)},c=f(0),d=f(.2);a=x;b=y;
    for(let j=0;j<6;j++){let z=ap[j];const u=a-c*z;a=c*u+z;ap[j]=u;z=ap[j+6];const v=b-d*z;b=d*v+z;ap[j+6]=v}
    fl=a;fr=b;const k=Math.sqrt(1-fb*fb);a*=k;b*=k}
   else{
    if(mode==2){const d=s=>w-Math.max(3,.0019*3.75**(dep*Math.sin(TAU*(ph+s)))*sr);a=fl=at(bl,d(0));b=fr=at(br,d(.25));const k=Math.sqrt(1-fb*fb);a*=k;b*=k}
    else{const d=(o,s)=>w-(o+dep*Math.sin(TAU*(ph+s)))*sr,q=d(.0135,1/3),c=.55*.5*(at(bl,q)+at(br,q));fl=at(bl,d(.0105,0));fr=at(br,d(.0165,2/3));a=.8*fl+c;b=.8*fr+c}}
   w++;lpl+=(a-lpl)*kl;lpr+=(b-lpr)*kl;oL[i]+=lpl*g;oR[i]+=lpr*g;const q=Math.abs(a)+Math.abs(b);if(q>pk)pk=q}
  this.ph=ph%1;this.w=w;this.dep=dep;this.fb=fb;this.fl=fl;this.fr=fr;this.lp=[lpl,lpr];this.hp=[hl,hr];return pk;
 }
 reverb(L,R,oL,oR,n,g0){
  const c=REV[this.type],p=this.want.type==this.type?this.want:this.last||this.want,sr=this.sr,ms=sr/1000,m=this.mask,pm=this.pm;this.last=p;
  const sc=c.s[0]+c.s[1]*p.size,tone=p.tone,T60=p.decay*1.2,len=this.len,fb=this.fb,ln=this.line,ap=this.ap,d=this.d,ag=c.ag;
  const pre=(c.pre[0]+(c.pre[1]-c.pre[0])*p.size)*ms+(p.pre||0)*sr;const le2=this.le2;if(this.first){this.pre=this.pr2=pre;for(let j=0;j<8;j++)len[j]=le2[j]=c.l[j]*sc*ms;this.first=false}
  /* a new SIZE or PRE-DELAY crosses over, as in the delay: nothing in the tail is bent */
  if(!this.xf&&(this.pre!=pre||len[0]!=c.l[0]*sc*ms)){this.pr2=pre;for(let j=0;j<8;j++)le2[j]=c.l[j]*sc*ms;this.xf=1e-9}
  let x2=this.xf;const xs=1/(XF*sr);
  const kd=1-Math.exp(-TAU*Math.min(.45*sr,c.damp*5**((tone-.5)*2))/sr),kl=1-Math.exp(-TAU*Math.min(.45*sr,(tone<.5?1200*15**(tone*2):18000))/sr),kh=1-Math.exp(-TAU*c.cut*(p.thin??1)/sr);
  const wet=c.gain*T60**-.3,dg=(this.g-g0)/n,k=[];let g=g0,pk=0;
  for(let j=0;j<8;j++)fb[j]=10**(-3*len[j]/(T60*sr));
  for(let j=0;j<8;j++)k[j]=Math.max(1,Math.round(c.ap[j>>1]*ms*(j&1?1.09:1)*(.7+.5*p.size)));
  let w=this.w,[lpl,lpr]=this.lp,[hl,hr]=this.hp,ph=this.ph;const dp=TAU*.7/sr;
  for(let i=0;i<n;i++){
   this.pl[w&pm]=L[i];this.pr[w&pm]=R[i];if(x2>0&&(x2+=xs)>=1){x2=0;this.pre=this.pr2;len.set(le2);for(let j=0;j<8;j++)fb[j]=10**(-3*len[j]/(T60*sr))}
   const pi=w-Math.round(this.pre);let a=this.pl[pi&pm],b=this.pr[pi&pm],ea=0,eb=0;if(x2>0){const q=w-Math.round(this.pr2);a+=(this.pl[q&pm]-a)*x2;b+=(this.pr[q&pm]-b)*x2}
   if(c.er)for(let e=0;e<6;e++){const q=pi-Math.round(ER[e][0]*sc*ms),x=this.pl[q&pm]+this.pr[q&pm];ea+=x*ER[e][1];eb+=x*ER[e][2]}
   for(let j=0;j<8;j+=2){let z=ap[j][(w-k[j])&m],y=a+z*ag;ap[j][w&m]=y;a=z-y*ag;z=ap[j+1][(w-k[j+1])&m];y=b+z*ag;ap[j+1][w&m]=y;b=z-y*ag}
   ph+=dp;const mo=c.mod*ms*Math.sin(ph);let sum=0,sl=0,sr2=0;
   for(let j=0;j<8;j++){const q=j==2||j==7?mo:j==5?-mo:0,r=w-len[j]-q,ri=Math.floor(r),f=r-ri;let x=ln[j][ri&m]*(1-f)+ln[j][(ri+1)&m]*f;if(x2>0){const r=w-le2[j]-q,ri=Math.floor(r),f=r-ri;x+=(ln[j][ri&m]*(1-f)+ln[j][(ri+1)&m]*f-x)*x2}
    d[j]+=(x*fb[j]-d[j])*kd;sum+=d[j];const s=j&2?-x:x;if(j&1)sr2+=s;else sl+=s}
   sum*=.25;for(let j=0;j<8;j++)ln[j][w&m]=d[j]-sum+(j&1?b:a)*(j&4?-.5:.5);
   w++;a=sl+ea*c.er;b=sr2+eb*c.er;lpl+=(a-lpl)*kl;lpr+=(b-lpr)*kl;hl+=(lpl-hl)*kh;hr+=(lpr-hr)*kh;
   g+=dg;a=(lpl-hl)*wet;b=(lpr-hr)*wet;oL[i]+=a*g;oR[i]+=b*g;const q=Math.abs(a)+Math.abs(b);if(q>pk)pk=q}
  if(ph>TAU)ph-=TAU;this.ph=ph;this.w=w;this.xf=x2;this.lp=[lpl,lpr];this.hp=[hl,hr];return pk;
 }
}

/* ---- Rotary: a rotating-speaker cabinet, inserted on one instrument strip after its EQ. Drive, then a split at 800 Hz into a horn and a drum
   that turn in opposite directions, each with its own weight: the horn changes speed quickly, the drum slowly. Two microphones listen, WIDTH apart.
   Switched off (and faded out) it passes the sound through untouched. p: on, fast, drive 0..1, slow and quick in Hz (horn), ramp in s, width, mix, mode 'A' or 'B' ---- */
const lnCosh=x=>{const a=Math.abs(x);return a+Math.log1p(Math.exp(-2*a))-Math.LN2};
/* the ways the sound takes from a rotor to a microphone: straight, and by way of the cabinet's walls. Each with its own strength, how much it
   depends on where the rotor points (0 to 1), its angle, how the angle and the time differ between the microphones, its time and its swing in ms.
   Several of them together make every tone move in its own way. Fitted to measurements of a well-known rotary speaker plugin, tone by tone */
const HORN=[
  [1,0.822,0,0,1.3,0,0.447],
  [0.759,0.83,0.068,0.964,1.749,0.144,0.454],
  [0.542,0.674,-3.025,-0.249,2.946,0.153,0.297],
  [0.253,0.758,0.195,0.639,4.694,-0.187,0.163],
  [0.284,0.303,-1.53,-0.98,6.05,-0.343,0.508]],
 DRUM=[
  [1,0.289,0,0,1.6,0,0.46],
  [0.789,0.329,-1.323,0.337,3.54,0.46,0.03],
  [0.485,0.704,-2.741,-0.16,3.252,0.438,0.471],
  [0.654,0.547,-1.842,-0.446,7.279,0.596,0.557]],
 STILL=[0.716, 2.586, 0.388];/* highs that reach the microphone without the horn's movement: strength, time, difference between the sides */
/* MODE A (version 26), fitted to new recordings of the same cabinet at its normal settings, note by note. Its bass rotor stays calm between 200 and 300 Hz and
   moves both sides together; MODE B is the rotary of versions 21 to 25. WIDTH moves only the horn's microphones in mode A, the bass rotor's follow near 0 */
const HORNA=[
  [1,0.647,0,0,1.3,0,0.407],
  [0.299,0.637,1.28,0.018,1.927,0.052,0.337],
  [0.853,0.761,-1.278,0.219,2.956,-0.013,0.311],
  [0.612,0.412,-2.347,0.108,4.998,0.208,0.519],
  [0.253,0.819,0.659,-0.46,4.815,-0.054,0.139]],
 DRUMA=[
  [1,0.454,0,0,1.6,0,0.467],
  [0.872,0.915,1.633,1.0,2.133,0.6,0.51],
  [0.546,0.0,-1.578,0.522,2.523,-0.599,0.6],
  [0.265,0.622,2.108,-0.642,5.789,-0.12,0.348],
  [0.163,1.0,-1.845,-0.871,9.223,0.099,0.6]],
 STILLA=[0.223, 3.400, 0.107];
class Rotary{
 constructor(sr){this.sr=sr;const n=2**Math.ceil(Math.log2(sr*.05));this.h=new Float32Array(n);this.d=new Float32Array(n);this.q=new Float32Array(n);this.mask=n-1;this.w=0;this.a=0;this.rd=ROOM.map(x=>Math.round(x*sr/1000));this.rg=this.rd.map(x=>10**(-3*x/(.55*sr)));this.rm=this.rd.map(()=>new Float32Array(n));this.rz=new Float64Array(5);this.b=.3;this.va=this.vb=null;this.on=0;this.x=null;this.lv=0;
  this.lo=new Float32Array(BLK);this.hi=new Float32Array(BLK);this.z=new Float32Array(BLK);this.md='B';this.wt=0;this.k=new Float64Array(2*8*10);this.wd=null;this.clear()}
 clear(){this.h.fill(0);this.d.fill(0);this.q.fill(0);this.s=[0,1,2,3].map(()=>new Float64Array(4));this.u=null;this.dc=0;this.rm.forEach(a=>a.fill(0));this.rz.fill(0);this.t=new Float64Array(8);this.e=new Float64Array(8)}
 /* the rotors keep their speed changes going while nothing sounds */
 turn(p,n){if(!p)return;const f=p.fast?p.quick:p.slow,g=f*(this.md=='A'?p.fast?1.01:.85:.96);if(this.va==null){this.va=f;this.vb=g}
  const up=f>this.va,r=Math.max(.05,p.ramp)/2.3,k=(t)=>1-Math.exp(-n/(t*this.sr));this.va+=(f-this.va)*k(up?r:r*1.35);this.vb+=(g-this.vb)*k(g>this.vb?r*3.4:r*4)}
 /* everything that depends on WIDTH only: for each side and way the strength, and sine and cosine of its angle. The microphones stand opposite each other (180 degrees) at the top */
 ways(W){this.wd=W;const K=this.k,ms=this.sr/1000,M=MODEL[this.md];let o=0;for(let c=-1;c<2;c+=2)for(const T of [M.horn,M.drum])for(const [g,d,ph,ka,D,dl,E] of T){const w=T==DRUMA?Math.min(1,W/(Math.PI/4))*Math.PI*.45:W,a=c*w*(1+ka)+ph;K[o]=g*(1-d*.5);K[o+1]=g*d*.5;K[o+2]=Math.cos(a);K[o+3]=Math.sin(a);K[o+4]=(D+c*w/(Math.PI/2)*dl)*ms;K[o+5]=E*ms*M.steady;o+=8}}
 /* boost: how much the equalizer in front adds, as a factor. DRIVE takes most of it back before the curve and gives it back behind it; it also follows
   the level itself, slowly and only in part. So playing harder still drives it, but the equalizer or a loud sample hardly does */
 run(L,R,n,p,boost=1){
  /* the other mode: fades to the plain sound, changes over, waits until the echoes of the old mode are gone, and fades in again: no click */
  const md=p?p.mode||'B':this.md;let on=!!p&&p.on;if(md!=this.md){if(this.on<5e-4){this.md=md;this.wd=null;this.wt=on&&this.on?.06*this.sr:0}else on=false}
  const wt=on&&this.wt>0;if(wt){this.wt-=n;on=false}else this.wt=0;
  if(!p||!on&&this.on<1e-4&&!wt){if(this.on){this.on=0;this.clear()}this.turn(p,n);return}
  const {sr,mask:m,h,d,q:st,lo,hi,z,t,e:E}=this,k=1-Math.exp(-n/(.02*sr)),a0=this.va??0,b0=this.vb??0;this.turn(p,n);
  const X=this.x??(this.x={dr:p.drive,wi:p.width,mx:p.mix}),mx0=X.mx,on0=this.on;X.dr+=(p.drive-X.dr)*k;X.wi+=(p.width-X.wi)*k;X.mx+=(p.mix-X.mx)*k;this.on+=((on?1:0)-on0)*k;if(on&&this.on>.9999)this.on=1;const M=MODEL[this.md];
  if(Math.abs(p.width-X.wi)<1e-4)X.wi=p.width;const wa=(1-(1-X.wi)**1.5)*Math.PI/2,sw=.5*M.wide*X.wi;/* the horn is spread a little more, the bass stays solid */if(this.wd!==wa)this.ways(wa);
  /* drive: a round, slightly uneven curve. It is worked out from its integral, which keeps harsh aliasing away; loudness is held at a usual playing level.
     At 0 it is a straight wire. The more drive, the more the highs are held back in front of the curve and behind it: warm, with rounded edges */
  let ee=0;for(let i=0;i<n;i++){const x=(L[i]+R[i])*.5;ee+=x*x}ee/=n;if(ee>1e-5)this.lv+=(clamp(Math.log(Math.sqrt(ee)/boost/.1),-2,2)-this.lv)*(1-Math.exp(-n/(3*sr)));
  const cp=Math.exp(-.75*Math.log(boost)-.35*clamp(this.lv,-1,1)),ci=1/cp,dry=1-Math.min(1,X.dr/.06),dr=X.dr,g=.15+9*dr**1.7,bias=.54*Math.min(1.2,dr),tb=Math.tanh(bias),G=.3/(Math.tanh(g*.3)),kd=1-Math.exp(-TAU*12/sr),kw=1-Math.exp(-TAU*1800/sr),wm=.28*Math.min(1,dr*1.5),kr=1-Math.exp(-TAU*Math.min(.45*sr,5200)/sr),rn=.55*Math.min(1,dr*1.2);let u=this.u??bias,F=lnCosh(u),dc=this.dc;
  for(let i=0;i<n;i++){const x0=(L[i]+R[i])*.5;let x=x0*cp;E[0]+=(x-E[0])*kw;x=E[0]+(x-E[0])*(1-wm);const v=x*g+bias,Fv=lnCosh(v),e=v-u;let y=(Math.abs(e)>1e-4?(Fv-F)/e:Math.tanh((v+u)*.5))-tb;u=v;F=Fv;dc+=(y-dc)*kd;y=(y-dc)*G;E[1]+=(y-E[1])*kr;y=(y+(E[1]-y)*rn)*ci;lo[i]=hi[i]=y+(x0-y)*dry}
  this.u=u;this.dc=dc;
  const lp=lowPass(800,.7071,sr),hp=highPass(800,.7071,sr);z.fill(0);svfRun(lp,this.s[0],lo,z,0,n);z.fill(0);svfRun(lp,this.s[1],lo,z,0,n);z.fill(0);svfRun(hp,this.s[2],hi,z,0,n);z.fill(0);svfRun(hp,this.s[3],hi,z,0,n);
  let w=this.w,A=this.a,B=this.b;const at=(b,q)=>{const i=Math.floor(q),f=q-i,a=b[(i-1)&m],c=b[i&m],e=b[(i+1)&m],g=b[(i+2)&m];return ((.5*(g-a)+1.5*(c-e))*f+(a-2.5*c+2*e-.5*g))*f*f+.5*(e-a)*f+c},
   da=(this.va-(a0||this.va))/n,db=(this.vb-(b0||this.vb))/n,K1=1-Math.exp(-TAU*2600/sr),KS=1-Math.exp(-TAU*1500/sr),K=this.k,nh=M.horn.length,nd=M.drum.length,HG=M.hg,DG=M.dg,sg=M.still[0],s0=(M.still[1]-X.wi*M.still[2])*sr/1000,s1=(M.still[1]+X.wi*M.still[2])*sr/1000;let va=a0||this.va,vb=b0||this.vb;
  const [r0,r1,r2,r3]=this.rm,[l0,l1,l2,l3]=this.rd,[g0,g1,g2,g3]=this.rg,rz=this.rz,kz=1-Math.exp(-TAU*3200/sr),kb=1-Math.exp(-TAU*220/sr),rw=Math.min(1,X.wi)*RMG;
  /* the rotors turn a little with every sample, so sine and cosine need to be worked out only twice */
  for(let i=0;i<n;i++){const mx=(mx0+(X.mx-mx0)*i/n)*(on0+(this.on-on0)*i/n);
   va+=da;vb+=db;A+=TAU*va/sr;B-=TAU*vb/sr;h[w&m]=hi[i];d[w&m]=lo[i];t[2]+=(hi[i]-t[2])*KS;st[w&m]=(hi[i]-t[2])*sg;
   const ca=Math.cos(A),sa=Math.sin(A),cb=Math.cos(B),sb=Math.sin(B);let o=0,y=0,Y=0,hs=0;
   for(let c=0;c<2;c++){let j=at(st,w-(c?s1:s0));
    for(let r=0;r<nh;r++,o+=8){const x=ca*K[o+2]-sa*K[o+3];let v=at(h,w-K[o+4]+K[o+5]*x);if(!r){/* the direct way is also duller when the horn points away */t[c]+=(v-t[c])*K1;v=t[c]+(v-t[c])*(.65+.35*x)}j+=v*(K[o]+K[o+1]*x)}
    j*=HG;hs+=c?-j:j;for(let r=0;r<nd;r++,o+=8){const x=cb*K[o+2]-sb*K[o+3];j+=DG*at(d,w-K[o+4]+K[o+5]*x)*(K[o]+K[o+1]*x)}
    if(c)Y=j;else y=j}
   const a=rz[0]+=(r0[(w-l0)&m]*g0-rz[0])*kz,b=rz[1]+=(r1[(w-l1)&m]*g1-rz[1])*kz,c=rz[2]+=(r2[(w-l2)&m]*g2-rz[2])*kz,e=rz[3]+=(r3[(w-l3)&m]*g3-rz[3])*kz,sm=(a+b+c+e)*.5,q=(y+Y)*.5,v=q-(rz[4]+=(q-rz[4])*kb),p=w&m;
   r0[p]=v+a-sm;r1[p]=v+b-sm;r2[p]=v+c-sm;r3[p]=v+e-sm;const M=(a+b+c+e)*RMG,S=(a-b+c-e)*rw;{const s=hs*sw;y+=s;Y-=s}y+=M+S;Y+=M-S;
   w++;L[i]+=(y-L[i])*mx;R[i]+=(Y-R[i])*mx}
  this.w=w;this.a=A%TAU;this.b=B%TAU}
}
/* reflections and room are kept back a little against the direct sound: close microphones */
const NEAR=.62,WIDE=.3,STEADY=.93;for(const T of [HORN,DRUM])for(const x of T.slice(1))x[0]*=NEAR;
/* loudness (hg, dg) as in version 20, and the same in both modes */
const MODEL={A:{horn:HORNA,drum:DRUMA,still:STILLA,hg:1,dg:.73,wide:0,steady:1},B:{horn:HORN,drum:DRUM,still:STILL,hg:.98,dg:1.1,wide:WIDE,steady:STEADY}};
const ROOM=[17.3,23.9,31.1,41.7],RMG=.06;/* a small, soft room around the cabinet: four delays in ms that feed each other, about half a second long */

/* ---- LOOP SUSTAIN: the middle of a sample goes round with a long crossfade ----
   h = {a, b: start and end, as a part of the sample, or auto; x: crossfade, as a part of the loop; m: LEVEL MATCH, 0 to 1; f: FADE OUT, 0 = none,
   1 = as fast as the sample itself fades}. The end is moved by up to 30 ms to where the waveform fits best. LEVEL MATCH follows the level all through
   the loop, lows and highs apart, because a piano gets darker as it fades, and holds both where they were at the start. Kept with the sample */
const LG=512,LSPLIT=900;
/* energy of a sample's lows and highs in steps of 512 samples. Worked out when the sample is loaded, not in the audio thread */
function bandEnv(l,r,sr){const n=Math.ceil(l.length/LG),e=[new Float32Array(n),new Float32Array(n)],k=1-Math.exp(-TAU*LSPLIT/sr);let a=0,b=0;
 for(let g=0,i=0;g<n;g++){let u=0,v=0;const t=Math.min(l.length,i+LG),c=t-i;for(;i<t;i++){a+=(l[i]-a)*k;let h=l[i]-a;u+=a*a;v+=h*h;if(r){b+=(r[i]-b)*k;h=r[i]-b;u+=b*b;v+=h*h}}e[0][g]=u/c;e[1][g]=v/c}
 return e}
/* what lows and highs are multiplied by at a place in the loop */
function gainAt(a,q,p){const u=Math.max(0,Math.min(a.length-1.001,p/LG-.5-q.g0)),i=u|0;return a[i]+(a[i+1]-a[i])*(u-i)}
function padLoop(x,h,sr){
 const ma=h.m??1,key=(h.auto?'auto|'+h.x:[h.a,h.b,h.x].join('|'))+'|'+ma;if(x.pl?.key==key)return x.pl;
 const n=x.n,[a,b]=h.auto?x.al||[.3,.8]:[h.a,h.b],l=x.l,r=x.r||l;let ls=Math.round(clamp(a,0,.98)*n),le=Math.round(clamp(Math.max(b,a+.01),0,1)*(n-3));le=Math.max(le,Math.min(n-3,ls+Math.round(.05*sr)));
 if(le-ls<.02*sr)return x.pl={key,ok:false};
 const W=Math.min(Math.round(.09*sr),ls,le-ls)|0,M=Math.min(Math.round(.03*sr),(le-ls)>>2),st=Math.max(1,W>>7),m=i=>l[i]+r[i];
 /* how alike the stretch before the end and the stretch before the start are, for an end moved by d */
 const like=(d,s)=>{let p=0,q=0,o=0;for(let i=1;i<=W;i+=s){const u=m(le+d-i),v=m(ls-i);p+=u*u;q+=v*v;o+=u*v}return o/Math.sqrt(p*q+1e-20)};
 let best=-2,D=0;if(W>16){for(let d=-M;d<=0;d+=3){const c=like(d,st);if(c>best){best=c;D=d}}const c0=D;for(let d=Math.max(-M,c0-3);d<=Math.min(0,c0+3);d++){const c=like(d,st);if(c>best){best=c;D=d}}}
 le+=D;const X=Math.max(1,Math.min(Math.round(h.x*(le-ls)),ls,le-ls));
 /* the level around each point, over about a third of a second, or less in a short loop */
 const E=x.be||(x.be=bandEnv(l,x.r,sr)),g0=Math.floor((ls-X)/LG),N=Math.ceil(le/LG)-g0+2,w=Math.max(1,Math.min(Math.round(.17*sr/LG),Math.round((le-ls)/LG/4))),
  lev=e=>Float64Array.from({length:N},(_,i)=>{let s=0,c=0;for(let d=-w;d<=w;d++){const g=g0+i+d;if(g<0||g>=e.length)continue;const k=1-Math.abs(d)/(w+1);s+=e[g]*k;c+=k}return 10*Math.log10(s/(c||1)+1e-12)}),
  at=(L,p)=>{const q=clamp(p/LG-.5-g0,0,N-1.001),i=q|0;return L[i]+(L[i+1]-L[i])*(q-i)};
 const lo=lev(E[0]),hi=lev(E[1]),l0=at(lo,ls),h0=at(hi,ls),gl=new Float32Array(N),gh=new Float32Array(N);
 for(let i=0;i<N;i++){const u=clamp(l0-lo[i],-24,24),v=clamp(h0-hi[i],-24,24);gl[i]=10**(u*ma/20);gh[i]=10**(clamp(v,u-12,u+12)*ma/20)}
 /* exactly 1 where the loop starts, so that nothing jumps when a note gets there */
 const u=at(gl,ls),v=at(gh,ls);for(let i=0;i<N;i++){gl[i]/=u;gh[i]/=v}
 /* how fast the sample fades by itself, in dB for each of its samples: a straight line through the level of the loop */
 const fall=L=>{const a=Math.max(0,Math.floor(ls/LG)-g0),b=Math.min(N-1,Math.floor(le/LG)-g0),c=b-a+1;if(c<4)return 0;let sx=0,sy=0,xx=0,xy=0;for(let i=a;i<=b;i++){sx+=i;sy+=L[i];xx+=i*i;xy+=i*L[i]}return Math.max(0,-(c*xy-sx*sy)/(c*xx-sx*sx)/LG)};
 return x.pl={key,ok:true,ma,ls,le,X,c:clamp(best,0,1),g0,gl,gh,fl:fall(lo),fh:fall(hi)}}

/* ---- SHIMMER of a pad, carried over from GAB REVERB (its Lush mode): the pad goes into a slowly drifting reverb, comes out an octave higher,
   then with the fifth above it and two octaves up as well, and is blurred by a second reverb. ---- */
const LUSH={l:[41.3,47.9,55.7,63.1,71.9,79.3,87.7,97.1],s:[.5,.9],pre:[10,40],ap:[5.9,9.1,13.9,19.3],ag:.64,cut:70,gain:.6};
class Tank{
 constructor(sr){this.sr=sr;const p=x=>2**Math.ceil(Math.log2(x)),n=p(sr*.17),o=p(sr*.1);this.mask=n-1;this.pm=o-1;
  this.line=Array.from({length:8},()=>new Float32Array(n));this.ap=Array.from({length:8},()=>new Float32Array(n));this.pl=new Float32Array(o);this.pr=new Float32Array(o);
  this.fb=new Float64Array(8);this.d=new Float64Array(8);this.ri=new Float64Array(8);this.clear()}
 clear(){for(let j=0;j<8;j++){this.line[j].fill(0);this.ap[j].fill(0)}this.pl.fill(0);this.pr.fill(0);this.d.fill(0);this.w=0;this.mp=Float64Array.from({length:8},(_,j)=>j*2.399);this.wp=Float64Array.from({length:8},(_,j)=>j*1.3);this.lp=[0,0];this.hp=[0,0];this.x=null}
 /* starts in step with another tank, so that the two can be put together later */
 like(o){this.w=o.w;this.mp.set(o.mp);this.wp.set(o.wp);this.x=o.x}
 /* takes in what rings in another tank that runs in step with it; k: how loud its own part still is */
 add(o,k){const z=(a,b,ms,m)=>{for(let i=Math.ceil(ms*this.sr/1000)+4,r=this.w-i;i>=0;i--,r++)a[r&m]=a[r&m]*k+b[r&m]};for(let j=0;j<8;j++){z(this.line[j],o.line[j],120,this.mask);z(this.ap[j],o.ap[j],30,this.mask);this.d[j]=this.d[j]*k+o.d[j]}
  z(this.pl,o.pl,45,this.pm);z(this.pr,o.pr,45,this.pm);for(let i=0;i<2;i++)this.hp[i]=this.hp[i]*k+o.hp[i]}
 /* p: size 0 to 1, t60 in s, pre in samples, damp in Hz, mod 0 to 1; replaces what is in oL, oR */
 run(p,L,R,oL,oR,n){
  const c=LUSH,sr=this.sr,ms=sr/1000,m=this.mask,pm=this.pm,{fb,line:ln,ap,d,mp,wp}=this,ag=c.ag,sc=c.s[0]+c.s[1]*p.size,k=[],len=c.l.map(x=>x*sc*ms);
  const kd=1-Math.exp(-TAU*Math.min(.45*sr,p.damp)/sr),kh=1-Math.exp(-TAU*c.cut*p.thin/sr),wet=c.gain*p.t60**-.3,depth=p.mod*1.1*ms,rate=.35+.75*p.mod;
  for(let j=0;j<8;j++){fb[j]=10**(-3*len[j]/(p.t60*sr));k[j]=Math.max(1,Math.round(c.ap[j>>1]*ms*(j&1?1.09:1)*(.7+.5*p.size)))}
  /* every line drifts at its own speed, with a second slower drift on top, so it never sounds like a regular wobble. Worked out once a block, straight in between */
  const x0=this.x,x1=new Float64Array(8);for(let j=0;j<8;j++){mp[j]=(mp[j]+TAU*rate*(.71+.093*j)*n/sr)%TAU;wp[j]=(wp[j]+TAU*(.11+.017*j)*n/sr)%TAU;x1[j]=len[j]+depth*(.75*Math.sin(mp[j])+.25*Math.sin(wp[j]))}
  const from=x0||x1;let w=this.w,[hl,hr]=this.hp;
  for(let i=0;i<n;i++){
   this.pl[w&pm]=L[i];this.pr[w&pm]=R[i];const pi=w-Math.round(p.pre),q=(i+1)/n;let a=this.pl[pi&pm],b=this.pr[pi&pm];
   for(let j=0;j<8;j+=2){let z=ap[j][(w-k[j])&m],y=a+z*ag;ap[j][w&m]=y;a=z-y*ag;z=ap[j+1][(w-k[j+1])&m];y=b+z*ag;ap[j+1][w&m]=y;b=z-y*ag}
   let sum=0,sl=0,sr2=0;
   for(let j=0;j<8;j++){const r=w-(from[j]+(x1[j]-from[j])*q),ri=Math.floor(r),f=r-ri,x=ln[j][ri&m]*(1-f)+ln[j][(ri+1)&m]*f;d[j]+=(x*fb[j]-d[j])*kd;sum+=d[j];const s=j&2?-x:x;if(j&1)sr2+=s;else sl+=s}
   sum*=.25;for(let j=0;j<8;j++)ln[j][w&m]=d[j]-sum+(j&1?b:a)*(j&4?-.5:.5);
   w++;hl+=(sl-hl)*kh;hr+=(sr2-hr)*kh;oL[i]=(sl-hl)*wet;oR[i]=(sr2-hr)*wet}
  this.x=x1;this.w=w;this.hp=[hl,hr]}
}
/* The octave above, the fifth above that and two octaves up, exactly in tune (version 24; the two read heads used before could only give pitches in
   steps of about 24 Hz). The spectrum of the last 0.17 s is taken four times in that time. Every partial, a peak with what lies around it, is moved as a
   whole to its new place: by whole steps of the spectrum, and what is left over by turning its phase on from picture to picture. Both sides together, so
   that left and right keep their relation. The work is spread over two blocks: first the spectrum, in the next block the sound made from it.
   Version 27: two tones closer together than about 20 Hz look like one partial in 0.17 s, and moved as one, the weaker one ended up out of tune, by up to a
   half step in low chords (a third at 131 Hz is only 34 Hz wide, the partials of a chord lie much closer). So everything below 1 kHz is looked at for
   four times as long, 0.68 s, at a quarter of the sample rate. The look back in time is lopsided, slow to come up and quick to end, and only its last half
   is played: that tells close tones apart like a long picture, but is heard as soon as one of 0.34 s */
const FT={};
function fft(a,b,inv){
 const N=a.length,T=FT[N]??=(()=>{const c=new Float64Array(N/2),s=new Float64Array(N/2),r=new Uint32Array(N),q=Math.log2(N);for(let i=0;i<N/2;i++){c[i]=Math.cos(TAU*i/N);s[i]=Math.sin(TAU*i/N)}for(let i=0;i<N;i++){let x=i,y=0;for(let k=0;k<q;k++){y=y<<1|x&1;x>>=1}r[i]=y}return {c,s,r}})(),{c,s,r}=T,g=inv?1:-1;
 for(let i=1;i<N;i++){const j=r[i];if(i<j){let q=a[i];a[i]=a[j];a[j]=q;q=b[i];b[i]=b[j];b[j]=q}}
 for(let L=2;L<=N;L<<=1){const h=L>>1,d=N/L;for(let i=0;i<N;i+=L)for(let k=0,t=0;k<h;k++,t+=d){const u=c[t],v=g*s[t],p=i+k,q=p+h,x=a[q]*u-b[q]*v,y=a[q]*v+b[q]*u;a[q]=a[p]-x;b[q]=b[p]-y;a[p]+=x;b[p]+=y}}}
const LAG=7*BLK;/* samples until a picture is heard, enough for three of them to take turns */
const UP=[[2,7000],[2**(19/12),6000],[4,4500]];/* how far up, and from where the original gets softer */
const SPLIT=1017;/* Hz, between two notes; each partial belongs to one of the two halves */
/* sr, N, S: sample rate, length of a picture and of its last part that is played; ph: when it is taken, so that the two halves never work in the same block; lag; from, to: its partials in Hz */
class Shifter{
 constructor(sr,N,S,ph,lag,from,to,thin){Object.assign(this,{sr,N,S,ph,lag,from,to,thin});const M=N/2,a=n=>new Float64Array(n);this.H=S/4;const up=N-S/2;
  this.win=Float64Array.from({length:N},(_,i)=>i<up?.5-.5*Math.cos(Math.PI*i/up):.5+.5*Math.cos(Math.PI*(i-up)/(S/2)));this.out=this.win.map((v,i)=>i<=N-S?0:(.5-.5*Math.cos(TAU*(i-N+S)/S))**2/v);
  /* the last N samples of both sides, what is still to be played, and per partial the phase turned so far */
  this.il=a(N);this.ir=a(N);this.ol=a(2*N);this.or=a(2*N);this.re=a(N);this.im=a(N);this.p=[a(M+1),a(M+1),a(M+1),a(M+1)];this.x=[a(M+1),a(M+1),a(M+1),a(M+1)];this.mg=a(M+1);this.rot=UP.map(()=>a(M+1));this.nr=UP.map(()=>a(M+1));this.pk=new Int32Array(M);this.clear()}
 /* x and top too (version 30): one that starts in step with another may be right between the two halves of the work, and would play what it held the last time */
 clear(){for(const b of [this.il,this.ir,this.ol,this.or,...this.p,...this.x,...this.rot])b.fill(0);this.top=0;this.w=0;this.job=0;this.at=0;this.wait=0}
 like(o){this.w=o.w;this.job=o.job;this.at=o.at;this.wait=o.wait;if(o.job){this.re.fill(0);this.im.fill(0)}}
 /* L, R in, oL, oR out; W: how much of each of the three. turn: which block of the round is this one's, so that several do not all work in the same one */
 run(L,R,oL,oR,n,W,turn=0){
  const {N,H,il,ir,ol,or}=this,m=N-1,q=2*N-1;let w=this.w;
  if(this.job&&--this.wait<=0){if(this.job==1){this.look();this.job=2}else{this.make(W);this.job=0}}
  for(let i=0;i<n;i++){il[w&m]=L[i];ir[w&m]=R[i];const o=w&q;oL[i]=ol[o];oR[i]=or[o];ol[o]=or[o]=0;w++;
   if((w+H-this.ph)%H==0){const {re,im,win}=this;if(this.job)this.rush(W);for(let j=0;j<N;j++){const k=(w+j)&m;re[j]=il[k]*win[j];im[j]=ir[k]*win[j]}this.at=w+this.lag-N+this.S;this.job=1;this.wait=1+turn*2}}
  this.w=w}
 rush(W){if(this.job==1)this.look();if(this.job)this.make(W);this.job=0}
 look(){const {N,re,im,mg}=this,M=N/2,[a,b,c,d]=this.x;fft(re,im);let top=0;
  for(let k=0;k<=M;k++){const j=(N-k)%N,x=re[k],y=im[k],u=re[j],v=im[j];a[k]=(x+u)/2;b[k]=(y-v)/2;c[k]=(y+v)/2;d[k]=(u-x)/2;const g=mg[k]=a[k]*a[k]+b[k]*b[k]+c[k]*c[k]+d[k]*d[k];if(g>top)top=g}this.top=top}
 make(W){
  const {N,S,H,re,im,mg,pk,nr,sr,out,top,thin}=this,M=N/2,X=this.x,[a,b,c,d]=X,[pa,pb,pc,pd]=this.p;re.fill(0);im.fill(0);
  if(top>1e-9){let np=0;const lo=Math.max(1e-9,top*1e-9);for(let k=2;k<M-2;k++){const g=mg[k];if(g>lo&&g>mg[k-1]&&g>=mg[k+1]&&g>mg[k-2]&&g>=mg[k+2])pk[np++]=k}
   const st=TAU/N;let from=1;
   for(let j=0;j<np;j++){const k=pk[j];let to=M;if(j<np-1){to=k+1;let v=mg[to];for(let i=k+2;i<pk[j+1];i++)if(mg[i]<v){v=mg[i];to=i}}
    /* the exact frequency, from how far the phase has moved since the last picture */
    let t=Math.atan2(b[k]*pa[k]-a[k]*pb[k]+d[k]*pc[k]-c[k]*pd[k],a[k]*pa[k]+b[k]*pb[k]+c[k]*pc[k]+d[k]*pd[k])-st*k*H;t-=TAU*Math.round(t/TAU);const w=st*k+t/H,hz=w*sr/TAU,mine=hz>=this.from&&hz<this.to;
    for(let q=0;q<3;q++){const [r,cut]=UP[q],y=(r-1)*w,sh=Math.round(y/st),z=(this.rot[q][k]+y*H)%TAU,g=mine?W[q]/(1+(hz/cut)**2)*(thin?even(r*hz/sr):1):0;nr[q].fill(z,from,to);
     if(g<1e-6||k+sh>=M)continue;const u=g*Math.cos(z),v=g*Math.sin(z);
     for(let i=from;i<to&&i+sh<M;i++){const o=i+sh,lr=a[i]*u-b[i]*v,li=a[i]*v+b[i]*u,rr=c[i]*u-d[i]*v,ri=c[i]*v+d[i]*u;re[o]+=lr-ri;im[o]+=li+rr;re[N-o]+=lr+ri;im[N-o]+=rr-li}}
    from=to}
   if(np){this.nr=this.rot;this.rot=nr}
   fft(re,im,1);const q=2*N-1,{ol,or}=this,s=1/N/1.5,p=this.at;for(let i=N-S;i<N;i++){const o=(p+i)&q,x=out[i]*s;ol[o]+=re[i]*x;or[o]+=im[i]*x}}
  this.p=X;this.x=[pa,pb,pc,pd]}
 /* takes in another one that runs in step with it; k: how loud its own part still is */
 add(o,k){const z=(a,b)=>{for(let i=0;i<a.length;i++)a[i]=a[i]*k+b[i]};let e=0,f=0;for(let i=0;i<this.N;i+=7){e+=(this.il[i]*k)**2;f+=o.il[i]**2}
  z(this.il,o.il);z(this.ir,o.ir);z(this.ol,o.ol);z(this.or,o.or);this.p.forEach((a,i)=>z(a,o.p[i]));if(f>e)this.rot.forEach((a,i)=>a.set(o.rot[i]))}
}
/* what the straight lines between the samples of the lower half take away towards its top */
const even=x=>{const y=Math.PI*Math.min(.45,x);return y<1e-3?1:(y/Math.sin(y))**2};
class Pitch{
 constructor(sr){this.sr=sr;const N=2**Math.round(Math.log2(sr*.16));this.hi=new Shifter(sr,N,N,0,LAG,SPLIT,1e9,false);this.lo=new Shifter(sr/4,N,N/2,N/32,LAG/4,0,SPLIT,true);
  const f=()=>new Float32Array(BLK);this.a=f();this.b=f();this.c=f();this.d=f();this.e=f();this.f=f();this.dn=STEEP[6].map(q=>[lowPass(2200,q,sr),new Float64Array(4)]);this.up=STEEP[4].map(q=>[lowPass(5000,q,sr),new Float64Array(4)]);this.z=new Float64Array(4);this.t=0}
 clear(){this.hi.clear();this.lo.clear();for(const q of [...this.dn,...this.up])q[1].fill(0);this.z.fill(0);this.t=0}
 like(o){this.hi.like(o.hi);this.lo.like(o.lo);this.t=o.t}
 get job(){return this.hi.job||this.lo.job}
 run(L,R,oL,oR,n,W,turn=0){
  const {a,b,c,d,e,f,z}=this;this.hi.run(L,R,oL,oR,n,W,turn);
  for(let i=0;i<n;i++){a[i]=L[i];b[i]=R[i]}for(const q of this.dn)svfRun(q[0],q[1],a,b,0,n);
  /* every fourth sample goes in; what comes out is joined by straight lines and smoothed */
  const t0=this.t;let m=0;for(let i=0,t=t0;i<n;i++,t++)if(!(t&3)){c[m]=a[i];d[m++]=b[i]}if(m)this.lo.run(c,d,e,f,m,W,turn);
  for(let i=0,j=0,t=t0;i<n;i++,t++){if(!(t&3)){z[0]=z[1];z[2]=z[3];z[1]=e[j];z[3]=f[j++]}const u=(t&3)*.25;a[i]=z[0]+(z[1]-z[0])*u;b[i]=z[2]+(z[3]-z[2])*u}
  this.t=t0+n&3;for(const q of this.up)svfRun(q[0],q[1],a,b,0,n);for(let i=0;i<n;i++){oL[i]+=a[i];oR[i]+=b[i]}}
 add(o,k){this.hi.add(o.hi,k);this.lo.add(o.lo,k);for(let i=0;i<4;i++){this.z[i]=this.z[i]*k+o.z[i];for(const s of ['dn','up'])this[s].forEach((q,j)=>q[1][i]=q[1][i]*k+o[s][j][1][i])}}
}
/* p = {v: SHIMMER, t: GLOW in seconds to fade by 60 dB, tone: 0 warm to 1 airy, mo: MOTION, fi: FIFTH, fo: FADE OUT in seconds}, or nothing. The shimmer is added to the sound.
   MOTION: three slow cycles of slightly different length that set in one after another, tone, then level, then a turn from side to side, much milder than
   the Rotary. The shimmer moves fully, the sound itself about half as much, and only above 250 Hz. In the middle of the knob: tone 20 %, level 2 dB */
/* how far the reverbs drift (little enough to stay in tune), how much goes past the first one into the octaves and past the second one to the outputs
   (evens out notes that a reverb happens to swallow), and what keeps the shimmer as loud as it was before version 24 */
const DRIFT=.3,PAST=[.3,.15],LIFT=.635;
const MOT=[[5.2,.4],[5.7,4],[6.1,7.6]];/* length of a cycle and when it sets in, in seconds */
/* how much of the fifth came with SHIMMER and TONE up to version 22, where it had no knob */
const fifthOf=(v,tone)=>clamp(v*1.7-.45,0,1)*(.25+.75*tone);
/* The shimmer of notes that belong together: a reverb, the octaves made from it, a second reverb. A strip has up to two for held notes and one, the tail,
   that takes in the shimmer of everything that was let go and fades out. in: the notes that go into it, when there are more than one of them */
class Glow{
 constructor(sr){this.A=new Tank(sr);this.B=new Tank(sr);this.P=new Pitch(sr);this.z=new Float64Array(4);this.g=1;this.L=new Float32Array(BLK);this.R=new Float32Array(BLK);this.lp=new Float64Array(4);this.hp=new Float64Array(4);this.eq=[0,1,2,3].map(()=>new Float64Array(4));this.eo=[null,null,null,null];this.en=[0,0,0,0];this.all=new Map();this.gone=new Map();this.t=0}
 clear(o){this.A.clear();this.B.clear();this.P.clear();if(o){this.A.like(o.A);this.B.like(o.B);this.P.like(o.P)}this.z.fill(0);this.lp.fill(0);this.hp.fill(0);this.eq.forEach(q=>q.fill(0));this.eo.fill(null);this.g=1;this.all.clear();this.gone.clear();return this}
 add(o){const k=this.g,z=(a,b)=>{for(let i=0;i<4;i++)a[i]=a[i]*k+b[i]};this.A.add(o.A,k);this.B.add(o.B,k);this.P.add(o.P,k);z(this.z,o.z);
  /* the filters in front of it carry on with the sound itself, which does not fade */
  for(let i=0;i<4;i++){this.lp[i]+=o.lp[i];this.hp[i]+=o.hp[i];for(let j=0;j<4;j++)this.eq[j][i]+=o.eq[j][i]}this.g=1}
}
const TOGETHER=.08;/* seconds: keys pressed within this time are one chord */
class Shimmer{
 constructor(sr){this.sr=sr;this.held=[];this.tail=null;this.pool=[];this.many=false;this.W=[0,0,0];this.g=0;this.left=0;this.mt=0;this.mo=0;this.mx=[0,0,0];this.mz=new Float64Array(4);this.buf=Array.from({length:10},()=>new Float32Array(BLK))}
 clear(){for(const g of this.list()){g.on=false;this.pool.push(g)}this.held=[];this.tail=null;this.many=false;this.mt=0;this.mz.fill(0)}
 list(){return this.tail?[...this.held,this.tail]:this.held}
 fresh(t){const o=this.held[0]||this.tail,g=(this.pool.pop()||new Glow(this.sr)).clear(o);g.t=t;this.held.push(g);return g}
 /* Before each block: which notes go into which shimmer. s: the strip, V: all notes that sound, t: the time in samples.
    A new chord gets a shimmer of its own, also while the old one is still held. When a chord is let go, its shimmer goes into the tail. When at least half
    of it is let go and newer notes are held, that is a change of chord as well: what is still held goes over to the new one */
 plan(s,V,t){
  if(!s.p.sh)return;if(!this.left){this.clear();this.left=1}this.planned=true;
  /* nothing to do as long as no note came, was let go or ended */
  const up=v=>v.rel||v.fd||v.pi<0||v.dead||v.after;const sig=()=>{let x=s.dn.size*1e6+(this.tail?5e5:0)+this.held.length*1e5;for(const v of V)if(v.st==s)x+=!v.gw?.on?.5:up(v)?257:1;return x};
  if(!this.wait&&sig()==this.sig)return;this.wait=false;
  const key=v=>v.pad?'p'+v.note:v.note,dt=TOGETHER*this.sr,mine=V.filter(v=>v.st==s);let {held}=this;
  for(const v of mine)if(!v.gw||!v.gw.on){let g=held.at(-1);if(up(v))g=this.tail||g;else if(!g||(t-g.t>dt&&held.length<2))g=this.fresh(t);if(!g)g=this.fresh(t);g.on=true;v.gw=g;g.all.set(key(v),v.bt)}
  /* what is held now: notes that sound and were not let go, and keys that are down although their sample has ended */
  const now=new Map(held.map(g=>[g,new Map()]));for(const v of mine){const m=!up(v)&&now.get(v.gw);if(m)m.set(key(v),v.bt)}
  for(const [g,m] of now)for(const [n,b] of g.gone)if(s.dn.get(n)?.t==b)m.set(n,b);else g.gone.delete(n);
  for(const g of [...held]){const m=now.get(g);if(!g.all.size)continue;if(this.tail&&(this.tail.P.job||g.P.job)){this.wait=true;continue}/* two are only put together when neither is at work on a picture */
   if(m.size){let last=-1;for(const [n,b] of g.all)if(!m.has(n)&&b>last)last=b;
    if(last<0||(g.all.size-m.size)*2<g.all.size||![...now.values()].some(q=>[...q.values()].some(b=>b>last+dt)))continue;
    let o=held.filter(q=>q!=g).at(-1);if(!o){o=this.fresh(t);o.on=true;now.set(o,new Map())}const om=now.get(o);
    for(const v of mine)if(v.gw==g&&!up(v)){v.gw=o;o.all.set(key(v),v.bt);om.set(key(v),v.bt)}for(const [n,b] of g.gone)if(m.has(n)){o.gone.set(n,b);o.all.set(n,b);om.set(n,b)}}
   this.drop(g,mine);held=this.held}
  const many=this.list().length>1;
  if(many&&!this.many)for(const g of this.list())if(g==this.sole){g.lp.set(s.lp);g.hp.set(s.hp);g.eq.forEach((q,i)=>q.set(s.eq.b[i].s))}
  /* the tail stays as long as notes that were let go still sound */
  this.busy=!!this.tail&&mine.some(v=>v.gw==this.tail);this.many=many;this.sole=many?null:this.list()[0];this.sig=sig()}
 drop(g,mine){this.held=this.held.filter(q=>q!=g);g.all.clear();g.gone.clear();if(!this.tail){this.tail=g;return}
  this.tail.add(g);for(const v of mine)if(v.gw==g)v.gw=this.tail;g.on=false;this.pool.push(g)}
 /* the same filter and equalizer for each one's own notes as for the whole strip */
 filter(cut,low,eq,n){for(const g of this.list()){if(cut)svfRun(cut,g.lp,g.L,g.R,0,n);else g.lp.fill(0);if(low)svfRun(low,g.hp,g.L,g.R,0,n);else g.hp.fill(0);eq.b.forEach((b,i)=>{if(b.mix){if(g.en[i]!=b.n||!g.eo[i]){g.eo[i]=g.eq[i];g.eq[i]=new Float64Array(4);g.en[i]=b.n}
    const l=g.L.slice(0,n),r=g.R.slice(0,n);svfRun(b.c,g.eq[i],g.L,g.R,0,n);svfRun(b.mix[2],g.eo[i],l,r,0,n);mixIn(g.L,g.R,l,r,n,b.mix[0],b.mix[1])}
   else{g.eo[i]=null;if(!b.flat&&b.c)svfRun(b.c,g.eq[i],g.L,g.R,0,n);else g.eq[i].fill(0)}})}}
 /* L, R: the strip's sound; the shimmer is added to it. whole: everything goes into the newest one, whatever plan() found */
 run(L,R,n,p,whole){
  if(p){if(!this.left)this.clear();this.p=p;this.left=this.sr*p.t*1.6;if(!this.held.length&&!this.tail&&!this.planned)this.fresh(0).on=true}else if(!this.left)return;else this.left=Math.max(0,this.left-n);
  const {t:t60,tone:tn,v,fo}=this.p,sr=this.sr,[iL,iR,a,b,xl,xr,sl,so,yl,yr]=this.buf,s1=x=>clamp(x,0,1),hz=1500*8**clamp(tn+.2*this.mx[0],-.3,1.3),g0=this.g,to=p?1:0;this.g+=(to-this.g)*(1-Math.exp(-n/(.05*sr)));const dg=(this.g-g0)/n;
  this.mt+=n/sr;this.mo+=((p?.mo||0)*2*to-this.mo)*(1-Math.exp(-n/(.15*sr)));const mo=this.mo<1e-4?0:this.mo,mv=MOT.map(([T,a])=>{const u=this.mt-a;return u<=0?0:mo*Math.min(1,u/1.5)*Math.sin(TAU*u/T)}),m0=this.mx;this.mx=mv;
  /* the octave first, then two octaves; TONE opens the top and lets more of the upper one in. The fifth above the octave has a knob of its own, p.fi (version 23) */
  const w=[1,this.p.fi??fifthOf(v,tn),s1(v*2-.9)*(.15+.85*tn)],amp=2.1*v**1.1*LIFT,kt=1-Math.exp(-TAU*Math.min(.45*sr,hz)/sr),W=this.W,kw=1-Math.exp(-.0005*n);for(let j=0;j<3;j++)W[j]+=(w[j]*amp*.5-W[j])*kw;
  sl.fill(0,0,n);so.fill(0,0,n);const all=this.list(),last=this.held.at(-1)||this.tail;
  all.forEach((q,turn)=>{const split=this.many&&!whole,X=split?q.L:L,Y=split?q.R:R,mute=whole&&q!=last;
   /* switched off, it takes in nothing new and rings out */
   for(let i=0;i<n;i++){const g=mute?0:g0+dg*i;iL[i]=X[i]*g;iR[i]=Y[i]*g}
   q.A.run({size:.75,t60:Math.min(6,t60*.8),pre:.02*sr,damp:6000,thin:1,mod:DRIFT},iL,iR,a,b,n);
   for(let i=0;i<n;i++){a[i]+=iL[i]*PAST[0];b[i]+=iR[i]*PAST[0]}q.P.run(a,b,yl,yr,n,W,turn);const z=q.z;for(let i=0;i<n;i++){z[0]+=(yl[i]-z[0])*kt;z[1]+=(z[0]-z[1])*kt;z[2]+=(yr[i]-z[2])*kt;z[3]+=(z[2]-z[3])*kt;xl[i]=z[1];xr[i]=z[3]}
   q.B.run({size:.75,t60,pre:.02*sr,damp:Math.max(6000,hz),thin:2.5,mod:DRIFT},xl,xr,a,b,n);
   /* FADE OUT: the time in which the tail falls by 60 dB */
   const k=q==this.tail&&fo?Math.exp(-6.9078/(fo*sr)):1;let g=q.g;for(let i=0;i<n;i++){sl[i]+=(a[i]*1.1+xl[i]*PAST[1])*g;so[i]+=(b[i]*1.1+xr[i]*PAST[1])*g;g*=k}q.g=g});
  if(this.tail&&this.tail.g<3e-5&&!this.busy){this.tail.on=false;this.pool.push(this.tail);this.tail=null}
  if(!mo){for(let i=0;i<n;i++){L[i]+=sl[i];R[i]+=so[i]}return}
  const q=this.mz,kl=1-Math.exp(-TAU*250/sr),kh=1-Math.exp(-TAU*1500/sr),dB=.115;
  for(let i=0;i<n;i++){const u=i/n,t=m0[0]+(mv[0]-m0[0])*u,l=(m0[1]+(mv[1]-m0[1])*u)*dB,s=(m0[2]+(mv[2]-m0[2])*u)*dB*2;
   /* the sound itself: its lows stay, its highs get lighter and darker */
   const hi=t*.13,gl=l*.5-s*.35,gr=l*.5+s*.35;q[0]+=(L[i]-q[0])*kl;q[1]+=(R[i]-q[1])*kl;q[2]+=(L[i]-q[2])*kh;q[3]+=(R[i]-q[3])*kh;
   L[i]+=(L[i]-q[2])*hi+(L[i]-q[0])*gl+sl[i]*Math.max(0,1+l-s);R[i]+=(R[i]-q[3])*hi+(R[i]-q[1])*gr+so[i]*Math.max(0,1+l+s)}}
}

/* ---- the sampler ---- */
const MAXV=128;
/* small automatic changes for one-sample round robin: cents, dB, tone % (the first hit is the original).
   Ilko's limits: 20 cents, 0.5 dB, 10 %. Keep the pairing: tuned up goes with a darker tone and tuned down with a brighter one,
   because tuning a sample up also brightens it, so the two balance out and it still sounds like the same drum.
   The last number is how much of the RING knob the hit gets; softer hits get more, so the 1 dB limit also holds with the ring up */
/* tuning and tone alone also make a drum a little louder or softer, bright ones most. This finds the gain that evens it out,
   from the first 200 ms of the sample as it will be played; kept with the sample, so each case is worked out once */
const KT=.28;
function energy(x,semi,tg,hc){
 const inc=2**(semi/12),{l,n}=x,r=x.r||l;let pos=x.on||0,y=0,e=0;
 for(let i=0;i<9600;i++,pos+=inc){const p=pos|0;if(p+2>=n)break;const f=pos-p,q=p?p-1:0,a=l[q]+r[q],b=l[p]+r[p],c=l[p+1]+r[p+1],d=l[p+2]+r[p+2];let v=((.5*(d-a)+1.5*(b-c))*f+(a-2.5*b+2*c-.5*d))*f*f+.5*(c-a)*f+b;y+=(v-y)*KT;v=y+(v-y)*tg;if(hc)for(const c of hc){const z=c[0]*v+c[1]*c[3]+c[2]*c[4];c[3]=v;c[4]=v=z}e+=v*v}
 return e}
function evenGain(x,semi,ct,tg,h,vel,sr){
 /* with the velocity high cut on, in sixteen steps of velocity */
 const q=h&&h.on&&vel&&vel<127?(vel>>3)*8+4:0,cut=()=>q?velCut(h,q,sr):null;
 const k=semi.toFixed(2)+'|'+ct+'|'+tg.toFixed(3)+(q?'|'+[q,h.f.toFixed(0),h.slope]:''),m=x.even||(x.even=new Map());let g=m.get(k);
 if(g==null){const e=energy(x,semi+ct/100,tg,cut());g=e>0?Math.min(2,Math.max(.5,Math.sqrt(energy(x,semi,1,cut())/e))):1;if(m.size>200)m.clear();m.set(k,g)}
 return g}
const HITS=[[0,0,0,80],[20,-.5,-10,120],[-20,.5,10,100],[-10,-.4,8,90]], MIX={2:[100,0],3:[100,0,50],4:[100,0,70,30]};
/* velocity high cut: the softest hit is cut from f upwards, harder ones from higher up, a full hit not at all. The slope can be anything
   from 3 to 15 dB per octave: every 6 dB is one plain low-pass stage, and what is left over comes from gentle steps (a pole and a zero)
   two octaves apart. Each stage is [b0,b1,p, and the last input and output of both sides], exact at 0 Hz and at the top of the range */
function velCut(h,vel,sr){
 if(!h||!h.on||vel>=127)return null;
 const f=h.f*(40000/h.f)**((Math.max(1,vel)-1)/126),o=h.slope/6,m=Math.floor(o+1e-6),r=o-m,l=[];
 const stage=(p,z)=>{const e=Math.exp(-TAU*p/sr),q=sr/2,G=Math.sqrt((1+(z?(q/z)**2:0))/(1+(q/p)**2)),a=1-e,b=G*(1+e);l.push(Float64Array.of((a+b)/2,(a-b)/2,e,0,0,0,0))};
 for(let i=0;i<m;i++)stage(f);if(r>.01)for(let p=f;p<60000;p*=4)stage(p,p*4**r);
 return l}
/* ---- SFZ modulation. A value is [base, added at full velocity, [[controller, amount, curve, smoothing in ms, step], ...]].
   The definitions are shared: a zone's mi points into the instrument's table x.md, made by sfz.js ---- */
const CURVE=[x=>x,x=>2*x-1,x=>1-x,x=>1-2*x,x=>x*x,x=>Math.sqrt(x),x=>Math.sqrt(1-x)];
const EGK=8;/* decay and release fall by exp(-8) in their time, as measured in ARIA (sfzformat.com, ampeg_attack) */
function wave(w,p){p-=Math.floor(p);const sq=d=>p<d?1:-1;return w==0?(p<.25?4*p:p<.75?2-4*p:4*p-4):w==2?sq(.75):w==3?sq(.5):w==4?sq(.25):w==5?sq(.125):w==6?2*p-1:w==7?1-2*p:Math.sin(TAU*p)}
/* hold-type envelope: level at t seconds, or tr seconds after the key was let go at level l0 */
function adsr(e,t,tr,l0){if(tr!=null)return e.re>.001?l0*Math.exp(-EGK*tr/e.re):0;
 if((t-=e.de)<0)return e.st;if(t<e.at)return e.st+(1-e.st)*t/e.at;t-=e.at+e.ho;return t<=0?1:e.dc>.001?Math.max(e.su,Math.exp(-EGK*t/e.dc)):e.su}
/* envelope of points: from point a on, starting at level l0; stops at the sustain point b until the key is let go */
const bent=(u,k)=>k?(k>0?u**(1+k):1-(1-u)**(1-k)):u;
function flex(p,t,a,l0,b){let l=l0;for(let i=a;i<p.length;i++){const [d,v,k]=p[i];if(t<d)return l+(v-l)*bent(t/d,k);t-=d;l=v;if(i==b)break}return l}
/* crossfade position between two values: 0 to 1, equal power unless the file asks for a straight line */
const xpos=(v,[lo,hi],out,lin)=>{let x=hi>lo?clamp((v-lo)/(hi-lo),0,1):v>=(out?hi+.5:lo)?1:0;if(out)x=1-x;return lin?x:Math.sqrt(x)};
const cutDb=(l,f,sr)=>{const c=Math.cos(TAU*f/sr);return (l||[]).reduce((s,[a,b,p])=>s+10*Math.log10((a*a+b*b+2*a*b*c)/(1+p*p-2*p*c)),0)};
class Engine{
 constructor(sr,rand=Math.random){this.sr=sr;this.rand=rand;this.smp=new Map();this.st=new Map();this.v=[];this.late=new Set();this.hu=0;this.cur=this.newSet(1);this.sets=[this.cur];this.fx=this.cur.fx;
  this.fL=new Float32Array(BLK);this.fR=new Float32Array(BLK);this.bL=new Float32Array(BLK);this.bR=new Float32Array(BLK);this.oL=new Float32Array(BLK);this.oR=new Float32Array(BLK);
  this.mpk=0;this.lim=1;this.sus={};this.bend={};this.cc={};this.aft={};this.pa={};this.time=0;this.eid=0;this.hits=[];this.age=0;this.dec=Math.exp(-BLK/(.18*sr))}
 /* Everything a song plays through: three effects, their inputs, the sum of its strips and its master level (mg moves towards mt).
    When the song changes (swap), the old set stays with the old strips until both are silent, and the new song gets a set of its own */
 newSet(g){const a=()=>new Float32Array(BLK),t=()=>[a(),a(),a()];return {fx:[0,1,2].map(()=>new Fx(this.sr)),sL:t(),sR:t(),mL:a(),mR:a(),mg:g,mt:g}}
 swap(g){for(const s of this.st.values())s.left=true;this.cur=this.newSet(g);this.sets.push(this.cur);this.fx=this.cur.fx;
  /* at most three old songs ring on; the oldest one then fades out quickly */
  const old=this.sets.filter(S=>S!=this.cur&&!S.end);if(old.length>3){const S=old[0];S.end=true;S.mt=0;for(const v of this.v)if(v.st.set==S)this.fade(v,.05)}}
 /* samples that were taken away while an old song may still need them */
 sweep(){for(const id of this.late)if(![...this.st.values()].some(s=>s.left&&s.all?.some(z=>z?.id==id))){this.late.delete(id);this.smp.delete(id)}}
 msg(m){
  switch(m.t){
   case 'smp':this.late.delete(m.id);this.smp.set(m.id,m);break;
   case 'free':this.v=this.v.filter(v=>v.s.id!=m.id||v.st.left);this.late.add(m.id);this.sweep();break;
   case 'swap':this.swap(m.g);break;
   /* the held pads of songs that were left fade out, while the new song's pad comes in */
   case 'padgo':for(const s of this.st.values())if(s.left&&s.pad!=null){s.pad=null;for(const v of this.v)if(v.st==s&&v.pad)v.pi=-1/(Math.max(.02,m.T)*this.sr)}break;
   case 'strip':this.strip(m);break;
   case 'drop':{const s=this.st.get(m.id);if(s){this.v.forEach(v=>{if(v.st==s)this.fade(v,.02)});s.gone=true}break}
   case 'fx':m.fx.forEach((p,i)=>this.fx[i].set(p));break;
   case 'master':{/* what still rings from older songs follows the knob, from the level it has */
    const a=this.cur.mt;for(const S of this.sets)if(S!=this.cur&&!S.end)S.mt=a>1e-6?S.mt*m.g/a:S.mt;this.cur.mt=m.g;break}
   case 'on':this.on(m.lay,m.n,m.v,m.only,m.ch);break;
   case 'off':this.off(m.lay,m.n,m.only,m.ch);break;
   case 'hit':{const s=this.st.get(m.id);if(s)this.drum(s,m.v);break}
   case 'slot':{const s=this.st.get(m.id),z=s&&s.all[m.i],x=z&&this.smp.get(z.id);this.hush(.012);if(x)this.play(s,x,{g:this.vel(m.v)*10**(z.lv/20),semi:z.tn,atk:s.p.atk,listen:true,drum:s.p.lay=='drum',once:true,off0:z.of,...s.p.lay=='inst'&&{z:{...z,ds:0,xc:0,mi:null},key:z.rt,vl:m.v}});break}
   case 'slotoff':this.hush(.25);break;
   case 'sus':this.sus[m.ch||0]=m.on;this.lift();break;
   case 'cc':{const c=m.ch||0;(this.cc[c]??={})[m.n]=m.v;(this.cc[0]??={})[m.n]=m.v;if(m.n==1)for(const s of this.st.values())s.wm=null;this.ccStart(m);break}
   /* the PITCH and MOD wheels on the screen belong to one instrument (version 29). x in half steps, mod 0 to 127 */
   case 'wheel':{const s=this.st.get(m.id);if(s){if(m.x!=null)s.wb=m.x;if(m.mod!=null){s.wm=m.mod;this.ccStart({n:1,v:m.mod})}}break}
   case 'aft':if(m.n==null)this.aft[m.ch||0]=this.aft[0]=m.v;else this.pa[m.n]=m.v;break;
   case 'bend':this.bend[m.ch||0]=this.bend.any=m.x;break;
   case 'pad':{const s=this.st.get(m.id);if(s)this.pad(s,m.root,m.oct||0,m.T);break}
   case 'panic':{if(m.all)this.hu=this.hu||Math.round(.03*this.sr);const mine=s=>!s.p||this.hears(s,m.ch);this.v.forEach(v=>{if(mine(v.st))this.fade(v,.02)});if(m.ch)this.sus[m.ch]=false;else this.sus={};const q=Math.exp(-6.9/(.05*this.sr));this.st.forEach(s=>{if(!mine(s))return;s.pad=null;s.held=[];s.dn.clear();s.kd.clear();s.rq=[];for(const r of s.ring)r.k=r.kw=q});break}
  }
 }
 strip(m){let s=this.st.get(m.id);if(s?.left){this.st.delete(m.id);s.id=m.id+'~'+(++this.eid);this.st.set(s.id,s);s=null}
  if(!s){s={id:m.id,set:this.cur,left:false,eq:new Eq(this.sr),co:new Comp(this.sr),ro:new Rotary(this.sr),shm:null,pad:null,lp:new Float64Array(4),hp:new Float64Array(4),cut:null,low:null,gl:0,gr:0,s1:0,s2:0,s3:0,pk:0,rr:{},bag:{},held:[],seq:{},dn:new Map(),kd:new Set(),rq:[],sw:null,swp:null,lastv:100,x:{},quiet:0,fresh:true,ring:[]};this.st.set(m.id,s)}
  s.gone=false;if(m.p){s.p=m.p;s.eq.set(m.p.eqOn,m.p.eq);if(m.p.comp)s.co.set(m.p.comp);if(s.pad!=null&&!m.p.pad)this.pad(s,null);else if(s.pad!=null)this.pad5(s);this.sustain(s);this.lift()}
  if(m.z){s.layers=m.z.layers;s.all=m.z.all;s.keys=new Set(m.z.keys);s.offk=new Set(m.z.off)}
  if(m.x!==undefined){s.x=m.x||{};s.sw=s.swp=null;s.seq={}}
 }
 vel(v,e=1.5){return (v/127)**e}
 /* MIDI channels: an instrument with p.ch = 1 to 16 listens to that channel only, for notes, pedal and pitch bend. 0 = all channels.
    Messages without a channel come from the screen or the computer keyboard and reach every instrument */
 hears(s,ch){return !ch||!s.p.ch||s.p.ch==ch}
 pedal(s){return s.p.ch?!!(this.sus[s.p.ch]||this.sus[0]):Object.values(this.sus).some(x=>x)}
 lift(){for(const v of this.v)if(v.sus&&!this.pedal(v.st)){v.sus=false;this.release(v)}
  for(const s of this.st.values())if(s.rq.length&&!this.pedal(s))for(const a of s.rq.splice(0))this.inst(s,a[0],a[1].v,a[1].ch,'release',a[1])}
 on(lay,n,v,only,ch){
  for(const s of this.st.values()){if(s.gone||s.left||!s.p||s.p.lay!=lay||(only&&s.id!=only)||!this.hears(s,ch)||s.p.pad)continue;
   /* key switches of an SFZ file choose between its sounds; they may lie outside the instrument's range */
   if(lay=='inst')s.kd.add(n);if(lay=='inst'&&s.x.sw){for(const [a,b] of s.x.sw)if(n>=a&&n<=b)s.sw=n}
   if(lay=='drum'){if(s.p.mode=='range'?n>=s.p.from&&n<=s.p.to:s.keys.has(n))this.drum(s,v)}
   else if(n>=s.p.from&&n<=s.p.to&&!s.offk.has(n)){
    /* fixed velocity, for organs: the same for every key press of this instrument */
    const vel=v;v=s.p.fix||v;
    if(!s.p.poly){s.held=s.held.filter(h=>h[0]!=n);s.held.push([n,v,ch]);this.v.forEach(x=>{if(x.st==s&&!x.pad)this.fade(x,.012)})}
    else this.v.forEach(x=>{if(x.st==s&&x.note==n&&!x.after&&!x.pad)this.release(x)});
    this.inst(s,n,v,ch);s.dn.set(n,{v,ch,t:this.time});s.swp=n;s.lastv=v;v=vel}}
 }
 /* LOOP SUSTAIN switched while notes sound: they join the loop, or leave it and play on to their end. Level and tone stay where they are:
    v.qa and v.qb are what lows and highs are multiplied by on top of the loop's own correction */
 sustain(s){const h=!!s.p.hold?.on;if(h==!!s.hd)return;s.hd=h;for(const v of this.v)if(v.st==s&&!v.pad&&v.note>=0){v.lpOff=!h&&!!v.lp;
  if(h&&!v.lp&&!v.le&&!v.once&&!v.after&&!v.rel){const q=padLoop(v.s,s.p.hold,this.sr);if(q.ok&&q.le<v.N&&v.pos<q.le-q.X){this.enter(v,q);if(v.pos>q.ls)this.ease(v,q,-1)}}}}
 /* LOOP SUSTAIN switched while a note sounds: the note keeps its level at that moment, and within half a second goes to where the sample's slow fade
    would have it. So a moment that happened to be soft or loud does not stay for good. d: 1 leaving the loop, -1 going in */
 ease(v,q,d){const N=Math.round(.5*this.sr),f=(L,F)=>{const g=gainAt(L,q,v.pos),t=10**(F*(v.pos-q.ls)*q.ma/20);return [g**d,(t/g)**(d/N)]},a=f(q.gl,q.fl),b=f(q.gh,q.fh);v.qa*=a[0];v.qb*=b[0];v.eg=[a[1],b[1],N]}
 enter(v,q){v.lp=q;v.qa??=1;v.qb??=1;v.za??=0;v.zb??=0;v.ya??=0;v.yb??=0}
 /* pad mode: root, fifth and octave of one key, held until another key (they cross over) or null (they fade out). fade: another time than
    the pad's own CROSSFADE, for a change of song. p.pad.no5 leaves the fifth out */
 pad(s,root,oct,fade){
  /* from silence it comes in with FADE IN (p.pad.fin, version 27), slowly at first; CROSSFADE is for going from key to key and for the end */
  const fin=s.pad==null&&root!=null&&fade==null?s.p.pad?.fin:null,T=this.padT=fade??s.p.pad?.fade??s.padT??1.5;if(fade==null)s.padT=T;for(const v of this.v)if(v.st==s&&v.pad)v.pi=-1/(Math.max(.02,T)*this.sr);
  s.pad=root;if(root==null||!s.p.pad)return;
  /* the octave asked for, or the nearest one in which the instrument has samples */
  const has=k=>s.all.some(z=>z&&k+(s.p.tr||0)>=z.lo&&k+(s.p.tr||0)<=z.hi),fit=b=>[0,7,12].filter(i=>has(b+i)).length,b0=48+root+12*oct,b=[0,12,-12,24,-24,36].map(o=>b0+o).reduce((a,c)=>fit(c)>fit(a)?c:a);
  s.pb=b;s.no5=!!s.p.pad.no5;if(fin!=null)this.padT=fin;this.soft=fin!=null;for(const i of s.no5?[0,12]:[0,7,12])this.padNote(s,b,i);this.soft=false}
 padNote(s,b,i){this.newPad=i+1;this.pg0=i?.8:1;this.inst(s,b+i,96);this.newPad=0}
 /* the fifth switched off or on while the pad sounds: only the fifth fades out or in */
 pad5(s){const n=!!s.p.pad.no5;if(n==s.no5)return;s.no5=n;const T=this.padT=s.p.pad.fade??1.5;if(n){for(const v of this.v)if(v.st==s&&v.pad==8)v.pi=-1/(Math.max(.02,T)*this.sr)}else this.padNote(s,s.pb,7)}
 /* the state of a controller, 0 to 1, for an instrument or one of its voices. From 128 on they are not MIDI controllers */
 ctl(s,n,v){const c=s.p.ch||0;switch(n){case 128:return (((c?this.bend[c]:this.bend.any)||0)+(s.wb||0))/2;case 129:return (this.aft[c]||0)/127;case 130:return (v&&this.pa[v.note]||0)/127;
   case 131:return v?v.vl/127:0;case 133:return v?v.key/127:0;case 135:return v?v.r1:0;case 136:return v?2*v.r1-1:0;case 137:return v?v.alt:0}
  if(n==1&&s.wm!=null)return s.wm/127;
  return (this.cc[c]?.[n]??s.x.cc?.[n]??({7:100,10:64,11:127})[n]??0)/127}
 curve(s,k,x){const f=s.x.cv?.[k];if(!f)return (CURVE[k]||CURVE[0])(x);const q=x*127;let a=f[0];for(const b of f){if(b[0]>=q)return b[0]==a[0]?b[1]:a[1]+(b[1]-a[1])*(q-a[0])/(b[0]-a[0]);a=b}return a[1]}
 item(s,v,q,n){const [c,amt,cu,sm,st]=q;let x=this.curve(s,cu||0,this.ctl(s,c,v));if(st)x=Math.round(x*Math.abs(amt)/st)*st/Math.abs(amt||1);
  if(sm&&v&&n){const o=v.sm.get(q);x=o==null?x:o+(x-o)*(1-Math.exp(-n/(sm*.001*this.sr)));v.sm.set(q,x)}return x*amt}
 val(s,v,V,n){if(!V)return 0;let y=V[0]+V[1]*(v?v.vl/127:0);if(V[2])for(const q of V[2])y+=this.item(s,v,q,n);return y}
 /* may this zone play now? */
 may(s,z,m,n,ch,trig){const w=m.sw,inn=(x,[a,b])=>x>=a&&x<=b;
  if((m.tr||'attack')!=trig&&!(trig=='attack'&&(m.tr=='first'?!s.dn.size:m.tr=='legato'?s.dn.size>0:false)))return false;
  if(m.if)for(const [c,a,b] of m.if){const x=this.ctl(s,c)*127;if(x<a-.001||x>b+.001)return false}
  if(m.ch&&!inn(ch||1,m.ch)||m.bd&&!inn(this.ctl(s,128)*8192,m.bd)||m.bpm&&!inn(s.p.bpm||120,m.bpm))return false;
  if(w){if(w.l&&!inn(s.sw??w.d??-1,w.l))return false;if(w.dn!=null&&!s.kd.has(w.dn))return false;if(w.up!=null&&s.kd.has(w.up))return false;if(w.pv!=null&&s.swp!=w.pv)return false}
  return true}
 /* regions that a controller starts */
 ccStart(m){for(const s of this.st.values()){if(s.gone||s.left||!s.x.on||!this.hears(s,m.ch))continue;s.x.on.forEach(i=>{const z=s.all[i],q=z&&s.x.md?.[z.mi];if(!q?.oc)return;
   const now=q.oc.every(([c,a,b])=>{const x=this.ctl(s,c)*127;return x>=a-.001&&x<=b+.001});if(now&&!(s.was??={})[i]&&q.oc.some(c=>c[0]==m.n))this.inst(s,z.rt,Math.max(1,m.v),m.ch,'cc',null,i);(s.was??={})[i]=now})}}
 inst(s,n,v,ch,trig='attack',rec,one){
  /* transpose: key n plays what key k plays otherwise, samples and all. The instrument's own key range is about the keys pressed */
  const r=this.rand(),k=trig=='cc'?n:n+(s.p.tr||0),hit=[],eid=++this.eid;const q0=trig=='attack'?s.seq[n]=(s.seq[n]??-1)+1:0;
  for(const [i,z] of s.all.entries()){if(!z||(one!=null?i!=one:k<z.lo||k>z.hi||v<z.a||v>z.b))continue;
   const m=z.mi!=null?s.x.md?.[z.mi]:null;if(m?!this.may(s,z,m,n,ch,trig):trig!='attack')continue;
   /* SFZ counts turns for each region, everything else for each key */
   const q=z.sn>1&&z.q?s.seq['z'+i]=(s.seq['z'+i]??-1)+1:q0;
   if(z.sn>1&&q%z.sn!=z.sp-1)continue;if(z.r0!=null&&(r<z.r0||r>=z.r1))continue;
   if(z.g)this.cutGroup(s,z.g,eid);
   const x=this.smp.get(z.id);if(!x||m?.mute)continue;if(trig=='attack')hit.push(i);
   if(m){this.sfz(s,x,z,m,{n,k,v:m.vp&&trig=='attack'?s.lastv:v,ch,trig,rec,eid,i,alt:(s.seq.alt=(s.seq.alt||0)+(hit.length<2))%2});continue}
   /* a SoundFont group in which only one sound may play at a time, such as closed and open hi-hat */
   if(z.xc)for(const w of this.v)if(w.st==s&&w.xc==z.xc&&w.note!=n)this.fade(w,.012);
   this.play(s,x,{g:(z.vt==null?this.vel(v):z.vt<0?-z.vt*(1-this.vel(v,2)):1-z.vt+z.vt*this.vel(v,2))*10**(z.lv/20),semi:(k-z.rt)*(z.kt??1)+z.tn,note:n,key:k,ch,off0:z.of,lm:z.lm,ls:z.ls,le:z.le,z,vl:v,eid,i})}
  if(hit.length)this.hits.push([s.id,0,0,hit,n,v]);
 }
 /* SFZ groups: a region that starts in a group stops the voices that name this group in off_by, but not those of the same stroke */
 cutGroup(s,g,eid){for(const w of this.v)if(w.st==s&&w.z?.ob==g&&w.eid!=eid&&!w.fd){if(w.z.om=='normal')this.release(w);else this.fade(w,w.z.om=='time'?Math.max(.001,w.z.ot??.006):.006)}}
 /* a zone with modulation or conditions: everything that is settled when the note starts */
 sfz(s,x,z,m,{n,k,v,ch,trig,rec,eid,i,alt}){
  const sr=this.sr,rt=x.rt||1,t={note:n,key:k,vl:v,r1:this.rand(),alt,sm:new Map(),st:s},V=a=>this.val(s,t,a),rnd=()=>this.rand()*2-1,after=/^release/.test(m.tr||'');
  let c=(v/127)**2;if(m.vc){let a=[0,0];for(const b of m.vc){if(b[0]>=v){c=a[1]+(b[1]-a[1])*(v-a[0])/((b[0]-a[0])||1);break}a=b;c=b[1]}}
  const vt=clamp((z.vt??1)+V(m.vtc)/100,-1,1);let db=z.lv+(m.ak?m.ak*(k-(m.akc??60)):0)+(m.ar?m.ar*rnd():0);if(after&&m.rd&&rec)db-=m.rd*(this.time-rec.t)/sr;
  let g=(vt<0?-vt*(1-c):1-vt+vt*c)*10**(db/20);
  for(const [kind,w,out] of [['xk',k-(s.p.rs||0),0],['xv',v,0]]){const q=m[kind];if(!q)continue;if(q[0])g*=xpos(w,q[0],0,q[2]);if(q[1])g*=xpos(w,q[1],1,q[2])}
  if(g<1e-6&&!m.c&&!m.xc)return;
  let semi=(k-z.rt)*(z.kt??1)+z.tn+(m.pv?m.pv*v/127/100:0)+(m.pr?m.pr*rnd()/100:0);
  if(m.np||m.po){const l=this.v.filter(w=>w.st==s&&!w.fd&&w.eid!=eid&&(z.g?w.z?.g==z.g:w.i==i));for(const [max,q] of [[m.np,l.filter(w=>w.note==n)],[m.po,l]])if(max)q.slice(0,Math.max(0,q.length-max+1)).forEach(w=>this.fade(w,.012))}
  const E=m.env&&Object.fromEntries(Object.entries(m.env).map(([a,b])=>[a,V(b)])),off=(z.of||0)+((m.ox?m.ox*this.rand():0)+Math.max(0,V(m.of)))*rt;
  let y=m.rev?x.rev??={...x,l:x.l.slice().reverse(),r:x.r&&x.r.slice().reverse()}:x;
  this.play(s,y,{g,semi,note:n,key:k,ch,off0:off,lm:after||m.ct||trig=='cc'?'one_shot':z.lm,ls:z.ls,le:z.le,z,vl:v,eid,i,m,E,t,after});
 }
 off(lay,n,only,ch){
  for(const s of this.st.values()){if(!s.p||s.p.lay!='inst'||(only&&s.id!=only&&!s.left))continue;
   /* the channel a note came in on also ends it, even if the instrument was switched to another channel meanwhile */
   const mine=c=>!ch||!s.p.ch||!c||c==ch;
   s.kd.delete(n);
   if(!s.p.poly){const top=s.held.at(-1);s.held=s.held.filter(h=>h[0]!=n||!mine(h[2]));if(top&&top[0]==n&&mine(top[2])&&s.held.length){this.v.forEach(x=>{if(x.st==s&&!x.pad)this.fade(x,.012)});this.inst(s,...s.held.at(-1));continue}}
   const rec=s.dn.get(n);if(rec&&mine(rec.ch)){s.dn.delete(n);if(s.x.rel){this.inst(s,n,rec.v,rec.ch,'release_key',rec);if(this.pedal(s))s.rq=[...s.rq.filter(a=>a[0]!=n),[n,rec]];else this.inst(s,n,rec.v,rec.ch,'release',rec)}}
   for(const v of this.v)if(v.st==s&&v.note==n&&mine(v.ch)&&!v.rel&&!v.once&&!v.pad){if(v.wait>0){v.dead=true;continue}if(this.pedal(s)&&!v.m?.ns)v.sus=true;else this.release(v)}}
 }
 release(v){if(v.rel)return;v.rel=true;v.rk=Math.exp(-6.9/(Math.max(.004,v.st.p.rel+v.xr)*this.sr));
  /* an envelope of points that shapes the volume has its own ending */
  if(v.tail)v.rk=1,v.end=v.tail*this.sr}
 /* LISTEN: one sample at a time, until the button is let go */
 hush(t){for(const v of this.v)if(v.listen)this.fade(v,t)}
 fade(v,t){const d=1/(t*this.sr);if(!v.fd||d>v.fd)v.fd=d}
 drum(s,vel){
  const c=s.p;if(c.choke)for(const v of this.v)if(v.st!=s&&v.st.p.choke==c.choke&&v.st.p.lay=='drum')this.fade(v,.012);
  if(c.choke)for(const o of this.st.values())if(o!=s&&o.p&&o.p.choke==c.choke)o.ring.length=0;
  let mine=0;for(let i=this.v.length;i--;)if(this.v[i].st==s&&++mine>=8)this.fade(this.v[i],.03);
  let any=false;
  s.layers.forEach((l,li)=>{if(vel<l.a||vel>l.b)return;
   const z=l.s.filter(x=>this.smp.has(x.id)),n=z.length;if(!n)return;any=true;const g=this.vel(vel),key=l.a+'-'+l.b,last=s.rr[key]??-1;
   const one=(x,o={})=>{const m=this.smp.get(x.id);this.play(s,m,{g:g*10**(x.lv/20)*(o.g??1),semi:x.tn+(o.ct||0)/100,atk:c.atk,drum:true,vel,ct:o.ct,tone:o.tone,lag:o.lag,base:o.base})};
   let k;
   if(n>2||!c.rr){k=(last+1)%n;one(z[k])}
   else{k=this.next(s,key,c.rrn,last);const h=HITS[k],plain=n==2&&k<2;
    if(n==1)one(z[0],{ct:h[0],g:10**(h[1]/20),tone:h[2]});
    else{const a=MIX[c.rrn][k]/100,j=k>1?h:HITS[0],v={ct:j[0],tone:j[2]};let G=10**(j[1]/20);
     if(a==1)one(z[0]);else if(a==0)one(z[1]);
     else{const pr=l.pr||{lag:0,inv:1};
      /* two different sounds partly cancel when mixed: bring the mix back to a loudness between the two */
      if(pr.ab!=null){const p=a*10**(z[0].lv/20),q=(1-a)*10**(z[1].lv/20),e=p*p*pr.aa+q*q*pr.bb+2*p*q*pr.ab;if(e>0)G*=Math.min(2,Math.max(.5,Math.sqrt((p*p*pr.aa/a+q*q*pr.bb/(1-a))/e)))}
      one(z[0],{...v,g:a*G});one(z[1],{...v,g:(1-a)*G*pr.inv,lag:pr.lag,base:this.smp.get(z[0].id)})}}
    /* the ring only adds: the drum itself is never turned down for it */
    if(c.ring>0){const w=n==2&&MIX[c.rrn][k]<50?1:0;s.ring.push(this.ringOf(this.smp.get(z[w].id),c,g*c.ring*h[3]/100*10**(z[w].lv/20),2**((c.tune+z[w].tn+(plain?0:h[0]/100))/12)));s.ring.at(-1).hc=velCut(c.hc,vel,this.sr);if(s.ring.length>4)s.ring.shift()}}
   s.rr[key]=k;this.hits.push([s.id,li,k])});
  if(!any)this.hits.push([s.id,-1,0]);
 }
 /* every variation once in random order, then again in a new order, never the same twice in a row */
 next(s,key,n,last){let b=s.bag[key];if(!b||!b.length||b.n!=n||b.length==1&&b[0]==last){b=s.bag[key]=Array.from({length:n},(_,i)=>i);b.n=n}
  const l=b.filter(x=>x!=last),k=last<0?0:l[Math.floor(this.rand()*l.length)];b.splice(b.indexOf(k),1);return k}
 play(s,x,o){
  const sr=this.sr,v={st:s,s:x,listen:!!o.listen,note:o.note??-1,ch:o.ch,once:o.once||o.lm=='one_shot',semi:o.semi||0,g:o.g,pos:o.off0||0,env:1,ai:0,bo:0,bk:1,rel:false,rk:1,fd:0,fm:1,gl:1,gr:1,dg:1,dh:0,dm:1,df:1,fl:null,dgl:0,dgr:0,pad:this.newPad||0,pg:this.newPad?0:1,pi:this.newPad?1/(Math.max(.02,this.padT)*sr):0,soft:!!(this.newPad&&this.soft),pl:null,lp:null,wait:0,ed:0,N:x.n,ct:0,wd:1,mp:0,end:0,m:null,z:o.z,eid:o.eid,i:o.i,after:o.after,xc:0,xr:0,sus:false,tl:0,tr:0,tg:1,age:this.age++,bt:this.time,ls:0,le:0,lm:''};
  if(o.drum){
   const a=(o.atk-.5)*2;let skip=0;
   if(a<0){skip=-a*(o.base||x).on;v.bo=-a*.5;v.bk=Math.exp(-1/(.012*sr))}
   if(a>0){v.env=0;v.ai=1/(Math.max(.0005,.1*a*a)*sr)}else if(skip>1){v.env=0;v.ai=1/(.0003*sr)}
   v.pos+=skip+(o.lag||0)}
  else{const t=o.once?0:s.p.att+(o.z?.xa||0);if(t>.0005){v.env=0;v.ai=1/(t*sr)}
   const lm=o.lm||(x.le?'loop_continuous':'');if(/^loop/.test(lm)&&!o.once){const r=x.rt||1,ls=o.ls!=null?o.ls*r:x.ls||0,le=o.le!=null?(o.le+1)*r:x.le||x.n;if(le-ls>8&&le<=x.n+1){v.lm=lm;v.ls=ls;v.le=Math.min(le,x.n)}}}
  if(v.pad)v.g*=this.pg0;
  if(!o.drum&&!o.listen&&!v.le&&(s.p.hold?.on||v.pad)&&(!v.once||v.pad)&&!o.after){const q=padLoop(x,s.p.hold||{auto:true,x:.6},sr);if(q.ok&&q.le<v.N&&v.pos<q.le){this.enter(v,q);v.once=false}}
  const z=o.z;
  if(z){
   /* what SoundFont and SFZ files set per sample: pan, level after the attack (hold, decay, sustain) and a filter of its own */
   if(z.pn!=null){const a=(z.pn+1)*Math.PI/4;v.gl=Math.SQRT2*Math.cos(a);v.gr=Math.SQRT2*Math.sin(a)}
   if(z.ds>0){const k=c=>2**((60-(o.key??60))*(c||0)/1200);v.dh=Math.round((z.dh||0)*k(z.hk)*sr);v.dm=10**(-5/(Math.max(.001,z.dd*k(z.dk))*sr));v.df=10**(-z.ds/20)}
   if(z.fc||z.fi||z.pe){const l=zoneFx(z,o.key??60,o.vl||100,this.rand(),sr);if(l.length)v.fl=l.map(c=>[c,new Float64Array(4)])}
   v.xc=z.xc;v.xr=z.xr||0}
  if(o.m){const m=o.m,E=o.E,t=o.t;Object.assign(v,{m,vl:t.vl,key:t.key,r1:t.r1,alt:t.alt,sm:t.sm,t:0,T:{},ph:(m.l||[]).map(l=>l.ph||0)});
   v.wait=Math.round((Math.max(0,this.val(s,v,m.dl))+(m.dr?m.dr*this.rand():0))*sr);v.pn=clamp((z.pn||0)+(m.pk?m.pk*(v.key-(m.pkc??60))/100:0)+(m.pvt?m.pvt*v.vl/12700:0)+(m.pnr?m.pnr*(this.rand()*2-1)/100:0),-1,1);
   if(m.end!=null)v.N=Math.min(x.n,Math.max(1,(m.end+1)*(x.rt||1)));if(v.le>v.N)v.le=0;if(v.lp&&v.lp.le>v.N)v.lp=null;v.ct=m.ct||0;v.wd0=m.wd??1;
   if(E){const at=Math.max(0,(o.once?0:s.p.att+(z.xa||0))+(E.at||0)),st=clamp((E.st||0)/100,0,1);v.env=at>.0005||E.de>0?st:1;v.ai=v.env<1?(1-st)/(Math.max(.0005,at)*sr):0;v.ed=Math.max(0,Math.round((E.de||0)*sr));
    const su=clamp(E.su,0,100)/100;v.df=Math.max(1e-5,su);v.dg=1;v.dh=Math.max(0,Math.round(E.ho*sr));v.dm=su<1?Math.exp(-EGK/(Math.max(.001,E.dc)*sr)):1;v.xr=(z.xr||0)+(E.re||0)}
   v.egs=(m.e||[]).map(e=>e.p?{p:e.p.map(([a,b,c])=>[Math.max(0,this.val(s,v,a)),this.val(s,v,b),c]),s:e.s}:Object.fromEntries(['de','st','at','ho','dc','su','re'].map(k=>[k,Math.max(0,this.val(s,v,e[k]))*(k=='st'||k=='su'?.01:1)])));
   for(const e of v.egs)if(!e.p){e.st=Math.min(1,e.st);e.su=Math.min(1,e.su)}
   (m.e||[]).forEach((e,i)=>{if(e.main){const p=v.egs[i].p;v.tail=Math.max(.01,p.slice((e.s??p.length-1)+1).reduce((a,b)=>a+b[0],0));if(e.s==null){v.once=true;v.env=1;v.end=p.reduce((a,b)=>a+b[0],0)*sr;v.rel=true;v.rk=1}}});
   this.mod(v,0)}
  if(o.tone)v.tg=10**(o.tone*.3/20);
  if(o.ct)v.g*=evenGain(x,v.semi-o.ct/100+s.p.tune,o.ct,v.tg,s.p.hc,o.vel,sr);
  if(o.vel&&s.p.hc)v.hc=velCut(s.p.hc,o.vel,sr);
  this.v.push(v);
  if(this.v.length>MAXV){let old=null;for(const w of this.v)if(!w.fd&&!w.pad&&(!old||(w.rel&&!old.rel)||(w.rel==old.rel&&w.age<old.age)))old=w;if(old)this.fade(old,.01)}
  if(this.v.length>MAXV+48)this.v.shift();
 }
 /* controllers, LFOs and envelopes of a voice, once per block; volume and pan glide to their new values within it */
 mod(v,n){const m=v.m,s=v.st,z=v.z,sr=this.sr,T=v.T;for(const k in T)T[k]=0;let a=1;const dt=n/sr;v.t+=dt;
  const add=(to,x)=>{for(const k in to){const d=this.val(s,v,to[k],n);if(k=='a')a*=x.eg?1-Math.min(1,Math.abs(d)/100)+d/100*x.y:1+d/100*x.y;else T[k]=(T[k]||0)+d*x.y}};
  if(m.c)for(const [k,q] of m.c){if(k=='a')for(const c of q)a*=this.item(s,v,c,n)/100;else for(const c of q)T[k]=(T[k]||0)+this.item(s,v,c,n)}
  if(m.xc)for(const [c,lo,hi,out,lin] of m.xc)a*=xpos(this.ctl(s,c,v)*127,[lo,hi],out,lin);
  (m.l||[]).forEach((l,i)=>{const t=v.t-Math.max(0,this.val(s,v,l.d));if(t<0)return;v.ph[i]+=Math.max(0,this.val(s,v,l.f,n))*dt;const p=v.ph[i],q=l.n&&p-(l.ph||0)>=l.n?0:l.w==12?(v.sh??={},v.sh[i+'|'+Math.floor(p)]??=this.rand()*2-1):wave(l.w,p),fa=Math.max(0,this.val(s,v,l.a));add(l.to,{y:(q*(l.sc??1)+(l.o||0))*(fa>0?Math.min(1,t/fa):1)})});
  if(v.rel&&v.t0==null){v.t0=v.t;v.l0=v.lv}
  const tr=v.t0!=null&&!v.once?v.t-v.t0:null;v.lv=(m.e||[]).map((e,i)=>{const q=v.egs[i],y=q.p?tr!=null&&q.s!=null?flex(q.p,tr,q.s+1,v.l0[i]):flex(q.p,v.t,0,q.p[0][0]?0:q.p[0][1],q.s):adsr(q,v.t,tr,v.l0?.[i]);add(e.to,{y,eg:1});return y});
  const g=a*10**((T.v||0)/20),pn=clamp(v.pn+(T.pan||0)/100,-1,1),ps=clamp((m.ps||0)+(T.pos||0)/100,-1,1),A=(pn+1)*Math.PI/4,B=(ps+1)*Math.PI/4,gl=g*2*Math.cos(A)*Math.cos(B),gr=g*2*Math.sin(A)*Math.sin(B);
  if(n){v.dgl=(gl-v.gl)/n;v.dgr=(gr-v.gr)/n}else{v.gl=gl;v.gr=gr}
  v.mp=(T.p||0)/100;v.wd=v.wd0+(T.wid||0)/100;
  if(m.f&&(z.fi||z.pe)){v.x0??=this.rand();const l=zoneFx(z,v.key,v.vl,v.x0,sr,T);v.fl=l.map((c,i)=>[c,v.fl?.[i]?.[1]||new Float64Array(4)])}}
 voice(v,L,R,n){
  /* LOOP SUSTAIN was switched off: outside the crossfade the note leaves the loop, at the level and tone it has reached */
  if(v.lpOff&&v.pos<=v.lp.le-v.lp.X){if(v.pos>v.lp.ls)this.ease(v,v.lp,1);v.lp=null;v.lpOff=false}
  /* FADE OUT: once a note goes round, its lows and highs fall at the sample's own rate times the knob. A sound that does not fade by itself
     gets a gentle rate instead, faster for higher notes */
  let fa=1,fb=1;if(v.lp&&v.pos>v.lp.ls){v.go=true;const f=v.pad?0:v.st.p.hold?.f||0;if(f){const c=2**((v.semi+v.st.p.tune)/12),a=Math.max(v.lp.fl*this.sr*c,1.5*2**(((v.key??v.note)-60)/18)),b=clamp(v.lp.fh*this.sr*c,a,a*2.5);fa=10**(-a*f/20/this.sr);fb=10**(-b*f/20/this.sr)}}
  if(v.eg){const e=v.eg,k=Math.min(1,e[2]/n);fa*=e[0]**k;fb*=e[1]**k;if((e[2]-=n)<=0)v.eg=null}
  const x=v.s,l=x.l,r=x.r||x.l,N=v.N,inc=2**((v.semi+v.mp+v.st.p.tune+(v.note>=0?this.bent(v):0))/12);
  let {pos,env,ai,bo,bk,fm,tl,tr,dg,dh,gl,gr,ed}=v;const {dm,df,dgl,dgr,wd}=v,hc=v.hc,fd=v.fd,rel=v.rel,rk=v.rk,g=v.g,tg=v.tg,kt=KT,loop=v.le&&!(v.lm=='loop_sustain'&&rel),ls=v.ls,le=v.le,st=x.r!=null;
  const lp=v.lp,sp=v.go||v.eg,KS=1-Math.exp(-TAU*LSPLIT/this.sr);let {qa=1,qb=1,za=0,zb=0,ya=0,yb=0}=v;let pg=v.pg;const pi=v.pi,soft=v.soft;/* the pad's own LEVEL, also while it sounds */let pl=1,dl=0;if(v.pad){const to=v.st.p.pad?.lv??v.pt??1;v.pt=to;pl=v.pl??to;v.pl=Math.abs(to-pl)<1e-4?to:pl+(to-pl)*(1-Math.exp(-n/(.03*this.sr)));dl=(v.pl-pl)/n}let i=0;if(v.wait>0){i=Math.min(n,v.wait);v.wait-=i}
  for(;i<n;i++){
   if(pos<0){pos+=inc;continue}
   if(loop&&pos>=le)pos=ls+(pos-le)%(le-ls);
   if(lp&&pos>=lp.le){pos-=lp.le-lp.ls;za=ya;zb=yb}
   let p=pos|0;if(p>=N){if(v.ct>1){v.ct--;pos-=N;p=pos|0;if(p>=N)p=pos=0}else{v.dead=true;break}}
   const f=pos-p,i0=p?p-1:0,i2=p+1<N?p+1:p,i3=p+2<N?p+2:i2,at=p+2>=N&&!loop?0:1;
   /* 4-point, 3rd-order Hermite interpolation; exact when the pitch is unchanged */
   let a=l[i0],b=l[p],c=l[i2],d=l[i3],y=((.5*(d-a)+1.5*(b-c))*f+(a-2.5*b+2*c-.5*d))*f*f+.5*(c-a)*f+b,z=y;
   if(st){a=r[i0];b=r[p];c=r[i2];d=r[i3];z=((.5*(d-a)+1.5*(b-c))*f+(a-2.5*b+2*c-.5*d))*f*f+.5*(c-a)*f+b}
   if(lp&&pos>lp.ls){const ga=gainAt(lp.gl,lp,pos),gb=gainAt(lp.gh,lp,pos);za+=(y-za)*KS;zb+=(z-zb)*KS;y=za*ga*qa+(y-za)*gb*qb;z=zb*ga*qa+(z-zb)*gb*qb;const t=(pos-lp.le+lp.X)/lp.X;
    if(t>0){/* the long crossfade: what comes before the start fades in under the end. How alike they are decides the level in between */
     const s=Math.sin(t*Math.PI/2),o=Math.cos(t*Math.PI/2),q=1/Math.sqrt(1+2*lp.c*s*o),P=pos-(lp.le-lp.ls),j=Math.floor(P),u=P-j,ip=a=>{const A=a[j-1]??0,B=a[j]??0,C=a[j+1],D=a[j+2];return ((.5*(D-A)+1.5*(B-C))*u+(A-2.5*B+2*C-.5*D))*u*u+.5*(C-A)*u+B},g=gainAt(lp.gl,lp,P),h=gainAt(lp.gh,lp,P);
     let c=ip(l),d=st?ip(r):c;ya+=(c-ya)*KS;yb+=(d-yb)*KS;c=ya*g*qa+(c-ya)*h*qb;d=yb*g*qa+(d-yb)*h*qb;y=(y*o+c*s)*q;z=(z*o+d*s)*q}
    qa*=fa;qb*=fb}
   else if(sp||qa!=1){za+=(y-za)*KS;zb+=(z-zb)*KS;y=za*qa+(y-za)*qb;z=zb*qa+(z-zb)*qb;qa*=fa;qb*=fb}
   if(wd!=1){const a=(y+z)*.5,b=(y-z)*.5*wd;y=a+b;z=a-b}
   if(tg!=1){tl+=(y-tl)*kt;tr+=(z-tr)*kt;y=tl+(y-tl)*tg;z=tr+(z-tr)*tg}
   if(hc)for(const c of hc){let q=c[0]*y+c[1]*c[3]+c[2]*c[4];c[3]=y;c[4]=y=q;q=c[0]*z+c[1]*c[5]+c[2]*c[6];c[5]=z;c[6]=z=q}
   if(ed>0&&!rel)ed--;else if(ai&&!rel){env+=ai;if(env>=1){env=1;ai=0}}else if(rel)env*=rk;
   if(dg>df&&!ai&&!rel){if(dh>0)dh--;else if((dg*=dm)<df)dg=df}
   let e=env*g*at*dg;if(bo){e*=1+bo;bo*=bk;if(bo<1e-4)bo=0}
   if(pi){pg+=pi;if(pg>=1)pg=1;else if(pg<=0){v.dead=true;break}}if(pg<1){const q=Math.sin(pg*Math.PI/2);e*=soft?q*q:q}if(pl!=1||dl){e*=pl;pl+=dl}
   if(fd){fm-=fd;if(fm<=0){v.dead=true;break}e*=fm}
   L[i]+=y*e*gl;R[i]+=z*e*gr;gl+=dgl;gr+=dgr;pos+=inc}
  if(v.end>0&&(v.end-=n)<=0)this.fade(v,.005);
  if((rel&&env<1e-4)||dg<2e-5||qa<3e-5)v.dead=true;v.qa=qa;v.qb=qb;v.za=za;v.zb=zb;v.ya=ya;v.yb=yb;
  v.pg=pg;if(pg>=1&&pi>0){v.pi=0;v.soft=false}v.pos=pos;v.gl=gl;v.gr=gr;v.ed=ed;v.dg=dg;v.dh=dh;v.env=env;v.ai=ai;v.bo=bo;v.fm=fm;v.tl=tl;v.tr=tr;
 }
 /* pitch wheel in half steps: two each way unless an SFZ file says otherwise */
 bent(v){const c=v.st.p.ch,x=((c?this.bend[c]:this.bend.any)||0)+(v.st.wb||0),b=v.z?.bw;if(!b)return x;let y=x>0?x/2*b[0]:-x/2*b[1];if(b[2])y=Math.trunc(y/b[2])*b[2];return y/100}
 /* a ring in the character of its sample (see character() in host.js): same tone, brightness and noise share, dying away
    half as fast as the drum itself so that it can be heard behind it. up = how far the drum is tuned */
 ringOf(m,c,g,up){
  const sr=this.sr,r=m.rg||{t:1.2,tw:.8,lo:1000,hi:9000,o:[.8,.5,.2],noise:.6},w=c.buzz?Math.sqrt(Math.min(.95,Math.max(.4,r.noise))):0,
   t=x=>Math.min(5,Math.max(.5,2*x/up)),pole=f=>1-Math.exp(-TAU*Math.min(.45,f*up/sr)),kh=pole(r.lo),kl=pole(r.hi);
  /* overtones: at least a little, or a low drum's ring would hide under the drum */
  const o=r.o.map((x,i)=>Math.max(x,[.5,.35,0][i])),p=Math.sqrt(.12+o.reduce((s,x)=>s+x*x,0)),T=.68*Math.sqrt(1-w*w)/p;
  /* the wire noise is brought to the same strength whatever its colour */
  let e=0;for(let i=1;i<64;i++){const q=2-2*Math.cos(Math.PI*i/64),l=kl*kl/(kl*kl+(1-kl)*q);e+=l*l*(1-kh)*(1-kh)*q/(kh*kh+(1-kh)*q)}
  return {f:m.f0*up,ph:0,a:g*(m.pk??1)*1.15,o:[(c.buzz?0:.35)*T,o[0]*T,o[1]*T,o[2]*T],w:w*.48*Math.sqrt(3*63/(e||1)),kh,kl,k:Math.exp(-6.9/(t(r.t)*sr)),kw:Math.exp(-6.9/(t(r.tw)*sr)),e:1,ew:1,in:0,ai:1/((c.buzz?.015:.03)*sr),l1:0,l2:0,h:0}}
 ringing(s,L,R,n){
  for(const q of s.ring){const w=TAU*q.f/this.sr,[a,b,c,d]=q.o;
   for(let i=0;i<n;i++){if(q.in<1)q.in+=q.ai;q.ph+=w;const p=q.ph;
    let y=(a*Math.sin(p)+b*Math.sin(p*1.59)+c*Math.sin(p*2.14)+d*Math.sin(p*2.65))*q.e;
    if(q.w){const x=this.rand()*2-1;q.l1+=(x-q.l1)*q.kl;q.l2+=(q.l1-q.l2)*q.kl;q.h+=(q.l2-q.h)*q.kh;y+=(q.l2-q.h)*q.w*q.ew;q.ew*=q.kw}
    if(q.hc)for(const c of q.hc){const z=c[0]*y+c[1]*c[3]+c[2]*c[4];c[3]=y;c[4]=y=z}
    y*=q.a*q.in;q.e*=q.k;L[i]+=y;R[i]+=y}
   if(q.ph>1e4)q.ph%=TAU*100}
  s.ring=s.ring.filter(q=>q.a*Math.max(q.e,q.w?q.ew:0)>1e-5);
 }
 /* out: 2 to 16 channel buffers, in pairs. A strip sent to a pair that is not there plays on 1/2 */
 process(out,n){for(let o=0;o<n;o+=BLK)this.block(out,o,Math.min(BLK,n-o))}
 block(out,o,n){
  const {bL,bR}=this,sm=1-Math.exp(-n/(.006*this.sr)),pairs=out.length>>1;
  this.time+=n;for(const S of this.sets){S.mL.fill(0);S.mR.fill(0);S.use=false;for(let i=0;i<3;i++){S.sL[i].fill(0);S.sR[i].fill(0)}}for(const c of out)c.fill(0,o,o+n);
  for(const s of this.st.values()){
   const {mL,mR,sL,sR}=s.set;s.set.use=true;if(!s.p)continue;let live=s.ring.length>0;for(const v of this.v)if(v.st==s){live=true;break}
   if(live)s.quiet=0;else if(s.quiet>this.sr*.4){s.pk*=this.dec;if(s.gone||s.left){this.st.delete(s.id);if(this.late.size)this.sweep()}else if(!s.idle){s.idle=true;s.eq.clear();s.ro.clear();s.shm=null;s.co.env=0;s.lp.fill(0);s.hp.fill(0)}if(s.fresh||s.idle)this.jump(s);s.ro.on=s.p.rot?.on?1:0;s.ro.x=null;s.ro.turn(s.p.rot,n);continue}
   s.idle=false;bL.fill(0);bR.fill(0);const q=s.p.sh,rot=s.p.rot?.on;if(q&&!s.shm)s.shm=new Shimmer(this.sr);const sh=s.shm;if(sh){sh.plan(s,this.v,this.time);if(sh.many)for(const g of sh.list()){g.L.fill(0);g.R.fill(0)}}
   if(live){for(const v of this.v)if(v.st==s){const own=sh?.many&&v.gw,X=own?v.gw.L:bL,Y=own?v.gw.R:bR;if(v.m?.dyn&&!(v.wait>n))this.mod(v,n);if(!v.fl)this.voice(v,X,Y,n);else{const {fL,fR}=this;fL.fill(0);fR.fill(0);this.voice(v,fL,fR,n);for(const [c,m] of v.fl)svfRun(c,m,fL,fR,0,n);for(let i=0;i<n;i++){X[i]+=fL[i];Y[i]+=fR[i]}}
     if(sh&&v.dead&&v.gw&&!v.rel&&!v.fd&&v.note>=0&&!v.pad)v.gw.gone.set(v.note,v.bt)}
    if(sh?.many)for(const g of sh.list())for(let i=0;i<n;i++){bL[i]+=g.L[i];bR[i]+=g.R[i]}
    if(s.ring.length)this.ringing(s,bL,bR,n)}
   let cut=null;if(s.p.lay=='inst'){s.cut=s.cut==null?Math.log(s.p.cut):s.cut+(Math.log(s.p.cut)-s.cut)*sm;const f=Math.exp(s.cut);cut=f<19500?lowPass(f,.7071,this.sr):null;if(cut)svfRun(cut,s.lp,bL,bR,0,n);else s.lp.fill(0)}
   /* LOW CUT of an instrument (version 29): 12 dB per octave, as the high cut. p.low in Hz, 0 = off, and then nothing at all happens here */
   let low=null;if(s.p.low||s.low){const f=s.p.low,to=Math.log(f||10);s.low=s.low==null?(f?to:0):(s.low||Math.log(10))+(to-(s.low||Math.log(10)))*sm;if(!f&&s.low<Math.log(10.5))s.low=0;if(s.low){low=highPass(Math.exp(s.low),.7071,this.sr);svfRun(low,s.hp,bL,bR,0,n)}
    else{/* its last block goes over into the plain sound, so that switching it off does not click */
     const c=highPass(10.5,.7071,this.sr),x=bL.slice(0,n),y=bR.slice(0,n);svfRun(c,s.hp,bL,bR,0,n);for(let i=0;i<n;i++){const k=(i+1)/n;bL[i]+=(x[i]-bL[i])*k;bR[i]+=(y[i]-bR[i])*k}s.hp.fill(0)}}else s.low=0;
   let e0=0,e1=0;if(rot)for(let i=0;i<n;i++)e0+=bL[i]*bL[i]+bR[i]*bR[i];
   s.eq.run(bL,bR,n);if(rot){for(let i=0;i<n;i++)e1+=bL[i]*bL[i]+bR[i]*bR[i];/* what the equalizer adds, over about a second */const k=1-Math.exp(-n/(1*this.sr));s.b0=(s.b0||0)+(e0-(s.b0||0))*k;s.b1=(s.b1||0)+(e1-(s.b1||0))*k}
   s.co.run(bL,bR,n);s.ro.run(bL,bR,n,s.p.rot,s.b0>1e-7?clamp(Math.sqrt(s.b1/s.b0),.1,10):1);
   /* with the Rotary on, the sound of all notes together goes through it, so the newest shimmer gets everything */
   if(sh){if(sh.many&&!rot)sh.filter(cut,low,s.eq,n);sh.run(bL,bR,n,q,rot)}
   if(s.fresh)this.jump(s);
   const p=s.p,g=p.on&&!s.gone?p.g:0,a=(p.pan+1)*Math.PI/4,tl=g*Math.min(1,Math.SQRT2*Math.cos(a)),tr=g*Math.min(1,Math.SQRT2*Math.sin(a));
   const l0=s.gl,r0=s.gr,p0=s.s1,q0=s.s2,r3=s.s3;s.gl+=(tl-l0)*sm;s.gr+=(tr-r0)*sm;s.s1+=(p.f1-p0)*sm;s.s2+=(p.f2-q0)*sm;s.s3+=((p.f3||0)-r3)*sm;
   const dl=(s.gl-l0)/n,dr=(s.gr-r0)/n,d1=(s.s1-p0)/n,d2=(s.s2-q0)/n,d3=(s.s3-r3)/n,pr=p.out<pairs?p.out:0,oL=pr?out[pr*2]:mL,oR=pr?out[pr*2+1]:mR,oo=pr?o:0,send=p0>1e-5||s.s1>1e-5||q0>1e-5||s.s2>1e-5||r3>1e-5||s.s3>1e-5;
   let pk=0;for(let i=0;i<n;i++){const x=bL[i]*(l0+dl*i),y=bR[i]*(r0+dr*i);oL[i+oo]+=x;oR[i+oo]+=y;const m=Math.max(Math.abs(x),Math.abs(y));if(m>pk)pk=m;
    if(send){const u=p0+d1*i,w=q0+d2*i,z=r3+d3*i;sL[0][i]+=x*u;sR[0][i]+=y*u;sL[1][i]+=x*w;sR[1][i]+=y*w;sL[2][i]+=x*z;sR[2][i]+=y*z}}
   s.pk=Math.max(pk,s.pk*this.dec);if(!live){if(pk<1e-5)s.quiet+=n;else s.quiet=0}
  }
  if(this.v.some(v=>v.dead))this.v=this.v.filter(v=>!v.dead);
  /* each song's effects and master level, then a safety limiter that does nothing below 0 dB */
  const {oL,oR}=this;oL.fill(0);oR.fill(0);
  for(const S of this.sets){const {mL,mR}=S;for(let i=0;i<3;i++)S.fx[i].run(S.sL[i],S.sR[i],mL,mR,n);const g0=S.mg;S.mg+=(S.mt-g0)*sm;const dg=(S.mg-g0)/n;for(let i=0;i<n;i++){const g=g0+dg*i;oL[i]+=mL[i]*g;oR[i]+=mR[i]*g}}
  if(this.sets.length>1)this.sets=this.sets.filter(S=>{if(S==this.cur)return true;
   if(S.end&&S.mg<1e-5){this.v=this.v.filter(v=>v.st.set!=S);for(const s of [...this.st.values()])if(s.set==S)this.st.delete(s.id);return false}
   return S.use||!S.fx.every(f=>f.idle)});
  if(this.hu){/* the PANIC button: everything goes down in 30 ms, echoes and reverbs too, and is then empty */
   const N=.03*this.sr,h=this.hu;for(let i=0;i<n;i++){const g=Math.max(0,(h-i)/N);oL[i]*=g;oR[i]*=g}this.hu=Math.max(0,h-n);if(!this.hu)this.empty()}
  const up=1-Math.exp(-1/(.12*this.sr));let pk=0,lm=this.lim,A=out[0],B=out[1];
  for(let i=0;i<n;i++){let x=oL[i],y=oR[i];const m=Math.max(Math.abs(x),Math.abs(y));if(m>pk)pk=m;const w=m>.985?.985/m:1;lm=w<lm?w:lm+(w-lm)*up;A[i+o]=x*lm;B[i+o]=y*lm}
  this.lim=lm;this.mpk=Math.max(pk,this.mpk*this.dec);
 }
 empty(){for(const s of [...this.st.values()]){if(s.left){this.st.delete(s.id);continue}s.eq.clear();s.ro.clear();s.shm=null;s.lp.fill(0);s.hp.fill(0);s.ring=[]}this.v=this.v.filter(v=>!v.fd&&!v.st.left);this.sets=[this.cur];
  this.fx.forEach((f,i)=>{const q=this.fx[i]=new Fx(this.sr);if(f.want)q.set(f.want)});this.sweep()}
 jump(s){const p=s.p,g=p.on?p.g:0,a=(p.pan+1)*Math.PI/4;s.gl=g*Math.min(1,Math.SQRT2*Math.cos(a));s.gr=g*Math.min(1,Math.SQRT2*Math.sin(a));s.s1=p.f1;s.s2=p.f2;s.s3=p.f3||0;s.cut=null;s.low=null;s.fresh=false}
 report(){const m={};this.st.forEach(s=>{if(s.pk>1e-4)m[s.id]=s.pk});const h=this.hits;this.hits=[];return {m,k:this.mpk,h,n:this.v.length}}
}
return {zoneFx,Engine,Eq,Fx,Comp,Rotary,Shimmer,fifthOf,bandEnv,padLoop,reductionDb,makeupDb,eqCoeffs,svfDb,bell,lowShelf,highShelf,velCut,cutDb,lowPass,highPass,HITS,MIX,DELAY_CUT};
}
soundEngine.damp={room:6500,hall:5200,plate:12000};
