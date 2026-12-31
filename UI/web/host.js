const VERSION='@VERSION@';
/* an iPad may call itself a Mac; its touch screen gives it away */
const TABLET=/iPad|iPhone|Android/.test(navigator.userAgent)||/Mac/.test(navigator.userAgent)&&navigator.maxTouchPoints>1;
/* the layout made for a computer (version 29): one shared keyboard with all key ranges above it. An iPad keeps the layout of version 28 */
/* the layout with one shared keyboard: on computers since version 29, on iPads and tablets of that size since version 30. A phone keeps the layout of version 28 */
const DESK=!TABLET||Math.min(screen.width,screen.height)>=700;
const PAD=TABLET&&DESK;
/* what the AUDIO / MIDI SETUP window decides, kept in the browser (misc / io). out: sound output, lat: size of the sound buffer, kb: the keyboard, ct: which devices are controllers,
   copy: may samples be copied into the browser's storage? 'yes', 'no', or '' = not asked yet. Empty = as it comes */
const io={out:'',outN:'',lat:'normal',kb:'',ct:{},copy:''},LAT={low:['LOWEST',0],normal:['NORMAL','interactive'],safe:['SAFE',.05]};
/* storage, sample loading, the audio thread and MIDI */
const store={ok:false,db:null,
 open(){return new Promise(r=>{try{const q=indexedDB.open('gab-drums',1);q.onupgradeneeded=()=>{q.result.createObjectStore('samples',{keyPath:'key'});q.result.createObjectStore('kits',{keyPath:'key'});q.result.createObjectStore('misc',{keyPath:'key'})};q.onsuccess=()=>{this.db=q.result;this.ok=true;navigator.storage?.persist?.().catch(()=>{});r()};q.onerror=q.onblocked=()=>r()}catch{r()}})},
 run(s,mode,f){return new Promise((r,j)=>{if(!this.db)return j(Error('no storage'));const t=this.db.transaction(s,mode),q=f(t.objectStore(s));t.oncomplete=()=>r(q.result);t.onerror=t.onabort=()=>j(t.error)})},
 put(s,o){return this.run(s,'readwrite',x=>x.put(o))},get(s,k){return this.run(s,'readonly',x=>x.get(k))},del(s,k){return this.run(s,'readwrite',x=>x.delete(k))},all(s){return this.run(s,'readonly',x=>x.getAll())},keys(s){return this.run(s,'readonly',x=>x.getAllKeys())}
};
const meta=new Map(),busy=new Set(),saving=new Set();
/* samples that play without a copy (version 29). Nothing is copied to the computer's drive before the user has said yes. Without a copy the file itself is remembered until the page is closed;
   a file from the disk takes no memory here, it is read again where it is */
const ram=new Map();let copyOn=false,asking=null;
const smpGet=async id=>{let r,e;try{r=await store.get('samples',id)}catch(x){e=x}if(r)return r;if(ram.has(id))return {key:id,blob:ram.get(id)};if(e)throw e},
 smpKeys=async()=>[...new Set([...await store.keys('samples').catch(()=>[]),...ram.keys()])],
 smpPut=async(id,blob,src=blob)=>{if(!copyOn)return void ram.set(id,src);const n=await isNew(id);await store.put('samples',{key:id,blob});if(n)copyLog(blob.size)};
/* every later copy is told, with its size (version 30). The first one is not: the question before it says how much it is */
const isNew=id=>store.run('samples','readonly',x=>x.count(id)).then(n=>!n,()=>false),copies={n:0,b:0,asked:false},copyLog=b=>{copies.n++;copies.b+=b};
function copyTold(){const {n,b,asked}=copies;Object.assign(copies,{n:0,b:0,asked:false});if(!n||asked||io.copy!='yes')return;const t=`Copied ${pl(n,'sample')} (${fsize(b)}) into this browser, because you chose KEEP A COPY.`,e=$('#toast'),x=e.firstChild;
 /* a message that has just come up, like "Imported ...", stays and this is added to it */
 if(!e.hidden&&x?.nodeType==3&&!/^(Loading|Importing|Looking|Copying|Writing)|samples loaded\.$/.test(x.data)){x.data+=' '+t;if(!e.querySelector('button')){const k=x.data;toast(k,SETNAME,setupOpenIt)}}else toast(t,SETNAME,setupOpenIt)}
/* the question, once, before the first copy. bytes: how much it would be, if that is known */
const askCopy=bytes=>{if(io.copy){copyOn=io.copy=='yes';return Promise.resolve()}
 copies.asked=true;return asking??=(async()=>{const at=TABLET?'this iPad':"this computer's drive",a=await choice('KEEP A COPY OF THE SAMPLES?',`With a copy, SoundCrate stores the samples inside this browser, on ${at}${bytes?` (${fsize(bytes)} now)`:''}. They are there every time you open it.\n\nWithout a copy, nothing is written. The samples play from where they are, and when you open SoundCrate again it asks for their folder.\n\nYour answer is remembered. You can change it in ${SETNAME}.`,['ONLY PLAY THEM','KEEP A COPY']);
  copyOn=a==1;if(a>=0){io.copy=copyOn?'yes':'no';saveIo()}asking=null})()};
const SETNAME=DESK?'SETTINGS':'AUDIO / MIDI SETUP';
const pool=async(l,f,n=4)=>{let i=0;await Promise.all(Array.from({length:Math.min(n,l.length)},async()=>{while(i<l.length)await f(l[i++])}))};

/* Chrome does not open AIFF, so it is turned into WAV first */
const tag=(d,o)=>String.fromCharCode(d.getUint8(o),d.getUint8(o+1),d.getUint8(o+2),d.getUint8(o+3));
function chunks(d,le){const m={};for(let o=12;o+8<=d.byteLength;){const n=d.getUint32(o+4,le);m[tag(d,o)]??=[o+8,Math.min(n,d.byteLength-o-8)];o+=8+n+(n&1)}return m}
function aiffToWav(buf){
 const d=new DataView(buf),c=chunks(d,false);if(!c.COMM||!c.SSND)throw Error('AIFF');const o=c.COMM[0],ch=d.getUint16(o),bits=d.getUint16(o+6),B=Math.ceil(bits/8),e=(d.getUint16(o+8)&0x7fff)-16383,sr=Math.round(d.getUint32(o+10)*2**(e-31));
 const t=tag(d,8)=='AIFC'?tag(d,o+18):'NONE',fl=/fl32|FL32|fl64|FL64/.test(t);if(!fl&&!/NONE|sowt|twos|in24|in32/.test(t))throw Error('compressed AIFF');
 const s0=c.SSND[0]+8+d.getUint32(c.SSND[0]),frames=Math.min(d.getUint32(o+2),Math.floor((c.SSND[0]+c.SSND[1]-s0)/(ch*B))),n=frames*ch*B,out=new ArrayBuffer(44+n),w=new DataView(out),b=new Uint8Array(out),src=new Uint8Array(buf,s0,n);
 const str=(o,s)=>[...s].forEach((x,i)=>b[o+i]=x.charCodeAt(0));str(0,'RIFF');w.setUint32(4,36+n,true);str(8,'WAVEfmt ');w.setUint32(16,16,true);w.setUint16(20,fl?3:1,true);w.setUint16(22,ch,true);w.setUint32(24,sr,true);w.setUint32(28,sr*ch*B,true);w.setUint16(32,ch*B,true);w.setUint16(34,B*8,true);str(36,'data');w.setUint32(40,n,true);
 if(t=='sowt')b.set(src,44);else if(B==1)for(let i=0;i<n;i++)b[44+i]=src[i]^128;else for(let i=0;i<n;i+=B)for(let j=0;j<B;j++)b[44+i+j]=src[i+B-1-j];
 return out}
/* the file's own sample rate and loop, which decoding throws away */
function info(buf){const d=new DataView(buf),o={};if(d.byteLength<44)return o;const t=tag(d,0);
 if(t=='RIFF'){const c=chunks(d,true);if(c['fmt '])o.sr=d.getUint32(c['fmt '][0]+4,true);if(c.smpl&&c.smpl[1]>=60&&d.getUint32(c.smpl[0]+28,true)){o.ls=d.getUint32(c.smpl[0]+44,true);o.le=d.getUint32(c.smpl[0]+48,true)+1}}
 else if(t=='OggS'&&d.byteLength>60){/* samples of .sf3 files: without the rate, a short loop would be too long or too short, and so out of tune */const h=tag(d,28);if(h=='\x01vor')o.sr=d.getUint32(40,true);else if(h=='Opus')o.sr=48000}
 else if(t=='fLaC')o.sr=d.getUint8(18)<<12|d.getUint8(19)<<4|d.getUint8(20)>>4;return o}
/* what the RING knob copies from a sample: how fast its body and its wires die away, how bright it is, and how much of it is noise */
function character(m,n,on,f0,sr){
 /* decay: a straight line through the level in dB, 10 ms at a time, from 20 ms after the hit down to 35 dB below it */
 const F=Math.round(.01*sr),lo=[],hi=[],k=1-Math.exp(-2*Math.PI*1000/sr);let y=0,y2=0;
 for(let i=on;i+F<=n&&lo.length<400;i+=F){let a=0,b=0;for(let j=0;j<F;j++){const v=m(i+j);y+=(v-y)*k;y2+=(y-y2)*k;a+=y2*y2;b+=(v-y)*(v-y)}lo.push(10*Math.log10(a/F+1e-14));hi.push(10*Math.log10(b/F+1e-14))}
 const t60=(e,d)=>{const s=e.slice(2),top=Math.max(...s.slice(0,4));let c=s.findIndex(v=>v<top-35);if(c<0)c=s.length;if(c<4||top<-100)return d;let X=0,Y=0,Q=0,W=0;for(let i=0;i<c;i++){X+=i;Y+=s[i];Q+=i*i;W+=i*s[i]}const g=(c*W-X*Y)/(c*Q-X*X);return g<-.02?Math.min(6,-.6/g):6};
 /* average spectrum of 10 to 200 ms after the hit */
 const N=4096,P=new Float64Array(N/2),a0=on+Math.round(.01*sr),a1=Math.min(n,on+Math.round(.2*sr));
 for(let a=a0;a==a0||a+N/2<a1;a+=N/2){const re=new Float64Array(N),im=new Float64Array(N);for(let i=0;i<N&&a+i<n;i++)re[i]=m(a+i)*(.5-.5*Math.cos(2*Math.PI*i/N));fft(re,im);for(let i=1;i<N/2;i++)P[i]+=re[i]*re[i]+im[i]*im[i]}
 const hz=sr/N,near=f=>{let p=0;for(let i=Math.max(1,Math.floor(f*.9/hz));i<=Math.ceil(f*1.1/hz)&&i<N/2;i++)p=Math.max(p,P[i]);return Math.sqrt(p)},b=near(f0)||1,o=[1.59,2.14,2.65].map(x=>Math.min(1.2,near(f0*x)/b));
 /* the noise part: everything above 800 Hz */
 const i0=Math.ceil(800/hz);let all=0,up=0,cen=0;for(let i=1;i<N/2;i++){all+=P[i];if(i>=i0){up+=P[i];cen+=P[i]*i*hz}}
 let c=0,i=i0;while(i<N/2-1&&(c+=P[i])<up*.1)i++;const low=Math.min(5000,Math.max(300,i*hz*.7));cen=up>0?cen/up:4000;
 /* the top of the wire noise is set so that its brightness (average frequency) equals the sample's */
 let u=500,v=sr*.45;for(let q=0;q<14;q++){const h=Math.sqrt(u*v);let s=0,w=0;for(let f=800;f<sr/2;f+=100){const p=wirePower(f,low,h,sr);s+=p;w+=p*f}if(w/s<cen)u=h;else v=h}
 return {t:t60(lo,1.2),tw:t60(hi,.8),lo:low,hi:u,o,noise:all>0?up/all:0}}
function wirePower(f,lo,hi,sr){const a=pole(lo,sr),b=pole(hi,sr),c=2-2*Math.cos(2*Math.PI*f/sr),l=b*b/(b*b+(1-b)*c);return l*l*(1-a)*(1-a)*c/(a*a+(1-a)*c)}
const pole=(f,sr)=>1-Math.exp(-2*Math.PI*Math.min(f,sr*.45)/sr);
function fft(re,im){
 const n=re.length;for(let i=1,j=0;i<n;i++){let b=n>>1;for(;j&b;b>>=1)j^=b;j^=b;if(i<j){[re[i],re[j]]=[re[j],re[i]];[im[i],im[j]]=[im[j],im[i]]}}
 for(let s=2;s<=n;s*=2)for(let k=0;k<s/2;k++){const c=Math.cos(2*Math.PI*k/s),d=-Math.sin(2*Math.PI*k/s);for(let i=k;i<n;i+=s){const j=i+s/2,x=re[j]*c-im[j]*d,y=re[j]*d+im[j]*c;re[j]=re[i]-x;im[j]=im[i]-y;re[i]+=x;im[i]+=y}}}
function study(id,l,r,sr,x={}){
 const n=l.length,m=i=>r?(l[i]+r[i])*.5:l[i];let pk=0;for(let i=0;i<n;i++){const a=Math.abs(l[i]);if(a>pk)pk=a}let top=pk;if(r)for(let i=0;i<n;i++){const a=Math.abs(r[i]);if(a>top)top=a}
 /* where the hit starts to be loud: used by the attack knob and to line up blended samples */
 let st=0;while(st<n&&Math.abs(l[st])<pk*.02)st++;const end=Math.min(n,st+Math.round(.1*sr));let lp=0;for(let i=st;i<end;i++)lp=Math.max(lp,Math.abs(l[i]));let on=st;while(on<end&&Math.abs(l[on])<lp*.5)on++;if(on>=n)on=0;
 /* strongest low tone, for the Ring knob */
 let f0=180,best=0;const a=Math.min(n,on+Math.round(.02*sr)),len=Math.min(n-a,Math.round(.2*sr));if(len>2000)for(let k=0;k<56;k++){const f=55*10**(k/55),w=2*Math.PI*f*6/sr;let re=0,im=0;for(let i=0,j=0;i<len;i+=6,j++){const v=m(a+i)*(1-i/len);re+=v*Math.cos(w*j);im+=v*Math.sin(w*j)}const p=re*re+im*im;if(p>best){best=p;f0=f}}
 /* for LOOP SUSTAIN: the picture of the sample, and the part of it that sounds steadily (between coming up to 3 dB below its loudest and falling 10 dB below) */
 const wn=300,wv=new Float32Array(wn),ev=new Float32Array(wn);for(let k=0;k<wn;k++){const a=Math.floor(k*n/wn),b=Math.max(a+1,Math.floor((k+1)*n/wn)),q=Math.max(1,(b-a)>>9);let p=0,e=0,c=0;for(let i=a;i<b&&i<n;i+=q){const v=Math.abs(m(i));if(v>p)p=v;e+=v*v;c++}wv[k]=p;ev[k]=Math.sqrt(e/c)}
 const sm=ev.map((_,k)=>{let s=0,c=0;for(let j=Math.max(0,k-4);j<=Math.min(wn-1,k+4);j++){s+=ev[j];c++}return s/c}),tp=Math.max(...sm);let s0=sm.findIndex(v=>v>=tp*.7),s1=wn-1;while(s1>s0&&sm[s1]<tp*.316)s1--;const al=[(s0+.3*(s1-s0))/wn,(s1-.08*(s1-s0))/wn];
 const hl=Math.min(n,Math.round(.2*sr)),head=new Float32Array(hl);for(let i=0;i<hl;i++)head[i]=m(i);
 const rt=sr/(x.sr||sr),rg=character(m,n,on,f0,sr);meta.set(id,{on,top,head,rt,n,bytes:n*4*(r?2:1),sr,wv,al,x:{l:head,r:null,n:hl,on,f0,pk,rg}});
 host.send({t:'smp',id,l,r,n,on,f0,pk,rt,rg,al,be:DSP.bandEnv(l,r,sr),...x.le&&{ls:x.ls*rt,le:Math.min(n,x.le*rt)}},r?[l.buffer,r.buffer]:[l.buffer]);status()}
async function decode(id,buf){
 const t=tag(new DataView(buf),0);if(t=='FORM')buf=aiffToWav(buf);const x=info(buf),b=await host.ctx.decodeAudioData(buf),l=b.getChannelData(0).slice(),r=b.numberOfChannels>1?b.getChannelData(1).slice():null;
 study(id,l,r&&r.some((v,i)=>v!=l[i])?r:null,b.sampleRate,x)}
async function addSample(file){
 /* waves that an SFZ file asks for by name are made by the app: small, and nobody could find them again, so they are always kept */
 const made=!(file instanceof Blob)&&file.name?.[0]=='*',buf=await file.arrayBuffer();if(buf.byteLength<16)throw Error('empty');let id;
 try{id=[...new Uint8Array(await crypto.subtle.digest('SHA-1',buf))].map(x=>x.toString(16).padStart(2,'0')).join('')}catch{id='r'+Math.random().toString(36).slice(2)}
 if(!copyOn&&!made)ram.set(id,file instanceof Blob?file:file.file?await file.file():new Blob([buf]));
 else{const n=!made&&copyOn&&await isNew(id),p=store.put('samples',{key:id,blob:new Blob([buf])});if(n)p.then(()=>copyLog(buf.byteLength),()=>{});p.catch(()=>{if(!addSample.told){addSample.told=1;toast('These samples play now, but this browser window could not store them, so they will be gone after a reload.')}});saving.add(p);p.finally(()=>saving.delete(p)).catch(()=>{})}
 if(!meta.has(id))await decode(id,buf);return id}
async function fetchSample(id){if(id[1]==':'){const l=builtIn(id.slice(2),host.ctx.sampleRate);study(id,l,null,host.ctx.sampleRate);return true}
 const r=await smpGet(id);if(!r)return false;await decode(id,await r.blob.arrayBuffer());return true}
/* two samples blended in one hit: how far to shift the second so both peaks land together, and whether to flip it */
const pairs=new Map();
function pairOf(a,b){const A=meta.get(a),B=meta.get(b);if(!A||!B)return;const k=a+'|'+b;if(pairs.has(k))return pairs.get(k);
 const w=Math.round(.009*A.sr),pre=Math.round(.001*A.sr),rg=Math.round(.0015*A.sr),base=B.on-A.on;let best=0,lag=base,inv=1;
 for(let d=-rg;d<=rg;d++){let s=0;for(let i=-pre;i<w;i++)s+=(A.head[A.on+i]||0)*(B.head[B.on+i+d]||0);if(Math.abs(s)>best){best=Math.abs(s);lag=base+d;inv=s<0?-1:1}}
 let aa=0,bb=0,ab=0;for(let i=A.on;i<A.head.length;i++){const p=A.head[i],q=inv*(B.head[B.on+i-A.on+lag-base]||0);aa+=p*p;bb+=q*q;ab+=p*q}
 const r={lag,inv,aa,bb,ab};pairs.set(k,r);return r}

/* the built-in sounds, made by calculation so the app plays before any sample is loaded */
function builtIn(k,sr){
 let seed=[...k].reduce((h,c)=>h*31+c.charCodeAt(0)|0,7)>>>0||1;const rnd=()=>(seed=(seed*1664525+1013904223)>>>0)/2147483648-1,[nm,v,r]=k.split('.'),hard=v!='s';
 const mk=(t,f)=>{const n=Math.round(t*sr),o=new Float32Array(n);let p=0;for(let i=0;i<n;i++){o[i]=f(i/sr,i);p=Math.max(p,Math.abs(o[i]))}const g=.8/p,fd=Math.round(.02*sr);for(let i=0;i<n;i++)o[i]*=g*(i>n-fd?(n-i)/fd:1);return o};
 const lp=f=>{let y=0;const c=1-Math.exp(-2*Math.PI*f/sr);return x=>y+=(x-y)*c},hp=f=>{const l=lp(f);return x=>x-l(x)},exp=Math.exp,sin=x=>Math.sin(2*Math.PI*x);
 const sweep=(f0,f1,d)=>{let p=0;return t=>{p+=(f1+(f0-f1)*exp(-t/d))/sr;return sin(p)}};
 const metal=[1,1.342,1.231,1.655,1.946,2.484,2.93,3.41],cy=(base,dec,t0)=>{const h=hp(6500),h2=hp(5200),ph=metal.map(()=>rnd());return mk(t0,t=>{let s=0;for(let j=0;j<8;j++){ph[j]+=base*metal[j]/sr;s+=ph[j]%1<.5?1:-1}return h2(h(s*.09+rnd()*.5))*(exp(-t/dec)*.75+exp(-t/(dec*.2))*.45)*Math.min(1,t/.0006)})};
 if(nm=='kick'){const s=sweep(hard?190:140,49,.028),b=lp(hard?5200:1800);return mk(.55,t=>Math.tanh(s(t)*(hard?1.7:1.1))*exp(-t/.16)+b(rnd())*exp(-t/.006)*(hard?.9:.25))}
 if(nm=='snare'){const d=v=='i'?1.02:1,a=sweep(260*d,188*d,.02),b=sweep(420*d,332*d,.015),h=hp(hard?1500:1100),l=lp(hard?11000:6000);return mk(.42,t=>(a(t)*exp(-t/.085)+.55*b(t)*exp(-t/.05))*.75+l(h(rnd()))*(exp(-t/.11)*.75+exp(-t/.012)*.7)*(hard?1.15:.7))}
 if(nm=='hhc')return cy(431,.035,.2);if(nm=='hho')return cy(431,.26,1.1);
 if(nm=='crash'){const c=cy(377,.75,2.8),h=hp(2500),e=mk(2.8,t=>h(rnd())*exp(-t/.5)*Math.min(1,t/.002));for(let i=0;i<c.length;i++)c[i]=c[i]*.6+e[i]*.35;return c}
 const T={tom1:[215,158,.24],tom2:[178,124,.29],floor:[128,86,.38]}[nm];
 if(T){const s=sweep(T[0],T[1],.045),s2=sweep(T[0]*1.6,T[1]*1.58,.03),b=lp(3800);return mk(T[2]*4.2,t=>s(t)*exp(-t/T[2])+.3*s2(t)*exp(-t/(T[2]*.35))+b(rnd())*exp(-t/.009)*.7)}
 const f=440*2**((+r-69)/12),dec=2.6*2**((60-r)/30);
 return mk(Math.min(5,dec*2),t=>{const m=sin(f*t),ti=sin(f*14*t)*(f*14<sr*.45?1:0)*exp(-t/.09);return (sin(f*t+(hard?.3:.12)*m*exp(-t/(dec*.5)))+.22*sin(f*t+(hard?.12:.05)*ti)+(hard?.07:.02)*ti)*exp(-t/dec)*Math.min(1,t/.0012)})}

const host={ctx:null,node:null,q:[],eng:null,ports:[],err:'',mAcc:null,mErr:'',onreport(){},
 send(m,tr){if(this.eng)this.eng.msg(m);else if(this.node)this.node.port.postMessage(m,tr||[]);else this.q.push([m,tr])},
 outs(){/* always all eight pairs; the ones the sound card does not have play on 1/2 */return Array.from({length:8},(_,i)=>`${i*2+1}/${i*2+2}`)},
 pairs(){return Math.max(2,Math.min(16,this.ctx?.destination.maxChannelCount||2))>>1},
 async start(){
  let c;const want={latencyHint:LAT[io.lat]?.[1]??'interactive'};this.lost=false;try{c=new AudioContext({...want,...io.out&&this.canOut()&&{sinkId:io.out}})}catch(e){console.warn(e);c=new AudioContext(want);this.lost=!!io.out}
  /* an output that is not there any more only shows here, and the browser's own one is used instead */
  c.onerror=()=>{if(io.out&&!this.lost&&c==this.ctx){this.lost=true;c.setSinkId?.('').catch(()=>{});status()}};
  this.ctx=c;const n=this.pairs()*2;c.onstatechange=status;
  try{c.destination.channelCount=n;c.destination.channelInterpretation='discrete'}catch{}
  const code=`const E=(${soundEngine})();registerProcessor('gab',class extends AudioWorkletProcessor{constructor(){super();this.e=new E.Engine(sampleRate);this.c=0;this.port.onmessage=m=>this.e.msg(m.data)}process(i,o){const b=o[0];this.e.process(b,b[0].length);if(++this.c%8==0)this.port.postMessage(this.e.report());return true}})`;
  let ok=false;for(const u of [()=>URL.createObjectURL(new Blob([code],{type:'text/javascript'})),()=>'data:text/javascript;charset=utf-8,'+encodeURIComponent(code)]){try{await c.audioWorklet.addModule(u());ok=true;break}catch(e){this.err=String(e)}}
  if(ok){this.node=new AudioWorkletNode(c,'gab',{numberOfInputs:0,outputChannelCount:[n]});this.node.port.onmessage=e=>this.onreport(e.data);this.node.onprocessorerror=()=>{this.err='The sound engine stopped. Reload the page.';status()};this.node.connect(c.destination)}
  else{/* where the audio thread is not allowed, the same engine runs in the page, with more delay */
   const e=new (soundEngine().Engine)(c.sampleRate),s=c.createScriptProcessor(512,0,2);let k=0;this.eng=e;s.onaudioprocess=x=>{const o=x.outputBuffer;e.process([o.getChannelData(0),o.getChannelData(1)],o.length);if(++k%2==0)this.onreport(e.report())};s.connect(c.destination);this.keep=s}
  const q=this.q;this.q=[];q.forEach(x=>this.send(...x));
  if(!this.woken){this.woken=1;const wake=()=>this.wake();for(const t of ['pointerdown','pointerup','keydown'])document.addEventListener(t,wake,true)}
  if(navigator.userActivation?.hasBeenActive)this.wake();status()},
 canOut:()=>'setSinkId' in AudioContext.prototype&&!TABLET,
 /* a new sound output or buffer size needs a new audio context; everything the engine knew is sent again */
 async restart(){const old=this.ctx,n=this.node;this.node=this.eng=this.keep=null;this.q=[];this.err='';if(n)n.port.onmessage=null;await old?.close().catch(()=>{});await this.start()},
 names(){return this.mAcc?[...new Set([...this.mAcc.inputs.values()].filter(i=>i.state!='disconnected').map(i=>i.name||'MIDI device'))]:[]},
 has(n){return this.names().includes(n)},
 async scan(){if(this.mAcc){this.mAcc.onstatechange=null;this.mAcc.inputs.forEach(i=>i.onmidimessage=null)}this.mAcc=null;await this.midi(true)},
 wake(){if(this.ctx&&this.ctx.state!='running')this.ctx.resume().then(status).catch(()=>{});if(!this.asked&&this.ctx){this.asked=1;this.midi(true)}},
 async midi(ask){
  if(this.mAcc)return;if(!navigator.requestMIDIAccess){this.mErr='no';status();return}
  if(!ask){try{const p=await navigator.permissions.query({name:'midi'});if(p.state!='granted')return}catch{return}}
  try{const a=this.mAcc=await navigator.requestMIDIAccess();
   /* every input is closed and opened again, so a controller that had gone silent comes back without pulling its cable (version 29) */
   await Promise.all([...a.inputs.values()].filter(i=>i.state!='disconnected').map(async i=>{try{await i.close?.();await i.open?.()}catch{}}));if(this.mAcc!=a)return;
   const bind=()=>{a.inputs.forEach(i=>i.onmidimessage=e=>midi(e.data,i.name||'MIDI device'));portsChanged();status()};a.onstatechange=bind;this.mErr='';bind()}catch(e){this.mErr=/polic|secur|disallow/i.test(e.message+e.name)&&self!==top?'frame':'denied';status()}},
 state(){const c=this.ctx,r=c?.state=='running',ins=this.names(),lat=c?Math.round(((c.baseLatency||0)+(c.outputLatency||0))*1000):0,dead=this.err&&!this.node&&!this.eng;
  return {snd:dead?'Sound could not start':this.err&&/stopped/.test(this.err)?this.err:!r?'Click to turn the sound on':'',sc:dead||this.err&&/stopped/.test(this.err)?'bad':r?'ok':'wait',lat,run:r,mc:ins.length?'ok':'',
   midi:this.mErr=='frame'?'No MIDI in this preview. Open the downloaded app in Chrome.':this.mErr=='no'?'This browser has no MIDI. Use Chrome, or a Web MIDI browser on the iPad.':this.mErr?'MIDI is blocked. Allow it in Chrome: click the icon at the left of the address bar.':!this.mAcc?'MIDI is not connected yet. Press SCAN.':ins.length?'':'Nothing found. Connect your keyboard or controller, then press SCAN.',blocked:this.mErr=='denied'}}
};

/* folders the app may look into for the samples of an SFZ file. Chrome lets a page see only folders that were picked by hand; it can keep them,
   and asks again after a restart. Elsewhere a picked folder is known until the page is closed */
const lib={roots:[],
 can:()=>typeof showDirectoryPicker=='function'&&self===top,
 async load(){try{this.roots=(await store.get('misc','library'))?.data?.map(h=>({name:h.name,h}))||[]}catch{}},
 save(){store.put('misc',{key:'library',data:this.roots.filter(r=>r.h).map(r=>r.h)}).catch(()=>{})},
 forget(){this.roots=[];this.save()},
 async allowed(r){if(!r.h||!r.h.queryPermission)return true;try{return await r.h.queryPermission({mode:'read'})=='granted'}catch{return false}},
 /* only from a click */
 async allow(){for(const r of this.roots)if(!await this.allowed(r))try{await r.h.requestPermission({mode:'read'})}catch{}},
 async pickSfz(){const o={types:[{description:'SFZ instrument',accept:{'text/plain':['.sfz']}}]};for(const r of this.roots)if(r.h&&await this.allowed(r)){o.startIn=r.h;break}
  let h;try{[h]=await showOpenFilePicker(o)}catch(e){if(e.name=='AbortError')return null;delete o.startIn;[h]=await showOpenFilePicker(o)}return {file:await h.getFile(),h}},
 async pickDir(){const h=await showDirectoryPicker({mode:'read'}),l=[];/* a folder inside one that is known already, or the other way round, is kept once */
  for(const r of this.roots)if(!r.h||!(await h.resolve(r.h).catch(()=>null)))l.push(r);this.roots=[{name:h.name,h},...l].slice(0,12);this.save();return this.roots[0]},
 addFiles(files){const name=(files[0].webkitRelativePath||files[0].path||'').split('/')[0]||'Folder',r={name,list:files.map(f=>({name:f.name,path:f.webkitRelativePath||f.path||f.name,file:async()=>f,arrayBuffer:()=>f.arrayBuffer(),text:()=>f.text()}))};this.roots=[r,...this.roots.filter(x=>x.h||x.name!=name)];return r},
 /* every file in a folder and the folders inside it: names only, nothing is read */
 /* wait: called before every folder; the search for missing samples can rest there */
 async files(r,wait){if(r.list)return r.list;const o=[],walk=async(d,p)=>{if(wait)await wait();const sub=[];for await(const e of d.values()){if(e.name[0]=='.')continue;if(e.kind=='directory')sub.push(e);else o.push({name:e.name,path:p+e.name,file:()=>e.getFile(),arrayBuffer:async()=>(await e.getFile()).arrayBuffer(),text:async()=>(await e.getFile()).text()})}await Promise.all(sub.map(e=>walk(e,p+e.name+'/')))};
  await walk(r.h,r.name+'/');return o},
 /* where the SFZ file itself is */
 async dirOf(r,list,name,h){if(r.h&&h)try{const p=await r.h.resolve(h);if(p)return [r.name,...p.slice(0,-1)].join('/')}catch{}
  const l=list.filter(f=>f.name.toLowerCase()==name.toLowerCase());return l.length==1?l[0].path.split('/').slice(0,-1).join('/'):null}
};
