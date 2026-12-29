/* The page's connection to the plugin. It takes the place of the web app's host.js: samples, sound, MIDI and storage are on the
   C++ side here (Source/Core.cpp), reached through Source/PluginEditor.cpp. Everything the rest of the page uses keeps its name. */
if(!Array.prototype.at)Object.defineProperty(Array.prototype,'at',{value(i){return this[i<0?this.length+i:i]}});
window.structuredClone??=x=>x instanceof Set?new Set([...x].map(structuredClone)):Array.isArray(x)?x.map(structuredClone):x&&typeof x=='object'?Object.fromEntries(Object.entries(x).map(([k,v])=>[k,structuredClone(v)])):x;

/* sent as one plain ASCII text: JUCE cuts messages with other letters short on Linux. No character that C++ would stop at */
const toPlugin=o=>__JUCE__.backend.emitEvent('gab',JSON.stringify(o,(k,v)=>typeof v=='string'&&v.length<4096?v.replace(/\0|[\ud800-\udbff](?![\udc00-\udfff])/g,''):v).replace(/[^\x00-\x7f]/g,c=>'\\u'+c.charCodeAt(0).toString(16).padStart(4,'0')));
/* the page is scaled to the window. Older versions of macOS measure inside the scaled part as if it were not */
{const a=document.createElement('div');a.style.cssText='zoom:2;position:absolute;width:10px;height:1px';document.body.append(a);const w=a.getBoundingClientRect().width;a.remove();
 if(w<15){const o=Element.prototype.getBoundingClientRect;Element.prototype.getBoundingClientRect=function(){const r=o.call(this),z=+this.closest('.wrap')?.style.zoom||1;return z==1?r:new DOMRect(r.x*z,r.y*z,r.width*z,r.height*z)}}}

const plug={n:0,wait:new Map(),info:null,st:{},
 ask(f,a=null){post();return new Promise(r=>{const i=++this.n;this.wait.set(i,r);toPlugin({i,f,a})})},
 on:{}};
__JUCE__.backend.addEventListener('gab',t=>{const {k,v}=JSON.parse(t);if(k=='done'){const f=plug.wait.get(v.i);plug.wait.delete(v.i);f&&f(v.r)}else plug.on[k]?.(v)});

const VERSION='@VERSION@',TABLET=false;
/* which device is the keyboard and which are controllers; in a DAW it does not matter, there all MIDI comes from the track */
const io={out:'',lat:'normal',kb:'',ct:{}},LAT={};
const parts=async(b,then)=>{const u=new Uint8Array(b),key='u'+(++plug.n);for(let i=0;i<u.length;i+=1572864)await plug.ask('part',{key,data:b64(u.subarray(i,i+1572864))});return plug.ask('whole',{key,name:'',...then})};

/* storage: the session goes into the DAW's project; kits, set lists and MIDI links into the app's folder. Samples are files on the disk */
const FILED={session:'session',midi:'links',io:'io',sets:'sets',view:'view',library:'library'};
const store={ok:true,ask:null,
 async open(){host.send({t:'begin'});plug.info=await plug.ask('hello');document.body.classList.toggle('daw',!plug.info.standalone)},
 async put(s,o){let r;
  if(s=='samples'){const b=o.blob;r=b.disk!=null?await plug.ask('relink',{id:o.key,i:b.disk}):(await parts(b.byteLength!=null?b:await b.arrayBuffer(),{id:o.key})).id}
  else r=await(s=='kits'?plug.ask('kit',o):o.key=='session'?plug.ask('session',o.data):o.key=='midi'?plug.ask('links',o.data):o.key=='io'&&!plug.info.standalone?true:plug.ask('misc',o));
  if(!r)throw Error('not stored')},
 async get(s,k){if(s=='samples'){const n=await this.size(k);return n<0?undefined:{key:k,blob:{size:n,id:k}}}
  if(k=='io'&&!plug.info.standalone)return;const v=plug.info[FILED[k]];return v?{data:v}:undefined},
 /* sizes are asked for in one go */
 size(id){return new Promise(r=>{if(!this.ask){this.ask=[];setTimeout(async()=>{const l=this.ask;this.ask=null;const n=await plug.ask('sizes',l.map(x=>x[0]))||[];l.forEach((x,i)=>x[1](n[i]??-1))},0)}this.ask.push([id,r])})},
 async del(s,k){if(s=='kits')await plug.ask('delkit',k);else if(s=='samples')await plug.ask('forget',k)},
 async all(){return plug.info.kits||[]},
 /* samples stay when no preset here uses them: a project in the DAW may */
 async keys(){return host.begun?await plug.ask('known')||[]:[]}};
const meta=new Map(),busy=new Set(),saving=new Set(),pairs=new Map();
const pool=async(l,f,n=8)=>{let i=0;await Promise.all(Array.from({length:Math.min(n,l.length)},async()=>{while(i<l.length)await f(l[i++])}))};
const pairOf=()=>undefined;/* worked out in the plugin */
const tag=(d,o)=>String.fromCharCode(d.getUint8(o),d.getUint8(o+1),d.getUint8(o+2),d.getUint8(o+3));

/* a file on the disk. Only its place comes over; what is in it stays where it is until somebody reads it */
const diskFile=x=>({name:x.name,size:x.size,byteLength:x.size,webkitRelativePath:x.rel||'',disk:x.i,dir:x.dir,async file(){return this},
 slice(a=0,b=x.size){b=Math.min(b,x.size);return {size:Math.max(0,b-a),disk:x.i,from:a,arrayBuffer:async()=>b>a?(await fetch(`/f/${x.i}/${a}/${b-a}`)).arrayBuffer():new ArrayBuffer(0),async text(){return new TextDecoder().decode(await this.arrayBuffer())}}},
 arrayBuffer(){return this.slice().arrayBuffer()},text(){return this.slice().text()}});
const raw=async f=>f.disk!=null&&f.from==null?f:f.arrayBuffer();/* to pass a file on without reading it */
const b64=u=>{let s='';for(let i=0;i<u.length;i+=32766)s+=btoa(String.fromCharCode(...u.subarray(i,i+32766)));return s};
/* the picture for LOOP SUSTAIN comes as two hex digits a point */
const got=r=>{if(!r||r.bad||r.missing!=null){if(r?.disk)toast('The disk is full, or this sample could not be written to it.');return null}
 meta.set(r.id,{on:0,head:null,rt:1,n:r.n,bytes:r.bytes,sr:host.ctx.sampleRate,top:r.top,al:r.al,_w:null,get wv(){return this._w??=Float32Array.from(r.wv.match(/../g)||[],h=>parseInt(h,16)/255)}});return r.id};
async function addSample(file){
 let r;if(file.disk!=null)r=await plug.ask('file',file.disk);else{const b=await file.arrayBuffer();if(b.byteLength<16)throw Error('empty');r=await parts(b,{name:file.name||''})}
 const id=got(r);if(!id)throw Error('not a sound file');status();return id}
async function fetchSample(id){const x=got(await plug.ask('ensure',id));status();return !!x}

/* folders the app looks into for the samples of an SFZ file. They are remembered, and never asked for again */
const under=(p,d)=>{const f=x=>x.replace(/\\/g,'/').replace(/\/$/,'')+'/';return f(p).startsWith(f(d))};
const lib={roots:[],can:()=>true,
 async load(){this.roots=(plug.info.library||[]).filter(r=>r.path)},
 save(){store.put('misc',{key:'library',data:this.roots.map(({name,path})=>({name,path}))}).catch(()=>{})},
 forget(){this.roots=[];this.save()},allowed:async()=>true,async allow(){},
 async pickSfz(){const [f]=await plug.ask('pick','sfzfile')||[];if(f)await openSfz(diskFile(f));return null},
 async pickDir(){const [r]=await plug.ask('pick','library')||[];if(!r)throw Object.assign(Error('closed'),{name:'AbortError'});
  this.roots=[r,...this.roots.filter(x=>!under(x.path,r.path))].slice(0,12);this.save();return r},
 /* what is in it is looked up once a minute at most */
 async files(r){if(!r.l||performance.now()-r.t>6e4){r.l=(await plug.ask('folder',r.path)||[]).map(x=>Object.assign(diskFile(x),{path:x.rel}));r.t=performance.now()}return r.l},
 async dirOf(r,list,name,h){if(h&&r.path&&under(h,r.path)){const q=x=>x.replace(/\\/g,'/').replace(/\/$/,'');return [r.name,...q(h).slice(q(r.path).length).split('/').filter(Boolean)].join('/')}
  const l=list.filter(f=>f.name.toLowerCase()==name.toLowerCase());return l.length==1?l[0].path.split('/').slice(0,-1).join('/'):null}};

/* the page's file buttons open the computer's own windows */
const pickers=['file','multi','dir','sfzfile','sfzdir','sf2file','pffile','gapdir','gapfiles'];
for(const k of pickers)document.getElementById(k).click=async function(){
 const l=(await plug.ask('pick',k=='pffile'?'pffile:'+(this.accept||PACK.preset):k)||[]).map(diskFile);if(!l.length)return;
 Object.defineProperty(this,'files',{value:l,configurable:true});this.dispatchEvent(new Event('change',{bubbles:true}))};
/* the samples an SFZ file names: in the library, as in the web app, or beside the file itself, without being shown their folder */
async function openSfz(f){
 const have=[],seen=new Set();sf.dir='';await setSfz(f,null,f.dir);
 for(let round=0;round<9;round++){
  const p=parseSfz(sf.txt),want=[...new Set([...p.regs.map(x=>x.path).filter(x=>x[0]!='*'),...[...sf.txt.matchAll(/^[ \t]*#include\s+"([^"]+)"/gm)].map(m=>m[1])])].filter(x=>!seen.has(x)&&!sfzFind(x));
  if(!want.length)break;want.forEach(x=>seen.add(x));
  const l=(await plug.ask('beside',{i:f.disk,names:want})||[]).map(x=>Object.assign(diskFile(x),{path:x.rel}));if(!l.length)break;
  have.push(...l);const auto=sf.auto;sf.have=sfzIndex(have);sf.txt=await sfzJoin(sf.raw);sf.auto=auto}
 if(have.length&&!sf.where)sf.dir=(f.dir||'').split(/[\\/]/).pop()||'the same folder';sfzWin()}

/* files dropped on the window. On the Mac the plugin gets them, with their places on the disk, and they are handed to the page as
   if the browser had brought them. On Windows the browser part brings them itself, and they are copied into the app's folder */
const tree=l=>{const root={d:new Map()};for(const f of l){const q=f.webkitRelativePath.split('/');let o=root;for(const p of q.slice(0,-1)){if(!o.d.has(p))o.d.set(p,{name:p,d:new Map()});o=o.d.get(p)}o.d.set(q.at(-1),f)}
 const en=x=>x.d?{name:x.name,isDirectory:true,createReader:()=>{let done=false;return {readEntries(r){r(done?[]:[...x.d.values()].map(en));done=true}}}}:{name:x.name,isFile:true,file:r=>r(x)};return [...root.d.values()].map(en)};
const drag=(type,x,y,l=[])=>{const e=new Event(type,{bubbles:true,cancelable:true}),t=document.elementFromPoint(x,y)||document.body;Object.assign(e,{dataTransfer:{items:tree(l).map(x=>({webkitGetAsEntry:()=>x})),files:l},relatedTarget:null});t.dispatchEvent(e)};
plug.on.drag=v=>v?drag('dragover',v.x,v.y):drag('dragleave',0,0);
plug.on.drop=v=>drag('drop',v.x,v.y,v.files.map(diskFile));

/* everything that is sent in one go arrives in one go */
let mail=[];const post=()=>{if(!mail.length)return;const m=mail;mail=[];toPlugin({m})};
const nice=n=>String(Math.round(n*10)/10),AU=()=>plug.au||{};
const host={ctx:{sampleRate:48000,state:'running'},mAcc:null,lost:false,onreport(){},own:true,begun:false,
 /* while a MIDI message is being shown on the page, what it would play is left out: the plugin has played it already */
 send(m){if(!this.own&&(/^(on|off|cc|sus|aft|bend)$/.test(m.t)||m.t=='panic'&&!m.all))return;if(!mail.length)queueMicrotask(()=>{post();host.begun&&host.sync()});mail.push(m)},
 outs(){return Array.from({length:16},(_,i)=>`${i*2+1}/${i*2+2}`).filter((_,i)=>!plug.st.outs||plug.st.outs.includes(i))},pairs:()=>16,
 async start(){
  /* pads that are held go on while the window is closed */
  for(const [u,k] of Object.entries(plug.info.pads||{}))padKey.set(u,k);
  /* a plugin that is opened for the first time has nothing to draw yet but the start; from now on it is part of the project */
  if(!plug.info.session)saveNow();this.send({t:'end'});this.begun=true;this.sync();if(!plug.info.standalone)grip()},
 async restart(){},wake(){},midi(){},canOut:()=>false,
 names(){return plug.st.ins||[]},has(n){return this.names().includes(n)},
 async scan(){plug.au=await plug.ask('audio',{scan:1})},
 state(){const s=plug.st,app=plug.info?.standalone,no=app&&s.ok===false,ins=this.names();
  return {snd:no?'No sound card':'',sc:no?'wait':'ok',lat:nice(s.lat||0),run:!no,mc:app?ins.length?'ok':'':'ok',blocked:no,
   midi:!app?`MIDI comes from ${s.host||'the host'}. Which keyboard plays is set there.`:ins.length?'':'Nothing found. Connect your keyboard or controller, then press SCAN.'}},
 /* AUDIO in the setup window: the app's own sound card; in a DAW only a word about who looks after it */
 head(){const s=plug.st;return plug.info.standalone?s.ok===false?'No sound card':`Latency ${nice(s.lat||0)} ms`:s.khz||''},
 html(){const s=plug.st;if(!plug.info.standalone)return `<p class="all">Sound card, buffer size and sample rate are set in ${esc(s.host||'the host')}. The plugin follows it.</p>`;
  if(!plug.au||performance.now()-plug.auT>3000){plug.auT=performance.now();plug.ask('audio').then(a=>{plug.au=a;setupWin()})}
  const a=AU(),row=(l,k,o,now,t=x=>x)=>`<div class="sr2"><span class="lbl">${l}</span><span class="combo"><select data-au="${k}" aria-label="${l}">${o.includes(now)?'':`<option value="" selected>${now?esc(t(now)):'Choose…'}</option>`}${o.map(x=>`<option value="${esc(x)}"${x==now?' selected':''}>${esc(t(x))}</option>`).join('')}</select></span></div>`,ms=n=>`${n} samples${a.rate?`, ${nice(n/a.rate*1000)} ms`:''}`;
  return `${a.types?.length>1?row('DRIVER','type',a.types,a.type):''}${row('OUTPUT','out',a.outs||[],a.out)}${a.bufs?.length?row('BUFFER','buf',a.bufs,a.buf,ms):''}${a.rates?.length?row('SAMPLE RATE','rate',a.rates,a.rate,x=>nice(x/1000)+' kHz'):''}
  <div class="sr2"><span class="lbl"></span>${a.panel?'<button class="btn" data-aupanel>DRIVER PANEL</button>':''}<button class="btn" data-aumore>MORE</button></div>${a.error?`<p class="warn">${esc(a.error)}</p>`:'<p>A small buffer answers fastest. If the sound crackles, take the next larger one.</p>'}`},

 /* files: samples go from file to file without coming through the page */
 async sha(b){if(b.disk!=null)return plug.ask('sha',b.disk);return (await parts(b,{sha:1})).sha},
 async take(s){if(s.blob.disk!=null)return plug.ask('unpack',{i:s.blob.disk,from:s.blob.from,size:s.blob.size,id:s.id});
  const b=await s.blob.arrayBuffer();if(isSha(s.id)&&await this.sha(b)!=s.id)return 'damaged';return (await parts(b,{id:s.id})).id?'':'full'},
 /* version 0.1.0 had names of its own for samples; in a file they get the one every SoundCrate knows */
 async modern(ks){const l=[...new Set(ks.flatMap(ownIds))].filter(i=>/^[ps][0-9a-f]{32}$/.test(i));if(!l.length)return ks;const to=await plug.ask('modern',l)||{};
  return ks.map(k=>({...k,data:k.data.replace(/"id":"([\w-]+)"/g,(m,i)=>to[i]?`"id":"${to[i]}"`:m)}))},
 packed:(j,l)=>({size:16+j.length+l.reduce((a,s)=>a+s.size,0),head:new TextDecoder().decode(j),ids:l.map(s=>s.id)}),
 async saveAs(name,ext,make){const t=await plug.ask('savewhere',{name,ext});if(!t?.name)return null;toast('Writing the file…');const p=await make(),f=p.files[0].blob,r=await plug.ask('write',{i:t.i,head:f.head,ids:f.ids});
  if(!r||r.error)throw Object.assign(Error('not written'),{sample:r?.error=='sample'?r.path:''});return {...p,size:r.size,name:t.name,where:''}},

 /* which layout plays, how many strips there are, the keys that choose the note of a pad, and whether a controller is waited for: 1, a key
    would do as well: 2, or links just rest: 3 */
 said:'',mute:'[]',sync(){const n=st.inst.length,d=st.drum.length,id=qL?qL.done?null:qL.id:mSel,l=mLearn||pLearn||setLearn||sLearn!=null||qL?id?ONOFF.test(id)?2:1:3:0;
  const pads=st.inst.map(c=>c.pad.on&&PADK[c.pad.keys]?[...PADK[c.pad.keys],c.mch||0]:0).filter(Boolean),k=JSON.stringify([lay,n,d,pads]),o=this.said.split('#');
  if(k!=o[0]){this.send({t:'lay',lay,n,d,pads});if(o[0]&&!o[0].startsWith(`["${lay}"`))saveNow()}if(l!=o[1])this.send({t:'learning',n:l});this.said=k+'#'+l;
  if(plug.info.standalone){const m=JSON.stringify(this.names().filter(x=>!plays(x)));if(m!=this.mute){this.mute=m;plug.ask('muted',JSON.parse(m))}}}};
const saveNow=()=>store.put('misc',{key:'session',data:keep({st,fx,master,lay})}).catch(()=>{});
for(const t of ['click','change','keyup','pointerup'])document.addEventListener(t,()=>setTimeout(()=>host.begun&&host.sync(),0));
plug.on.report=r=>host.onreport(r);
plug.on.midi=l=>{host.own=false;try{for(const [a,b,c,d] of l)midi([a,b,c],d)}finally{host.own=true}host.sync();if(isDirty)push()};
plug.on.reload=()=>location.reload();
plug.on.status=s=>{const o=plug.st;plug.st=s;if(s.rate>0)host.ctx.sampleRate=s.rate;if(String(o.outs)!=String(s.outs))strips();
 if(s.ins&&(String(o.ins)!=String(s.ins)||String(o.mouts)!=String(s.mouts))){const m=l=>new Map(l.map(n=>[n,{id:n,name:n,send:b=>plug.ask('midiout',{d:n,b})}]));host.mAcc={inputs:m(s.ins),outputs:m(s.mouts||[])};portsChanged();host.begun&&host.sync()}
 /* in a DAW the tempo is the project's */
 const b=document.getElementById('bpm'),on=s.bpm>0;document.body.classList.toggle('hosted',on);
 if(b){let h=document.getElementById('hbpm');if(!h){h=document.createElement('span');h.id='hbpm';h.style.fontWeight=700;b.after(h)}
  const t=on?String(Math.round(s.bpm*100)/100):'',x=on?t+' from the project':'';if(h.textContent!=x)h.textContent=x;h.hidden=!on;b.hidden=document.getElementById('tap').hidden=on;$$('.ctl [data-bpm]').forEach(e=>{if(on&&e.textContent!=t)e.textContent=t})}
 status()};
const songBpm=()=>plug.st.bpm>0?Math.round(plug.st.bpm*100)/100:st.bpm;
document.addEventListener('click',e=>{const g=q=>e.target.closest(q);if(g('[data-aumore]'))plug.ask('settings');else if(g('[data-aupanel]'))plug.ask('audio',{panel:1}).then(a=>{plug.au=a;setupWin()});else if(g('[data-reveal]'))plug.ask('reveal')});
document.addEventListener('change',async e=>{const k=e.target.dataset?.au,v=e.target.value;if(!k||!v)return;e.target.blur();const a=await plug.ask('audio',{[k]:k=='rate'||k=='buf'?+v:v});plug.au=a;plug.auT=performance.now();setupSig='';setupWin()});
document.addEventListener('contextmenu',e=>{if(!/INPUT|TEXTAREA/.test(e.target.tagName))e.preventDefault()});
/* a plugin window has no edge to pull at in every DAW, so the page has a corner for it */
function grip(){const g=document.createElement('div');g.id='grip';g.title='Drag to change the size of the window';document.body.append(g);
 g.addEventListener('pointerdown',e=>{e.preventDefault();g.setPointerCapture(e.pointerId);const x=e.screenX-innerWidth,y=e.screenY-innerHeight;let w=0;
  const f=ev=>{const s={w:ev.screenX-x,h:ev.screenY-y};if(!w)requestAnimationFrame(()=>{w=0;plug.ask('size',f.s)});w=1;f.s=s};g.onpointermove=f;g.onpointerup=g.onpointercancel=()=>g.onpointermove=null})}
