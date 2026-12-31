/* ---- the pop-up of one instrument in LIVE VIEW (version 27): right-click its picture, or hold a finger on it for 1.2 seconds ----
   It opens in the middle, moves by its title bar and stays open, where it is, until its X is pressed (version 30); the faders, MUTE and SOLO around it go on working. panelFor is the instrument's uid, so it follows the
   instrument when strips move. All its controls are the ones of the instrument strip, with the same data- names, so they work and link to MIDI in the same way */
let panelFor=null;
function panelOpen(i){const u=st.inst[i]?.uid;if(!u)return;if(!panelFor)home($('#panel'));panelFor=u;cur=i;strips();order()}
/* version 30: while it is open it goes over to the channel that is used: its picture, its fader and what is beside it, its knobs, and its knobs on the controller, but not MUTE and SOLO.
   Never while something in the pop-up itself is held, or while another window lies on top of it. When two knobs of a controller turn together, the one that started last has it:
   only the start of a movement calls the pop-up, going on does not */
let panelHeld=0,panelMenu=-1e9;const panelSeen=new Map();
function panelGo(i){const u=st.inst[i]?.uid;if(!panelFor||!u||u==panelFor||!mixOpen||mLearn||lay!='inst'||panelHeld||performance.now()-panelMenu<6000||pile.at(-1)?.id!='panel')return;panelFor=u;cur=i;panelWin()}
function panelTurn(i){const u=st.inst[i]?.uid,t=performance.now(),was=panelSeen.get(u)??-1e9;panelSeen.set(u,t);if(t-was>500)panelGo(i)}
$('#panel').addEventListener('pointerdown',e=>{panelHeld++;panelMenu=e.target.closest('select')?performance.now():-1e9;const u=()=>{panelHeld=Math.max(0,panelHeld-1);removeEventListener('pointerup',u);removeEventListener('pointercancel',u)};addEventListener('pointerup',u);addEventListener('pointercancel',u)},true);
$('#panel').addEventListener('change',()=>{panelMenu=-1e9},true);
$('#mix').addEventListener('pointerdown',e=>{if(!panelFor)return;panelMenu=-1e9;const m=e.target.closest('.mx');if(m&&!e.target.closest('[data-ms],.pen'))panelGo($$('#mix .mx').indexOf(m))},true);
function panelWin(){const w=$('#panel'),i=panelFor&&mixOpen&&!mLearn&&lay=='inst'?st.inst.findIndex(c=>c.uid==panelFor):-1;$$('#mix .mx.qon').forEach(e=>e.classList.remove('qon'));
 if(i<0){panelFor=null;if(!w.hidden){w.hidden=true;w.innerHTML=''}return}
 const c=st.inst[i],k=q=>ck(c,i,q),sw=(m,x='')=>`<div class="qg"><button class="mi" data-modo="${m}" data-c="${i}" aria-label="${MN[m]} settings of ${esc(c.n)}" title="${MN[m]} settings">${modIcons[m]}</button><button class="sm eqsw${c[m].on?' lit':''}" data-modt="${m}" data-c="${i}" aria-pressed="${c[m].on}">${MN[m]}</button>${x}</div>`;
 w.className='map panel'+colCl(c);for(const p of ['--sc','--sg'])w.style.removeProperty(p);if(c.col){w.style.setProperty('--sc',STRIP[c.col]);w.style.setProperty('--sg',GLOW[c.col])}
 w.innerHTML=`<div class="ph"><span>${icons[c.i]}</span><span class="t">${esc(c.n)}</span><button class="x" aria-label="Close">✕</button></div>
 <div class="qa"><div class="qk">${['tr','tune','att','rel','cut'].map(k).join('')}${['f1','f2','f3','pan','lc'].map(k).join('')}</div><div class="qe">${eq(c,i)}<button class="sm eqsw${c.eqOn?' lit':''}" data-eqsw="${i}" aria-label="Equalizer of ${esc(c.n)}" aria-pressed="${c.eqOn}">ON</button></div></div>
 <div class="qs">${sw('hold')}${sw('pad',keyBox(c,i))}${sw('rot',`<button class="sm spd${c.rot.fast?' fast':''}" data-rotf="${i}" aria-pressed="${c.rot.fast}" title="Rotary speed"${c.rot.on?'':' disabled'}>${c.rot.fast?'FAST':'SLOW'}</button>`)}</div>`;
 w.hidden=false;panelPlace(i)}
/* in the middle, at whole pixels; its title bar moves it from there. A quiet line around the instrument shows whose it is */
function panelPlace(i=st.inst.findIndex(c=>c.uid==panelFor)){const w=$('#panel'),m=$$('#mix .mx')[i],P=$('#wins');if(w.hidden)return;m?.classList.add('qon');
 w.style.left=Math.round((P.offsetWidth-w.offsetWidth)/2)+'px';w.style.top=Math.max(8,Math.round((P.offsetHeight-w.offsetHeight)/2))+'px'}
addEventListener('resize',()=>{if(panelFor)panelPlace()});
