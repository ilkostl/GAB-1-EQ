/* ---- the pop-up of one instrument in LIVE VIEW (version 27): right-click its picture, or hold a finger on it for 1.2 seconds ----
   It opens in the middle, moves by its title bar and stays open while playing; the faders, MUTE and SOLO around it go on working. panelFor is the instrument's uid, so it follows the
   instrument when strips move. All its controls are the ones of the instrument strip, with the same data- names, so they work and link to MIDI in the same way */
let panelFor=null;
function panelOpen(i){const u=st.inst[i]?.uid;if(!u)return;if(!panelFor)home($('#panel'));panelFor=panelFor==u?null:u;if(panelFor)cur=i;strips();order()}
function panelWin(){const w=$('#panel'),i=panelFor&&mixOpen&&!mLearn&&lay=='inst'?st.inst.findIndex(c=>c.uid==panelFor):-1;$$('#mix .mx.qon').forEach(e=>e.classList.remove('qon'));
 if(i<0){panelFor=null;if(!w.hidden){w.hidden=true;w.innerHTML=''}return}
 const c=st.inst[i],k=q=>ck(c,i,q),sw=(m,x='')=>`<div class="qg"><button class="mi" data-modo="${m}" data-c="${i}" aria-label="${MN[m]} settings of ${esc(c.n)}" title="${MN[m]} settings">${modIcons[m]}</button><button class="sm eqsw${c[m].on?' lit':''}" data-modt="${m}" data-c="${i}" aria-pressed="${c[m].on}">${MN[m]}</button>${x}</div>`;
 w.className='map panel'+colCl(c);for(const p of ['--sc','--sg'])w.style.removeProperty(p);if(c.col){w.style.setProperty('--sc',STRIP[c.col]);w.style.setProperty('--sg',GLOW[c.col])}
 w.innerHTML=`<div class="ph"><span>${icons[c.i]}</span><span class="t">${esc(c.n)}</span><button class="x" aria-label="Close">✕</button></div>
 <div class="qk">${['tr','tune','cut','att','rel'].map(k).join('')}</div>
 <div class="qk two">${['f1','f2','f3','pan'].map(k).join('')}<div class="qe">${eq(c,i)}<button class="sm eqsw${c.eqOn?' lit':''}" data-eqsw="${i}" aria-label="Equalizer of ${esc(c.n)}" aria-pressed="${c.eqOn}">ON</button></div></div>
 <div class="qs">${sw('hold')}${sw('pad',keyBox(c,i))}${sw('rot',`<button class="sm spd${c.rot.fast?' fast':''}" data-rotf="${i}" aria-pressed="${c.rot.fast}" title="Rotary speed"${c.rot.on?'':' disabled'}>${c.rot.fast?'FAST':'SLOW'}</button>`)}</div>`;
 w.hidden=false;panelPlace(i)}
/* in the middle, at whole pixels; its title bar moves it from there. A quiet line around the instrument shows whose it is */
function panelPlace(i=st.inst.findIndex(c=>c.uid==panelFor)){const w=$('#panel'),m=$$('#mix .mx')[i],P=$('.plugin');if(w.hidden)return;m?.classList.add('qon');
 w.style.left=Math.round((P.offsetWidth-w.offsetWidth)/2)+'px';w.style.top=Math.max(8,Math.round((P.offsetHeight-w.offsetHeight)/2))+'px'}
addEventListener('resize',()=>{if(panelFor)panelPlace()});
/* a click on an empty place closes it; faders, buttons and pictures go on working beside it */
$('.plugin').addEventListener('click',e=>{if(panelFor&&pile.at(-1)?.id=='panel'&&!e.target.closest('#panel,button,select,input,label,.combo,.fader,.knob,.ident,.mk,.sbar,.sb'))close()});
