/* ---- missing samples (version 28), as in a DAW: a list of what is missing, a folder is chosen, what is found is linked again, the rest stays on the list for the next folder ----
   A sample is known by its id, the SHA-1 of the file, so the right one is recognised for certain, even under another name. In this order:
   preset and backup files (they hold samples), a file of the same name, any sound file of the same size, a SoundFont with the same instrument.
   A file with the right name but other contents is used only after a question; it gets its own id, and the presets are changed to it.
   The SFZ file itself is not needed: everything it says is in the preset */
let reads=0;/* how many files were read in the last search, for the tests */
let gap=null;/* {ks: the kits it is about, or null for what is on screen, l: the list, first: how many at the start, busy, note, parts} */
const sizeHint=new Map(),shaOf=async b=>[...new Uint8Array(await crypto.subtle.digest('SHA-1',b))].map(x=>x.toString(16).padStart(2,'0')).join(''),isSha=id=>/^[0-9a-f]{40}$/.test(id),fkey=n=>String(n).normalize('NFC').toLowerCase();
/* every slot whose sample is nowhere: {id, f, c: strip, k: name of the kit} */
async function gapList(ks){const have=new Set(await smpKeys()),o=[],seen=new Set();
 for(const [k,l] of ks?ks.map(k=>[k.name,back(k.data).strips]):[[null,[...st[lay],...st[lay=='drum'?'inst':'drum']]]])for(const c of l)for(const s of c.slots)if(s?.id&&s.id[1]!=':'&&!have.has(s.id)&&!(ks?false:meta.has(s.id))){const q=k+c.uid+s.id;if(!seen.has(q)){seen.add(q);o.push({id:s.id,f:s.f,c,k})}}
 return o}
/* On an iPad only files can be chosen, many at once: MIDIWeb lets one pick a folder but gives the page nothing (tried 2026-12-29) */
/* a preset saved as several files, and not all of them were opened: which ones are lacking */
const lack=p=>{const l=span(1,p.n).filter(i=>!p.got.has(i));return `This was saved as ${p.n} files. ${l.length==1?'File':'Files'} ${l.length>1?l.slice(0,-1).join(', ')+' and '+l.at(-1):l[0]} ${l.length==1?'was':'were'} not opened.`};
const gapIds=l=>new Set(l.map(x=>x.id)).size;
/* opens the window if something is missing. Gives the number of samples */
/* samples that are only played, not copied, are missing after every start. The folders the app may still look into are tried in silence; the window opens only when that is not enough,
   at the start, or else a line at the bottom says so */
async function seekAgain(first){if(gap&&!(gap.hide&&gap.pause))return;const n=await openGaps(null,[],first?'sign':'quiet'),g=gap;if(!n||!g)return;await g.seek;if(gap!=g)return;if(!g.hide)return;if(!g.l.length){gap=null;gapWin();toast('');return}
 if(first){g.hide=false;gapWin();return}const k=gapIds(g.l);gap=null;gapWin();toast(`${pl(k,'sample')} to find. `,'FIND',()=>openGaps())}
async function openGaps(ks=null,parts=[],hide=false){const l=await gapList(ks);if(!l.length){/* a file opened meanwhile may have brought what the window lists */if(gap?.l.length){const have=new Set(await smpKeys());gap.l=gap.l.filter(x=>!have.has(x.id));gapWin()}return 0}const more=parts.filter(p=>p.got.size<p.n);
 gapEnd();const g=gap={ks:ks&&ks.map(k=>k.key),l,first:gapIds(l),busy:'',note:'',parts:more,hide:!!hide,sign:hide=='sign',lock:'',run:0,pause:null,t0:0,dirs:new Map()};gapWin();
 /* folders the app may look into already are tried without asking */
 g.seek=!lib.roots.length?null:(async()=>{for(const r of [...lib.roots]){if(gap!=g||g.run||!g.l.length)return;if(!await lib.allowed(r)){g.lock||=r.name;continue}try{gapBusy(g,`Looking in "${r.name}"…`);await gapSearch(g,await lib.files(r,gapWait(g)),r.name,true)}catch(e){if(!e.off)console.warn(e)}}})().finally(()=>{if(gap==g&&!g.run){g.busy='';gapWin()}});
 return g.first}
/* The search takes a break after 30 seconds in which it found nothing new, and shows what is still missing (version 30). KEEP LOOKING goes on from there; nothing that was found is lost, and it plays already.
   g.pause: the break, g.run: goes up when another folder is chosen, which ends a search that is still under way */
let REST=30000;
const gapBusy=(g,t)=>{if(!g.busy)g.t0=performance.now();g.busy=t;if(gap==g)gapWin()},
 gapEnd=()=>{const g=gap;gap=null;g?.pause?.go()},
 gapTake=g=>{g.run++;const q=g.pause;g.pause=null;g.busy='';q?.go();return g.run},
 gapWait=g=>{const me=g.run;return async()=>{while(g.pause&&gap==g&&g.run==me)await g.pause.p;if(gap!=g||g.run!=me)throw Object.assign(Error('stopped'),{off:1})}};
function gapPause(g,mine){if(gap!=g||g.pause||!g.busy||!g.l.length)return;let go;const p=new Promise(r=>go=r);g.pause={p,go,mine};const quiet=g.hide&&!g.sign&&!mine;if(!quiet)g.hide=false;gapWin();
 if(quiet)toast(`${pl(gapIds(g.l),'sample')} still to find. `,'FIND',()=>{if(gap==g){g.hide=false;gapWin()}else openGaps()});else if(g.told)toast('');
 gapFolds(g).then(()=>ensure(true)).catch(e=>console.warn(e))}
function gapGo(g){const q=g?.pause;if(!q)return;g.pause=null;g.t0=performance.now();gapWin();q.go()}
setInterval(()=>{const g=gap;if(!g?.busy||g.pause)return;const t=performance.now();if(!$('#qask').hidden)g.t0=t;else if(t-g.t0>REST)gapPause(g);
 /* no window and no sign: a line at the bottom, once it takes longer than a moment */
 else if(g.hide&&!g.sign&&t-g.t0>1500&&!g.told){g.told=true;gapWin()}},Math.min(500,REST));
/* the presets that use a sample learn the name of the folder it was found in, so that the next search looks there first. Only that one entry of a preset changes */
async function gapFolds(g){const d=new Map(g.dirs);g.dirs.clear();if(!d.size)return;const add=l=>{let any=false;for(const c of l){const n=[...new Set((c.slots||[]).map(s=>s?.id&&d.get(s.id)).filter(Boolean))],old=(c.fold||[]).map(x=>x.n);if(!n.length||n.every(x=>old.includes(x)))continue;c.fold=[...n,...old.filter(x=>!n.includes(x))].slice(0,12).map(n=>({n}));any=true}return any};
 const same0=!changed();for(const k of [...kits]){if(![...d.keys()].some(i=>k.data.includes(i)))continue;const o=JSON.parse(k.data);if(!add(o.strips))continue;const n={...k,data:JSON.stringify(o)};await store.put('kits',n).catch(()=>{});const i=kits.indexOf(k);if(i<0)continue;kits[i]=n;bases.delete(k.key)}
 let any=false;for(const l of ['drum','inst'])any=add(st[l])||any;if(any){if(same0)now=shot();commit();autosave()}}
function gapWin(){const w=$('#gaps'),g=gap,sg=$('#seek'),dots=!!g&&g.hide&&g.sign&&!!g.busy&&!g.pause;w.hidden=!g||g.hide;sg.hidden=!dots;if(dots){const k=g.first-gapIds(g.l);$('#seekn').textContent=`${k} of ${g.first} found`;$('#seekb').style.width=k/g.first*100+'%'}
 else if(g?.hide&&g.told&&g.busy&&!g.pause)toast(`Looking for samples… ${g.first-gapIds(g.l)} of ${g.first} found.`,'STOP LOOKING',()=>gapPause(g,true));
 if(w.hidden){w._h='';return}const n=gapIds(g.l),wait=g.busy&&!g.pause,by=new Map(),one=g.ks&&g.ks.length==1?g.ks[0].split('|').slice(1).join('|'):'';
 for(const x of g.l){const k=(x.k||'')+'|'+x.c.uid;by.has(k)?by.get(k).l.push(x):by.set(k,{x,l:[x]})}
 const src=c=>{const l=(c.fold||[]).map(x=>x.n).filter(n=>n!=c.src);return [c.src,l.length?`folder ${l.slice(0,3).join(', ')}${l.length>3?' …':''}`:''].filter(Boolean).map(esc).join(' · ')},h=`<div class="ph"><span class="t" id="gptitle">${n?'MISSING SAMPLES'+(n<g.first?` · ${g.first-n} OF ${g.first} FOUND`:''):'ALL SAMPLES FOUND'}</span><button class="x" aria-label="Close">✕</button></div>
 ${n?`<p>${pl(n,'sample')} ${one?`of "${esc(one)}" `:''}${n==1?'is':'are'} not in the app. ${TABLET?`Tap CHOOSE FILES, go into the folder ${n==1?'it is':'they are'} in, on this iPad or on a drive, and select all the files there. Files that are not needed do no harm.`:`Choose the folder ${n==1?'it is':'they are'} in, on this computer or on a drive; the folders inside it are searched too.`} What is not found stays on this list, so you can look in another place.${g.parts.length?` <b>${g.parts.map(lack).join(' ')} Choose ${g.parts.length==1&&g.parts[0].n-g.parts[0].got.size==1?'it':'them'} with CHOOSE FILES.</b>`:''}</p>
 <div class="gl">${[...by.values()].map(({x,l})=>`<div class="gh"><b>${esc(x.c.n)}</b>${x.k&&!one?`<i>${esc(x.k)}</i>`:''}<span>${src(x.c)}</span><em>${l.length} missing</em></div><div class="gf">${l.slice(0,300).map(y=>`<span title="${esc(y.f)}">${esc(y.f)}</span>`).join('')}${l.length>300?`<span>and ${l.length-300} more</span>`:''}</div>`).join('')}</div>`:`<p class="gok">✓ ${g.first==1?'The sample is':`All ${g.first} samples are`} linked again${copyOn?' and kept in the app':''}.</p>`}
 ${n&&g.lock?`<div class="glock"><button class="btn on" data-gpa${wait?' disabled':''}>OPEN "${esc(g.lock)}"</button><span>The folder you used last. The browser asks once if SoundCrate may look into it.</span></div>`:''}
 <div class="gsr"><div class="gs"></div>${!n?'':wait?'<button class="btn" data-gph>STOP LOOKING</button>':g.pause?'<button class="btn on" data-gpk>KEEP LOOKING</button>':''}</div>
 <div class="surebtns${TABLET?'':' g3'}">${n?`<button class="btn" data-gpx>LATER</button><button class="btn${TABLET&&!g.pause?' on':''}" data-gpf${wait?' disabled':''}>CHOOSE FILES</button>${TABLET?'':`<button class="btn${g.pause?'':' on'}" data-gpd${wait?' disabled':''}>CHOOSE FOLDER</button>`}`:`<span></span>${TABLET?'':'<span></span>'}<button class="btn on" data-gpx>DONE</button>`}</div>`;
 const say=wait?g.busy:g.pause?`${g.pause.mine?'Stopped looking':'Nothing new was found for 30 seconds'}: ${g.first-n} of ${g.first} found. What was found is kept.`:g.note;
 if(w._h==h){w.querySelector('.gs').textContent=say;return}const y=w.querySelector('.gl')?.scrollTop||0;w.innerHTML=w._h=h;w.querySelector('.gs').textContent=say;const q=w.querySelector('.gl');if(q)q.scrollTop=y}
/* looks through files [{name, path, file()}] */
async function gapSearch(g,files,from,quiet){
 const want=new Map();for(const x of g.l){const q=want.get(x.id)||{names:new Set(),sf:new Set(),fold:new Set(),size:sizeHint.get(x.id)};q.names.add(fkey(x.f));for(const y of x.c.fold||[])q.fold.add(fkey(y.n));if(x.c.src)q.fold.add(fkey(x.c.src));if(/^SF2 · /.test(x.c.src||''))q.sf.add(x.c.src);want.set(x.id,q)}
 const n0=want.size,me=g.run,stop=()=>gap!=g||g.run!=me,rest=async()=>{while(g.pause&&!stop())await g.pause.p},other=new Map(),cache=new Map();let full=false;reads=0;
 const say=t=>{if(!stop())gapBusy(g,t)},hit1=(id,f)=>{g.l=g.l.filter(x=>x.id!=id);g.t0=performance.now();const d=f?.path?.split('/').slice(0,-1).pop();if(d)g.dirs.set(id,d.slice(0,120))},put=async(id,buf,src,f)=>{try{await smpPut(id,new Blob([buf]),src)}catch(e){full=true;throw e}sizeOf.set(id,buf.byteLength);want.delete(id);hit1(id,f)};
 say(`Looking through ${pl(files.length,'file')}${from?` in "${from}"`:''}…`);await new Promise(r=>setTimeout(r));
 /* nothing is copied without a yes. A search that starts by itself never asks: then the samples are only played */
 if(!quiet)await askCopy();else copyOn=io.copy=='yes';if(stop())return;
 const got=()=>`Looking… ${n0-want.size} of ${n0} found`;
 try{
 /* 1. preset and backup files */
 for(const f of files.filter(isPack)){await rest();if(!want.size||stop())break;try{const p=await readPack(await f.file()),q=p.part&&g.parts.find(q=>q.set==p.set),l=p.samples.filter(s=>want.has(s.id));if(q)q.got.add(p.part[0]);if(l.length){await takeSamples({...p,samples:l});for(const s of l){sizeOf.set(s.id,s.blob.size);want.delete(s.id);hit1(s.id)}}}catch(e){if(e.message=='full'){full=true;throw e}}}
 /* 2. the same name. Of several, those in a folder of the name that the preset remembers come first, then those in a folder where something was found already:
    five pianos with the same file names would otherwise all be read */
 const by=new Map();for(const f of files){const k=fkey(f.name);by.has(k)?by.get(k).push(f):by.set(k,[f])}
 const read=async f=>{const src=await f.file(),b=await src.arrayBuffer();reads++;return {b,src,h:await shaOf(b)}},good=new Map(),dirOf2=f=>f.path.split('/').slice(0,-1).join('/'),hit=f=>{const d=dirOf2(f);good.set(d,(good.get(d)||0)+1)};
 const rank=(f,q)=>{const d=fkey(dirOf2(f)).split('/');return (q.fold.has(d.at(-1))?4:d.some(x=>q.fold.has(x))?2:0)+(good.has(dirOf2(f))?1:0)};
 await pool([...want],async([id,q])=>{if(stop())return;for(const f of [...q.names].flatMap(n=>by.get(n)||[]).map(f=>[rank(f,q),f]).sort((a,b)=>b[0]-a[0]).map(x=>x[1])){await rest();if(!want.has(id)||stop())return;let x;try{x=await read(f)}catch{continue}
   if(x.h==id||!isSha(id)){hit(f);await put(id,x.b,x.src,f);say(got());return}/* it may still be one of the others: names like C3.wav come more than once */if(want.has(x.h)){hit(f);await put(x.h,x.b,x.src,f);say(got())}else if(!other.has(id))other.set(id,[f,x.h])}},3);
 /* 3. another name, the same size and contents */
 const sizes=new Map();for(const [id,q] of want)if(q.size&&isSha(id))sizes.set(q.size,1);
 if(sizes.size&&!stop())await pool(files.filter(f=>AUD.test(f.name)),async f=>{await rest();if(!want.size||stop())return;try{const x=await f.file();if(!sizes.has(x.size))return;const b=await x.arrayBuffer(),h=await shaOf(b);if(want.has(h)){await put(h,b,x,f);say(got())}}catch(e){if(full)throw e}},4);
 /* 4. SoundFonts: the instrument of that name, its samples made again */
 if([...want.values()].some(q=>q.sf.size))for(const f of files.filter(f=>/\.sf[23]$/i.test(f.name))){await rest();if(!want.size||stop())break;try{const sf=await openSf2(await f.file());
   for(const p of sf.presets){if(stop()||![...want.values()].some(q=>[...q.sf].some(s=>s=='SF2 · '+p.name||s.startsWith(`SF2 · ${p.name} (`))))continue;const names=new Set([...want.values()].flatMap(q=>[...q.names]));
    for(const j of sf2Slots(sf,p).jobs){if(!names.has(fkey(j.f)))continue;await rest();if(stop())break;const b=await j.file.arrayBuffer(),h=await shaOf(b);if(want.has(h)){await put(h,b);say(got())}}}}catch(e){if(full)throw e}}
 }catch(e){console.warn(e);if(full)toast('This browser has no storage left for more samples.')}
 for(const id of [...other.keys()])if(!want.has(id))other.delete(id);
 /* 5. right name, other contents */
 if(other.size&&!full&&!quiet&&!stop()){const l=[...other],nm=l.slice(0,4).map(([,[f]])=>f.name).join(', ')+(l.length>4?` and ${l.length-4} more`:'');
  if(await choice('SAME NAME, OTHER SOUND',`${l.length==1?'One file has':l.length+' files have'} the right name but ${l.length==1?'is':'are'} not the same recording as in the preset, perhaps another version or quality:\n${nm}\n\nUse ${l.length==1?'it':'them'} anyway?`,['USE '+(l.length==1?'IT':'THEM'),'LEAVE OUT'])==0){const to=new Map();
   try{for(const [id,[f,h]] of l){const src=await f.file(),b=await src.arrayBuffer();await smpPut(h,new Blob([b]),src);sizeOf.set(h,b.byteLength);to.set(id,h);want.delete(id);const d=f.path?.split('/').slice(0,-1).pop();if(d)g.dirs.set(h,d.slice(0,120))}}catch(e){console.warn(e);toast('This browser has no storage left for more samples.')}await gapSwap(to)}}
 g.l=g.l.filter(x=>want.has(x.id)||!n0);const n=n0-want.size;
 /* ended because another folder was chosen, or the window was closed: what it found is still used */
 if(stop()){if(n){await gapFolds(g);await ensure(true)}return}
 g.busy='';if(!quiet||n)g.note=n?`${pl(n,'sample')} found in ${from?`"${from}"`:pl(files.length,'file')}.${want.size?` ${want.size} still missing.`:''}`:`Nothing found in ${from?`"${from}"`:pl(files.length,'file')}. Try another folder.`;
 if(TABLET&&want.size&&!quiet)g.note=`${pl(files.length,'file')} arrived from the iPad, ${pl(n,'sample')} found. ${want.size} still missing: tap CHOOSE FILES again for the rest. What was found is kept.`;/* the iPad's window sometimes hands over fewer files than were ticked: 42 or only 1 of 43 (tried 2026-12-29) */
 g.parts=g.l.length?g.parts.filter(p=>p.got.size<p.n):[];if(!stop())gapWin();if(n){await gapFolds(g);await ensure();preload();if(open)voice()}if(filesOpen){filesSig='';filesWin()}copyTold()}
/* other samples in place of the old ones: in every preset that uses them and on the screen */
async function gapSwap(to){if(!to.size)return;const sw=l=>{for(const c of l)for(const s of c.slots)if(s&&to.has(s.id))s.id=to.get(s.id)},same0=!changed();
 for(const k of [...kits]){if(![...to.keys()].some(i=>k.data.includes(`"id":"${i}"`)))continue;const n={...k,data:k.data.replace(/"id":"([\w-]+)"/g,(m,i)=>to.has(i)?`"id":"${to.get(i)}"`:m)};await store.put('kits',n).catch(()=>{});kits[kits.indexOf(k)]=n;bases.delete(k.key)}
 for(const l of ['drum','inst'])sw(st[l]);if(same0)now=shot();all();commit()}
const gapFiles=(l,from,mine)=>{const g=gap;if(!g||!l.length)return;if(!mine)gapTake(g);host.wake();gapSearch(g,l,from).catch(e=>{console.warn(e);g.busy='';g.note='These files could not be read.';gapWin()})};
const asEntry=f=>({name:f.name,path:f.webkitRelativePath||f.path||f.name,file:async()=>f});
$('#gapdir').addEventListener('change',e=>{const l=[...e.target.files];gapFiles(l.map(asEntry),(l[0]?.webkitRelativePath||'').split('/')[0])});
$('#gapfiles').addEventListener('change',e=>gapFiles([...e.target.files].map(asEntry),''));
$('#gaps').addEventListener('click',e=>{const g=s=>e.target.closest(s);
 if(g('[data-gpx]'))close();
 else if(g('[data-gpk]'))gapGo(gap);
 else if(g('[data-gph]')){if(!e.detail)gapPause(gap,true)}
 else if(g('[data-gpa]')){const me=gap;lib.allow().then(async()=>{const run=gapTake(me);for(const r of [...lib.roots]){if(gap!=me||me.run!=run||!me.l.length)return;if(await lib.allowed(r)){me.lock='';gapBusy(me,`Looking in "${r.name}"…`);await gapSearch(me,await lib.files(r,gapWait(me)),r.name)}}}).catch(e=>{if(e.off)return;console.warn(e);if(gap==me){me.busy='';me.note='This folder could not be read. Is the drive connected?';gapWin()}})}
 else if(g('[data-gpf]')){const f=$('#gapfiles');f.value='';f.click()}
 else if(g('[data-gpd]')){const old=()=>{const f=$('#gapdir');f.value='';f.click()},me=gap;if(!lib.can())old();else lib.pickDir().then(async r=>{if(gap!=me)return;gapTake(me);gapBusy(me,`Looking in "${r.name}"…`);let l;try{l=await lib.files(r,gapWait(me))}catch(e){if(e.off)return;throw e}if(l.length)gapFiles(l,r.name,true);else{me.busy='';me.note=`Nothing found in "${r.name}". Try another folder.`;gapWin()}},e=>{if(e.name!='AbortError'){console.warn(e);old()}})}});
/* on the way down: the line above it may be drawn again before the button is let go */
for(const w of ['#gaps','#seek'])$(w).addEventListener('pointerdown',e=>{if(!e.button&&e.target.closest('[data-gph]'))gapPause(gap,true)});
$('#seek').addEventListener('click',e=>{if(!e.detail&&e.target.closest('[data-gph]'))gapPause(gap,true)});
