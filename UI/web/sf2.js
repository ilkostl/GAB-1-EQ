/* SoundFont files (.sf2, and .sf3 with Ogg samples). The file is read in slices, so its size does not matter:
   only the list of instruments is read when it opens, and only the samples of the chosen instrument when it loads. */
const G2={START:0,END:1,LS:2,LE:3,STARTC:4,VIB:6,FC:8,Q:9,ENVFC:11,ENDC:12,CHORUS:15,REVERB:16,PAN:17,MSUS:29,ATT:34,HOLD:35,DEC:36,SUS:37,REL:38,KHOLD:39,KDEC:40,INST:41,KEY:43,VEL:44,LSC:45,GAIN:48,LEC:50,COARSE:51,FINE:52,SMP:53,MODE:54,SCALE:56,XCL:57,ROOT:58};
/* what a generator is worth when the file does not say */
const G2DEF={8:13500,33:-12000,34:-12000,35:-12000,36:-12000,38:-12000,56:100,58:-1};
/* these may not be set on the preset level */
const G2INST=new Set([0,1,2,3,4,12,45,46,47,50,54,57,58]);
const tc=x=>x<=-12000?0:2**(x/1200);
async function openSf2(file){
 const rd=async(a,n)=>new DataView(await file.slice(a,a+n).arrayBuffer()),id=(d,o)=>String.fromCharCode(...[0,1,2,3].map(i=>d.getUint8(o+i)));
 const h=await rd(0,12);if(h.byteLength<12||id(h,0)!='RIFF'||id(h,8)!='sfbk')throw Error('This is not a SoundFont file (.sf2).');
 const at={};
 const walkRiff=async(a,end)=>{while(a+8<=end){const d=await rd(a,12);if(d.byteLength<8)return;const t=id(d,0),n=d.getUint32(4,true);if(t=='LIST')await walkRiff(a+12,Math.min(end,a+8+n));else at[t]??=[a+8,n];a+=8+n+(n&1)}};
 await walkRiff(12,file.size);
 if(!['phdr','pbag','pgen','inst','ibag','igen','shdr','smpl'].every(k=>at[k]))throw Error('This SoundFont file is incomplete.');
 const part=async(k,size)=>{const d=await rd(...at[k]);return {d,n:Math.floor(d.byteLength/size)}};
 const str=(d,o,n)=>{let s='';for(let i=0;i<n;i++){const c=d.getUint8(o+i);if(!c)break;s+=String.fromCharCode(c)}return s.trim()};
 const [ph,pb,pg,ih,ib,ig,sh]=await Promise.all([part('phdr',38),part('pbag',4),part('pgen',4),part('inst',22),part('ibag',4),part('igen',4),part('shdr',46)]);
 const mods=k=>at[k]&&at[k][1]>=20;
 const u16=(x,o)=>o+2<=x.d.byteLength?x.d.getUint16(o,true):0;
 const samples=Array.from({length:Math.max(0,sh.n-1)},(_,i)=>{const d=sh.d,o=i*46,u=j=>d.getUint32(o+j,true);return {i,n:str(d,o,20),s:u(20),e:u(24),ls:u(28),le:u(32),sr:u(36),key:d.getUint8(o+40),ct:d.getInt8(o+41),link:d.getUint16(o+42,true),type:d.getUint16(o+44,true)}});
 /* the zones between two bags; a first zone without its closing generator holds the values for all others */
 const zones=(bag,gen,a,b,last)=>{let glob={};const l=[];for(let z=a;z<b&&z+1<bag.n;z++){const g={},g0=u16(bag,z*4),g1=Math.min(gen.n,u16(bag,z*4+4));
   for(let j=g0;j<g1;j++){const o=j*4,k=gen.d.getUint16(o,true);g[k]=k==G2.KEY||k==G2.VEL?[gen.d.getUint8(o+2),gen.d.getUint8(o+3)]:k==last||k==G2.MODE?gen.d.getUint16(o+2,true):gen.d.getInt16(o+2,true)}
   if(g[last]==null){if(z==a)glob=g}else l.push({...glob,...g})}return l};
 const presets=Array.from({length:Math.max(0,ph.n-1)},(_,i)=>({name:str(ph.d,i*38,20)||'No name',prog:u16(ph,i*38+20),bank:u16(ph,i*38+22),a:u16(ph,i*38+24),b:u16(ph,(i+1)*38+24)})).sort((x,y)=>x.bank-y.bank||x.prog-y.prog);
 const info=at.INAM?str(await rd(...at.INAM),0,at.INAM[1]):'';
 return {file,at,samples,presets,title:info,mods:mods('imod')||mods('pmod'),
  zones(p){const out=[];for(const z of zones(pb,pg,p.a,p.b,G2.INST)){const n=z[G2.INST];if(n>=ih.n-1)continue;
    for(const y of zones(ib,ig,u16(ih,n*22+20),u16(ih,n*22+42),G2.SMP)){const s=samples[y[G2.SMP]];if(!s)continue;
     const cut=(k,d)=>{const a=y[k]||d,b=z[k]||d;return [Math.max(a[0],b[0]),Math.min(a[1],b[1])]},key=cut(G2.KEY,[0,127]),vel=cut(G2.VEL,[0,127]);if(key[0]>key[1]||vel[0]>vel[1])continue;
     out.push({s,key,vel,g:k=>(y[k]??G2DEF[k]??0)+(G2INST.has(k)?0:z[k]??0)})}}
   return out}}}
/* one instrument of the file as sample slots plus the samples they need */
function sf2Slots(sf,p){
 const left=new Set(),jobs=new Map(),regs=[],cl=v=>Math.max(21,Math.min(108,v)),lim=(v,a,b)=>Math.max(a,Math.min(b,v)),r2=v=>Math.round(v*100)/100;let rom=0;
 for(const {s,key,vel,g} of sf.zones(p)){
  if(s.type&0x8000){rom++;continue}if(key[1]<21||key[0]>108||vel[1]<1)continue;
  const ogg=!!(s.type&16),s0=s.s+(ogg?0:g(G2.START)+32768*g(G2.STARTC)),e0=s.e+(ogg?0:g(G2.END)+32768*g(G2.ENDC));if(e0-s0<(ogg?32:8))continue;
  const base=ogg?0:s0,root=g(G2.ROOT)>=0?g(G2.ROOT):s.key<128?s.key:60,mode=g(G2.MODE)&3,q=lim(g(G2.Q),0,960);
  const sus=lim(g(G2.SUS),0,1000),fc=g(G2.FC)+Math.max(0,g(G2.ENVFC)*Math.max(.5,1-g(G2.MSUS)/1000));
  const y=slot(s.n+(ogg?'.ogg':'.wav'),Math.max(1,vel[0]),Math.min(127,vel[1]),{lo:cl(key[0]),hi:cl(key[1]),rt:root,
   lv:r2(lim(-.04*g(G2.GAIN)-q/40,-60,24)),tn:r2(lim(g(G2.COARSE)+(g(G2.FINE)+s.ct)/100,-24,24)),vt:1,lm:mode==1?'loop_continuous':mode==3?'loop_sustain':'no_loop'});
  if(g(G2.SCALE)!=100)y.kt=g(G2.SCALE)/100;
  if(y.lm!='no_loop'){y.ls=s.ls+g(G2.LS)+32768*g(G2.LSC)-base;y.le=s.le+g(G2.LE)+32768*g(G2.LEC)-base-1;if(y.le-y.ls<8){y.lm='no_loop';delete y.ls;delete y.le}}
  y.pn=lim(g(G2.PAN)/500,-1,1);
  /* the level after the attack: stays for dh seconds, then falls 100 dB in dd seconds, down to ds dB below the top.
     dk and hk make high keys shorter than low ones */
  if(sus>0){y.ds=sus/10;y.dd=r2(Math.max(.001,tc(g(G2.DEC)))*100)/100;y.dh=Math.round(tc(g(G2.HOLD))*1e3)/1e3;if(g(G2.KDEC))y.dk=g(G2.KDEC);if(g(G2.KHOLD))y.hk=g(G2.KHOLD)}
  if(fc<13400){y.fc=Math.round(8.176*2**(lim(fc,1500,13500)/1200));if(q)y.fq=q/10}
  if(g(G2.XCL))y.xc=g(G2.XCL);
  y.att=tc(g(G2.ATT));y.rel=.6*tc(g(G2.REL));
  if(g(5)||g(6)||g(7)||g(10)||g(13))left.add('vibrato and tremolo');if(g(G2.ENVFC))left.add('filter sweeps');if(g(G2.CHORUS)>0||g(G2.REVERB)>0)left.add('its own reverb and chorus amounts (use FX 1 and FX 2)');
  regs.push({y,s,s0,e0,ogg});
 }
 /* the left and right half of a stereo sample become one stereo sample */
 const same=(a,b)=>['lo','hi','a','b','rt','lv','tn','lm','ls','le','fc','fq','dd','ds','dh','kt','xc','att','rel'].every(k=>a.y[k]===b.y[k])&&a.s.sr==b.s.sr&&Math.abs((a.e0-a.s0)-(b.e0-b.s0))<=64;
 const used=new Set(),slots=[],job=(k,f,x)=>{if(!jobs.has(k))jobs.set(k,{f,...x});return jobs.get(k)};
 for(const a of regs){if(used.has(a))continue;used.add(a);const {y}=a;
  const b=!a.ogg&&Math.abs(y.pn)>.98?regs.find(b=>!used.has(b)&&!b.ogg&&b.y.pn==-y.pn&&(b.s.i==a.s.link||a.s.i==b.s.link)&&same(a,b)):null;
  if(b){used.add(b);const [l,r]=y.pn<0?[a,b]:[b,a];y.pn=0;y.lv=r2(Math.min(24,y.lv+3));y.f=y.f.replace(/[ _.-]*\(?[LR]\)?\.wav$/i,'.wav');y.job=job(`${l.s0}-${l.e0}/${r.s0}`,y.f,{l,r})}
  else y.job=job(`${a.s0}-${a.e0}`,y.f,{l:a});
  if(!y.pn)delete y.pn;slots.push(y)}
 const wide=sf.at.sm24?3:2;let bytes=0;
 for(const j of jobs.values()){j.file={arrayBuffer:()=>sf2Wav(sf,j)};bytes+=(j.l.e0-j.l.s0)*(j.l.ogg?1:wide)*(j.r?2:1)}
 const {att,rel}=envelopes(slots);
 if(sf.mods)left.add('its own controller assignments');
 if(rom)left.add(pl(rom,'sample')+' that sat in the memory of an old sound card');
 return {slots,jobs:[...jobs.values()],bytes,left:[...left],att,rel}}
/* a sample out of the file as WAV, or as Ogg where the file holds Ogg */
async function sf2Wav(sf,{l,r}){
 const [a0]=sf.at.smpl,get=async(o,n)=>new Uint8Array(await sf.file.slice(o,o+n).arrayBuffer());
 if(l.ogg)return (await get(a0+l.s0,l.e0-l.s0)).buffer;
 const n=r?Math.min(l.e0-l.s0,r.e0-r.s0):l.e0-l.s0,deep=!!sf.at.sm24,B=deep?3:2,C=r?2:1,out=new Uint8Array(44+n*B*C),w=new DataView(out.buffer),str=(o,s)=>{for(let i=0;i<4;i++)out[o+i]=s.charCodeAt(i)};
 str(0,'RIFF');w.setUint32(4,36+n*B*C,true);str(8,'WAVE');str(12,'fmt ');w.setUint32(16,16,true);w.setUint16(20,1,true);w.setUint16(22,C,true);w.setUint32(24,l.s.sr,true);w.setUint32(28,l.s.sr*B*C,true);w.setUint16(32,B*C,true);w.setUint16(34,B*8,true);str(36,'data');w.setUint32(40,n*B*C,true);
 for(const [c,x] of (r?[l,r]:[l]).entries()){const hi=await get(a0+x.s0*2,n*2),lo=deep?await get(sf.at.sm24[0]+x.s0,n):null;if(hi.length<n*2)throw Error('cut off');
  for(let i=0,o=44+c*B;i<n;i++,o+=B*C){if(deep){out[o]=lo[i]||0;out[o+1]=hi[2*i];out[o+2]=hi[2*i+1]}else{out[o]=hi[2*i];out[o+1]=hi[2*i+1]}}}
 return out.buffer}

/* the window */
let sf2Open=false;const s2={sf:null,name:'',sel:0,find:'',busy:false,err:''};
const mb=b=>b<1e5?Math.max(1,Math.round(b/1e3))+' KB':b<1e7?(b/1e6).toFixed(1)+' MB':b<1e9?Math.round(b/1e6)+' MB':(b/1e9).toFixed(1)+' GB';
async function setSf2(f){sf2Open=true;Object.assign(s2,{sf:null,name:f.name,sel:0,find:'',busy:true,err:''});sf2Win();
 try{const x=await openSf2(f);if(s2.name!=f.name)return;s2.sf=x;if(!x.presets.length)s2.err='There are no instruments in this file.'}catch(e){s2.err=/SoundFont/.test(e.message)?e.message:'This file could not be read.'}
 s2.busy=false;sf2Win()}
function sf2Win(){
 $('#sf2').hidden=!sf2Open;if(!sf2Open)return;const n=s2.sf?.presets.length||0;
 $('#sf2').innerHTML=`<div class="ph"><span class="t" id="f2title">${esc(ch().n)} · LOAD SOUNDFONT</span><button class="x" aria-label="Close">✕</button></div>
 <div class="r"><span class="lbl">SF2 FILE</span><button class="ld big" id="picksf2">CHOOSE SF2 FILE</button><b class="name">${esc(s2.name)||'<span class="sum">None chosen</span>'}</b><span class="sum">${s2.busy?'Reading…':s2.sf?`${mb(s2.sf.file.size)}, ${pl(n,'instrument')}`:''}</span></div>
 <div class="r"${n?'':' hidden'}><label class="lbl" for="f2find">SEARCH</label><input type="text" id="f2find" autocomplete="off" spellcheck="false" placeholder="Name or number" value="${esc(s2.find)}"></div>
 <div class="f2list" id="f2list" role="listbox" aria-label="Instruments in this file"${n?'':' hidden'}></div><div id="f2info"></div>`;
 sf2List();sf2Info()}
function sf2List(){if(!s2.sf)return;const q=s2.find.trim().toLowerCase(),l=s2.sf.presets,banks=new Set(l.map(p=>p.bank)).size>1;
 $('#f2list').innerHTML=l.map((p,i)=>{const no=(banks?p.bank+':':'')+String(p.prog+1).padStart(3,'0');return !q||p.name.toLowerCase().includes(q)||no.includes(q)?`<button role="option" data-f2="${i}" aria-selected="${i==s2.sel}"><i>${no}</i>${esc(p.name)}</button>`:''}).join('')||'<span class="sum">Nothing found.</span>'}
function sf2Pick(i){s2.sel=i;$$('#f2list [data-f2]').forEach(b=>b.setAttribute('aria-selected',b.dataset.f2==i));sf2Info()}
function sf2Info(){
 const p=s2.sf?.presets[s2.sel],x=p?s2.x=sf2Slots(s2.sf,p):null,own={},rs=x?[...new Set(x.slots.map(y=>y.rt))].sort((a,b)=>a-b):[];
 x?.slots.forEach(y=>{for(let m=y.lo;m<=y.hi;m++)own[m]??=y.rt});
 const L=!x?s2.err?[esc(s2.err)]:['<span>Choose a SoundFont file to see its instruments. It can be very large: only the instrument you pick is loaded.</span>']
  :!x.slots.length?['This instrument has no samples that can be played.']
  :[`<b>${esc(p.name)}</b>: ${pl(x.slots.length,'region')} on ${pl(rs.length,'root note')}, ${pl(x.jobs.length,'sample')}, ${mb(x.bytes)}.`,x.left.length?`<span>Not carried over: ${x.left.map(esc).join(', ')}.</span>`:''].filter(Boolean);
 $('#f2info').innerHTML=`<div class="keysbox"><div class="kb">${kbHTML(m=>(own[m]!=null?(rs.indexOf(own[m])%2?' z2':' z1'):'')+(rs.includes(m)?' root':''))}</div><div class="octs">${OCT}</div></div>
 <div class="stat">${L.join('<br>')}</div>
 <div class="r" style="margin:0"><span class="sum">${x?.slots.length?'Replaces the samples in this instrument. ATTACK and RELEASE follow the file.':''}</span><span class="sp"></span><button class="btn big" id="f2cancel">CANCEL</button><button class="ld big" id="f2load"${x?.slots.length?'':' disabled'}>LOAD INSTRUMENT</button></div>`}
async function applySf2(){
 const x=s2.x,p=s2.sf?.presets[s2.sel],cu=ch().uid;if(!x?.slots.length)return;sf2Open=false;all();
 if(!await loadAll(x.jobs))return;const c=[...st.inst].find(c=>c.uid==cu);if(!c)return;
 const l=x.slots.filter(y=>y.job.id).map(({job,...y})=>({...y,id:job.id}));if(!l.length)return;
 c.slots=l;c.rs=0;delete c.sfz;delete c.fold;c.src=`SF2 · ${p.name} (${s2.name})`;c.off.clear();c.from=Math.min(...l.map(y=>y.lo));c.to=Math.max(...l.map(y=>y.hi));
 c.att=Math.min(1,Math.sqrt(x.att/5));c.rel=Math.min(1,Math.sqrt(x.rel/8));
 $('#list').scrollTop=0;all();commit()}
