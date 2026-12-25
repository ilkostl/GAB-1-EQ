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
 ask(f,a=null){return new Promise(r=>{const i=++this.n;this.wait.set(i,r);toPlugin({i,f,a})})},
 on:{}};
__JUCE__.backend.addEventListener('gab',t=>{const {k,v}=JSON.parse(t);if(k=='done'){const f=plug.wait.get(v.i);plug.wait.delete(v.i);f&&f(v.r)}else plug.on[k]?.(v)});

/* storage: the session goes into the DAW's project, kits and MIDI links into the app's folder */
const store={ok:true,
 async open(){host.send({t:'begin'});plug.info=await plug.ask('hello')},
 async put(s,o){const r=await(s=='kits'?plug.ask('kit',o):o.key=='session'?plug.ask('session',o.data):plug.ask('links',o.data));if(!r)throw Error('not stored')},
 async get(s,k){const i=plug.info;return k=='session'?i.session?{data:i.session}:undefined:{data:i.links}},
 async del(s,k){if(s=='kits')await plug.ask('delkit',k)},
 async all(){return plug.info.kits},async keys(){return []}};
const meta=new Map(),busy=new Set(),saving=new Set();
const pool=async(l,f,n=8)=>{let i=0;await Promise.all(Array.from({length:Math.min(n,l.length)},async()=>{while(i<l.length)await f(l[i++])}))};
const pairOf=()=>undefined;/* worked out in the plugin */

/* a file on the disk. Only its place comes over; what is in it stays where it is until somebody reads it */
const diskFile=x=>({name:x.name,size:x.size,webkitRelativePath:x.rel||'',disk:x.i,
 slice(a=0,b=x.size){b=Math.min(b,x.size);return {arrayBuffer:async()=>b>a?(await fetch(`/f/${x.i}/${a}/${b-a}`)).arrayBuffer():new ArrayBuffer(0)}},
 arrayBuffer(){return this.slice().arrayBuffer()},async text(){return new TextDecoder().decode(await this.arrayBuffer())}});
const b64=u=>{let s='';for(let i=0;i<u.length;i+=32766)s+=btoa(String.fromCharCode(...u.subarray(i,i+32766)));return s};
let lost=[];/* where samples were expected that are not there any more */
const got=r=>{if(!r||r.bad||r.missing!=null){if(r?.missing)lost.push(r.missing);if(r?.disk)toast('The disk is full, or this sample could not be written to it.');return null}meta.set(r.id,{on:0,head:null,rt:1,n:r.n,bytes:r.bytes,sr:host.ctx.sampleRate});return r.id};
async function addSample(file){
 let r;if(file.disk!=null)r=await plug.ask('file',file.disk);
 else{const u=new Uint8Array(await file.arrayBuffer()),key='u'+(++plug.n);if(u.length<16)throw Error('empty');for(let i=0;i<u.length;i+=1572864)await plug.ask('part',{key,data:b64(u.subarray(i,i+1572864))});r=await plug.ask('whole',{key,name:file.name||''})}
 const id=got(r);if(!id)throw Error('not a sound file');status();return id}
async function fetchSample(id){const x=got(await plug.ask('ensure',id));status();return !!x}

/* the page's file buttons open the computer's own windows */
const pickers=['file','multi','dir','sfzfile','sfzdir','sf2file'];
for(const k of pickers)document.getElementById(k).click=async function(){
 const l=(await plug.ask('pick',k)||[]).map(diskFile);if(!l.length)return;
 if(k=='sfzfile'){await openSfz(l[0]);return}
 Object.defineProperty(this,'files',{value:l,configurable:true});this.dispatchEvent(new Event('change',{bubbles:true}))};
/* the samples an SFZ file names are found without being shown their folder */
async function openSfz(f){
 const have=[],seen=new Set();sf.dir='';await setSfz(f,null);
 for(let round=0;round<9;round++){
  const p=parseSfz(sf.txt),want=[...new Set([...p.regs.map(x=>x.path).filter(x=>x[0]!='*'),...[...sf.txt.matchAll(/^[ \t]*#include\s+"([^"]+)"/gm)].map(m=>m[1])])].filter(x=>!seen.has(x));
  if(!want.length)break;want.forEach(x=>seen.add(x));
  const l=(await plug.ask('beside',{i:f.disk,names:want})||[]).map(x=>Object.assign(diskFile(x),{path:x.rel}));if(!l.length)break;
  have.push(...l);await setSfz(f,have)}
 if(have.length)sf.dir='found beside the SFZ file';sfzWin()}

/* files dropped on the window. On the Mac the plugin gets them, with their places on the disk, and they are handed to the page as
   if the browser had brought them. On Windows the browser part brings them itself, and they are copied into the app's folder */
const tree=l=>{const root={d:new Map()};for(const f of l){const q=f.webkitRelativePath.split('/');let o=root;for(const p of q.slice(0,-1)){if(!o.d.has(p))o.d.set(p,{name:p,d:new Map()});o=o.d.get(p)}o.d.set(q.at(-1),f)}
 const en=x=>x.d?{name:x.name,isDirectory:true,createReader:()=>{let done=false;return {readEntries(r){r(done?[]:[...x.d.values()].map(en));done=true}}}}:{name:x.name,isFile:true,file:r=>r(x)};return [...root.d.values()].map(en)};
const drag=(type,x,y,l=[])=>{const e=new Event(type,{bubbles:true,cancelable:true}),t=document.elementFromPoint(x,y)||document.body;Object.assign(e,{dataTransfer:{items:tree(l).map(x=>({webkitGetAsEntry:()=>x})),files:l},relatedTarget:null});t.dispatchEvent(e)};
plug.on.drag=v=>v?drag('dragover',v.x,v.y):drag('dragleave',0,0);
plug.on.drop=v=>drag('drop',v.x,v.y,v.files.map(diskFile));

const host={ctx:{sampleRate:48000,state:'running'},mAcc:{},onreport(){},own:true,
 /* while a MIDI message is being shown on the page, what it would play is left out: the plugin has played it already */
 send(m){if(this.own||!/^(on|off|cc|sus|aft|bend|panic)$/.test(m.t))toPlugin({m:[m]})},
 outs(){return Array.from({length:16},(_,i)=>`${i*2+1}-${i*2+2}`).filter((_,i)=>!plug.st.outs||plug.st.outs.includes(i))},
 async start(){
  /* a plugin that is opened for the first time has nothing to draw yet but the start; from now on it is part of the project */
  if(!plug.info.session)saveNow();this.send({t:'end'});this.sync();if(!plug.info.standalone)grip()},
 wake(){},midi(ask){if(ask)plug.ask('settings')},
 state(){const s=plug.st;return {snd:s.snd||'',sc:s.sc||'ok',midi:s.midi||'',mc:s.mc||'',mt:s.mt||''}},
 /* which layout plays, and whether a controller is waited for: 1, a key would do as well: 2, or links just rest: 3 */
 said:'',sync(){const n=st.inst.length,l=(mLearn||sLearn!=null)?mSel?ONOFF.test(mSel)?2:1:3:0,k=lay+n+'.'+l;if(k==this.said)return;const x=this.said&&!this.said.startsWith(lay);this.said=k;this.send({t:'lay',lay,n});this.send({t:'learning',n:l});if(x)saveNow()}};
const saveNow=()=>store.put('misc',{key:'session',data:keep({st,fx,master,lay})}).catch(()=>{});
for(const t of ['click','change','keyup','pointerup'])document.addEventListener(t,()=>setTimeout(()=>host.sync(),0));
plug.on.report=r=>host.onreport(r);
plug.on.midi=l=>{host.own=false;try{for(const d of l)midi(d)}finally{host.own=true}host.sync();if(isDirty)push()};
plug.on.reload=()=>location.reload();
plug.on.status=s=>{const o=plug.st;plug.st=s;if(s.rate>0)host.ctx.sampleRate=s.rate;if(String(o.outs)!=String(s.outs))strips();
 /* in a DAW the tempo is the project's */
 const b=document.getElementById('bpm');if(b){let h=document.getElementById('hbpm');if(!h){h=document.createElement('span');h.id='hbpm';h.style.fontWeight=700;b.after(h)}
  const on=s.bpm>0;h.textContent=on?(Math.round(s.bpm*100)/100)+' from the project':'';h.hidden=!on;b.hidden=document.getElementById('tap').hidden=on}
 status()};
document.addEventListener('click',e=>{if(e.target.closest('#ssnd'))plug.ask('settings')});
document.addEventListener('contextmenu',e=>{if(!/INPUT|TEXTAREA/.test(e.target.tagName))e.preventDefault()});
/* a plugin window has no edge to pull at in every DAW, so the page has a corner for it */
function grip(){const g=document.createElement('div');g.id='grip';g.title='Drag to change the size of the window';document.body.append(g);
 g.addEventListener('pointerdown',e=>{e.preventDefault();g.setPointerCapture(e.pointerId);const x=e.screenX-innerWidth,y=e.screenY-innerHeight;let w=0;
  const f=ev=>{const s={w:ev.screenX-x,h:ev.screenY-y};if(!w)requestAnimationFrame(()=>{w=0;plug.ask('size',f.s)});w=1;f.s=s};g.onpointermove=f;g.onpointerup=g.onpointercancel=()=>g.onpointermove=null})}
