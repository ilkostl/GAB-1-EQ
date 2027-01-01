/* ---- the computer layout (version 29) ----
   The instrument strips have no keys of their own any more. One keyboard at the bottom belongs to the selected instrument, and above it the key ranges of all instruments lie on top of each other.
   On an iPad (PAD) it is used too since version 30, with sizes of its own: the fader stands upright, MIDI CH and OUTPUT lie above the hand, the box of ranges has four rows.
   A phone keeps the layout of version 28.
   Three sizes: .wrap has the zoom of version 28, so every window, the drum strips and LIVE VIEW are as large as before; the bar at the top, the effects and the instrument layout have a zoom of
   their own inside it, zh, made for a window of 1440 x 900 */
/* the hand that grabs (version 30): soft skin tone, no outline, see-through; the lines between the fingers are cut out */
const HAND='<svg viewBox="14 48 542 516" class="hsv" aria-hidden="true"><defs><mask id="mgh" maskUnits="userSpaceOnUse" x="0" y="0" width="600" height="600"><path d="M108 183L65 225C33 254 28 297 52 335L145 483C170 523 216 547 267 539L423 516C492 505 541 437 529 360L492 125A47 47 0 0 0 398 131L394 112A47 47 0 0 0 300 118L299 110A47 47 0 0 0 203 120L202 113A47 47 0 0 0 108 125L116 176Z" fill="#fff"/><path d="M394 98L403 176M298 90L310 192M201 92L217 214M114 166L130 270" fill="none" stroke="#000" stroke-width="22" stroke-linecap="round"/></mask><linearGradient id="gh" x1=".25" y1="0" x2=".7" y2="1"><stop offset="0" stop-color="#e1cfc3" stop-opacity=".32"/><stop offset="1" stop-color="#b9a59a" stop-opacity=".21"/></linearGradient></defs><path d="M108 183L65 225C33 254 28 297 52 335L145 483C170 523 216 547 267 539L423 516C492 505 541 437 529 360L492 125A47 47 0 0 0 398 131L394 112A47 47 0 0 0 300 118L299 110A47 47 0 0 0 203 120L202 113A47 47 0 0 0 108 125L116 176Z" fill="url(#gh)" mask="url(#mgh)"/></svg>';
const KW={n:88,o:9,mode:'fixed'},WV=26;/* keys shown, first white key when there are 44 (0 to 26), and what sliding does there: 'fixed' = plays, 'scroll' = moves the keyboard */
const modAt=new Map();/* MOD wheel of each instrument, 0 to 127, since it was moved on the screen */
let zb=1,zh=1,bendAt=0,modIn=0,rowAt=0,stripTop=0,lastSel=null,wasLrn=false;

/* ---- one strip ---- */
function hstripD(c,i,off){
 const L=sLearn=='all',m=(k,html,cls='')=>L?mc(i+'.'+k,html,cls,true):html,kn=k=>m(k,ck(c,i,k),'kn'),sw=(k,x)=>`<div class="mrow"><button class="mi" data-modo="${k}" data-c="${i}" aria-label="${MN[k]} settings of ${esc(c.n)}" title="${MN[k]} settings">${modIcons[k]}</button>${m(k,`<button class="sm eqsw${c[k].on?' lit':''}" data-modt="${k}" data-c="${i}" aria-pressed="${c[k].on}" title="Switch ${MN[k].toLowerCase()} ${c[k].on?'off':'on'}">${MN[k]}</button>`,'bt')}${x||''}</div>`;
 return `<div class="hs dk${i==cur?' sel':''}${off?' off':''}${L?' learning':''}${colCl(c)}" data-i="${i}" style="${colOf(c)}">${rmBtn(c,i)}
  <div class="id">${ident(c,i)}<div class="row2">${m('edit',`<button class="sm on" data-voice="${i}">EDIT</button>`,'bt')}</div><div class="row2">${['mute','solo'].map(k=>m(k,mbtn(c,i,k),'bt')).join('')}</div></div>
  <div class="g">${['tr','tune','att','rel','cut','f1','f2','f3','pan','lc'].map(kn).join('')}</div>
  <div class="eqsec">${eqBig(c,i)}${m('eqOn',`<button class="sm eqsw${c.eqOn?' lit':''}" data-eqsw="${i}" aria-label="Equalizer of ${esc(c.n)}" aria-pressed="${c.eqOn}" title="Switch the equalizer ${c.eqOn?'off':'on'}. HIGH CUT and LOW CUT stay">ON</button>`,'bt')}</div>
  <div class="modc">${sw('hold')}${sw('pad',`<select class="sm spd pk${padKey.has(c.uid)?' fast':''}" data-pkm="${i}" aria-label="Key of the pad of ${esc(c.n)}" title="Choose the key of the pad. Lit while it sounds">${PC.map((n,j)=>`<option value="${j}"${j==(padKey.get(c.uid)??c.pad.last)?' selected':''}>${n}</option>`).join('')}</select>`)}${sw('rot',m('rotf',`<button class="sm spd${c.rot.fast?' fast':''}" data-rotf="${i}" aria-pressed="${c.rot.fast}" title="Rotary speed. To link a wheel, pedal or button: right-click"${c.rot.on?'':' disabled'}>${c.rot.fast?'FAST':'SLOW'}</button>`,'bt sp'))}</div>
  ${PAD?padEnd(c,i,m):`<div class="hb"><div class="rw2">${chSel(c,i)}${outBox(c,i)}</div><div class="hf"><div class="top"><span class="lbl">VOLUME</span><span class="db">${dbOf(c.fv)} dB</span></div>${m('fv',fbody(c.fv,i),'fd')}${meter(i)}</div></div>
  <button class="far" data-grip="${i}" aria-label="${esc(c.n)}: click to select, drag to move, or use the up and down arrow keys" title="Click to select this instrument. Hold and drag to move it">${HAND}<span>SELECT / MOVE</span></button>`}</div>`}
/* the right end of a strip on an iPad */
const padEnd=(c,i,m)=>`<div class="vf"><span class="lbl">VOLUME</span><span class="db">${dbOf(c.fv)} dB</span><div class="fadersec">${m('fv',fbody(c.fv,i),'fd')}${meter(i)}</div></div>
  <div class="pfar">${chSel(c,i)}${outBox(c,i)}<button class="far" data-grip="${i}" aria-label="${esc(c.n)}: tap to select, drag to move, or use the up and down arrow keys" title="Tap to select this instrument. Drag to move it">${HAND}<span>SELECT / MOVE</span></button></div>`;
/* the EQ window of a strip: a grid with three frequencies; the curve has HIGH CUT and LOW CUT in it */
const eqBig=(c,i)=>`<button class="eqthumb${c.eqOn?'':' no'}" data-eq="${i}" aria-label="Open the equalizer"><span>EQ</span><svg viewBox="0 0 84 30" preserveAspectRatio="none"><path d="${curve(c,84,30,42,Math.max(16,peak(c)))}" stroke="#5aa2e0" stroke-width="2" fill="none" vector-effect="non-scaling-stroke"/></svg>${[[100,'100'],[1e3,'1k'],[1e4,'10k']].map(([f,n])=>`<i class="gr" style="left:${(Math.log(f/20)/Math.log(1e3)*100).toFixed(1)}%"></i><b class="fq" style="left:${(Math.log(f/20)/Math.log(1e3)*100).toFixed(1)}%">${n}</b>`).join('')}</button>`;

/* ---- the parts that stay: bar at the top, keyboard ---- */
const DARR=d=>`<svg viewBox="0 0 10 14" aria-hidden="true"><path d="${d<0?'M8 1L2 7L8 13':'M2 1L8 7L2 13'}" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/></svg>`;
const GEAR='<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" aria-hidden="true"><circle cx="12" cy="12" r="3"/><path d="M10.08 5.06L10.15 2.38L13.85 2.38L13.92 5.06L15.55 5.74L17.50 3.89L20.11 6.50L18.26 8.45L18.94 10.08L21.62 10.15L21.62 13.85L18.94 13.92L18.26 15.55L20.11 17.50L17.50 20.11L15.55 18.26L13.92 18.94L13.85 21.62L10.15 21.62L10.08 18.94L8.45 18.26L6.50 20.11L3.89 17.50L5.74 15.55L5.06 13.92L2.38 13.85L2.38 10.15L5.06 10.08L5.74 8.45L3.89 6.50L6.50 3.89L8.45 5.74Z"/></svg>';
if(DESK)(()=>{
 const mk=(tag,c,h='')=>{const e=document.createElement(tag);if(c)e.className=c;e.innerHTML=h;return e},hd=$('.head'),q=s=>hd.querySelector(s);
 $('.plugin').classList.add('desk');$('.wrap').classList.add('dw');document.body.classList.add('deskb');if(PAD)$('.plugin').classList.add('pad');$('#player').hidden=true;
 const t=mk('div','trow'),h=mk('div','hrow'),l=mk('div','hl'),r=mk('div','hr'),cnt=$('#cntlbl').parentNode;$('#cntlbl').hidden=true;
 t.append(q('.title'),mk('div','art'),mk('div','tinfo',`<span id="tvh"></span><span class="gtr" id="gtr" title="TRANSPOSE for all instruments, set in LIVE VIEW"></span><span id="hint"></span><button class="st" id="ssnd"></button><span class="ver" title="Version ${VERSION}">V.${VERSION}</span>`));
 const gl=mk('button','glearn','MIDI LEARN');gl.id='glearn';gl.title='Link knobs, faders and buttons to a MIDI controller';
 const st0=mk('button','btn gset','<span>SETTINGS</span>'+GEAR);st0.id='setupb';st0.title='Sound output, MIDI keyboard and controllers';
 l.append(q('.mode'),$('#kit').closest('.grp'),$('#reset'),$('#tophist'),$('#mixbtn'),gl);r.append(st0,cnt);h.append(l,r);hd.replaceChildren(t,h);
 const kopt=span(21,108).map(m=>`<option value="${m}">${nn(m)}</option>`).join(''),wh=(id,n,t)=>`<div class="wh"><div class="w0" id="${id}" title="${t}"><i></i></div><span>${n}</span></div>`;
 const k=mk('div','skb',`<div class="bar"></div><div class="kn0"></div>
 <div class="tv"><span id="tvk"></span><span class="krg"><span class="lbl">KEY RANGE</span><span class="kd"><select id="kfrom" aria-label="Lowest key of the selected instrument">${kopt}</select></span><span class="lbl">TO</span><span class="kd"><select id="kto" aria-label="Highest key of the selected instrument">${kopt}</select></span></span></div>
 <div class="mv"><button class="ar" data-kgo="-7" aria-label="One octave down">${DARR(-1)}</button><div class="mm0" id="kmini" title="Drag to move the keyboard"><i></i></div><button class="ar" data-kgo="7" aria-label="One octave up">${DARR(1)}</button></div>
 <div class="kc"><div class="kseg" id="kmode"><button data-kmode="fixed" title="Sliding over the keys plays them">FIXED</button><button data-kmode="scroll" title="Sliding over the keys moves the keyboard">SCROLL</button></div><div class="kseg"><button data-kn="88">88 KEYS</button><button data-kn="44">44 KEYS</button></div></div>
 <div class="kbody"><div class="nms"><div id="rnames"></div></div><div class="rb"><div class="rv" id="rv"><div class="ocs"></div><div id="rrows"></div></div></div><div class="rsc" id="rsc"><i></i></div>
 <div class="whs">${wh('wpitch','PITCH','Pitch wheel of the selected instrument: 2 half steps, springs back')}${wh('wmod','MOD','Modulation wheel of the selected instrument, for sounds that use it')}</div><div class="kwin" id="kwin"><div class="kin"><div class="kb" id="skeys">${kbHTML(()=>'')}</div><div class="octs">${OCT}</div></div></div></div>`);k.id='skb';k.hidden=true;$('#addbar').after(k);
 const tv=mk('span','tvc',`<span class="lbl">VELOCITY</span><span class="num drag" id="velo" title="How hard pictures and computer keys play. Drag up or down. On the keys on screen, lower down is louder."></span><span class="lbl tp t2">TEMPO</span><span class="num drag tp" id="bpm" title="Drag up or down"></span><button class="btn tp" id="tap">TAP</button>`);tv.id='tvc';$('#tvk').append(tv)})();

/* VELOCITY, TEMPO and TAP stand over the keyboard, or at the right of the title where there is none */
function deskPlayer(){const inst=lay=='inst',to=$(inst&&!mixOpen?'#tvk':'#tvh'),tv=$('#tvc');if(tv.parentNode!=to)to.append(tv);
 hint();$('#bpm').textContent=st.bpm;$('#velo').textContent=velo;const g=$('#gtr');g.textContent=st.gt&&inst?'ALL TRANSPOSED '+plus(st.gt):'';g.hidden=!g.textContent;status()}

/* ---- menus on the computer (version 31) ----
   The list of a menu is drawn by the page: dark, in the letters of everything else, as large as the window asks. The system's own list is never opened (on a Mac it is light gray, in small letters).
   It works as that one does: press, and choose with a click; or press, drag and let go; or arrow keys, letters, Enter and Esc. A click beside it only closes it. What cannot be chosen is gray and does nothing.
   The menu itself keeps its choice, so everything that reads it or listens to it stays as it was */
let ownEnd=null;
function ownMenu(q,press){ownEnd?.();const sel=q.id?'#'+q.id:(a=>a?`[${a.name}="${CSS.escape(a.value)}"]`:'')([...q.attributes].find(a=>a.name.startsWith('data-'))),box=q.closest('.combo,.out,.kd')||q,r=box.getBoundingClientRect(),d=document.createElement('div'),z=Math.max(.8,Math.min(1.6,zb/1.194));
 d.id='ownlist';d.setAttribute('role','listbox');d.style.fontSize=15*z+'px';const rows=[];
 for(const e of q.children){const g=e.tagName=='OPTGROUP';if(g){const h=document.createElement('div');h.className='og';h.textContent=e.label;d.append(h)}
  for(const o of g?e.children:[e]){const b=document.createElement('div');b.className='oo'+(o.selected?' on':'')+(o.disabled?' no':'');b.setAttribute('role','option');b.setAttribute('aria-selected',o.selected);if(o.disabled)b.setAttribute('aria-disabled','true');b.textContent=o.text;b._n=o.index;rows.push(b);d.append(b)}}
 document.body.append(d);d.style.minWidth=Math.max(90*z,r.width)+'px';
 /* under the menu, or over it where there is more room; in a low window as high as the window */
 const under=innerHeight-r.bottom-12,over=r.top-12,want=d.offsetHeight,down=want<=under||under>=over,room=down?under:over,h=Math.min(want,room<190*z?innerHeight-16:room);d.style.maxHeight=h+'px';
 const top=down?r.bottom+4:r.top-4-h;d.style.top=Math.round(Math.max(8,Math.min(top,innerHeight-h-8)))+'px';d.style.left=Math.round(Math.max(8,Math.min(r.left,innerWidth-d.offsetWidth-8)))+'px';
 let at=rows.find(b=>b._n==q.selectedIndex)||null,word='',wT=0;const mark=(b,show)=>{if(at!=b){at?.classList.remove('hv');at=b}if(!b)return;b.classList.add('hv');if(show)b.scrollIntoView({block:'nearest'})};
 if(at){d.scrollTop=at.offsetTop-(d.clientHeight-at.offsetHeight)/2;if(!press)mark(at)}
 const row=e=>{const b=document.elementFromPoint(e.clientX,e.clientY)?.closest?.('#ownlist .oo');return b&&d.contains(b)?b:null},t0=performance.now(),x0=press?.clientX,y0=press?.clientY;
 const L=[],on=(t,f)=>{addEventListener(t,f,true);L.push([t,f])},stop=e=>{e.preventDefault();e.stopImmediatePropagation()};
 /* its help text would come up over the list */
 const tip=q.getAttribute('title');if(tip!=null)q.removeAttribute('title');
 const end=ownEnd=()=>{ownEnd=null;if(tip!=null)q.setAttribute('title',tip);for(const [t,f] of L)removeEventListener(t,f,true);d.remove();if(!document.documentElement.classList.contains('tabbing'))q.blur()};
 const pick=b=>{if(!b||b.classList.contains('no'))return;const n=b._n,m=q.isConnected?q:sel&&document.querySelector(sel);end();if(!m||m.options[n]?.text!=b.textContent||m.selectedIndex==n)return;m.selectedIndex=n;m.dispatchEvent(new Event('change',{bubbles:true}))};
 /* the rest of a click that only closed the list does nothing either */
 const eat=()=>{const E=['mousedown','pointerup','mouseup','click'],off=()=>{for(const t of E)removeEventListener(t,f,true);removeEventListener('pointerdown',off,true)},f=e=>{stop(e);if(e.type=='click')off()};for(const t of E)addEventListener(t,f,true);setTimeout(()=>addEventListener('pointerdown',off,true))};
 on('pointerdown',e=>{if(d.contains(e.target)){e.stopImmediatePropagation();return}stop(e);end();eat()});
 on('mousedown',e=>{if(d.contains(e.target))stop(e)});on('contextmenu',e=>{if(d.contains(e.target))stop(e)});
 on('pointermove',e=>{const b=row(e);if(b||e.target==d)mark(b&&!b.classList.contains('no')?b:null)});
 on('pointerup',e=>{if(!press)return;press=null;const b=row(e);if(b&&(performance.now()-t0>350||Math.hypot(e.clientX-x0,e.clientY-y0)>8))pick(b)});
 on('click',e=>{if(d.contains(e.target)){stop(e);pick(e.target.closest('.oo'))}});
 on('wheel',e=>{if(!d.contains(e.target))end()});
 on('keydown',e=>{if(e.metaKey||e.ctrlKey||e.altKey)return;const k=e.key,l=rows.filter(b=>!b.classList.contains('no')),i=l.indexOf(at);stop(e);
  if(k=='Escape'||k=='Tab')end();else if(k=='Enter'||k==' '&&!word)at?pick(at):end();else if(k=='ArrowDown'||k=='ArrowUp'){const a=rows.indexOf(at),down=k=='ArrowDown';mark(i>=0?l[Math.max(0,Math.min(l.length-1,i+(down?1:-1)))]:down?l.find(b=>rows.indexOf(b)>a):l.filter(b=>rows.indexOf(b)<a).pop()||l[0],true)}
  else if(k=='Home')mark(l[0],true);else if(k=='End')mark(l.at(-1),true);else if(k.length==1){const t=performance.now();word=(t-wT<900?word:'')+k.toLowerCase();wT=t;const b=l.find(b=>b.textContent.toLowerCase().startsWith(word));if(b)mark(b,true)}});
 on('resize',end);on('blur',e=>{if(e.target==window)end()});
 q.focus({preventScroll:true})}
if(DESK&&!PAD){HTMLSelectElement.prototype.showPicker=function(){ownMenu(this)};
 /* where the page has handled the press itself (the key range menus are dragged) this stays out of it */
 document.addEventListener('mousedown',e=>{const q=e.target.closest?.('select');if(!q||e.button||e.ctrlKey||e.defaultPrevented)return;e.preventDefault();if(!q.disabled)ownMenu(q,e)});
 document.addEventListener('keydown',e=>{const q=e.target;if(q.tagName!='SELECT'||ownEnd||e.metaKey||e.ctrlKey||e.altKey||![' ','Enter','ArrowDown','ArrowUp'].includes(e.key))return;e.preventDefault();e.stopPropagation();ownMenu(q)},true)}

/* ---- sizes ---- */
const deskInst=()=>lay=='inst'&&!mixOpen;
function deskFit(){if(PAD){padFit();return}const W=innerWidth,H=innerHeight,w=$('.wrap'),P=$('.plugin');zb=Math.max(.6,Math.min(1.8,W/1266,H/750));zh=Math.max(.431,Math.min(1.8,W/1756,H/1012));
 w.style.zoom=zb;tz(w,zb);w.style.setProperty('--zh',zh);const pw=Math.max(1246,(W-20)/zb),ph=Math.max(738,(H-12)/zb);w.style.width=P.style.width=pw+'px';P.style.height=ph+'px';
 for(const e of [$('.head'),$('.master')]){e.style.zoom=zh/zb;tz(e,zh)}deskZoom();deskArt();deskNames()}
/* the iPad: two drawings, one for 4:3 (iPad 9, and larger on the 13 inch ones) and one for the wider screens (Air 11, Pro 11); .nar is the first one. All of it is scaled to the screen.
   A page that fills the whole screen keeps the strip of the clock and the line at the bottom free; inside a browser window with bars of its own there is nothing to keep free */
let padH=0;
function padFit(){const W=innerWidth,H=innerHeight,w=$('.wrap'),P=$('.plugin'),a=Math.min(screen.width,screen.height),b=Math.max(screen.width,screen.height),full=H>=(W>H?a:b)-3,btn=b/a<1.39&&a<=834,top=full?(btn?23:27):6,bot=full?(btn?6:20):6;padH=H-top-bot;
 zb=Math.max(.45,Math.min(1.8,W/1266,padH/738));zh=Math.max(.4,Math.min(1.8,(W-20)/1337,padH/984));document.body.style.padding=`${top}px 0 ${bot}px`;
 w.style.zoom=zb;tz(w,zb);w.style.setProperty('--zh',zh);w.style.width=P.style.width=(W-20)/zb+'px';P.style.height=padH/zb+'px';P.classList.toggle('nar',(W-20)/zh<1440);
 $('.head').style.zoom=zh/zb;tz($('.head'),zh);deskZoom();deskArt();deskNames()}
/* the row of buttons has the same gap everywhere, also before SETTINGS; the scroll piece above the keys fills the room between KEY RANGE and FIXED */
function padRow(I){const m=I?zh/zb:.938,h=$('.hrow'),r=$('.hr'),G=7.8*zb/zh;$('.master').style.zoom=m;tz($('.master'),m*zb);h.style.gap=G+'px';r.style.flexBasis=190*m*zb/zh+'px';
 const g=r.offsetWidth-$('#setupb').offsetWidth-9-r.lastElementChild.offsetWidth+G;$('.hl').style.gap=Math.max(9,g)+'px';
 if(!I)return;const k=$('.krg'),q=$('.plugin').classList.contains('nar')?15:26,mv=$('.skb .mv');mv.style.paddingLeft=$('.tv').offsetLeft+k.offsetLeft+k.offsetWidth+15+q+'px';mv.style.paddingRight=$('.kc').offsetWidth+11+q+'px'}
function deskZoom(){const I=deskInst(),a=$('.sarea'),s=$('#strips');a.style.zoom=I?zh/zb:1;tz(a,I?zh:zb);a.classList.toggle('din',I);a.classList.toggle('dlow',false);$('#skb').hidden=!I;if(PAD)padRow(I);if(!I){s.style.maxHeight='';return}
 /* four strips fill the room as they do in a window of 1440 x 900; a higher window shows more of them. In a lower one first the keys, then the strips get a little lower */
 const all=a.clientHeight,add=$('#addbar').hidden?0:37,k=$('#skb');const KH=PAD?81.7:98,KM=PAD?66:80,SH=PAD?149.5:155.5;k.style.setProperty('--kh',KH+'px');let room=all-k.offsetHeight-7-add;const lack=4*SH+21-room,kh=lack>0?Math.max(KM,KH-lack):KH;if(kh<KH){k.style.setProperty('--kh',kh+'px');room+=KH-kh}
 const n=Math.max(4,Math.floor((room+7)/(SH+1.5))),h=Math.max(138,(room+7)/n-7);s.style.setProperty('--sh',h+'px');s.style.maxHeight=room+'px';a.classList.toggle('dlow',h<150)}
/* the gray bars beside the title */
function deskArt(){const e=$('.trow .art'),W=e.clientWidth,H=e.clientHeight;if(!W||e._w==W)return;e._w=W;const m=H/2,p=6,w=3.6,N=Math.floor((W-w)/p),mx=m-w/2-.3,K=[.35,.74,1,.68,.84,.53,.62,.4,.55,.8,.95,.6,.88,.5,.72,.44],ss=(a,b,t)=>{t=Math.min(1,Math.max(0,(t-a)/(b-a)));return t*t*(3-2*t)};let d='';
 for(let i=0;i<=N;i++){const t=i/N,x=w/2+i*p,sw=.5+.5*Math.sin(2*Math.PI*(2.6*t+.02)+.6*Math.sin(9*t)),env=(.25+.75*ss(0,.05,t))*(1-.88*Math.pow(t,.85))*(.62+.38*sw),a=Math.max(.05,.66*mx*env*(.35+.65*K[(i*5+(i>>4)*3)%16]));d+=`M${x.toFixed(2)} ${(m-a).toFixed(2)}V${(m+a).toFixed(2)}`}
 e.innerHTML=`<svg width="${W}" height="${H}" aria-hidden="true"><defs><linearGradient id="gd" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="${W}" y2="0">${[[0,'#c3ccd8',.44],[.12,'#bac4d1',.42],[.4,'#a3aebd',.33],[.7,'#8b96aa',.2],[1,'#8b96aa',.04]].map(([o,c,a])=>`<stop offset="${o}" stop-color="${c}" stop-opacity="${a}"/>`).join('')}</linearGradient></defs><path d="${d}" fill="none" stroke="url(#gd)" stroke-width="${w}" stroke-linecap="round"/></svg>`}
/* a long name gets smaller letters: on the strips, beside the ranges, and in two rows beside VELOCITY */
function deskNames(){if(lay!='inst'){for(const e of $$('#strips .nm.long')){fsz(e,'');if(e.scrollWidth>e.clientWidth)fsz(e,Math.max(7.4,9*(e.clientWidth-2)/e.scrollWidth))}return}
 for(const e of $$('#strips .hs .nm')){fsz(e,'');if(e.scrollWidth>e.clientWidth)fsz(e,Math.max(9,13*(e.clientWidth-1)/e.scrollWidth))}
 for(const e of $$('#rnames em')){fsz(e,'');if(e.scrollWidth>e.clientWidth)fsz(e,Math.max(8,10.5*(e.clientWidth-1)/e.scrollWidth))}
 const n=$('#skb .kn0');n.className='kn0';fsz(n,'');let f=17;while(n.scrollWidth>n.clientWidth&&f>13)fsz(n,f-=.5);if(n.scrollWidth>n.clientWidth){n.className='kn0 two';f=12.5;fsz(n,'');while((n.scrollWidth>n.clientWidth||n.scrollHeight>n.clientHeight+1)&&f>8)fsz(n,f-=.25)}}

/* ---- the keyboard and the ranges ---- */
const kScale=()=>KW.n==44?2:1,kFrom=()=>KW.n==44?KW.o/W*100:0,kx=p=>(p-kFrom())*kScale();/* a place on 88 keys, in percent, on what is shown */
const colBar=c=>c.col?STRIP[c.col]:'var(--rl)';
/* called by strips(): everything about the selected instrument */
function desk(){deskLrn();deskZoom();if(lay!='inst')return;const c=ch(),k=$('#skb');if(!c)return;
 k.style.setProperty('--sc',colBar(c));$('#skb .kn0').textContent=nm16(c.n).replace(/-/g,'\u2011');$('#skb .kn0').title=c.n;$('#kfrom').value=c.from;$('#kto').value=c.to;
 const l=st.inst;$('#rnames').innerHTML=l.map((c,i)=>`<em data-rsel="${i}" class="${i==cur?'sel':''}" title="${esc(c.n)}">${esc(nm16(c.n))}</em>`).join('');rows();
 const kb=$('#skeys');if(lastSel!=c.uid){lastSel=c.uid;kb.querySelectorAll('.dn').forEach(e=>e.classList.remove('dn'));[...held.values()].forEach(h=>light(h[0],true))}recolour(kb,layerCl(c));
 keysAt();wheels();deskNames();rowsTo();
 if(deskInst()&&stripTop!=null){const s=$('#strips');if(stripTop&&!s.scrollTop)s.scrollTop=stripTop;stripTop=null}}
const rowHtml=(c,i)=>{const a=kx(EDGE[c.from][0]),b=kx(EDGE[c.to][1]),out=a>=100?1:b<=0?-1:0;return `<div class="rw${i==cur?' sel':''}" data-rsel="${i}" style="--c:${colBar(c)}">${out?`<svg class="${out>0?'r':'l'}" viewBox="0 0 6 8" aria-hidden="true"><path d="${out>0?'M0 0L6 4L0 8Z':'M6 0L0 4L6 8Z'}"/></svg>`:`<b style="left:${a}%;width:${b-a}%"></b>${i==cur?`<s data-rh="from" style="left:${a}%" title="Lowest key: drag"></s><s data-rh="to" style="left:${b}%" title="Highest key: drag"></s>`:''}`}</div>`};
const rows=()=>{$('#rrows').innerHTML=st.inst.map(rowHtml).join('');$('#rv .ocs').innerHTML=whites.filter(m=>m%12==0).map(m=>kx(EDGE[m][0])).filter(x=>x>0&&x<100).map(x=>`<i style="left:${x}%"></i>`).join('')};
/* the ranges scroll together with the strips: both are at the same part of their way */
const ROWH=14.5,RMAX=PAD?4:8;
function rowsTo(){const s=$('#strips'),n=st.inst.length,over=Math.max(0,n-RMAX),free=s.scrollHeight-s.clientHeight;rowAt=over&&free>1?over*Math.min(1,s.scrollTop/free):Math.min(rowAt,over);if(!over)rowAt=0;
 for(const q of ['#rnames','#rrows'])$(q).style.transform=`translateY(${-rowAt*ROWH}px)`;const b=$('#rsc'),i=b.firstElementChild;b.classList.toggle('no',!over);i.style.height=Math.min(1,RMAX/n)*100+'%';i.style.top=over?rowAt/n*100+'%':0}
/* where the 44 keys are */
function keysAt(){const s=kScale(),half=s==2,p=kFrom(),k=$('#skb .kin');k.style.width=s*100+'%';k.style.left=-p*s+'%';$('#skb').classList.toggle('half',half);
 $$('#skeys .b').forEach(e=>{const m=+e.dataset.m,w=whites.indexOf(m+1);/* a black key that would be cut in the middle is not shown */e.style.visibility=half&&(w==KW.o||w==KW.o+WV)?'hidden':''});
 const i=$('#kmini i');i.style.left=p+'%';i.style.width=100/s+'%';$$('[data-kn]').forEach(b=>b.classList.toggle('on',+b.dataset.kn==KW.n));$$('[data-kmode]').forEach(b=>{b.classList.toggle('on',b.dataset.kmode==KW.mode);b.disabled=!half});$$('[data-kgo]').forEach(b=>b.disabled=!half||(b.dataset.kgo<0?KW.o<=0:KW.o>=W-WV))}
let kwT;const saveView=()=>{clearTimeout(kwT);kwT=setTimeout(()=>store.put('misc',{key:'view',data:{colStyle,kw:{...KW}}}).catch(()=>{}),300)};
const keysGo=o=>{KW.o=Math.max(0,Math.min(W-WV,o));keysAt();rows();saveView()};
/* an instrument is selected at its range, its name or its hand; the strip comes into view */
function pick(i){if(i==cur||!st.inst[i])return;cur=i;strips();const e=$(`#strips .hs[data-i="${i}"]`),s=$('#strips'),t=e.offsetTop-s.offsetTop;if(t<s.scrollTop)s.scrollTop=t;else if(t+e.offsetHeight>s.scrollTop+s.clientHeight)s.scrollTop=t+e.offsetHeight-s.clientHeight;if(open||eqOpen)all()}
function setRange(h,m){const c=ch();c[h]=m;if(c.from>c.to)c[h=='from'?'to':'from']=m;rangeShow()}
function rangeShow(){const c=ch();$('#kfrom').value=c.from;$('#kto').value=c.to;const r=$$('#rrows .rw')[cur];if(r)r.outerHTML=rowHtml(c,cur);recolour($('#skeys'),layerCl(c));dirty()}

/* ---- PITCH and MOD: for the selected instrument. They also show what the wheels of the MIDI keyboard do ---- */
const wheels=()=>{const c=ch(),p=$('#wpitch i'),m=$('#wmod i');if(!c)return;p.style.top=50-bendAt/2*34+'%';m.style.top=84-(modAt.get(c.uid)??modIn)/127*68+'%'};
function wheelIn(n,v,c){const o=lay=='inst'&&ch();if(n==1){modAt.clear();modIn=v}else bendAt=v;if(o&&(!o.mch||o.mch==c))wheels()}
if(DESK){
 const S=$('#skb');
 S.addEventListener('pointerdown',e=>{if(e.button)return;const g=s=>e.target.closest(s);let t;
  if(t=g('[data-rh]')){const h=t.dataset.rh,r=$('#rv').getBoundingClientRect(),c=ch();track(e,(dy,dx,ev)=>{const m=keyAt((ev.clientX-r.left)/r.width*100/kScale()+kFrom()),v=h=='from'?Math.min(m,c.to):Math.max(m,c.from);if(v!=c[h]){c[h]=v;rangeShow()}},()=>{rows();if(open)voice()},$('#rv'));return}
  if(t=g('[data-rsel]')){const i=+t.dataset.rsel;if(e.pointerType=='mouse'){pick(i);return}
   /* a finger: a tap selects, sliding up or down scrolls the instruments */const s=$('#strips'),s0=s.scrollTop,free=s.scrollHeight-s.clientHeight,over=Math.max(1,st.inst.length-RMAX)*ROWH*zh;let mv=false;track(e,dy=>{if(mv||=Math.abs(dy)>7)s.scrollTop=s0+dy/over*free},()=>{if(!mv&&!cancelled)pick(i)},$('#rv'));return}
  if(g('#wpitch')){const c=ch(),r=$('#wpitch').getBoundingClientRect();host.wake();track(e,dy=>{const x=Math.max(-2,Math.min(2,dy/r.height*5));if(x!=bendAt){bendAt=x;host.send({t:'wheel',id:c.uid,x});wheels()}},()=>{bendAt=0;host.send({t:'wheel',id:c.uid,x:0});wheels()},$('#wpitch'));return}
  if(g('#wmod')){const c=ch(),r=$('#wmod').getBoundingClientRect(),v0=modAt.get(c.uid)??modIn;track(e,dy=>{const v=Math.max(0,Math.min(127,Math.round(v0+dy/r.height*160)));if(v!=modAt.get(c.uid)){modAt.set(c.uid,v);host.send({t:'wheel',id:c.uid,mod:v});wheels()}},null,$('#wmod'));return}
  if(g('#kmini')){if(KW.n!=44)return;const r=$('#kmini').getBoundingClientRect(),i=$('#kmini i').getBoundingClientRect();let o0=KW.o;if(e.clientX<i.left||e.clientX>i.right)keysGo(o0=Math.round((e.clientX-r.left-i.width/2)/r.width*W));track(e,(dy,dx,ev)=>keysGo(Math.round(o0+(ev.clientX-e.clientX)/r.width*W)),null,$('#kmini'));return}
  if(g('#rsc')){const s=$('#strips'),r=$('#rsc').getBoundingClientRect(),i=$('#rsc i').getBoundingClientRect(),free=r.height-i.height,max=s.scrollHeight-s.clientHeight;if(free<1||max<1)return;if(e.clientY<i.top||e.clientY>i.bottom)s.scrollTop=(e.clientY-r.top-i.height/2)/free*max;const s0=s.scrollTop;track(e,(dy,dx,ev)=>{s.scrollTop=s0+(ev.clientY-e.clientY)/free*max},null,$('#rsc'));return}
  if(t=g('#skeys [data-m]')){const c=ch();
   if(KW.n==44&&KW.mode=='scroll'){/* a tap plays, sliding moves the keyboard: the note waits a moment to know which of the two it is */
    const r=$('#kwin').getBoundingClientRect(),o0=KW.o,id='p'+e.pointerId,n=+t.dataset.m,v=velAt(e.clientY,t);let moved=false,on=false;host.wake();
    const play=()=>{if(on||moved)return;on=true;if(c.pad.on)padPress(cur,n%12);else{held.set(id,[n,c.uid]);noteOn(n,v,c.uid)}},T=setTimeout(play,90);
    track(e,(dy,dx,ev)=>{const d=ev.clientX-e.clientX;if(!moved&&Math.abs(d)<6)return;moved=true;clearTimeout(T);release(id);const o=Math.max(0,Math.min(W-WV,o0-d/r.width*WV));KW.o=o;keysAt();rows()},
     ()=>{clearTimeout(T);if(moved)keysGo(Math.round(KW.o));else if(on)release(id);else{play();setTimeout(()=>release(id),160)}},$('#kwin'));return}
   if(c.pad.on)padPress(cur,t.dataset.m%12);else glide(e,t,c)}});
 S.addEventListener('click',e=>{const g=s=>e.target.closest(s);let t;if(g('#tap'))tapTempo();else if(t=g('[data-kn]')){KW.n=+t.dataset.kn;keysAt();rows();saveView()}else if(t=g('[data-kmode]')){KW.mode=t.dataset.kmode;keysAt();saveView()}else if(t=g('[data-kgo]'))keysGo(Math.round(KW.o)+ +t.dataset.kgo)});
 /* FROM and TO: dragged up and down like VELOCITY, a click or a tap opens the list (version 30). A mouse would open it on the way down, so the list waits until the button is let go;
    on a tablet the menu itself gets no touches (Safari keeps the finger that lands on a menu), so the field works like VELOCITY and opens the list after a tap */
 /* Safari cannot open the list of a menu from a script: a small list of our own. On the computer every menu opens that list (ownMenus below) */
 if(PAD&&!('showPicker' in HTMLSelectElement.prototype))HTMLSelectElement.prototype.showPicker=function(){document.getElementById('ownlist')?.remove();const q=this,r=q.getBoundingClientRect(),d=document.createElement('div');d.id='ownlist';d.tabIndex=-1;
  d.innerHTML=[...q.options].map((o,i)=>`<button${i==q.selectedIndex?' class="on"':''} data-n="${i}"></button>`).join('');[...d.children].forEach((b,i)=>b.textContent=q.options[i].text);document.body.append(d);
  const h=Math.min(PAD?440:320,innerHeight-16);d.style.maxHeight=h+'px';d.style.left=Math.min(r.left,innerWidth-d.offsetWidth-8)+'px';d.style.top=Math.max(8,r.top-Math.min(h,d.offsetHeight)-4)+'px';d.querySelector('.on')?.scrollIntoView({block:'center'});
  const end=()=>{d.remove();removeEventListener('pointerdown',away,true);removeEventListener('keydown',esc0,true)},away=e=>{if(!d.contains(e.target))end()},esc0=e=>{if(e.key=='Escape'){e.stopPropagation();end()}};
  addEventListener('pointerdown',away,true);addEventListener('keydown',esc0,true);d.onclick=e=>{const b=e.target.closest('button');if(!b)return;q.selectedIndex=+b.dataset.n;end();q.dispatchEvent(new Event('change',{bubbles:true}))}};
 let kdMoved=0;S.addEventListener('mousedown',e=>{if(e.button==0&&e.target.closest('.kd')&&'showPicker' in HTMLSelectElement.prototype)e.preventDefault()});
 for(const k of $$('#skb .kd'))k.addEventListener('pointerdown',e=>{const q=k.querySelector('select'),mouse=e.pointerType=='mouse';if(e.button||mouse&&!('showPicker' in q))return;const h=q.id=='kfrom'?'from':'to',c=ch(),v0=c[h];let on=false;kdMoved=0;
  const f=ev=>{if(ev.pointerId!=e.pointerId)return;const dy=(e.clientY-ev.clientY)*(ev.shiftKey?.2:1);if(!on){if(Math.abs(dy)<5)return;on=true;k.classList.add('drg');host.wake()}ev.preventDefault();const v=Math.max(21,Math.min(108,Math.round(v0+dy*LIM.from[2])));if(v!=c[h]&&c==ch())setRange(h,v)},
  u=ev=>{if(ev.pointerId!=e.pointerId)return;for(const [t,x] of [['pointermove',f],['pointerup',u],['pointercancel',u]])removeEventListener(t,x);k.classList.remove('drg');if(on){kdMoved=performance.now();rows();if(open)voice()}else if((mouse||PAD)&&ev.type=='pointerup'){q.focus({preventScroll:true});try{q.showPicker()}catch{}}};
  try{q.setPointerCapture(e.pointerId)}catch{}addEventListener('pointermove',f);addEventListener('pointerup',u);addEventListener('pointercancel',u)});
 S.addEventListener('click',e=>{if(e.target.closest('.kd')&&performance.now()-kdMoved<400){e.preventDefault();e.stopPropagation()}},true);
 S.addEventListener('change',e=>{const h={kfrom:'from',kto:'to'}[e.target.id];if(h){setRange(h,+e.target.value);rows();if(open)voice()}});
 S.addEventListener('wheel',e=>{if(e.target.closest('.rb,.nms,.rsc'))$('#strips').scrollTop+=e.deltaY;else if(KW.n==44&&e.target.closest('.kwin,.mv')&&Math.abs(e.deltaX)>Math.abs(e.deltaY)){e.preventDefault();keysGo(Math.max(0,Math.min(W-WV,Math.round(KW.o+Math.sign(e.deltaX)))))}},{passive:false});
 $('#strips').addEventListener('scroll',()=>{if(deskInst())rowsTo()});
 /* one MIDI LEARN for everything: on the strips, the effects and the master, and in LIVE VIEW */
 $('#glearn').addEventListener('click',()=>{mSel=null;pLearn=setLearn=false;if(mixOpen){mLearn=!mLearn;if(mLearn)host.wake();mixer()}else{sLearn=sLearn?null:'all';if(sLearn)host.wake();strips()}})}
function deskLrn(){const on=fxLrn(),b=$('#glearn');b.textContent=on?'● DONE':'MIDI LEARN';b.classList.toggle('armed',on);b.setAttribute('aria-pressed',on);hint();if(on||wasLrn)drawFx();wasLrn=on}
