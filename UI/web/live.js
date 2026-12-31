/* ---- playing live (version 23): LIVE VIEW, set lists, smooth changes from song to song, one TRANSPOSE for everything, PANIC ----
   A song is one preset or kit with its own transpose, tempo and pad key. The lists are kept in the browser (misc / sets), not in the kits.
   st.song is the song that was called up last; as long as its preset is still the one on screen, TRANSPOSE and TEMPO are saved with the song */
const GLIDES=[.2,.5,1,1.5,2,3,4,5,6,8,10,15,20],MINUS='−',plus=v=>v>0?'+'+v:v<0?MINUS+-v:'0',glideT=v=>v<1?v.toFixed(1)+' s':v+' s';
const LI={l:'<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M12.5 4l-6 6 6 6"/></svg>',r:'<svg viewBox="0 0 20 20" aria-hidden="true"><path d="M7.5 4l6 6-6 6"/></svg>'};
const curList=()=>sets.lists.find(l=>l.id==sets.cur)||sets.lists[0],songs=()=>curList().songs,songAt=()=>songs().findIndex(s=>s.id==st.song);
const kitName=s=>s.kit==STD_KIT?'Standard Kit (empty)':s.kit||strips0[s.lay],kitOf=s=>kits.find(k=>k.lay==s.lay&&k.name==s.kit),gone=s=>own(s.kit)&&!kitOf(s);
/* the song that is really on screen: called up from the list, and no other preset picked by hand since then */
const songOn=()=>{const s=songs()[songAt()];return s&&s.lay==lay&&s.kit==(st.kn[lay]||'')?s:null};
let saveSetT;const saveSets=()=>{clearTimeout(saveSetT);saveSetT=setTimeout(()=>store.put('misc',{key:'sets',data:sets}).catch(()=>{if(!saveSets.told){saveSets.told=1;toast('This browser window could not store the set list, so it will be gone after a reload.')}}),300)};
const newSong=o=>({id:uid(),n:'SCENE',lay,kit:'',tr:0,bpm:120,pk:{},...o});
/* where an instrument is in the preset as it was saved: a song's pad keys count from there. -1: it is new and not saved yet */
const savedU=new WeakMap(),uidsOf=k=>{if(!savedU.has(k))savedU.set(k,JSON.parse(k.data).strips.map(c=>c.uid));return savedU.get(k)};
const savedAt=(c,i)=>{const k=kits.find(k=>k.lay=='inst'&&k.name==st.kn.inst);return k?uidsOf(k).indexOf(c.uid):i};
function songKey(c,i,k){const s=songOn(),j=s?savedAt(c,i):-1;if(j<0||s.pk?.[j]===k)return;(s.pk??={})[j]=k;saveSets()}
/* a preset was saved with its instruments in another order: the pad keys of its songs move along */
function rekey(name,old){if(!old)return;const a=uidsOf(old),b=st.inst.map(c=>c.uid),on=songOn();if(a.join()==b.join())return;let n=0;
 for(const s of new Set([...sets.lists.flatMap(l=>l.songs)]))if(s.lay=='inst'&&s.kit==name){const p={};b.forEach((u,i)=>{const j=a.indexOf(u),v=j<0?undefined:s.pk?.[j],c=st.inst[i];if(s==on?v!=null||j<0&&c.pad.on:v!=null)p[i]=s==on?c.pad.last:v});s.pk=p;n++}
 if(n)saveSets()}
function syncSong(){const s=songOn();if(s&&(s.bpm!=st.bpm||s.tr!=st.gt)){s.bpm=st.bpm;s.tr=st.gt;saveSets();if(setOpen)setWin()}}

/* ---- from song to song ---- */
let change=0,lastJump=0;
function goSong(i,pedal){const s=songs()[i];if(!s)return;const t=performance.now();if(pedal&&t-lastJump<180)return;lastJump=t;host.wake();
 if(gone(s)){st.song=s.id;all();commit();toast(`"${s.n}" needs the ${s.lay=='drum'?'kit':'preset'} "${s.kit}", which is not there any more. Nothing was changed.`);return}
 loadKit(s.kit,s)}
const goBy=(d,pedal)=>{const i=songAt();goSong(i<0?(d>0?0:-1):i+d,pedal)};
/* everything that sounds stays with its old strips, effects and level until it has died away. A held pad waits for the new samples, then crosses over */
function smooth(padsOn){const t=++change;host.send({t:'swap',g:fdb(master)});sent.clear();fxSent='';push();
 const go=()=>{if(t!=change)return;host.send({t:'padgo',T:sets.glide});if(padsOn&&lay=='inst'){st.inst.forEach(c=>{if(c.pad.on&&!padKey.has(c.uid)){padKey.set(c.uid,c.pad.last);host.send({t:'pad',id:c.uid,root:c.pad.last,oct:c.pad.oct,T:sets.glide})}});padShow()}};
 const need=usedIds(list());if(need.every(id=>meta.has(id)))go();else ensure().then(async()=>{for(let i=0;i<400&&t==change&&need.some(id=>busy.has(id));i++)await new Promise(r=>setTimeout(r,50));go()});}
function panic(){host.wake();change++;host.send({t:'panic',all:true});padKey.clear();held.clear();$$('.kb .dn').forEach(e=>e.classList.remove('dn'));padShow();const b=$('.ctl .pan');if(b){b.classList.add('hit');setTimeout(()=>b.classList.remove('hit'),200)}}
/* one transpose for all instruments, on top of each strip's own. A pad that sounds moves along */
function setGt(v){v=Math.max(-12,Math.min(12,v));if(v==st.gt)return;st.gt=v;const g=$('.ctl [data-tr0]');if(g){g.classList.toggle('lit',!!v);g.lastChild.textContent=plus(v)}if(lay=='inst')st.inst.forEach((c,i)=>kbShow(i));player();push();if(lay=='inst')st.inst.forEach(c=>{const k=padKey.get(c.uid);if(k!=null)host.send({t:'pad',id:c.uid,root:k,oct:c.pad.oct})})}
const setBpm=v=>{st.bpm=Math.round(Math.max(40,Math.min(240,v)));const q=$('#bpm');if(q)q.textContent=st.bpm;const b=$('.ctl [data-bpm]');if(b)b.textContent=st.bpm;dirty()};
const tapTempo=()=>{const t=performance.now();taps=taps.filter(x=>t-x<2500&&t-(taps.at(-1)||0)<1500).slice(-5).concat(t);if(taps.length>1){setBpm(60000*(taps.length-1)/(t-taps[0]));commit()}};
const lstep=(k,d)=>{if(k=='tr')setGt(st.gt+d);else if(k=='bpm')setBpm(st.bpm+d);else{sets.glide=GLIDES[Math.max(0,Math.min(GLIDES.length-1,GLIDES.findIndex(x=>x>=sets.glide)+d))];saveSets();$$('[data-glide]').forEach(b=>b.textContent=glideT(sets.glide))}};

/* ---- samples of the songs around the current one are loaded ahead, so a change is immediate ---- */
const ROOM=(TABLET?350:1000)*1048576,idsOf=new Map();
const songIds=s=>{const k=kitOf(s),key=s.lay+'|'+s.kit;if(!idsOf.has(key)||idsOf.get(key)[0]!=k)idsOf.set(key,[k,[...new Set(usedIds(k?back(k.data).strips:s.kit==STD_KIT||gone(s)?[]:s.lay=='drum'?electro():fresh().inst))]]);return idsOf.get(key)[1]};
/* next, previous, then further and further away */
const around=()=>{const l=songs(),i=songAt(),o=[];for(let d=1;d<=l.length;d++)for(const j of [i+d,i-d])if(l[j])o.push(l[j]);return o};
/* what stays in memory: the current sounds, the next and the previous song, and more songs as long as there is room */
function keepIds(){const u=new Set(usedIds([...st.drum,...st.inst])),size=()=>[...u].reduce((s,id)=>s+(meta.get(id)?.bytes||0),0);around().forEach((s,n)=>{if(n<2||size()<ROOM)songIds(s).forEach(id=>u.add(id))});return u}
let ahead=0,lastNote=0;
async function preload(){const t=++ahead;await new Promise(r=>setTimeout(r,400));
 for(const [n,s] of around().entries())for(const id of songIds(s)){
  /* reading a sample takes a moment, so it waits for a gap in the playing, but not for ever */
  for(let i=0;i<20&&performance.now()-lastNote<350;i++)await new Promise(r=>setTimeout(r,120));
  if(t!=ahead)return;if(meta.has(id)||busy.has(id))continue;if(n>1&&[...meta.values()].reduce((a,x)=>a+x.bytes,0)>ROOM)return;
  busy.add(id);try{await fetchSample(id)}catch{}busy.delete(id);status();await new Promise(r=>setTimeout(r,15))}}

/* ---- LIVE VIEW: the place where the mixer was, in both layouts ---- */
let liveFx=false,setOpen=false,setLearn=false,listSure=0,lastShown='';
/* a control outside the strips that can be linked: PREVIOUS, NEXT and the master knob */
const lrnAll=()=>mLearn||sLearn=='all',lkCl=id=>lrnAll()?` lk${mSel==id?' pick':''}`:'',lkTag=id=>{if(!lrnAll())return '';const l=links[id];return `<span class="mb${l?'':' none'}">${l?mcName(l)+`<button data-unlink="${id}" aria-label="Remove this link">✕</button>`:mSel==id?'MOVE IT':'LINK'}</span>`};
const stepper=(k,label,val,cls='',tap='')=>`<div class="sb"><button class="lb" data-step="${k}|-1" aria-label="${label} down">${MINUS}</button><div class="v ${cls}"${k=='tr'?' data-tr0 title="Double-click for 0"':''}><small>${label}</small><b ${k=='bpm'?'data-bpm':k=='glide'?'data-glide':''}>${val}</b></div><button class="lb" data-step="${k}|1" aria-label="${label} up">+</button>${tap}</div>`;
const ends2=(s,d)=>{const id=d<0?'s.prev':'s.next',w=d<0?'PREVIOUS SCENE':'NEXT SCENE';return `<div class="nxw${lkCl(id)}" data-mid="${id}"><button class="lb nx${d<0?' pv':''}" data-go="${d}"${s||mLearn?'':' disabled'}>${d<0?LI.l:''}<span><small>${w}</small><b>${s?esc(s.n):'–'}</b><em>${s?(gone(s)?'Preset is missing':esc(kitName(s))):'&nbsp;'}</em></span>${d>0?LI.r:''}</button>${lkTag(id)}</div>`};
const keyBox=(c,i,cls='')=>{const k=padKey.get(c.uid);return `<select class="sm spd pk key${cls}${k!=null?' fast':''}" data-pkm="${i}" aria-label="Key of the pad of ${esc(c.n)}" title="Key of the pad">${PC.map((n,j)=>`<option value="${j}"${j==(k??c.pad.last)?' selected':''}>${n}</option>`).join('')}</select>`};
const hot=(c,i)=>{const s=padKey.has(c.uid);return `<div class="hot">${mc(i+'.pad',`<button class="sm spd pk${s?' fast':c.pad.on?' wait':''}" data-modt="pad" data-c="${i}" aria-pressed="${s}" title="Pad hold on and off. Right-click, or hold your finger on it, for its settings">PAD HOLD</button>`,'bt')}<div class="mc bt k1">${keyBox(c,i)}</div></div>`};
const DP=()=>lay=='drum'?'d':'';
function mixer(){
 const m=$('#mix'),dr=lay=='drum';m.hidden=!mixOpen;$('.wrap').classList.toggle('live',mixOpen);$('.plugin').classList.toggle('mixing',mixOpen);const mb=$('#mixbtn');mb.textContent=mixOpen?'EXIT LIVE':'LIVE VIEW';mb.title=mixOpen?'Back to the strips':'Scenes, faders and everything you need while playing';mb.classList.toggle('on',mixOpen);
 const k=$('#master .mk');if(k){k.parentNode.classList.toggle('learning',lrnAll());k.className='mk'+lkCl('m.fv');k.dataset.mid='m.fv';k.querySelector('.mb')?.remove();k.insertAdjacentHTML('beforeend',lkTag('m.fv'))}
 if(DESK)deskLrn();barLearn();if(!mixOpen){sbar();panelWin();return}
 const l=list(),so=l.some(c=>c.solo),n=Object.keys(links).length,no=host.state().mc!='ok',sx=m.querySelector('.mxs')?.scrollLeft||0,sy=m.querySelector('.sgs')?.scrollTop||0,S=songs(),at=songAt(),on=songOn(),P=DP();m.className='mix lvw'+(liveFx?' fxm':'')+(mLearn?' learning':'');
 m.innerHTML=`<div class="mxh"><span class="t" id="mxtitle">LIVE VIEW</span>${DESK?'':`<button class="learn${mLearn?' armed':''}" data-mlearn>● ${mLearn?'DONE':'MIDI LEARN'}</button>`}${mLearn&&n?`<button class="btn${mClr?' red':''}" data-mclear>${mClr?'REMOVE ALL?':'REMOVE ALL LINKS'}</button>`:''}<span class="mhint">${!mLearn?(n?pl(n,'control')+' linked to MIDI':''):no?'No MIDI controller is connected yet.':mSel?'Now move the knob, fader or button on your controller.':'Click a control here, then move the one on your controller.'}</span><span class="spacer"></span><div class="mode"><button data-lfx="" class="${liveFx?'':'on'}">FADERS</button><button data-lfx="1" class="${liveFx?'on':''}">FX + PAN</button></div></div>
 <div class="slist"><div class="hh"><span class="combo"><select data-setsel aria-label="Set list">${sets.lists.map(x=>`<option value="${x.id}"${x==curList()?' selected':''}>${esc(x.n)}</option>`).join('')}</select></span><button class="btn" data-setopen>EDIT</button></div><div class="sgs">${S.map((s,i)=>`<button class="sg ${i==at?'cur':i==at+1?'nxt':i<at?'dn':''}" data-song="${i}"><i>${i+1}</i><span><b>${esc(s.n)}</b><small>${gone(s)?'Preset is missing':esc(kitName(s))}</small></span></button>`).join('')||'<p class="none">No scenes yet. Add the preset that is on screen, or press EDIT to build your list.</p>'}${S.length?'':'<button class="addl" data-addsong>+ ADD THIS SOUND</button>'}</div></div>
 <div class="stage">${ends2(S[at-1],-1)}<div class="now">${on?`<span class="no">${at+1}</span>`:''}<span><b>${esc(on?on.n:!own(st.kn[lay])&&changed()?(dr?'Unsaved kit':'Unsaved preset'):kitName({lay,kit:st.kn[lay]||''}))}</b><em>${on?(dr?'Kit: ':'Preset: ')+esc(kitName(on)):'Not from the set list'}</em></span><span class="chg"></span></div>${ends2(S[at+1],1)}</div>
 <div class="ctl"><div class="cb${dr?' dis':''}">${stepper('tr','TRANSPOSE',dr?'–':plus(st.gt),!dr&&st.gt?'lit':'')}</div><div class="cb">${stepper('bpm','TEMPO',st.bpm,'','<button class="lb t" data-ltap>TAP</button>')}</div><div class="cb">${stepper('glide','PAD GLIDE',glideT(sets.glide))}</div><button class="lb pan" data-panic title="Stops every sound at once">PANIC</button></div>
 <div class="mxs${dr?' dr':''}">${l.map((c,i)=>`<div class="mx${(so?!c.solo:c.mute)?' off':''}${colCl(c)}" style="${colOf(c)}"><button class="grip" data-grip="${i}" aria-label="Move ${esc(c.n)}: drag, or use the left and right arrow keys" title="Drag to move this ${dr?'channel':'instrument'}"><i></i></button><div class="ident" data-hit="${i}" title="Click to play"><span class="led"></span><span class="no">${i+1}</span>${icons[c.i]}<div class="nm" title="${esc(c.n)}">${esc(nmOf(c))}</div>${DESK?PEN(c,i):''}</div>${dr?'':hot(c,i)}
  ${liveFx?`<div class="kks">${['f1','f2','f3','pan'].map(k=>mc(P+i+'.'+k,ck(c,i,k),'kk')).join('')}</div>`:mc(P+i+'.fv',fader(c.fv,i),'mf')}
  <div class="row2">${['mute','solo'].map(k=>mc(P+i+'.'+k,mbtn(c,i,k),'ms')).join('')}</div></div>`).join('')}</div>`;
 m.querySelector('.mxs').scrollLeft=sx;const g=m.querySelector('.sgs');g.scrollTop=sy;
 /* the current song comes into view when it changes, together with the one after it */
 const key=sets.cur+st.song;if(key!=lastShown){lastShown=key;const e=g.children[at],e2=g.children[at+1]||e;if(e&&e.offsetTop!=null){const top=e.offsetTop-g.offsetTop,bot=e2.offsetTop+e2.offsetHeight-g.offsetTop;if(top<g.scrollTop)g.scrollTop=top;else if(bot>g.scrollTop+g.clientHeight)g.scrollTop=bot-g.clientHeight}}
 /* long names get a little smaller so that they fit */
 for(const e of m.querySelectorAll('.mx .nm'))if(e.scrollWidth>e.clientWidth)e.style.fontSize=Math.max(7.6,10.3*(e.clientWidth-1)/e.scrollWidth)+'px';
 sbar();liveSign();panelWin();if(now)histBtns()}
/* the sound on screen is no longer what was saved: said in the song row in place of the preset's name, with a SAVE beside it (version 24) */
function liveSign(){const e=mixOpen&&$('#mix .now .chg'),c=!!e&&changed();if(!e||!!e.firstChild==c)return;e.parentNode.classList.toggle('dif',c);e.innerHTML=c?'<i>changed, not saved</i><button class="btn" data-nowsave>SAVE</button>':''}
/* a sound that came with the app cannot be written over: it gets a name first, and the song that is on then uses the new one */
function nowSave(){const k=st.kn[lay],s=songOn();if(own(k)){saveKit(k);return}
 ask(s?()=>{s.kit=st.kn[lay];if(lay=='inst'){const p={};st.inst.forEach((c,i)=>{if(c.pad.on||s.pk?.[i]!=null)p[i]=c.pad.last});s.pk=p}saveSets();commit();liveBack();preload();toast(`Saved "${s.kit}". Scene ${songAt()+1} uses it from now on.`)}:null)}
const liveBack=()=>{if(mixOpen)mixer();if(setOpen)setWin()};

/* ---- the set list window ---- */
const kitOpts=s=>{const o=(l,k)=>`<option value="${esc(l+'|'+k)}"${s.lay==l&&s.kit==k?' selected':''}>${esc(kitName({lay:l,kit:k}))}</option>`,mine=l=>kits.filter(k=>k.lay==l).map(k=>k.name).sort((a,b)=>a.localeCompare(b)).map(k=>o(l,k)).join('');
 return (gone(s)?`<option value="" selected>Missing: ${esc(s.kit)}</option>`:'')+`<optgroup label="PRESETS">${mine('inst')}${o('inst','')}</optgroup><optgroup label="KITS">${mine('drum')}${o('drum','')}${o('drum',STD_KIT)}</optgroup>`};
const pedal=(id,t)=>{const l=links[id],on=setLearn&&mSel==id;return `<div class="ped"><button class="learn${on?' armed':''}" data-pedal="${id}">${on?'PRESS THE PEDAL':'SET '+t}</button><span class="pl">${l?`${mcName(l)}<button data-unpedal="${id}" aria-label="Remove this link" title="Remove this link">✕</button>`:'not set'}</span></div>`};
function setWin(){const w=$('#setl');w.hidden=!setOpen;if(!setOpen)return;const S=songs(),at=songAt(),sy=w.querySelector('.rows')?.scrollTop||0,cl=curList(),now=songOn();
 w.innerHTML=`<div class="ph hd"><span class="t" id="setltitle">SET LIST</span><span class="combo"><select data-setsel aria-label="Set list">${sets.lists.map(x=>`<option value="${x.id}"${x==cl?' selected':''}>${esc(x.n)}</option>`).join('')}</select></span><button class="btn" data-lnew>NEW</button><button class="btn" data-lcopy>COPY</button><button class="btn" data-lren>RENAME</button><button class="btn${listSure?' red':''}" data-ldel>${listSure?'DELETE?':'DELETE'}</button><button class="x" aria-label="Close">✕</button></div>
 <p class="why">A preset is the whole stack of instruments on the screen. A scene is one preset or kit with its own name, transpose and tempo.</p>
 <div class="sh"><span></span><span></span><span>SCENE</span><span>PRESET OR KIT</span><span>TRANSPOSE</span><span>TEMPO</span><span></span></div>
 <div class="rows">${S.map((s,i)=>`<div class="sr ${i==at?'cur':i==at+1?'nxt':''}" data-sr="${i}"><button class="g" data-sgrip="${i}" aria-label="Move ${esc(s.n)}: drag, or use the up and down arrow keys" title="Drag to move this scene">⠿</button><span class="n">${i+1}</span><span class="nw"><input type="text" data-sn="${i}" maxlength="40" autocomplete="off" spellcheck="false" aria-label="Name of scene ${i+1}" value="${esc(s.n)}">${i==at?`<span class="tag">${now?'PLAYING':'LAST'}</span>`:i==at+1?'<span class="tag">NEXT</span>':''}</span><span class="combo${gone(s)?' miss':''}"><select data-sk="${i}" aria-label="Preset or kit of ${esc(s.n)}">${kitOpts(s)}</select></span>${s.lay=='drum'?'<span class="q" title="Drums are not transposed">–</span>':`<select class="q${s.tr?' lit':''}" data-str="${i}" aria-label="Transpose of ${esc(s.n)}">${span(-12,12).reverse().map(v=>`<option value="${v}"${v==s.tr?' selected':''}>${plus(v)}</option>`).join('')}</select>`}<input class="q" type="text" inputmode="numeric" maxlength="3" data-sbpm="${i}" autocomplete="off" aria-label="Tempo of ${esc(s.n)}" value="${s.bpm}"><button class="z" data-sdel="${i}" aria-label="Remove ${esc(s.n)}" title="Remove this scene from the list. The preset stays">✕</button></div>`).join('')}</div>
 <button class="addl" data-addsong>+ ADD SCENE</button>
 <div class="ft"><div class="fb"><div class="c"><span class="lbl">SMOOTH CHANGE</span><p>Held notes and echoes ring out. A held pad glides into the next scene.</p></div>${stepper('glide','PAD GLIDE',glideT(sets.glide))}</div><div class="fb"><div class="c"><span class="lbl">FOOT PEDAL</span><p>${setLearn?(host.state().mc!='ok'?'No MIDI pedal is connected yet.':'Press the pedal now.'):'Press SET, then the pedal.'}</p></div>${pedal('s.prev','PREVIOUS')}${pedal('s.next','NEXT')}</div></div>`;
 w.querySelector('.rows').scrollTop=sy}
const openSets=()=>{setOpen=true;mLearn=setLearn=false;mSel=null;liveBack()};
/* the sound on screen becomes a song. fromSave: straight after SAVE */
function addSong(fromSave){const k=st.kn[lay]||'',nm=own(k)?k:kitName({lay,kit:k}).replace(/ \(.*/,''),s=newSong({n:nm,lay,kit:k,bpm:st.bpm,tr:lay=='inst'?st.gt:0});
 if(lay=='inst')st.inst.forEach((c,i)=>{const j=savedAt(c,i);if(c.pad.on&&j>=0)s.pk[j]=c.pad.last});songs().push(s);if(songAt()<0||fromSave)st.song=s.id;saveSets();liveBack();commit();preload();
 if(fromSave)toast(`Added to "${curList().n}" as scene ${songs().length}.`);
 else if(setOpen){$('#setl .rows').scrollTop=1e5;const e=$(`#setl [data-sn="${songs().length-1}"]`);e.focus();e.select()}}
function delSong(i){const l=curList(),s=l.songs[i];l.songs.splice(i,1);saveSets();liveBack();toast(`"${s.n}" was removed from the list.`,'UNDO',()=>{l.songs.splice(i,0,s);saveSets();liveBack()})}
function moveSong(i,j){const S=songs();if(j<0||j>=S.length||i==j)return;const [x]=S.splice(i,1);S.splice(j,0,x);saveSets();liveBack();preload()}
function useList(id){sets.cur=id;listSure=0;saveSets();liveBack();preload()}
const freeName=n=>{let k=n,i=2;while(sets.lists.some(l=>l.n==k))k=n+' '+i++;return k};
$('.plugin').addEventListener('click',e=>{const g=s=>e.target.closest(s);let t;
 if(g('[data-nowsave]')){nowSave();return}
 if(t=g('[data-go]'))goBy(+t.dataset.go);
 else if(t=g('[data-song]'))goSong(+t.dataset.song);
 else if(g('[data-setopen]'))openSets();
 else if(t=g('[data-lfx]')){liveFx=!!t.dataset.lfx;mixer()}
 else if(g('[data-ltap]'))tapTempo();
 else if(t=g('[data-step]')){if(!e.detail){const [k,d]=t.dataset.step.split('|');lstep(k,+d);if(k=='tr')$(`.ctl [data-step="${k}|${d}"]`)?.focus()}}
 /* a sound that is not saved anywhere yet is saved first, so that the song can find it again */
 else if(g('[data-addsong]')){if(!setOpen&&changed())ask(()=>addSong(true));else addSong()}
 else if(t=g('[data-sdel]'))delSong(+t.dataset.sdel);
 else if(g('[data-lnew]'))askName('NEW SET LIST',freeName('Set list'),'CREATE',n=>{const l={id:uid(),n:freeName(n),songs:[]};sets.lists.push(l);useList(l.id)});
 else if(g('[data-lcopy]')){const c=curList(),l={id:uid(),n:freeName(c.n+' copy'),songs:c.songs.map(s=>({...structuredClone(s),id:uid()}))},at=songAt();sets.lists.push(l);if(at>=0)st.song=l.songs[at].id;useList(l.id);toast(`Copied to "${l.n}".`)}
 else if(g('[data-lren]')){const l=curList();askName('RENAME SET LIST',l.n,'RENAME',n=>{l.n=n==l.n?n:freeName(n);saveSets();liveBack()})}
 else if(g('[data-ldel]')){clearTimeout(listSure);if(!listSure){listSure=setTimeout(()=>{listSure=0;if(setOpen)setWin()},3000);setWin();return}listSure=0;const l=curList(),i=sets.lists.indexOf(l);sets.lists.splice(i,1);if(!sets.lists.length)sets.lists.push({id:uid(),n:'My set list',songs:[]});useList((sets.lists[i]||sets.lists.at(-1)).id);toast(`Deleted "${l.n}". The presets stay.`,'UNDO',()=>{sets.lists.splice(i,0,l);useList(l.id)})}
 else if(t=g('[data-pedal]')){const id=t.dataset.pedal;if(setLearn&&mSel==id){setLearn=false;mSel=null}else{setLearn=true;mSel=id;host.wake()}setWin()}
 else if(t=g('[data-unpedal]')){delete links[t.dataset.unpedal];saveLinks();liveBack()}});
/* + and - go on while they are held; PANIC works on the way down, not on the way up */
$('.plugin').addEventListener('pointerdown',e=>{if(e.button)return;if(e.target.closest('[data-panic]')){panic();return}const b=e.target.closest('[data-step]');if(!b||mLearn)return;const [k,d]=b.dataset.step.split('|');let n=0,T;const go=()=>{lstep(k,+d);T=setTimeout(go,n++?k=='bpm'?70:220:420)},up=()=>{clearTimeout(T);for(const x of ['pointerup','pointercancel','blur'])removeEventListener(x,up)};go();for(const x of ['pointerup','pointercancel','blur'])addEventListener(x,up)});
$('.plugin').addEventListener('keydown',e=>{if((e.key=='Enter'||e.key==' ')&&e.target.closest?.('[data-panic]')){e.preventDefault();panic()}});
$('.plugin').addEventListener('dblclick',e=>{if(e.target.closest('[data-tr0]')&&lay=='inst'){setGt(0);commit()}});
$('.plugin').addEventListener('change',e=>{const d=e.target.dataset,S=songs();if(d.setsel!=null)useList(e.target.value);
 else if(d.sk!=null){const s=S[d.sk],[l,...r]=e.target.value.split('|'),same=s.n==kitName(s).replace(/ \(.*/,'');if(!l)return;s.lay=l;s.kit=r.join('|');if(l=='drum')s.tr=0;const k=kitOf(s);if(k){const b=back(k.data).bpm;if(b)s.bpm=b}if(same)s.n=kitName(s).replace(/ \(.*/,'');saveSets();liveBack();preload()}
 else if(d.str!=null){const s=S[d.str];s.tr=+e.target.value;if(songOn()==s)setGt(s.tr);saveSets();liveBack()}
 else if(d.sbpm!=null){const s=S[d.sbpm],v=parseInt(e.target.value);if(!isNaN(v)){s.bpm=Math.max(40,Math.min(240,v));if(songOn()==s)setBpm(s.bpm)}saveSets();liveBack()}
 else if(d.sn!=null){const s=S[d.sn];s.n=e.target.value.trim()||kitName(s).replace(/ \(.*/,'');e.target.value=s.n;saveSets();if(mixOpen)mixer()}});
$('.plugin').addEventListener('keydown',e=>{const t=e.target,g=t.closest?.('[data-sgrip]'),d={ArrowUp:-1,ArrowDown:1}[e.key];if(g&&d){e.preventDefault();const i=+g.dataset.sgrip,j=Math.max(0,Math.min(songs().length-1,i+d));moveSong(i,j);$(`[data-sgrip="${j}"]`).focus()}else if(e.key=='Enter'&&t.closest?.('#setl input'))t.blur()});
/* a song follows the finger while the others make room; the list changes when it is let go */
$('#setl').addEventListener('pointerdown',e=>{const g=e.target.closest('[data-sgrip]');if(!g||e.button)return;const box=$('#setl .rows'),els=[...box.children],i=+g.dataset.sgrip,me=els[i],h=me.offsetHeight+5,z=me.getBoundingClientRect().height/me.offsetHeight,s0=box.scrollTop;let j=i,py=e.clientY,on=true;me.classList.add('moving');
 const draw=()=>{const d=Math.max(-i*h,Math.min((els.length-1-i)*h,(py-e.clientY)/z+box.scrollTop-s0));j=i+Math.round(d/h);me.style.transform=`translateY(${d}px)`;els.forEach((x,k)=>{if(k!=i)x.style.transform=k>i&&k<=j?`translateY(${-h}px)`:k<i&&k>=j?`translateY(${h}px)`:''})};
 const roll=()=>{if(!on)return;const r=box.getBoundingClientRect(),v=py<r.top+24?-6:py>r.bottom-24?6:0;if(v&&py!=e.clientY){box.scrollTop+=v;draw()}requestAnimationFrame(roll)};roll();
 track(e,(dy,dx,ev)=>{py=ev.clientY;draw()},()=>{on=false;if(i==j)setWin();else moveSong(i,j)},g)});
/* page-turn pedals that act as a computer keyboard */
document.addEventListener('keydown',e=>{if(!mixOpen||setOpen||e.repeat||e.metaKey||e.ctrlKey||e.altKey||/INPUT|SELECT|TEXTAREA/.test(e.target.tagName)||e.target.closest?.('.fader,.mk,.knob,.grip'))return;const d={PageDown:1,ArrowRight:1,PageUp:-1,ArrowLeft:-1}[e.key];if(d){e.preventDefault();goBy(d,true)}});

/* ---- the scroll bar under the channels: an element of its own, because an iPad does not show the browser's ---- */
/* the instrument strips have a fat one on the left, always there, so that a finger never has to look for a free place between keys and knobs (version 28) */
function vbar(){const b=$('#vscr'),s=$('#strips'),on=lay=='inst'&&!mixOpen;b.hidden=!on;$('.sarea').classList.toggle('vs',on);if(!on)return;if(DESK)b.style.height=s.offsetHeight+'px';const H=s.clientHeight,A=s.scrollHeight,h=A>H+1?Math.max(12,H/A*100):100,t=b.firstChild;t.style.height=h+'%';t.style.top=(100-h)*(A>H+1?Math.min(1,Math.max(0,s.scrollTop/(A-H))):0)+'%'}
new ResizeObserver(()=>vbar()).observe($('#strips'));
$('#vscr').addEventListener('wheel',e=>{$('#strips').scrollTop+=e.deltaY},{passive:true});
$('#vscr').addEventListener('pointerdown',e=>{const s=$('#strips');if(e.button)return;e.preventDefault();if(barPick(e))return;const b=$('#vscr'),t=b.firstChild,r=b.getBoundingClientRect(),q=t.getBoundingClientRect(),free=r.height-q.height,max=s.scrollHeight-s.clientHeight;if(free<1||max<1)return;
 if(e.target!=t&&(e.clientY<q.top||e.clientY>q.bottom)){s.scrollTop=(e.clientY-r.top-q.height/2)/free*max;vbar()}const s0=s.scrollTop;t.classList.add('on');track(e,(dy,dx,ev)=>{s.scrollTop=s0+(ev.clientY-e.clientY)/free*max;vbar()},()=>t.classList.remove('on'),b)});
const sbox=()=>mixOpen?$('#mix .mxs'):lay=='drum'?$('#strips'):null;
function sbar(){vbar();const b=$('#sbar'),s=sbox(),W=s?.clientWidth||0,A=s?.scrollWidth||0;b.classList.toggle('lv',mixOpen);b.hidden=!s||A<=W+1;if(b.hidden)return;const w=Math.max(14,W/A*100),t=b.firstChild;t.style.width=w+'%';t.style.left=(100-w)*Math.min(1,Math.max(0,s.scrollLeft/(A-W)))+'%'}
$('.sarea').addEventListener('scroll',e=>{if(e.target==sbox()||e.target.id=='strips'){sbar();if(links['sc.pos'])dirty()}},true);addEventListener('resize',sbar);
$('#sbar').addEventListener('pointerdown',e=>{const s=sbox();if(!s||e.button)return;e.preventDefault();if(barPick(e))return;const b=$('#sbar'),t=b.firstChild,r=b.getBoundingClientRect(),q=t.getBoundingClientRect(),free=r.width-q.width,max=s.scrollWidth-s.clientWidth;
 /* a press beside the handle brings the handle there */
 if(e.target!=t)s.scrollLeft=(e.clientX-r.left-q.width/2)/free*max;const s0=s.scrollLeft;t.classList.add('on');track(e,(dy,dx,ev)=>{s.scrollLeft=s0+(ev.clientX-e.clientX)/free*max;sbar()},()=>t.classList.remove('on'),b)});

/* the scroll bar of the view that is open can be linked to a knob, fader or wheel (version 29). One link, 'sc.pos', serves all views: left or top is 0, the other end 127 */
const barBox=()=>{const m=sbox();return m?[m,'scrollLeft',m.scrollWidth-m.clientWidth]:(s=>[s,'scrollTop',s.scrollHeight-s.clientHeight])($('#strips'))},
 barAt=()=>{const [s,k,f]=barBox();return f>1?Math.min(1,s[k]/f):0},barGo=x=>{const [s,k,f]=barBox();if(f>1)s[k]=x*f};
function barLearn(){for(const q of ['#vscr','#sbar']){const b=$(q),on=lrnAll();b.classList.toggle('lk',on);b.classList.toggle('pick',on&&mSel=='sc.pos');b.querySelector('.mb')?.remove();if(on)b.insertAdjacentHTML('beforeend',lkTag('sc.pos'))}}
function barPick(e){if(!lrnAll())return false;const u=e.target.closest('[data-unlink]');if(u){delete links['sc.pos'];saveLinks()}else mSel=mSel=='sc.pos'?null:'sc.pos';relearn();return true}
