/* ---- AUDIO / MIDI SETUP (version 27): one button and one light at the bottom left, everything else in a window ---- */
let setupOpen=false,outs=null,setupSig='',setupT;
const canList=()=>host.canOut()&&!!navigator.mediaDevices?.enumerateDevices;
function setupOpenIt(){setupOpen=true;setupSig='';setupWin();if(canList())listOuts();clearInterval(setupT);setupT=setInterval(()=>setupOpen?setupWin():clearInterval(setupT),1000)}
/* the browser names the sound outputs only after the microphone was allowed. Nothing is recorded: it is let go at once */
async function listOuts(ask){let l=[];try{if(ask){const s=await navigator.mediaDevices.getUserMedia({audio:true});s.getTracks().forEach(t=>t.stop())}l=(await navigator.mediaDevices.enumerateDevices()).filter(d=>d.kind=='audiooutput'&&d.deviceId&&d.deviceId!='default'&&d.label)}
 catch(e){if(ask)toast(/NotFound/.test(e.name)?'Chrome found no microphone to ask for, so it does not name the other outputs.':'Chrome names the other outputs only when the microphone is allowed. Nothing is recorded.')}
 if(l.length||!outs)outs=l;setupWin()}
/* a new context starts silent and empty; samples, strips and effects are given to it again. What was sounding stops */
/* one restart at a time; of several asked for in a row only the last one is made */
let soundT=0,soundQ=Promise.resolve();function newSound(){saveIo();const t=++soundT;change++;toast('Starting the sound again…');padKey.clear();held.clear();
 return soundQ=soundQ.then(async()=>{if(t!=soundT)return;for(let i=0;i<150&&busy.size;i++)await new Promise(r=>setTimeout(r,60));await host.restart();sent.clear();fxSent='';modAt.clear();meta.clear();pairs.clear();push();await ensure();preload();if(t==soundT)toast('');all();setupWin()}).catch(e=>console.warn(e))}
/* KEEP A COPY also takes in what was only played until now; the message says so. The other way round nothing is deleted */
async function setCopy(k){if(io.copy==k)return;io.copy=k;copyOn=k=='yes';saveIo();setupWin();if(!copyOn||!ram.size)return;const u=new Set([...kits.flatMap(ownIds),...usedIds([...st.drum,...st.inst])]);let n=0,b=0,bad=0;
 for(const [id,f] of [...ram])if(u.has(id))try{const x=await f.arrayBuffer();if(!copyOn)return;await store.put('samples',{key:id,blob:new Blob([x])});ram.delete(id);n++;b+=x.byteLength;toast(`Copying ${n} samples…`)}catch(e){console.warn(e);bad++}
 toast(n||bad?`${pl(n,'sample')} (${fsize(b)}) copied into this browser.${bad?` ${pl(bad,'sample')} could not be copied.`:''}`:'')}
function setupWin(){const w=$('#setup');w.hidden=!setupOpen;if(!setupOpen)return;
 const h=host.state(),names=host.names(),kb=io.kb,mb=[...meta.values()].reduce((s,x)=>s+x.bytes,0)/1048576,pc=!TABLET,known=outs||[],O=io.out&&!known.some(d=>d.deviceId==io.out);
 const html=`<div class="ph"><span class="t" id="suptitle">${SETNAME}</span><button class="x" aria-label="Close">✕</button></div>
 <section><h3><i class="${h.sc}"></i>AUDIO<span>${h.run?`Latency ${h.lat} ms`:esc(h.snd)}</span></h3>
 ${host.canOut()?`<div class="sr2"><span class="lbl">OUTPUT</span><span class="combo"><select data-ioout aria-label="Sound output"><option value="">Same as the computer</option>${O?`<option value="${esc(io.out)}" selected>${esc(io.outN||'Chosen output')}${host.lost?' (not connected)':''}</option>`:''}${known.map(d=>`<option value="${esc(d.deviceId)}"${d.deviceId==io.out?' selected':''}>${esc(d.label)}</option>`).join('')}</select></span>${canList()&&!known.length?'<button class="btn" data-iolist>SHOW ALL</button>':''}</div>${canList()&&!known.length?'<p>SHOW ALL: Chrome asks for the microphone before it names your outputs. SoundCrate does not record anything.</p>':''}${host.lost?'<p class="warn">The chosen output is not there, so the sound comes from the computer\'s own.</p>':''}`:''}
 ${pc?`<div class="sr2"><span class="lbl">BUFFER</span><div class="mode">${Object.entries(LAT).map(([k,[t]])=>`<button data-iolat="${k}" class="${io.lat==k?'on':''}" aria-pressed="${io.lat==k}">${t}</button>`).join('')}</div></div><p>LOWEST answers fastest. If the sound crackles, take NORMAL or SAFE. A change stops the sound for a moment.</p>`:''}</section>
 <section><h3><i class="${h.mc||(h.midi?'':'ok')}"></i>MIDI<span></span><button class="btn" data-ioscan>SCAN</button></h3>
 ${h.midi?`<p class="all${h.blocked?' warn':''}">${esc(h.midi)}</p>`:''}
 ${names.length||kb?`<div class="sr2"><span class="lbl">KEYBOARD</span><span class="combo"><select data-iokb aria-label="MIDI keyboard"><option value="">All devices</option>${[...new Set([...names,...kb?[kb]:[]])].map(n=>`<option value="${esc(n)}"${n==kb?' selected':''}>${esc(n)}${names.includes(n)?'':' (not connected)'}</option>`).join('')}</select></span></div>${kb&&!names.includes(kb)?'<p class="warn">Until it is back, every connected device plays.</p>':''}`:''}
 ${names.length?`<div class="sr2" style="align-items:flex-start"><span class="lbl" style="line-height:34px">CONTROLLERS</span><div class="cts">${names.map(n=>n==kb?'':`<label><input type="checkbox" data-ioct="${esc(n)}"${isCtl(n)?' checked':''}>${esc(n)}<small>${isCtl(n)?outOf(n)?'lights follow the screen':'no way back for the lights':''}</small></label>`).join('')||'<p class="all" style="line-height:22px">None besides the keyboard.</p>'}</div></div><p>Tick what has your linked knobs and buttons. Its lights then follow the screen.</p>`:''}</section>
 <section><h3><i class="ok"></i>SAMPLES<span></span></h3><div class="sr2"><span class="lbl">COPIES</span><div class="mode">${[['no','ONLY PLAY THEM'],['yes','KEEP A COPY']].map(([k,t])=>`<button data-iocopy="${k}" class="${io.copy==k?'on':''}" aria-pressed="${io.copy==k}">${t}</button>`).join('')}</div></div><p>${io.copy=='yes'?'Samples you load are also stored inside this browser, so they are there after a restart.':io.copy=='no'?'Samples play from where they are. After a restart the app asks for their folder. Copies made earlier stay.':'Not chosen yet: the app asks before it copies the first sample.'}</p></section>
 <div class="mem">Samples in memory: ${mb<10?mb.toFixed(1):Math.round(mb)} MB</div>`;
 /* an open menu is not pulled away */
 if(html==setupSig||w.contains(document.activeElement)&&document.activeElement.tagName=='SELECT'&&w.innerHTML)return;setupSig=html;w.innerHTML=html}
$('#setup').addEventListener('click',e=>{const g=s=>e.target.closest(s);let t;if(g('[data-iolist]'))listOuts(true);
 else if(g('[data-ioscan]')){host.scan().then(()=>{resend();setupSig='';setupWin();const n=host.names().length;toast(n?pl(n,'MIDI device')+' found.':host.state().midi||'Nothing found.')})}
 else if(t=g('[data-iocopy]'))setCopy(t.dataset.iocopy);
 else if((t=g('[data-iolat]'))&&io.lat!=t.dataset.iolat){io.lat=t.dataset.iolat;setupWin();newSound()}});
$('#setup').addEventListener('change',e=>{const d=e.target.dataset;
 if(d.ioout!=null){io.out=e.target.value;io.outN=io.out?e.target.selectedOptions[0].textContent.replace(/ \(not connected\)$/,''):'';newSound()}
 else if(d.iokb!=null){io.kb=e.target.value;releaseAll();host.send({t:'panic'});saveIo();resend()}
 else if(d.ioct!=null){io.ct[d.ioct]=e.target.checked;saveIo();resend()}
 e.target.blur();setupSig='';setupWin()});
/* the light beside the button: green when all is well. Words only when something has to be done */
function status(){const a=$('#ssnd');if(!a)return;const h=host.state(),lost=host.lost,t=h.snd||(h.blocked?'MIDI is blocked':lost?'Sound output not connected':'');
 if(a.textContent!=t)a.textContent=t;a.className='st '+(h.snd?h.sc:t?'wait':'ok');a.setAttribute('aria-label',t||'Sound is on');a.title=h.snd?'':`Latency ${h.lat} ms`;if(setupOpen)setupWin()}
