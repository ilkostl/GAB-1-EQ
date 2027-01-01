/* ---- MIDI learn for one control (version 26): right-click, or a finger held still on it for 1.2 seconds, opens a small menu.
   It works for everything that can be linked, and for every round knob: the effects and the windows too. The MIDI LEARN buttons stay as they are.
   Names of links, besides those in ui.js: x0.level is LEVEL of effect 1, whatever effect is there (MIX of the modulation counts as LEVEL);
   3.r1 a knob in a window of instrument 4: h high cut, y dynamics, r Rotary, s LOOP SUSTAIN, g shimmer, p PAD HOLD, e2g band 3 GAIN of the equalizer */
const WK={h:'hc',y:'dyn',r:'r',s:'s',g:'sh',p:'p'},winKnob=k=>{let m;return (m=/^([hyrsgp])(\d)$/.exec(k))?WK[m[1]]+'.'+m[2]:(m=/^e(\d)([fgq])$/.exec(k))?`eq.${m[1]}.${m[2]}`:''};
const fxKey=l=>l=='MIX'?'level':l.toLowerCase().replace(/[^a-z]/g,''),fxAt=(n,k)=>FXT[fx[n].t][1].findIndex(d=>fxKey(d[0])==k);
const HOLD_LEARN=1200,HOLD_MOVED=8;
let qL=null;/* the menu: {id, wait: waiting for the controller, done} */
/* the control under the mouse or finger, as the name of its link, or '' */
function linkAt(el){const g=s=>el.closest?.(s),P=lay=='drum'?'d':'',on=P+cur+'.';let t;if(!g('.plugin'))return '';
 if(g('.mk')||(t=g('.fader'))&&t.dataset.f=='m')return 'm.fv';
 if(g('.vscr,.sbar'))return 'sc.pos';
 if(t=g('.fader[data-f]'))return P+t.dataset.f+'.fv';
 if(t=g('.knob[data-ch]'))return P+t.dataset.ch+'.'+t.dataset.k;
 if(t=g('[data-x]')){const [a,n,p]=t.dataset.x.split('.');if(a=='fx')return `x${n}.${fxKey(FXT[fx[n].t][1][p][0])}`;if(a=='eq')return on+'e'+n+p;return on+Object.keys(WK).find(k=>WK[k]==a)+n}
 if(g('[data-ring]'))return on+'ring';
 if(t=g('[data-ms]'))return P+t.dataset.c+'.'+t.dataset.ms;
 if(t=g('[data-eqsw]'))return P+t.dataset.eqsw+'.eqOn';
 if(g('[data-eqon]'))return on+'eqOn';
 if(t=g('[data-go]'))return t.dataset.go<0?'s.prev':'s.next';
 if(P)return '';
 if(t=g('.hs [data-voice]'))return t.dataset.voice+'.edit';
 if(t=g('[data-modt]'))return t.dataset.c+'.'+t.dataset.modt;
 if(t=g('[data-rotf]'))return t.dataset.rotf+'.rotf';
 if(g('[data-modon]'))return on+modOpen;
 if(g('[data-rfast]'))return on+'rotf';
 if(t=g('[data-pk]'))return on+'pk'+t.dataset.pk;
 if(g('[data-pstop]'))return on+'pstop';
 return ''}
const linkStrip=id=>/^[msx]/.test(id)?null:list()[id.split('.')[0].replace('d','')];
function linkName(id){const [I,k]=id.split('.'),c=linkStrip(id);if(I=='m')return 'MASTER VOLUME';if(I=='sc')return 'SCROLL BAR';if(I=='s')return k=='next'?'NEXT SCENE':'PREVIOUS SCENE';
 if(I[0]=='x'){const p=fxAt(I[1],k);return `FX ${+I[1]+1} · ${p<0?k.toUpperCase():FXT[fx[I[1]].t][1][p][0]}`}
 const w=winKnob(k),B=/^e(\d)/.exec(k),pre={h:'HIGH CUT ',y:'DYN ',r:'ROTARY ',s:'LOOP ',g:'SHIMMER ',p:'PAD '}[k[0]]||'',l=w?B?`EQ ${+B[1]+1} ${xk(w,c).l}`:(q=>q.startsWith(pre.trim())?q:pre+q)(xk(w,c).l)
  :k=='fv'?'VOLUME':k=='eqOn'?'EQ ON/OFF':k=='edit'?'EDIT':k=='rotf'?'ROTARY SPEED':k=='pstop'?'PAD STOP':k=='ring'?'RING':/^pk/.test(k)?'PAD KEY '+PC[k.slice(2)]:MN[k]?MN[k]+' ON/OFF':K[k]?K[k].l:k.toUpperCase();
 return `${c.n} · ${l}`}
/* what a touch may already have changed before the menu opened, to put it back */
function snap(id){const [I,k]=id.split('.'),c=linkStrip(id),cp=o=>structuredClone(o);if(I=='m'){const v=master;return ()=>{master=v}}if(I[0]=='s')return ()=>{};
 if(I[0]=='x'){const x=fx[I[1]],t=x.t,a=[...x.p[t]];return ()=>{x.p[t]=a}}
 if(!c)return ()=>{};const w=winKnob(k);if(w){const s=cp({hc:c.hc,dyn:c.dyn,eq:c.eq,hold:c.hold}),r=[...c.rot.v],p=[...c.pad.v],sh=cp(c.pad.sh);return ()=>{Object.assign(c,s);c.rot.v=r;c.pad.v=p;c.pad.sh=sh}}
 const v=c[k];return typeof v=='number'?()=>{c[k]=v}:()=>{}}

/* ---- the menu ---- */
let qPoll;
function quickClose(){clearInterval(qPoll);if(!qL)return;clearTimeout(qL.T);qL.el.remove();qL=null;if(mixOpen)mixer()}
function quickOpen(id,x,y,set){quickClose();const el=document.createElement('div'),z=+$('.wrap').style.zoom||1;el.className='qmenu';el.setAttribute('role','dialog');el.setAttribute('aria-label','MIDI learn');el.style.zoom=z;tz(el,z);document.body.append(el);qL={id,el,wait:false,done:true,set};quickDraw();
 const w=el.offsetWidth,h=el.offsetHeight+14,X=x/z+10,Y=y/z+10,W=innerWidth/z,H=innerHeight/z;el.style.left=Math.max(6,X+w>W-6?x/z-w-10:X)+'px';el.style.top=Math.max(6,Math.min(Y,H-h-6))+'px';
 el.addEventListener('click',e=>{const a=e.target.closest('[data-q]')?.dataset.q;if(a=='learn'){host.wake();qL.wait=true;qL.done=false;quickDraw();clearInterval(qPoll);qPoll=setInterval(()=>qL&&!qL.done?quickDraw():clearInterval(qPoll),500)}else if(a=='clear'){delete links[id];saveLinks();quickClose();toast('The MIDI link was removed.')}else if(a=='set'){quickClose();cur=set;modOpen='pad';pLearn=false;all()}else if(a)quickClose()})}
function quickDraw(){const {id,el,wait,done,set}=qL,l=links[id],b=ONOFF.test(id),no=host.state().mc!='ok',is=l&&`Linked to ${mcName(l)}, channel ${l.c+1}.`,
 h=`<b>${esc(linkName(id))}</b>`+(wait&&!done?`<p class="go">${no?'No MIDI controller is connected yet.':b?'Now press the button on your controller.':'Now move the knob or fader on your controller.'}</p><div class="bt"><button data-q="x">CANCEL</button></div>`
  :wait?`<p class="ok">${is}</p>`:`<p>${is||'Not linked to a controller.'}</p><div class="bt"><button class="lr1" data-q="learn">MIDI LEARN</button>${l?'<button data-q="clear">CLEAR</button>':''}</div>${set!=null?'<div class="bt two"><button data-q="set">PAD HOLD SETTINGS</button></div>':''}`);if(el._h!=h)el.innerHTML=el._h=h}
/* linked: the menu says so for a moment. Until it goes, the controller moves nothing, so a button that springs back is recognised */
function quickDone(){qL.done=true;quickDraw();const me=qL;clearTimeout(me.T);me.T=setTimeout(()=>{if(qL==me)quickClose()},1500)}

/* ---- opening it ---- */
let press=null,eatClick=false,lastType='mouse';
const learning=()=>mLearn||pLearn||setLearn||sLearn!=null;
/* the value goes back to where it was before the finger or the mouse button came down */
function quickStart(id,back,x,y,set){if(trackEnd){trackEnd();back?.();drawFx();drawMaster();all()}else back?.();document.activeElement?.blur?.();quickOpen(id,x,y,set)}
/* PAD HOLD in LIVE VIEW: the menu also offers its settings. The picture of an instrument there opens its pop-up */
const padSet=t=>{const b=t.closest?.('#mix .hot [data-modt]');return b?+b.dataset.c:undefined},picAt=t=>{const b=lay=='inst'&&t.closest?.('#mix [data-hit]');return b?+b.dataset.hit:null};
const pressEnd=()=>{if(press){clearTimeout(press.T);press.T=0}};
document.addEventListener('pointerdown',e=>{lastType=e.pointerType;eatClick=false;if(qL&&!qL.el.contains(e.target))quickClose();const more=press&&press.T&&e.pointerType!='mouse';pressEnd();press=null;if(more||learning()||e.target.closest?.('[data-unlink]'))return;
 const id=linkAt(e.target),pic=picAt(e.target);if(!id&&pic==null)return;const p=press={id,x:e.clientX,y:e.clientY,p:e.pointerId,back:id?snap(id):null,T:0},set=padSet(e.target);
 if(e.pointerType!='mouse')p.T=setTimeout(()=>{p.T=0;if(learning())return;eatClick=true;if(pic!=null)panelOpen(pic);else quickStart(id,p.back,p.x,p.y,set)},HOLD_LEARN)},true);
document.addEventListener('pointermove',e=>{if(press?.T&&e.pointerId==press.p&&Math.hypot(e.clientX-press.x,e.clientY-press.y)>HOLD_MOVED)pressEnd()},true);
for(const t of ['pointerup','pointercancel'])document.addEventListener(t,e=>{if(press&&e.pointerId==press.p)pressEnd()},true);
/* letting go after a long press must not also work the button */
document.addEventListener('click',e=>{if(eatClick&&!qL?.el.contains(e.target)){eatClick=false;e.preventDefault();e.stopImmediatePropagation()}},true);
document.addEventListener('contextmenu',e=>{if(qL?.el.contains(e.target)){e.preventDefault();return}const id=linkAt(e.target),pic=picAt(e.target);if(!id&&pic==null)return;e.preventDefault();
 /* a finger also sends this, much earlier: there the 1.2 seconds count */
 if((e.pointerType||lastType)!='mouse'||learning())return;if(pic!=null){panelOpen(pic);return}quickStart(id,press?.id==id?press.back:null,e.clientX,e.clientY,padSet(e.target))},true);
document.addEventListener('keydown',e=>{if(e.key=='Escape'&&qL){e.preventDefault();e.stopImmediatePropagation();quickClose()}},true);
addEventListener('blur',pressEnd);

/* ---- the controller moves an effect's knob, or one that is in a window ---- */
function farKnob(id,v,o,i){const [I,k]=id.split('.');let w,c;
 if(I[0]=='x'){const p=fxAt(I[1],k);if(p<0)return;w=`fx.${I[1]}.${p}`}else{w=winKnob(k);c=o}
 const q=xk(w,c);q.set(q.bip&&v==64?.5:v/127);
 if(w[0]=='e')panelWin();
 if(!c){const e=$(`[data-x="${w}"]`);if(e)e.innerHTML=xi(w);else drawFx();return}
 if(w[0]=='e'){const t=$(`#strips [data-i="${i}"] .eqthumb`);if(t)t.outerHTML=eq(o,i)}
 if(i!=cur)return;if(w[0]=='h'){if(open)hcBox();return}if(w[0]=='e'){if(eqOpen)eqDraw();return}
 $$(`[data-x="${w}"]`).forEach(e=>e.innerHTML=xi(w));if(w[0]=='s'&&w[1]=='.'&&modOpen=='hold')susDraw()}
