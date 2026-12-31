/* ---- presets and kits as files on the computer (version 25): export, import, backup ----
   One preset or kit = .scpreset, everything = .scbackup. Both have the same form, which the plugin can read as well:
   8 letters SNDCRATE, format number, length of the description (both 32 bit, little endian), the description as JSON, then the samples one after the other.
   Description: kind, kits [{lay,name,data}] exactly as they are kept in the browser, samples [{id,size}] in the order of the file, missing [id],
   and in a backup also sets (set lists) and links (MIDI). A sample is the original audio file; its id is its SHA-1, so damage is noticed. Built-in sounds (b:...) are not in the file.
   Since version 28 the samples may be left out, or spread over several files (an iPad saves about 100 MB at a time). Every such file is complete in itself: all the kits, and the samples it has.
   left: [ids] that are not in this file on purpose, sizes: {id: bytes} of those, part: [number, of how many], set: the same word in all files that belong together.
   What is left out also stands in missing, so version 27 can open the file too. missing.js finds left out samples again */
const PACK={mark:'SNDCRATE',format:1,preset:'.scpreset',backup:'.scbackup'},isPack=f=>/\.sc(preset|backup)$/i.test(f.name);
let filesOpen=false,filesBusy=false,filesSig='';
const sizeOf=new Map(),fsize=b=>b<1048576?'under 1 MB':b<1e9?Math.round(b/1048576)+' MB':(b/1073741824).toFixed(1)+' GB';
const kitWord=(l=lay)=>l=='drum'?'kit':'preset',ownIds=k=>[...new Set(usedIds(back(k.data).strips))].filter(id=>id[1]!=':');

/* a question above everything else. Gives the number of the button, or -1 when it is closed. The last button is the easy choice */
let answer=()=>{};
const choice=(title,text,btns)=>new Promise(r=>{$('#qtitle').textContent=title;$('#qtext').textContent=text;$('#qbtns').innerHTML=btns.map((b,i)=>`<button class="btn${b.red?' red':(btns.some(b=>b.on)?b.on:i==btns.length-1)?' on':''}" data-qa="${i}">${b.t||b}</button>`).join('');
 answer=n=>{answer=()=>{};$('#qask').hidden=true;r(n)};$('#qbtns').classList.toggle('g3',btns.length==3);$('#qask').hidden=false;($('#qbtns .on')||$('#qbtns').lastChild).focus()});

/* ---- the window ---- */
const openFiles=()=>{filesOpen=true;filesSig='';sizeOf.clear();filesWin();measure()};
/* how big the samples are, without reading them */
async function measure(){const l=[...new Set(kits.flatMap(ownIds))].filter(id=>!sizeOf.has(id));await pool(l,async id=>{let n=-1;try{n=(await smpGet(id))?.blob.size??-1}catch{}sizeOf.set(id,n)},16);if(filesOpen)filesWin()}
/* where presets live. A page cannot put them into a folder one can open, so that is said plainly, with the room they take */
function whereText(){const n=l=>kits.filter(k=>k.lay==l).length,all=[...new Set(kits.flatMap(ownIds))],ids=all.filter(i=>!ram.has(i)),only=all.length-ids.length,wait=ids.some(i=>!sizeOf.has(i)),sum=kits.reduce((a,k)=>a+k.data.length,0)+ids.reduce((a,i)=>a+Math.max(0,sizeOf.get(i)||0),0),at=location.protocol=='file:'?'this SoundCrate file':location.host||'this page';
 return `<b>WHERE THEY ARE</b> Your ${pl(n('inst'),'preset')} and ${pl(n('drum'),'kit')} (${wait?'…':fsize(sum)}, ${only?`without ${pl(only,'sample')} that ${only==1?'plays':'play'} from ${only==1?'its':'their'} own place`:'samples included'}) are kept inside this ${TABLET?'browser app, in its storage for':"browser, in its storage for"} <i>${esc(at)}</i>. ${TABLET?'You cannot see them in the Files app.':'They are not files in a folder.'} Clearing the browser's website data deletes them, so keep a BACKUP.`}
function filesWin(){const w=$('#pfiles');w.hidden=!filesOpen;$('#kfiles').classList.toggle('on',filesOpen);if(!filesOpen)return;const K=kitWord(),on=st.kn[lay],l=kits.filter(k=>k.lay==lay).sort((a,b)=>(b.name==on)-(a.name==on)||a.name.localeCompare(b.name,undefined,{numeric:true}));
 const row=k=>{const ids=ownIds(k),wait=ids.some(i=>!sizeOf.has(i)),miss=wait?0:ids.filter(i=>sizeOf.get(i)<0).length;return `<div class="sr${k.name==on?' cur':''}"><span class="nw"><b title="${esc(k.name)}">${esc(k.name)}</b>${k.name==on?'<span class="tag">ON SCREEN</span>':''}</span><span class="d${miss?' miss':''}">${miss?`${pl(miss,'sample')} missing <button class="btn" data-fgap="${esc(k.name)}" aria-label="Find the missing samples of ${esc(k.name)}">FIND</button>`:ids.length?'With your samples':back(k.data).strips.some(c=>c.slots.some(Boolean))?'Built-in sounds only':'No samples'}</span><span class="s">${wait?'…':fsize(k.data.length+ids.reduce((a,i)=>a+Math.max(0,sizeOf.get(i)),0))}</span><button class="btn" data-fex="${esc(k.name)}" aria-label="Export ${esc(k.name)}">EXPORT</button><button class="z" data-fd="${esc(k.name)}" aria-label="Delete ${esc(k.name)}" title="Delete this ${K}">✕</button></div>`};
 const h=`<div class="ph hd"><span class="t" id="pftitle">${K.toUpperCase()} FILES</span><span class="sp"></span><button class="x" aria-label="Close">✕</button></div>
 ${l.length?`<div class="sh"><span>${K.toUpperCase()}</span><span>IN THE FILE</span><span>SIZE</span><span></span><span></span></div><div class="rows">${l.map(row).join('')}</div>`:`<p class="none">You have no saved ${K}s yet. Close this window and press SAVE to keep the sound on screen.</p>`}
 <div class="f3">${[['fimp',`IMPORT ${K.toUpperCase()}`,`Add ${K}s from .scpreset files`],['fback','BACKUP','Save all presets and set lists in one file'],['frest','IMPORT BACKUP','Bring a .scbackup file back']].map(([a,t,d])=>`<div><p>${d}</p><button class="btn" data-${a}>${t}</button></div>`).join('')}</div>
 <p class="where">${whereText()}</p>`;
 if(h==filesSig)return;const y=w.querySelector('.rows')?.scrollTop||0;w.innerHTML=filesSig=h;const r=w.querySelector('.rows');if(r)r.scrollTop=y}

/* ---- writing ---- */
const u32=n=>{const b=new DataView(new ArrayBuffer(4));b.setUint32(0,n,true);return b.buffer};
/* bare: without the samples. one: up to this size it stays one file; above it, files of about piece bytes, as far as the samples allow. Gives {files: [{name, blob}], size, missing} */
async function pack(kind,ks,more,name,{bare=false,one=Infinity,piece=one}={}){
 await Promise.all(saving);const all=[],missing=[],left=[],ext=PACK[kind];
 /* the waves an SFZ file asks for by name are made by the app and small: nobody could find them in a folder, so they always go along */
 const made=new Set(ks.flatMap(k=>back(k.data).strips).flatMap(c=>c.slots).filter(s=>s?.id&&/^Wave: /.test(s.f)).map(s=>s.id));
 for(const id of new Set(ks.flatMap(ownIds))){const r=await smpGet(id);if(!r)missing.push(id);else(bare&&!made.has(id)?left:all).push({id,size:r.blob.size,blob:r.blob})}
 const kk=ks.map(({lay,name,data})=>({lay,name,data})),whole=all.reduce((a,s)=>a+s.size,0)<one-2e6,room=whole?Infinity:Math.max(piece/4,piece-JSON.stringify(kk).length*1.3-all.length*120-5e4),bins=[[]];let n=0;
 for(const s of all){if(n&&n+s.size>room){bins.push([]);n=0}bins.at(-1).push(s);n+=s.size}
 const set=uid(),date=new Date().toISOString(),files=bins.map((b,i)=>{const out=[...left,...bins.flatMap((x,j)=>j==i?[]:x)],many=bins.length>1;
  const j=new TextEncoder().encode(JSON.stringify({app:'GAB-SoundCrate',version:VERSION,kind,date,kits:kk,...more,samples:b.map(({id,size})=>({id,size})),missing:[...missing,...out.map(s=>s.id)],...out.length&&{left:out.map(s=>s.id),sizes:Object.fromEntries(out.map(s=>[s.id,s.size]))},...many&&{part:[i+1,bins.length],set}}));
  return {name:name+(many?` ${i+1} of ${bins.length}`:'')+ext,blob:new Blob([PACK.mark,u32(PACK.format),u32(j.length),j,...b.map(s=>s.blob)],{type:'application/octet-stream'})}});
 return {files,size:files.reduce((a,f)=>a+f.blob.size,0),missing}}
const fileName=n=>n.replace(/[\\/:*?"<>|\x00-\x1f\x7f]+/g,'-').replace(/^[. ]+|[. ]+$/g,'')||'Preset';
/* where the file goes is asked first, because the browser only allows the question right after the click. An iPad has no such window: there the file goes through the iPad's own
   share window, where "Save to Files" asks for the folder (share.js). A browser with neither gets a plain download, and nobody can say where that ends up, so the message does not either.
   The private preview page, a page inside another, may not save files at all. make(size) builds the files, size = {one, piece} */
async function saveAs(name,ext,make){let h=null;
 if(self!==top){toast('This preview page cannot save files. Open the SoundCrate file on your computer to do that.');return null}
 if(typeof showSaveFilePicker=='function')try{h=await showSaveFilePicker({suggestedName:name+ext,types:[{description:ext==PACK.backup?'SoundCrate backup':'SoundCrate preset or kit',accept:{'application/octet-stream':[ext]}}]})}catch(e){if(e.name=='AbortError')return null;console.warn(e)}
 if(!h&&canShare())return shareOut(name,make);
 toast('Writing the file…');const p=await make(),b=p.files[0].blob;
 if(h){const w=await h.createWritable();try{await w.write(b);await w.close()}catch(e){await w.abort?.().catch(()=>{});throw e}return {...p,name:h.name||name+ext,where:''}}
 const a=document.createElement('a'),u=URL.createObjectURL(b);a.href=u;a.download=name+ext;document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(u),6e5);return {...p,name:name+ext,where:' Your browser saves it where it keeps downloads. Please check that it is there.'}}
/* with or without the samples? Asked only when there are any. Gives null when the question is closed */
async function askBare(what,ks){const ids=[...new Set(ks.flatMap(ownIds))];let n=0;for(const i of ids){if(!sizeOf.has(i))sizeOf.set(i,(await smpGet(i).catch(()=>null))?.blob.size??-1);n+=Math.max(0,sizeOf.get(i))}if(!n)return {};
 const b=ks.reduce((a,k)=>a+k.data.length,0),a=await choice(what,'With the samples, everything is in the file and it opens anywhere.\nWithout them the file is small. When it is opened, the app lists the samples that are missing and you choose where they are.',[{t:`WITHOUT SAMPLES<small>${fsize(b)}</small>`},{t:`WITH SAMPLES<small>${fsize(n+b)}</small>`}]);return a<0?null:{bare:a==0}}
const one=async f=>{if(filesBusy)return;filesBusy=true;try{await f()}finally{filesBusy=false}};
const writeErr=e=>{console.warn(e);toast('The file could not be written. Is there enough room on the disk?')};
const unsaved=n=>(n==null||n==st.kn[lay])&&changed()?' It holds what you saved last, not the changes on screen.':'';
const lost=(n,w)=>n?` ${pl(n,'sample')} could not be found and ${n==1?'is':'are'} not in it.`:'';
const exportKit=name=>one(async()=>{const k=kits.find(x=>x.lay==lay&&x.name==name);if(!k)return;const u=unsaved(name);
 try{const o=await askBare(`EXPORT "${name}"`,[k]);if(!o)return;const f=fileName(name),r=await saveAs(f,PACK.preset,z=>pack('preset',[k],{},f,{...o,...z}));if(!r)return;toast(`Exported "${r.name}" (${fsize(r.size)})${o.bare?', without its samples':''}.${r.where}${lost(r.missing.length)}${u}`)}catch(e){writeErr(e)}});
const count=(ks,ls,li)=>{const n=l=>ks.filter(k=>k.lay==l).length,p=[[n('inst'),'preset'],[n('drum'),'kit'],[ls.length,'set list']].filter(x=>x[0]).map(x=>pl(...x));if(Object.keys(li).length)p.push('MIDI links');return p.length>1?p.slice(0,-1).join(', ')+' and '+p.at(-1):p[0]||'nothing'};
const today=()=>{const d=new Date(),z=n=>String(n).padStart(2,'0');return `${d.getFullYear()}-${z(d.getMonth()+1)}-${z(d.getDate())}`};
const backup=()=>one(async()=>{const ls=sets.lists.filter(l=>l.songs.length),u=unsaved();if(!kits.length&&!ls.length&&!Object.keys(links).length){toast('There is nothing to back up yet. Save a preset or kit first.');return}
 try{const o=await askBare('BACKUP',kits);if(!o)return;const f='SoundCrate '+today(),r=await saveAs(f,PACK.backup,z=>pack('backup',kits,{sets:structuredClone({...sets,lists:ls}),links:{...links}},f,{...o,...z}));if(!r)return;toast(`Backup saved (${fsize(r.size)})${o.bare?', without samples':''}: ${count(kits,ls,links)}.${r.where}${lost(r.missing.length)}${u}`)}catch(e){writeErr(e)}});

/* ---- reading ---- */
const bad=t=>Object.assign(Error(t),{told:true});
/* what comes from a file is checked before anything is kept: names may hold any letters, everything else must be plain */
function clean(o,key=''){if(typeof o=='string'){if(!['n','f','src','name'].includes(key)&&/[<>"'&`]/.test(o))throw bad('damaged')}else if(o&&typeof o=='object')for(const k in o){if(/[<>"'&`]/.test(k))throw bad('damaged');clean(o[k],Array.isArray(o)?key:k)}}
function checkKit(k){if(!['drum','inst'].includes(k?.lay)||typeof k.name!='string'||typeof k.data!='string')throw bad('damaged');const name=k.name.trim().slice(0,60);if(!own(name))throw bad('damaged');clean(JSON.parse(k.data));const d=back(k.data);
 if(!Array.isArray(d.strips)||d.strips.length>64||!Array.isArray(d.fx)||typeof d.master!='number'||d.strips.some(c=>!c||typeof c.uid!='string'||typeof c.n!='string'||!icons[c.i]||!Array.isArray(c.slots)||!Array.isArray(c.eq)||!(c.keys instanceof Set)||!(c.off instanceof Set)||c.slots.some(s=>s&&s.id!=null&&typeof s.id!='string'))||d.fx.some(x=>!FXT[x?.t]||!x.p))throw bad('damaged');
 return {key:k.lay+'|'+name,lay:k.lay,name,data:k.data}}
async function readPack(file){
 const h=new DataView(await file.slice(0,16).arrayBuffer());if(h.byteLength<16||tag(h,0)+tag(h,4)!=PACK.mark)throw bad('other');if(h.getUint32(8,true)>PACK.format)throw bad('newer');
 const n=h.getUint32(12,true);if(16+n>file.size)throw bad('damaged');let j,ks;try{j=JSON.parse(await file.slice(16,16+n).text());ks=j.kits.map(checkKit)}catch{throw bad('damaged')}
 let o=16+n;const samples=[];for(const s of j.samples||[]){if(typeof s.id!='string'||!/^[\w-]{4,80}$/.test(s.id)||!(s.size>=0))throw bad('damaged');samples.push({id:s.id,blob:file.slice(o,o+s.size)});o+=s.size}if(o!=file.size)throw bad('damaged');
 let ls=[],li={};if(j.kind=='backup')try{ls=(j.sets?.lists||[]).map(l=>({n:String(l.n).slice(0,60),songs:l.songs.map(s=>{if(!['drum','inst'].includes(s.lay))throw 0;const N=(v,a,b,d)=>Number.isFinite(v)?Math.max(a,Math.min(b,Math.round(v))):d,pk={};for(const i in s.pk||{})if(/^\d+$/.test(i))pk[i]=N(s.pk[i],0,11,0);return {id:uid(),n:String(s.n).slice(0,40),lay:s.lay,kit:String(s.kit||''),tr:N(s.tr,-12,12,0),bpm:N(s.bpm,40,240,120),pk}})}));
  for(const [k,v] of Object.entries(j.links||{}))if(/^[\w.]+$/.test(k)&&v&&[v.n,v.c].every(Number.isInteger)&&(v.t===undefined||/^\w+$/.test(v.t)))li[k]={...v.t!==undefined&&{t:v.t},n:v.n,c:v.c,...v.up&&{up:1},...v.w&&{w:1},...Number.isInteger(v.k)&&{k:Math.max(-3,Math.min(3,v.k))},...typeof v.d=='string'&&{d:v.d.slice(0,80)}}}catch{throw bad('damaged')}
 return {kind:j.kind=='backup'?'backup':'preset',kits:ks,samples,lists:ls,links:li,glide:GLIDES.includes(j.sets?.glide)?j.sets.glide:null,missing:(j.missing||[]).filter(x=>!j.left?.includes(x)).length,sizes:sizesOf(j),part:Array.isArray(j.part)&&j.part.every(x=>x>0&&Number.isInteger(x))?j.part:null,set:String(j.set||'')}}
const sizesOf=j=>new Map(Object.entries(j.sizes&&typeof j.sizes=='object'?j.sizes:{}).filter(([k,v])=>/^[\w-]{4,80}$/.test(k)&&v>=0))
/* the samples that are not here yet. Each is checked against its name; if anything goes wrong, those already copied go out again */
async function takeSamples(p){const have=new Set(await smpKeys()),put=[],fresh=p.samples.filter(s=>!have.has(s.id));let i=0;if(fresh.length)await askCopy(fresh.reduce((a,x)=>a+x.blob.size,0));
 try{for(const s of p.samples){i++;if(have.has(s.id))continue;if(p.samples.length>3||p.samples.reduce((a,x)=>a+x.blob.size,0)>2e7)toast(`Importing sample ${i} of ${p.samples.length}…`);const b=await s.blob.arrayBuffer();
   if(/^[0-9a-f]{40}$/.test(s.id)&&crypto.subtle&&[...new Uint8Array(await crypto.subtle.digest('SHA-1',b))].map(x=>x.toString(16).padStart(2,'0')).join('')!=s.id)throw bad('damaged');
   await smpPut(s.id,new Blob([b]),s.blob);put.push(s.id);have.add(s.id)}}
 catch(e){copies.n=copies.b=0;for(const id of put){ram.delete(id);await store.del('samples',id).catch(()=>{})}throw e.told?e:bad('full')}}
const WHY={other:'is not a SoundCrate file.',newer:'was made with a newer version of SoundCrate.',damaged:'is damaged or not complete. Nothing was imported from it.',full:'does not fit: this browser has no storage left. Nothing was imported from it.'};
const freeKit=(l,n)=>{let k=n,i=2;while(kits.some(x=>x.lay==l&&x.name==k)){const e=' '+i++;k=n.slice(0,60-e.length)+e}return k};
/* two presets are the same when everything but their inner numbers is */
const same=(a,b)=>{const f=k=>JSON.stringify(back(k.data),(q,v)=>q=='uid'||q=='rrl'||q=='fold'?undefined:packed(q,v));return a.data==b.data||f(a)==f(b)};
const listKey=l=>JSON.stringify(l.songs.map(({n,lay,kit,tr,bpm,pk})=>[n,lay,kit,tr,bpm,Object.entries(pk||{})]));
/* everything an import changes, kept for UNDO */
const mark=()=>({kits:[...kits],sets:structuredClone(sets),links:{...links}});
async function putBack(m){const fresh=!changed(),here=lay+'|'+st.kn[lay],mine=kits.find(k=>k.key==here),old=new Map(m.kits.map(k=>[k.key,k]));for(const k of kits)if(!old.has(k.key))await store.del('kits',k.key).catch(()=>{});for(const k of m.kits)if(!kits.includes(k))await store.put('kits',k).catch(()=>{});kits=m.kits;sets=m.sets;links=m.links;bases.clear();for(const l of ['drum','inst'])if(own(st.kn[l])&&!old.has(l+'|'+st.kn[l]))st.kn[l]='';if(fresh&&mine&&old.has(here)&&old.get(here)!=mine)loadKit(st.kn[lay],songOn()||undefined);settle()}
function settle(){saveSets();saveLinks();kitMenu();liveBack();all();commit();preload();if(filesOpen)measure()}
/* saves kits. A preset that is on screen without changes follows the new one */
async function putKits(l){const fresh=!changed(),here=lay+'|'+st.kn[lay];for(const k of l){await store.put('kits',k);bases.delete(k.key);kits=kits.filter(x=>x.key!=k.key).concat(k)}if(fresh&&l.some(k=>k.key==here))loadKit(st.kn[lay],songOn()||undefined)}

/* said: what was answered for the other files of the same preset, so that it is asked once */
async function importPreset(p,file,said){const done=[],was=mark();let same0=0,skip=0;const todo=[];
 for(const k of p.kits){const mine=kits.find(x=>x.key==k.key),sk=p.set+'|'+k.key;if(!mine){todo.push(k);continue}if(same(mine,k)){same0++;done.push(k);continue}if(p.part){if(said.get(sk)==-1)continue;const q=kits.find(x=>x.lay==k.lay&&x.data==k.data);if(q){done.push(q);continue}}
  const W=kitWord(k.lay),a=await choice(`THIS ${W.toUpperCase()} EXISTS ALREADY`,`You have a ${W} called "${k.name}". Keep both, or replace yours with the one from the file?`,[{t:'REPLACE MINE',red:1},'KEEP BOTH']);if(p.part)said.set(sk,a);
  if(a<0){skip++;continue}if(a==1){const n=freeKit(k.lay,k.name);todo.push({...k,name:n,key:k.lay+'|'+n})}else todo.push(k)}
 if(done.length)await takeSamples(only(p,done));if(todo.length){await takeSamples(only(p,todo));try{await putKits(todo)}catch{await putBack(was);throw bad('full')}}
 return {new:todo,same:done,miss:p.missing}}
/* only the samples these kits use. A preset that is here already may still lack some that the file has */
const only=(p,l)=>{const need=new Set(l.flatMap(ownIds));return {...p,samples:p.samples.filter(s=>need.has(s.id))}};
async function importBackup(p,file,said){const mk=k=>kits.find(x=>x.key==k.key),ml=l=>sets.lists.find(x=>x.n==l.n&&x.songs.length),was=mark();
 const dk=p.kits.filter(k=>mk(k)&&!same(mk(k),k)),dl=p.lists.filter(l=>ml(l)&&listKey(ml(l))!=listKey(l));
 /* a MIDI link is in the way when the same control is linked to something else, or the same knob on the keyboard moves something else */
 const hit=(k,v)=>Object.keys(links).filter(q=>{const m=links[q],eq=m.t==v.t&&m.n==v.n&&m.c==v.c;return q==k?!eq:eq&&inWay(q,k)}),dm=Object.keys(p.links).filter(k=>hit(k,p.links[k]).length);
 const names=l=>{const n=l.slice(0,6).map(x=>x.name||x.n).join(', ');return n+(l.length>6?` and ${l.length-6} more`:'')},dif=[];for(const [l,w] of [[dk.filter(k=>k.lay=='inst'),'preset'],[dk.filter(k=>k.lay=='drum'),'kit'],[dl,'set list']])if(l.length)dif.push(`${pl(l.length,w)} ${l.length==1?'has':'have'} the same name as yours but ${l.length==1?'is':'are'} different: ${names(l)}.`);if(dm.length)dif.push(`${pl(dm.length,'MIDI link')} ${dm.length==1?'is':'are'} different from yours.`);
 let use=false;if(dif.length&&p.part&&said.has(p.set)){const a=said.get(p.set);if(a<0)return null;use=a==0}else if(dif.length){const a=await choice('IMPORT BACKUP',`${file.name}\n${count(p.kits,p.lists,p.links)}.\n\n${dif.join('\n')}\n\nWhich ones do you want? Nothing else of yours changes.`,['USE THE BACKUP','KEEP MINE']);if(p.part)said.set(p.set,a);if(a<0)return null;use=a==0}
 const add=p.kits.filter(k=>!mk(k)||use&&dk.includes(k)),here=p.kits.filter(k=>mk(k)&&same(mk(k),k));await takeSamples(only(p,[...add,...here]));
 try{await putKits(add)}catch{await putBack(was);throw bad('full')}
 const empty=!sets.lists.some(l=>l.songs.length);let nl=0;for(const l of p.lists){const m=ml(l);if(m){if(use&&dl.includes(l)){m.songs=l.songs;nl++}}else{sets.lists.push({id:uid(),n:sets.lists.some(x=>x.n==l.n&&x.songs.length)?freeName(l.n):l.n,songs:l.songs});nl++}}
 if(nl&&empty){sets.lists=sets.lists.filter(l=>l.songs.length);sets.cur=sets.lists[0].id;if(p.glide)sets.glide=p.glide}else if(use&&p.glide)sets.glide=p.glide;
 const lk={};for(const [k,v] of Object.entries(p.links)){const h=hit(k,v);if(h.length?!use:links[k])continue;for(const q of h)delete links[q];links[k]=lk[k]=v}
 return {new:add,same:here,lists:nl,links:lk,kept:dif.length&&!use,miss:p.missing}}
const importFiles=files=>one(async()=>{const was=mark(),got=[],same=[],bads=[];let lists=0,back1=false,miss=0,lk={},kept=false;const said=new Map(),parts=new Map();host.wake();
 for(const f of files)try{const p=await readPack(f),r=await(p.kind=='backup'?importBackup:importPreset)(p,f,said);p.sizes.forEach((v,k)=>sizeHint.set(k,v));if(p.part){const q=parts.get(p.set)||{set:p.set,n:p.part[1],got:new Set()};q.got.add(p.part[0]);parts.set(p.set,q)}if(!r)continue;got.push(...r.new);same.push(...r.same||[]);lists+=r.lists||0;Object.assign(lk,r.links);if(r.kept)kept=true;if(!p.part||p.part[0]==1)miss+=r.miss;if(p.kind=='backup')back1=true}catch(e){if(!e.told)console.warn(e);bads.push(`"${f.name}" ${WHY[e.told?e.message:'damaged']}`)}
 toast('');if(got.length||back1)settle();else if(same.length)ensure();
 for(let i=same.length-1;i>=0;i--)if(got.some(k=>k.key==same[i].key)||same.findIndex(k=>k.key==same[i].key)<i)same.splice(i,1);
 /* exactly one preset or kit: it comes on screen. A backup or several at once change nothing there */
 const all1=[...got,...same],one1=!back1&&all1.length==1&&new Set(files.map(f=>f.name)).size==(parts.size?files.length:1)?all1[0]:null;let sh=null;
 if(one1){sh=await showNew(kits.find(k=>k.key==one1.key)||one1);if(sh.saved)was.kits=[...was.kits.filter(k=>k.key!=sh.saved.key),sh.saved]}
 const gaps=await openGaps(all1,[...parts.values()]);
 const other=got.find(k=>k.lay!=lay),t=[],news=got.length||lists||Object.keys(lk).length;
 if(back1)t.push(news?`Backup imported: ${count(got,Array(lists),lk)} added or changed.`:kept?'Yours stayed as they are. There was nothing else new in the backup.':'You have all of this backup already.');
 else if(got.length==1)t.push(`Imported "${got[0].name}".${TABLET&&!other?' It is kept in this browser app now: FILES shows it.':''}${other?` It is a ${kitWord(other.lay)}: you find it in the ${other.lay=='drum'?'DRUM':'INSTRUMENT'} LAYOUT.`:''}${sh&&!sh.on?' What is on screen stays as it was.':''}`);else if(got.length)t.push(`Imported ${count(got,[],{})}.`);
 if(!back1&&same.length)t.push(same.length==1?`You have "${same[0].name}" already, exactly the same.`:`${same.length} were here already, exactly the same.`);
 if(gaps)t.push(`${pl(gaps,'sample')} to find: choose where ${gaps==1?'it is':'they are'}.`);else if(miss)t.push(`${pl(miss,'sample')} ${miss==1?'was':'were'} already missing when the file was made.`);t.push(...bads);
 /* the samples come first: their own message would push this one away */if(one1)for(let i=0;i<400&&busy.size;i++)await new Promise(r=>setTimeout(r,50));
 if(t.length)news?toast(t.join(' '),'UNDO',()=>{sh?.back?.();putBack(was)}):toast(t.join(' '));copyTold()});
const pickPack=ext=>{const f=$('#pffile');/* an iPad would grey out files it does not know, so there every file can be picked */f.accept=matchMedia('(pointer:coarse)').matches?'':ext;f.value='';f.click()};
/* one choice after the other, so that nothing is lost when an iPad hands the files over in two goes */
let pfLast=Promise.resolve();$('#pffile').addEventListener('change',e=>{const l=[...e.target.files];if(l.length)pfLast=pfLast.then(()=>importFiles(l)).catch(x=>console.warn(x))});

/* one imported preset or kit comes on screen (version 30). Changes there that are not saved are asked about first. Gives {on: it is on screen, back: puts the screen back, saved: the kit that was saved} */
async function showNew(k){const from=lay,W=kitWord(k.lay);
 const go=l=>{lay=l;cur=0;armed=offMode=open=mLearn=modOpen=pLearn=false;sLearn=mSel=galFor=null;$('#strips').scrollLeft=0;all()};if(k.lay!=lay)go(k.lay);
 const n=st.kn[lay];if(n==k.name&&!changed())return {on:true};let saved=null;
 if(changed()){const a=await choice(own(n)?`SAVE "${n.toUpperCase()}" FIRST?`:`SAVE THE ${W.toUpperCase()} ON SCREEN FIRST?`,`The ${W} on screen has changes that aren't saved. "${k.name}" will be loaded in its place.`,[{t:'SAVE',on:1},"DON'T SAVE",'CANCEL']);
  if(a==0){let ok;if(own(n)&&n!=k.name)ok=await saveKit(n,()=>{});else{ok=await new Promise(r=>{ask(()=>r(true));askNo=()=>r(false);if(own(n))$('#askname').value=freeKit(lay,n);$('#askname').select()});askNo=null}
   if(!ok){if(from!=lay)go(from);return {on:false}}saved=kits.find(x=>x.lay==lay&&x.name==st.kn[lay])}
  else if(a!=1){if(from!=lay)go(from);return {on:false}}}
 loadKit(k.name);return {on:true,saved,back:()=>step(past,next)}}

async function deleteKit(name){const k=kits.find(x=>x.lay==lay&&x.name==name),W=kitWord();if(!k)return;const used=sets.lists.filter(l=>l.songs.some(s=>s.lay==k.lay&&s.kit==name)).length;
 if(await choice(`DELETE THIS ${W.toUpperCase()}?`,`"${name}" will be deleted from the app.${used?` ${used==1?'A set list uses':'Set lists use'} it.`:''} Files you exported stay on your computer.`,[{t:'DELETE',red:1},'CANCEL'])!=0)return;
 const on=st.kn[k.lay]==name;store.del('kits',k.key).catch(()=>{});bases.delete(k.key);kits=kits.filter(x=>x!=k);if(on)st.kn[k.lay]='';kitMenu();commit();liveBack();filesWin();
 toast(`Deleted "${name}".${on?' It is still on screen until you load another.':''}`,'UNDO',()=>{store.put('kits',k).catch(()=>{});if(!kits.some(x=>x.key==k.key))kits.push(k);if(on)st.kn[k.lay]=name;bases.delete(k.key);kitMenu();commit();liveBack();filesWin()})}
$('.plugin').addEventListener('click',e=>{const g=s=>e.target.closest(s);let t;
 if(t=g('[data-qa]'))answer(+t.dataset.qa);
 else if(t=g('[data-fex]'))exportKit(t.dataset.fex);
 else if(t=g('[data-fgap]')){const k=kits.find(k=>k.lay==lay&&k.name==t.dataset.fgap);if(k)openGaps([k])}
 else if(t=g('[data-fd]'))deleteKit(t.dataset.fd);
 else if(g('[data-fimp]'))pickPack(PACK.preset);
 else if(g('[data-frest]'))pickPack(PACK.backup);
 else if(g('[data-fback]'))backup()});
