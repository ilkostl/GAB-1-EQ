/* ---- missing samples (version 28), as in a DAW: a list of what is missing, a folder is chosen, what is found is linked again, the rest stays on the list for the next folder ----
   A sample is known by its id, the SHA-1 of the file, so the right one is recognised for certain, even under another name. In this order:
   preset and backup files (they hold samples), a file of the same name, any sound file of the same size, a SoundFont with the same instrument.
   A file with the right name but other contents is used only after a question; it gets its own id, and the presets are changed to it.
   The SFZ file itself is not needed: everything it says is in the preset */
let gap=null;/* {ks: the kits it is about, or null for what is on screen, l: the list, first: how many at the start, busy, note, parts} */
const sizeHint=new Map(),shaOf=async b=>[...new Uint8Array(await crypto.subtle.digest('SHA-1',b))].map(x=>x.toString(16).padStart(2,'0')).join(''),isSha=id=>/^[0-9a-f]{40}$/.test(id),fkey=n=>String(n).normalize('NFC').toLowerCase();
/* every slot whose sample is nowhere: {id, f, c: strip, k: name of the kit} */
async function gapList(ks){const have=new Set(await store.keys('samples').catch(()=>[])),o=[],seen=new Set();
 for(const [k,l] of ks?ks.map(k=>[k.name,back(k.data).strips]):[[null,[...st[lay],...st[lay=='drum'?'inst':'drum']]]])for(const c of l)for(const s of c.slots)if(s?.id&&s.id[1]!=':'&&!have.has(s.id)&&!(ks?false:meta.has(s.id))){const q=k+c.uid+s.id;if(!seen.has(q)){seen.add(q);o.push({id:s.id,f:s.f,c,k})}}
 return o}
/* On an iPad only files can be chosen, many at once: MIDIWeb lets one pick a folder but gives the page nothing (tried 2026-12-29) */
/* a preset saved as several files, and not all of them were opened: which ones are lacking */
const lack=p=>{const l=span(1,p.n).filter(i=>!p.got.has(i));return `This was saved as ${p.n} files. ${l.length==1?'File':'Files'} ${l.length>1?l.slice(0,-1).join(', ')+' and '+l.at(-1):l[0]} ${l.length==1?'was':'were'} not opened.`};
const gapIds=l=>new Set(l.map(x=>x.id)).size;
/* opens the window if something is missing. Gives the number of samples */
async function openGaps(ks=null,parts=[]){const l=await gapList(ks);if(!l.length){/* a file opened meanwhile may have brought what the window lists */if(gap?.l.length){const have=new Set(await store.keys('samples').catch(()=>[]));gap.l=gap.l.filter(x=>!have.has(x.id));gapWin()}return 0}const more=parts.filter(p=>p.got.size<p.n);
 const g=gap={ks:ks&&ks.map(k=>k.key),l,first:gapIds(l),busy:'',note:'',parts:more};gapWin();
 /* folders the app may look into already are tried without asking */
 if(lib.roots.length)(async()=>{for(const r of [...lib.roots]){if(gap!=g||!g.l.length)return;if(!await lib.allowed(r))continue;try{await gapSearch(g,await lib.files(r),r.name,true)}catch(e){console.warn(e)}}})().finally(()=>{if(gap==g){g.busy='';gapWin()}});
 return g.first}
function gapWin(){const w=$('#gaps'),g=gap;w.hidden=!g;if(!g){w._h='';return}const n=gapIds(g.l),by=new Map(),one=g.ks&&g.ks.length==1?g.ks[0].split('|').slice(1).join('|'):'';
 for(const x of g.l){const k=(x.k||'')+'|'+x.c.uid;by.has(k)?by.get(k).l.push(x):by.set(k,{x,l:[x]})}
 const src=c=>c.src?esc(c.src):'',h=`<div class="ph"><span class="t" id="gptitle">${n?'MISSING SAMPLES'+(n<g.first?` · ${g.first-n} OF ${g.first} FOUND`:''):'ALL SAMPLES FOUND'}</span><button class="x" aria-label="Close">✕</button></div>
 ${n?`<p>${pl(n,'sample')} ${one?`of "${esc(one)}" `:''}${n==1?'is':'are'} not in the app. ${TABLET?`Tap CHOOSE FILES, go into the folder ${n==1?'it is':'they are'} in, on this iPad or on a drive, and select all the files there. Files that are not needed do no harm.`:`Choose the folder ${n==1?'it is':'they are'} in, on this computer or on a drive; the folders inside it are searched too.`} What is not found stays on this list, so you can look in another place.${g.parts.length?` <b>${g.parts.map(lack).join(' ')} Choose ${g.parts.length==1&&g.parts[0].n-g.parts[0].got.size==1?'it':'them'} with CHOOSE FILES.</b>`:''}</p>
 <div class="gl">${[...by.values()].map(({x,l})=>`<div class="gh"><b>${esc(x.c.n)}</b>${x.k&&!one?`<i>${esc(x.k)}</i>`:''}<span>${src(x.c)}</span><em>${l.length} missing</em></div><div class="gf">${l.slice(0,300).map(y=>`<span title="${esc(y.f)}">${esc(y.f)}</span>`).join('')}${l.length>300?`<span>and ${l.length-300} more</span>`:''}</div>`).join('')}</div>`:`<p class="gok">✓ ${g.first==1?'The sample is':`All ${g.first} samples are`} linked again and kept in the app.</p>`}
 <div class="gs">${g.busy?esc(g.busy):esc(g.note)}</div>
 <div class="surebtns${TABLET?'':' g3'}">${n?`<button class="btn" data-gpx>LATER</button><button class="btn${TABLET?' on':''}" data-gpf${g.busy?' disabled':''}>CHOOSE FILES</button>${TABLET?'':`<button class="btn on" data-gpd${g.busy?' disabled':''}>CHOOSE FOLDER</button>`}`:`<span></span>${TABLET?'':'<span></span>'}<button class="btn on" data-gpx>DONE</button>`}</div>`;
 if(w._h==h)return;const y=w.querySelector('.gl')?.scrollTop||0;w.innerHTML=w._h=h;const q=w.querySelector('.gl');if(q)q.scrollTop=y}
/* looks through files [{name, path, file()}] */
async function gapSearch(g,files,from,quiet){
 const want=new Map();for(const x of g.l){const q=want.get(x.id)||{names:new Set(),sf:new Set(),size:sizeHint.get(x.id)};q.names.add(fkey(x.f));if(/^SF2 · /.test(x.c.src||''))q.sf.add(x.c.src);want.set(x.id,q)}
 const n0=want.size,stop=()=>gap!=g,other=new Map(),cache=new Map();let full=false;
 const say=t=>{g.busy=t;if(!stop())gapWin()},put=async(id,buf)=>{try{await store.put('samples',{key:id,blob:new Blob([buf])})}catch(e){full=true;throw e}sizeOf.set(id,buf.byteLength);want.delete(id)};
 say(`Looking through ${pl(files.length,'file')}${from?` in "${from}"`:''}…`);await new Promise(r=>setTimeout(r));
 const got=()=>`Looking… ${n0-want.size} of ${n0} found`;
 try{
 /* 1. preset and backup files */
 for(const f of files.filter(isPack)){if(!want.size||stop())break;try{const p=await readPack(await f.file()),q=p.part&&g.parts.find(q=>q.set==p.set),l=p.samples.filter(s=>want.has(s.id));if(q)q.got.add(p.part[0]);if(l.length){await takeSamples({...p,samples:l});for(const s of l){sizeOf.set(s.id,s.blob.size);want.delete(s.id)}}}catch(e){if(e.message=='full'){full=true;throw e}}}
 /* 2. the same name. Of several, those whose folder is named in the source of the instrument come first */
 const by=new Map();for(const f of files){const k=fkey(f.name);by.has(k)?by.get(k).push(f):by.set(k,[f])}
 const read=async f=>{const b=await (await f.file()).arrayBuffer();return {b,h:await shaOf(b)}};
 await pool([...want],async([id,q])=>{if(stop())return;for(const f of [...q.names].flatMap(n=>by.get(n)||[])){if(!want.has(id)||stop())return;let x;try{x=await read(f)}catch{continue}
   if(x.h==id||!isSha(id)){await put(id,x.b);say(got());return}/* it may still be one of the others: names like C3.wav come more than once */if(want.has(x.h)){await put(x.h,x.b);say(got())}else if(!other.has(id))other.set(id,[f,x.h])}},3);
 /* 3. another name, the same size and contents */
 const sizes=new Map();for(const [id,q] of want)if(q.size&&isSha(id))sizes.set(q.size,1);
 if(sizes.size&&!stop())await pool(files.filter(f=>AUD.test(f.name)),async f=>{if(!want.size||stop())return;try{const x=await f.file();if(!sizes.has(x.size))return;const b=await x.arrayBuffer(),h=await shaOf(b);if(want.has(h)){await put(h,b);say(got())}}catch(e){if(full)throw e}},4);
 /* 4. SoundFonts: the instrument of that name, its samples made again */
 if([...want.values()].some(q=>q.sf.size))for(const f of files.filter(f=>/\.sf[23]$/i.test(f.name))){if(!want.size||stop())break;try{const sf=await openSf2(await f.file());
   for(const p of sf.presets){if(stop()||![...want.values()].some(q=>[...q.sf].some(s=>s=='SF2 · '+p.name||s.startsWith(`SF2 · ${p.name} (`))))continue;const names=new Set([...want.values()].flatMap(q=>[...q.names]));
    for(const j of sf2Slots(sf,p).jobs){if(!names.has(fkey(j.f)))continue;const b=await j.file.arrayBuffer(),h=await shaOf(b);if(want.has(h)){await put(h,b);say(got())}}}}catch(e){if(full)throw e}}
 }catch(e){console.warn(e);if(full)toast('This browser has no storage left for more samples.')}
 for(const id of [...other.keys()])if(!want.has(id))other.delete(id);
 /* 5. right name, other contents */
 if(other.size&&!full&&!quiet&&!stop()){const l=[...other],nm=l.slice(0,4).map(([,[f]])=>f.name).join(', ')+(l.length>4?` and ${l.length-4} more`:'');
  if(await choice('SAME NAME, OTHER SOUND',`${l.length==1?'One file has':l.length+' files have'} the right name but ${l.length==1?'is':'are'} not the same recording as in the preset, perhaps another version or quality:\n${nm}\n\nUse ${l.length==1?'it':'them'} anyway?`,['USE '+(l.length==1?'IT':'THEM'),'LEAVE OUT'])==0){const to=new Map();
   try{for(const [id,[f,h]] of l){const b=await (await f.file()).arrayBuffer();await store.put('samples',{key:h,blob:new Blob([b])});sizeOf.set(h,b.byteLength);to.set(id,h);want.delete(id)}}catch(e){console.warn(e);toast('This browser has no storage left for more samples.')}await gapSwap(to)}}
 g.l=g.l.filter(x=>want.has(x.id));const n=n0-want.size;g.busy='';if(!quiet||n)g.note=n?`${pl(n,'sample')} found in ${from?`"${from}"`:pl(files.length,'file')}.${want.size?` ${want.size} still missing.`:''}`:`Nothing found in ${from?`"${from}"`:pl(files.length,'file')}. Try another folder.`;
 if(TABLET&&want.size&&!quiet)g.note=`${pl(files.length,'file')} arrived from the iPad, ${pl(n,'sample')} found. ${want.size} still missing: tap CHOOSE FILES again for the rest. What was found is kept.`;/* the iPad's window sometimes hands over fewer files than were ticked: 42 or only 1 of 43 (tried 2026-12-29) */
 g.parts=g.l.length?g.parts.filter(p=>p.got.size<p.n):[];if(!stop())gapWin();if(n){await ensure();preload();if(open)voice()}if(filesOpen){filesSig='';filesWin()}}
/* other samples in place of the old ones: in every preset that uses them and on the screen */
async function gapSwap(to){if(!to.size)return;const sw=l=>{for(const c of l)for(const s of c.slots)if(s&&to.has(s.id))s.id=to.get(s.id)},same0=!changed();
 for(const k of [...kits]){if(![...to.keys()].some(i=>k.data.includes(`"id":"${i}"`)))continue;const n={...k,data:k.data.replace(/"id":"([\w-]+)"/g,(m,i)=>to.has(i)?`"id":"${to.get(i)}"`:m)};await store.put('kits',n).catch(()=>{});kits[kits.indexOf(k)]=n;bases.delete(k.key)}
 for(const l of ['drum','inst'])sw(st[l]);if(same0)now=shot();all();commit()}
const gapFiles=(l,from)=>{const g=gap;if(!g||!l.length)return;host.wake();gapSearch(g,l,from).catch(e=>{console.warn(e);g.busy='';g.note='These files could not be read.';gapWin()})};
const asEntry=f=>({name:f.name,path:f.webkitRelativePath||f.path||f.name,file:async()=>f});
$('#gapdir').addEventListener('change',e=>{const l=[...e.target.files];gapFiles(l.map(asEntry),(l[0]?.webkitRelativePath||'').split('/')[0])});
$('#gapfiles').addEventListener('change',e=>gapFiles([...e.target.files].map(asEntry),''));
$('#gaps').addEventListener('click',e=>{const g=s=>e.target.closest(s);
 if(g('[data-gpx]'))close();
 else if(g('[data-gpf]')){const f=$('#gapfiles');f.value='';f.click()}
 else if(g('[data-gpd]')){const old=()=>{const f=$('#gapdir');f.value='';f.click()},me=gap;if(!lib.can())old();else lib.pickDir().then(async r=>{if(gap!=me)return;me.busy=`Looking in "${r.name}"…`;gapWin();gapFiles(await lib.files(r),r.name)},e=>{if(e.name!='AbortError'){console.warn(e);old()}})}});
