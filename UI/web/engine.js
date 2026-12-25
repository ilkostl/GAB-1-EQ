/* GAB-SAMPLER sound engine. Plain JavaScript with no browser calls, so the same code runs in the audio thread,
   in the page (for drawing EQ curves), in tests, and can be carried over to C++ for the plugin later. */
function soundEngine(){
const TAU=2*Math.PI, clamp=(x,a,b)=>x<a?a:x>b?b:x;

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

/* ---- four-band stereo EQ with GAB-1's two-stage 8 ms smoothing ---- */
const STEP=16;
class Eq{
 constructor(sr){this.sr=sr;this.k=1-Math.exp(-STEP/(.008*sr));this.b=[0,1,2,3].map(i=>({i,t:[Math.log(1000),0,0],x:null,y:null,c:null,flat:true,mv:false,s:new Float64Array(4)}))}
 set(on,bands){bands.forEach((v,i)=>{const b=this.b[i];b.t=[Math.log(v.f),on?v.g:0,Math.log(v.q)];if(!b.x){b.x=[...b.t];b.y=[...b.t];b.mv=true}
   if(b.t.some((t,n)=>t!=b.y[n])){b.mv=true;if(b.flat&&b.t[1]){b.flat=false;b.s.fill(0);b.x=[b.t[0],0,b.t[2]];b.y=[...b.x]}}})}
 run(L,R,n){for(const b of this.b){if(!b.x||(b.flat&&!b.mv))continue;for(let o=0;o<n;o+=STEP)this.part(b,L,R,o,Math.min(n,o+STEP))}}
 part(b,L,R,o,e){
  if(b.mv){let near=true;for(let j=0;j<3;j++){b.x[j]+=(b.t[j]-b.x[j])*this.k;b.y[j]+=(b.x[j]-b.y[j])*this.k;if(Math.abs(b.t[j]-b.y[j])>1e-4)near=false}
   if(near){b.x=[...b.t];b.y=[...b.t];b.mv=false}
   if(!b.mv&&b.y[1]==0){b.flat=true;return}
   b.flat=false;b.c=eqCoeffs(b.i,Math.exp(b.y[0]),b.y[1],Math.exp(b.y[2]),this.sr)}
  if(b.flat||!b.c)return;
  svfRun(b.c,b.s,L,R,o,e);
 }
 clear(){this.b.forEach(b=>b.s.fill(0))}
}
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
const DELAY_CUT=15400/300;/* the delays' HIGH CUT runs from 300 Hz to 15.4 kHz, then it is open */
class Fx{
 constructor(sr){this.sr=sr;this.lc=0;this.ls=new Float64Array(4);this.type='';this.g=0;this.idle=true;this.quiet=0;this.want=null}
 set(p){this.want=p;if(!this.type)this.load(p.type)}
 load(type){const sr=this.sr;this.mode=this.want.mode;this.type=type;this.g=0;this.idle=true;this.lp=[0,0];this.hp=[0,0];this.first=true;
  if(isDelay(type)){this.near=this.far=undefined;const n=2**Math.ceil(Math.log2(sr*4.1));this.bl=new Float32Array(n);this.br=new Float32Array(n);this.mask=n-1;this.w=0;return}
  if(type=='mod'){const n=2**Math.ceil(Math.log2(sr*.06));this.bl=new Float32Array(n);this.br=new Float32Array(n);this.mask=n-1;this.w=0;this.ph=0;this.ap=new Float64Array(12);this.fl=this.fr=0;return}
  const n=2**Math.ceil(Math.log2(sr*.16));this.mask=n-1;this.w=0;this.line=Array.from({length:8},()=>new Float32Array(n));this.len=new Float64Array(8);this.fb=new Float64Array(8);this.d=new Float64Array(8);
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
    'right' gives the right side a time of its own (tempo sync) */
 delay(L,R,oL,oR,n,g0){
  const p=this.want.type==this.type?this.want:this.last||this.want,sr=this.sr,m=this.mask,wide=this.type=='sdelay',sp=p.spread||0;this.last=p;
  const T=clamp(p.time*sr*(wide?1-.12*sp:1),32,m-8),U=clamp((wide&&p.right||p.time)*sr*(wide?1+.12*sp:1),32,m-8),bl=this.bl,br=this.br,fb=p.fb,tone=p.tone;if(this.first){this.T=T;this.U=U;this.sp=sp;this.first=false}
  /* tone only darkens: 1 leaves the repeats as they are */
  const kl=1-Math.exp(-TAU*Math.min(.45*sr,tone<1?300*DELAY_CUT**tone:16000)/sr),kh=1-Math.exp(-TAU*30/sr);
  this.sp+=(sp-this.sp)*(1-Math.exp(-n/(.03*sr)));const an=(1+(wide?0:this.sp))*Math.PI/4,near=Math.SQRT2*Math.sin(an),far=Math.max(0,Math.SQRT2*Math.cos(an));
  const dn=(near-(this.near??near))/n,df=(far-(this.far??far))/n;let ne=this.near??near,fa=this.far??far;this.near=near;this.far=far;
  let w=this.w,[lpl,lpr]=this.lp,[hl,hr]=this.hp,t=this.T,u=this.U,pk=0;const kt=1-Math.exp(-1/(.09*sr)),dg=(this.g-g0)/n;let g=g0;
  for(let i=0;i<n;i++){
   t+=(T-t)*kt;u+=(U-u)*kt;let r=w-t,ri=Math.floor(r),f=r-ri,a=bl[ri&m]*(1-f)+bl[(ri+1)&m]*f;r=w-u;ri=Math.floor(r);f=r-ri;let b=br[ri&m]*(1-f)+br[(ri+1)&m]*f;
   lpl+=(a-lpl)*kl;lpr+=(b-lpr)*kl;hl+=(lpl-hl)*kh;hr+=(lpr-hr)*kh;a=lpl-hl;b=lpr-hr;
   if(wide){bl[w&m]=L[i]+a*fb;br[w&m]=R[i]+b*fb}else{bl[w&m]=(L[i]+R[i])*.5+b*fb;br[w&m]=a*fb}
   w++;g+=dg;let x=a,y=b;if(!wide){ne+=dn;fa+=df;x=a*ne+b*fa;y=a*fa+b*ne}
   oL[i]+=x*g;oR[i]+=y*g;const q=Math.abs(a)+Math.abs(b);if(q>pk)pk=q}
  this.w=w;this.lp=[lpl,lpr];this.hp=[hl,hr];this.T=t;this.U=u;return pk;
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
  const pre=(c.pre[0]+(c.pre[1]-c.pre[0])*p.size)*ms+(p.pre||0)*sr;if(this.first){this.pre=pre;for(let j=0;j<8;j++)len[j]=c.l[j]*sc*ms;this.first=false}
  const kd=1-Math.exp(-TAU*Math.min(.45*sr,c.damp*5**((tone-.5)*2))/sr),kl=1-Math.exp(-TAU*Math.min(.45*sr,(tone<.5?1200*15**(tone*2):18000))/sr),kh=1-Math.exp(-TAU*c.cut*(p.thin??1)/sr);
  const slew=1-Math.exp(-1/(.12*sr)),wet=c.gain*T60**-.3,dg=(this.g-g0)/n,k=[];let g=g0,pk=0;
  for(let j=0;j<8;j++)fb[j]=10**(-3*len[j]/(T60*sr));
  for(let j=0;j<8;j++)k[j]=Math.max(1,Math.round(c.ap[j>>1]*ms*(j&1?1.09:1)*(.7+.5*p.size)));
  let w=this.w,[lpl,lpr]=this.lp,[hl,hr]=this.hp,ph=this.ph;const dp=TAU*.7/sr;
  for(let i=0;i<n;i++){
   this.pl[w&pm]=L[i];this.pr[w&pm]=R[i];this.pre+=(pre-this.pre)*slew;
   const pi=w-Math.round(this.pre);let a=this.pl[pi&pm],b=this.pr[pi&pm],ea=0,eb=0;
   if(c.er)for(let e=0;e<6;e++){const q=pi-Math.round(ER[e][0]*sc*ms),x=this.pl[q&pm]+this.pr[q&pm];ea+=x*ER[e][1];eb+=x*ER[e][2]}
   for(let j=0;j<8;j+=2){let z=ap[j][(w-k[j])&m],y=a+z*ag;ap[j][w&m]=y;a=z-y*ag;z=ap[j+1][(w-k[j+1])&m];y=b+z*ag;ap[j+1][w&m]=y;b=z-y*ag}
   ph+=dp;const mo=c.mod*ms*Math.sin(ph);let sum=0,sl=0,sr2=0;
   for(let j=0;j<8;j++){len[j]+=(c.l[j]*sc*ms-len[j])*slew;const r=w-len[j]-(j==2||j==7?mo:j==5?-mo:0),ri=Math.floor(r),f=r-ri,x=ln[j][ri&m]*(1-f)+ln[j][(ri+1)&m]*f;
    d[j]+=(x*fb[j]-d[j])*kd;sum+=d[j];const s=j&2?-x:x;if(j&1)sr2+=s;else sl+=s}
   sum*=.25;for(let j=0;j<8;j++)ln[j][w&m]=d[j]-sum+(j&1?b:a)*(j&4?-.5:.5);
   w++;a=sl+ea*c.er;b=sr2+eb*c.er;lpl+=(a-lpl)*kl;lpr+=(b-lpr)*kl;hl+=(lpl-hl)*kh;hr+=(lpr-hr)*kh;
   g+=dg;a=(lpl-hl)*wet;b=(lpr-hr)*wet;oL[i]+=a*g;oR[i]+=b*g;const q=Math.abs(a)+Math.abs(b);if(q>pk)pk=q}
  if(ph>TAU)ph-=TAU;this.ph=ph;this.w=w;this.lp=[lpl,lpr];this.hp=[hl,hr];return pk;
 }
}

/* ---- the sampler ---- */
const BLK=128, MAXV=128;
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
 constructor(sr,rand=Math.random){this.sr=sr;this.rand=rand;this.smp=new Map();this.st=new Map();this.v=[];this.fx=[0,1,2].map(()=>new Fx(sr));
  this.fL=new Float32Array(BLK);this.fR=new Float32Array(BLK);this.bL=new Float32Array(BLK);this.bR=new Float32Array(BLK);this.sL=[0,1,2].map(()=>new Float32Array(BLK));this.sR=[0,1,2].map(()=>new Float32Array(BLK));this.mL=new Float32Array(BLK);this.mR=new Float32Array(BLK);
  this.mg=1;this.mt=1;this.mpk=0;this.lim=1;this.sus={};this.bend={};this.cc={};this.aft={};this.pa={};this.time=0;this.eid=0;this.hits=[];this.age=0;this.dec=Math.exp(-BLK/(.18*sr))}
 msg(m){
  switch(m.t){
   case 'smp':this.smp.set(m.id,m);break;
   case 'free':this.v=this.v.filter(v=>v.s.id!=m.id);this.smp.delete(m.id);break;
   case 'strip':this.strip(m);break;
   case 'drop':{const s=this.st.get(m.id);if(s){this.v.forEach(v=>{if(v.st==s)this.fade(v,.02)});s.gone=true}break}
   case 'fx':m.fx.forEach((p,i)=>this.fx[i].set(p));break;
   case 'master':this.mt=m.g;break;
   case 'on':this.on(m.lay,m.n,m.v,m.only,m.ch);break;
   case 'off':this.off(m.lay,m.n,m.only,m.ch);break;
   case 'hit':{const s=this.st.get(m.id);if(s)this.drum(s,m.v);break}
   case 'slot':{const s=this.st.get(m.id),z=s&&s.all[m.i],x=z&&this.smp.get(z.id);this.hush(.012);if(x)this.play(s,x,{g:this.vel(m.v)*10**(z.lv/20),semi:z.tn,atk:s.p.atk,listen:true,drum:s.p.lay=='drum',once:true,off0:z.of,...s.p.lay=='inst'&&{z:{...z,ds:0,xc:0,mi:null},key:z.rt,vl:m.v}});break}
   case 'slotoff':this.hush(.25);break;
   case 'sus':this.sus[m.ch||0]=m.on;this.lift();break;
   case 'cc':{const c=m.ch||0;(this.cc[c]??={})[m.n]=m.v;(this.cc[0]??={})[m.n]=m.v;this.ccStart(m);break}
   case 'aft':if(m.n==null)this.aft[m.ch||0]=this.aft[0]=m.v;else this.pa[m.n]=m.v;break;
   case 'bend':this.bend[m.ch||0]=this.bend.any=m.x;break;
   case 'panic':{const mine=s=>!s.p||this.hears(s,m.ch);this.v.forEach(v=>{if(mine(v.st))this.fade(v,.02)});if(m.ch)this.sus[m.ch]=false;else this.sus={};const q=Math.exp(-6.9/(.05*this.sr));this.st.forEach(s=>{if(!mine(s))return;s.held=[];s.dn.clear();s.kd.clear();s.rq=[];for(const r of s.ring)r.k=r.kw=q});break}
  }
 }
 strip(m){let s=this.st.get(m.id);
  if(!s){s={id:m.id,eq:new Eq(this.sr),co:new Comp(this.sr),lp:new Float64Array(4),cut:null,gl:0,gr:0,s1:0,s2:0,s3:0,pk:0,rr:{},bag:{},held:[],seq:{},dn:new Map(),kd:new Set(),rq:[],sw:null,swp:null,lastv:100,x:{},quiet:0,fresh:true,ring:[]};this.st.set(m.id,s)}
  s.gone=false;if(m.p){s.p=m.p;s.eq.set(m.p.eqOn,m.p.eq);if(m.p.comp)s.co.set(m.p.comp);this.lift()}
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
  for(const s of this.st.values()){if(s.gone||!s.p||s.p.lay!=lay||(only&&s.id!=only)||!this.hears(s,ch))continue;
   /* key switches of an SFZ file choose between its sounds; they may lie outside the instrument's range */
   if(lay=='inst')s.kd.add(n);if(lay=='inst'&&s.x.sw){for(const [a,b] of s.x.sw)if(n>=a&&n<=b)s.sw=n}
   if(lay=='drum'){if(s.p.mode=='range'?n>=s.p.from&&n<=s.p.to:s.keys.has(n))this.drum(s,v)}
   else if(n>=s.p.from&&n<=s.p.to&&!s.offk.has(n)){
    if(!s.p.poly){s.held=s.held.filter(h=>h[0]!=n);s.held.push([n,v,ch]);this.v.forEach(x=>{if(x.st==s)this.fade(x,.012)})}
    else this.v.forEach(x=>{if(x.st==s&&x.note==n&&!x.after)this.release(x)});
    this.inst(s,n,v,ch);s.dn.set(n,{v,ch,t:this.time});s.swp=n;s.lastv=v}}
 }
 /* the state of a controller, 0 to 1, for an instrument or one of its voices. From 128 on they are not MIDI controllers */
 ctl(s,n,v){const c=s.p.ch||0;switch(n){case 128:return ((c?this.bend[c]:this.bend.any)||0)/2;case 129:return (this.aft[c]||0)/127;case 130:return (v&&this.pa[v.note]||0)/127;
   case 131:return v?v.vl/127:0;case 133:return v?v.key/127:0;case 135:return v?v.r1:0;case 136:return v?2*v.r1-1:0;case 137:return v?v.alt:0}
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
 ccStart(m){for(const s of this.st.values()){if(s.gone||!s.x.on||!this.hears(s,m.ch))continue;s.x.on.forEach(i=>{const z=s.all[i],q=z&&s.x.md?.[z.mi];if(!q?.oc)return;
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
  for(const s of this.st.values()){if(!s.p||s.p.lay!=lay||lay=='drum'||(only&&s.id!=only))continue;
   /* the channel a note came in on also ends it, even if the instrument was switched to another channel meanwhile */
   const mine=c=>!ch||!s.p.ch||!c||c==ch;
   s.kd.delete(n);
   if(!s.p.poly){const top=s.held.at(-1);s.held=s.held.filter(h=>h[0]!=n||!mine(h[2]));if(top&&top[0]==n&&mine(top[2])&&s.held.length){this.v.forEach(x=>{if(x.st==s)this.fade(x,.012)});this.inst(s,...s.held.at(-1));continue}}
   const rec=s.dn.get(n);if(rec&&mine(rec.ch)){s.dn.delete(n);if(s.x.rel){this.inst(s,n,rec.v,rec.ch,'release_key',rec);if(this.pedal(s))s.rq=[...s.rq.filter(a=>a[0]!=n),[n,rec]];else this.inst(s,n,rec.v,rec.ch,'release',rec)}}
   for(const v of this.v)if(v.st==s&&v.note==n&&mine(v.ch)&&!v.rel&&!v.once){if(v.wait>0){v.dead=true;continue}if(this.pedal(s)&&!v.m?.ns)v.sus=true;else this.release(v)}}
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
  const sr=this.sr,v={st:s,s:x,listen:!!o.listen,note:o.note??-1,ch:o.ch,once:o.once||o.lm=='one_shot',semi:o.semi||0,g:o.g,pos:o.off0||0,env:1,ai:0,bo:0,bk:1,rel:false,rk:1,fd:0,fm:1,gl:1,gr:1,dg:1,dh:0,dm:1,df:1,fl:null,dgl:0,dgr:0,wait:0,ed:0,N:x.n,ct:0,wd:1,mp:0,end:0,m:null,z:o.z,eid:o.eid,i:o.i,after:o.after,xc:0,xr:0,sus:false,tl:0,tr:0,tg:1,age:this.age++,ls:0,le:0,lm:''};
  if(o.drum){
   const a=(o.atk-.5)*2;let skip=0;
   if(a<0){skip=-a*(o.base||x).on;v.bo=-a*.5;v.bk=Math.exp(-1/(.012*sr))}
   if(a>0){v.env=0;v.ai=1/(Math.max(.0005,.1*a*a)*sr)}else if(skip>1){v.env=0;v.ai=1/(.0003*sr)}
   v.pos+=skip+(o.lag||0)}
  else{const t=o.once?0:s.p.att+(o.z?.xa||0);if(t>.0005){v.env=0;v.ai=1/(t*sr)}
   const lm=o.lm||(x.le?'loop_continuous':'');if(/^loop/.test(lm)&&!o.once){const r=x.rt||1,ls=o.ls!=null?o.ls*r:x.ls||0,le=o.le!=null?(o.le+1)*r:x.le||x.n;if(le-ls>8&&le<=x.n+1){v.lm=lm;v.ls=ls;v.le=Math.min(le,x.n)}}}
  const z=o.z;
  if(z){
   /* what SoundFont and SFZ files set per sample: pan, level after the attack (hold, decay, sustain) and a filter of its own */
   if(z.pn!=null){const a=(z.pn+1)*Math.PI/4;v.gl=Math.SQRT2*Math.cos(a);v.gr=Math.SQRT2*Math.sin(a)}
   if(z.ds>0){const k=c=>2**((60-(o.key??60))*(c||0)/1200);v.dh=Math.round((z.dh||0)*k(z.hk)*sr);v.dm=10**(-5/(Math.max(.001,z.dd*k(z.dk))*sr));v.df=10**(-z.ds/20)}
   if(z.fc||z.fi||z.pe){const l=zoneFx(z,o.key??60,o.vl||100,this.rand(),sr);if(l.length)v.fl=l.map(c=>[c,new Float64Array(4)])}
   v.xc=z.xc;v.xr=z.xr||0}
  if(o.m){const m=o.m,E=o.E,t=o.t;Object.assign(v,{m,vl:t.vl,key:t.key,r1:t.r1,alt:t.alt,sm:t.sm,t:0,T:{},ph:(m.l||[]).map(l=>l.ph||0)});
   v.wait=Math.round((Math.max(0,this.val(s,v,m.dl))+(m.dr?m.dr*this.rand():0))*sr);v.pn=clamp((z.pn||0)+(m.pk?m.pk*(v.key-(m.pkc??60))/100:0)+(m.pvt?m.pvt*v.vl/12700:0)+(m.pnr?m.pnr*(this.rand()*2-1)/100:0),-1,1);
   if(m.end!=null)v.N=Math.min(x.n,Math.max(1,(m.end+1)*(x.rt||1)));if(v.le>v.N)v.le=0;v.ct=m.ct||0;v.wd0=m.wd??1;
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
  if(this.v.length>MAXV){let old=null;for(const w of this.v)if(!w.fd&&(!old||(w.rel&&!old.rel)||(w.rel==old.rel&&w.age<old.age)))old=w;if(old)this.fade(old,.01)}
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
  const x=v.s,l=x.l,r=x.r||x.l,N=v.N,inc=2**((v.semi+v.mp+v.st.p.tune+(v.note>=0?this.bent(v):0))/12);
  let {pos,env,ai,bo,bk,fm,tl,tr,dg,dh,gl,gr,ed}=v;const {dm,df,dgl,dgr,wd}=v,hc=v.hc,fd=v.fd,rel=v.rel,rk=v.rk,g=v.g,tg=v.tg,kt=KT,loop=v.le&&!(v.lm=='loop_sustain'&&rel),ls=v.ls,le=v.le,st=x.r!=null;
  let i=0;if(v.wait>0){i=Math.min(n,v.wait);v.wait-=i}
  for(;i<n;i++){
   if(pos<0){pos+=inc;continue}
   if(loop&&pos>=le)pos=ls+(pos-le)%(le-ls);
   let p=pos|0;if(p>=N){if(v.ct>1){v.ct--;pos-=N;p=pos|0;if(p>=N)p=pos=0}else{v.dead=true;break}}
   const f=pos-p,i0=p?p-1:0,i2=p+1<N?p+1:p,i3=p+2<N?p+2:i2,at=p+2>=N&&!loop?0:1;
   /* 4-point, 3rd-order Hermite interpolation; exact when the pitch is unchanged */
   let a=l[i0],b=l[p],c=l[i2],d=l[i3],y=((.5*(d-a)+1.5*(b-c))*f+(a-2.5*b+2*c-.5*d))*f*f+.5*(c-a)*f+b,z=y;
   if(st){a=r[i0];b=r[p];c=r[i2];d=r[i3];z=((.5*(d-a)+1.5*(b-c))*f+(a-2.5*b+2*c-.5*d))*f*f+.5*(c-a)*f+b}
   if(wd!=1){const a=(y+z)*.5,b=(y-z)*.5*wd;y=a+b;z=a-b}
   if(tg!=1){tl+=(y-tl)*kt;tr+=(z-tr)*kt;y=tl+(y-tl)*tg;z=tr+(z-tr)*tg}
   if(hc)for(const c of hc){let q=c[0]*y+c[1]*c[3]+c[2]*c[4];c[3]=y;c[4]=y=q;q=c[0]*z+c[1]*c[5]+c[2]*c[6];c[5]=z;c[6]=z=q}
   if(ed>0&&!rel)ed--;else if(ai&&!rel){env+=ai;if(env>=1){env=1;ai=0}}else if(rel)env*=rk;
   if(dg>df&&!ai&&!rel){if(dh>0)dh--;else if((dg*=dm)<df)dg=df}
   let e=env*g*at*dg;if(bo){e*=1+bo;bo*=bk;if(bo<1e-4)bo=0}
   if(fd){fm-=fd;if(fm<=0){v.dead=true;break}e*=fm}
   L[i]+=y*e*gl;R[i]+=z*e*gr;gl+=dgl;gr+=dgr;pos+=inc}
  if(v.end>0&&(v.end-=n)<=0)this.fade(v,.005);
  if((rel&&env<1e-4)||dg<2e-5)v.dead=true;
  v.pos=pos;v.gl=gl;v.gr=gr;v.ed=ed;v.dg=dg;v.dh=dh;v.env=env;v.ai=ai;v.bo=bo;v.fm=fm;v.tl=tl;v.tr=tr;
 }
 /* pitch wheel in half steps: two each way unless an SFZ file says otherwise */
 bent(v){const c=v.st.p.ch,x=(c?this.bend[c]:this.bend.any)||0,b=v.z?.bw;if(!b)return x;let y=x>0?x/2*b[0]:-x/2*b[1];if(b[2])y=Math.trunc(y/b[2])*b[2];return y/100}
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
 /* out: 2, 4, 6 or 8 channel buffers */
 process(out,n){for(let o=0;o<n;o+=BLK)this.block(out,o,Math.min(BLK,n-o))}
 block(out,o,n){
  const {bL,bR,mL,mR,sL,sR}=this,sm=1-Math.exp(-n/(.006*this.sr)),pairs=out.length>>1;
  this.time+=n;mL.fill(0);mR.fill(0);for(let i=0;i<3;i++){sL[i].fill(0);sR[i].fill(0)}for(const c of out)c.fill(0,o,o+n);
  for(const s of this.st.values()){
   if(!s.p)continue;let live=s.ring.length>0;for(const v of this.v)if(v.st==s){live=true;break}
   if(live)s.quiet=0;else if(s.quiet>this.sr*.4){s.pk*=this.dec;if(s.gone)this.st.delete(s.id);else if(!s.idle){s.idle=true;s.eq.clear();s.co.env=0;s.lp.fill(0)}if(s.fresh||s.idle)this.jump(s);continue}
   s.idle=false;bL.fill(0);bR.fill(0);
   if(live){for(const v of this.v)if(v.st==s){if(v.m?.dyn&&!(v.wait>n))this.mod(v,n);if(!v.fl)this.voice(v,bL,bR,n);else{const {fL,fR}=this;fL.fill(0);fR.fill(0);this.voice(v,fL,fR,n);for(const [c,m] of v.fl)svfRun(c,m,fL,fR,0,n);for(let i=0;i<n;i++){bL[i]+=fL[i];bR[i]+=fR[i]}}}if(s.ring.length)this.ringing(s,bL,bR,n)}
   if(s.p.lay=='inst'){s.cut=s.cut==null?Math.log(s.p.cut):s.cut+(Math.log(s.p.cut)-s.cut)*sm;const f=Math.exp(s.cut);if(f<19500)svfRun(lowPass(f,.7071,this.sr),s.lp,bL,bR,0,n);else s.lp.fill(0)}
   s.eq.run(bL,bR,n);s.co.run(bL,bR,n);
   if(s.fresh)this.jump(s);
   const p=s.p,g=p.on&&!s.gone?p.g:0,a=(p.pan+1)*Math.PI/4,tl=g*Math.min(1,Math.SQRT2*Math.cos(a)),tr=g*Math.min(1,Math.SQRT2*Math.sin(a));
   const l0=s.gl,r0=s.gr,p0=s.s1,q0=s.s2,r3=s.s3;s.gl+=(tl-l0)*sm;s.gr+=(tr-r0)*sm;s.s1+=(p.f1-p0)*sm;s.s2+=(p.f2-q0)*sm;s.s3+=((p.f3||0)-r3)*sm;
   const dl=(s.gl-l0)/n,dr=(s.gr-r0)/n,d1=(s.s1-p0)/n,d2=(s.s2-q0)/n,d3=(s.s3-r3)/n,pr=p.out<pairs?p.out:0,oL=pr?out[pr*2]:mL,oR=pr?out[pr*2+1]:mR,oo=pr?o:0,send=p0>1e-5||s.s1>1e-5||q0>1e-5||s.s2>1e-5||r3>1e-5||s.s3>1e-5;
   let pk=0;for(let i=0;i<n;i++){const x=bL[i]*(l0+dl*i),y=bR[i]*(r0+dr*i);oL[i+oo]+=x;oR[i+oo]+=y;const m=Math.max(Math.abs(x),Math.abs(y));if(m>pk)pk=m;
    if(send){const u=p0+d1*i,w=q0+d2*i,z=r3+d3*i;sL[0][i]+=x*u;sR[0][i]+=y*u;sL[1][i]+=x*w;sR[1][i]+=y*w;sL[2][i]+=x*z;sR[2][i]+=y*z}}
   s.pk=Math.max(pk,s.pk*this.dec);if(!live){if(pk<1e-5)s.quiet+=n;else s.quiet=0}
  }
  if(this.v.some(v=>v.dead))this.v=this.v.filter(v=>!v.dead);
  for(let i=0;i<3;i++)this.fx[i].run(sL[i],sR[i],mL,mR,n);
  /* master fader, then a safety limiter that does nothing below 0 dB */
  const g0=this.mg;this.mg+=(this.mt-g0)*sm;const dg=(this.mg-g0)/n,up=1-Math.exp(-1/(.12*this.sr));let pk=0,lm=this.lim,A=out[0],B=out[1];
  for(let i=0;i<n;i++){const g=g0+dg*i;let x=mL[i]*g,y=mR[i]*g;const m=Math.max(Math.abs(x),Math.abs(y));if(m>pk)pk=m;const w=m>.985?.985/m:1;lm=w<lm?w:lm+(w-lm)*up;A[i+o]=x*lm;B[i+o]=y*lm}
  this.lim=lm;this.mpk=Math.max(pk,this.mpk*this.dec);
 }
 jump(s){const p=s.p,g=p.on?p.g:0,a=(p.pan+1)*Math.PI/4;s.gl=g*Math.min(1,Math.SQRT2*Math.cos(a));s.gr=g*Math.min(1,Math.SQRT2*Math.sin(a));s.s1=p.f1;s.s2=p.f2;s.s3=p.f3||0;s.cut=null;s.fresh=false}
 report(){const m={};this.st.forEach(s=>{if(s.pk>1e-4)m[s.id]=s.pk});const h=this.hits;this.hits=[];return {m,k:this.mpk,h,n:this.v.length}}
}
return {zoneFx,Engine,Eq,Fx,Comp,reductionDb,makeupDb,eqCoeffs,svfDb,bell,lowShelf,highShelf,velCut,cutDb,HITS,MIX,DELAY_CUT};
}
soundEngine.damp={room:6500,hall:5200,plate:12000};
