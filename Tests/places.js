/* Runs inside the app, sent by places.py. Where things are is asked from the screen (elementFromPoint), never from the page's own
   measurements: version 0.3.0 measured wrongly on a Mac, and a test that trusts the page makes the same mistake and sees nothing. */
(async()=>{
const B=__JUCE__.backend,open=new Map();let n=8e6;
if(!window.__places){window.__places={open:null};B.addEventListener('gab',t=>{const {k,v}=JSON.parse(t.replace(/~[0-3]/g,x=>'~\\\'"'[x[1]]));if(k=='done')window.__places.open?.get(v.i)?.(v.r)});addEventListener('mousemove',e=>{window.__places.at=[e.clientX,e.clientY]},true)}
window.__places.open=open;
const ask=(f,a=null)=>new Promise(r=>{open.set(++n,r);B.emitEvent('gab',JSON.stringify({i:n,f,a}).replace(/[^\x00-\x7f]/g,c=>'\\u'+c.charCodeAt(0).toString(16).padStart(4,'0')))}),W=t=>new Promise(r=>setTimeout(r,t)),$=q=>document.querySelector(q),$$=q=>[...document.querySelectorAll(q)];
const say=o=>ask('log','@__ID__ '+JSON.stringify(o)),shown=e=>!!e&&!!e.offsetWidth,db=()=>$('.hs .hf .db')?.textContent;
const nm=e=>e.tagName.toLowerCase()+(e.id?'#'+e.id:typeof e.className=='string'&&e.className?'.'+e.className.trim().split(/\s+/)[0]:'');
/* the part of the screen that answers for a thing */
const area=(q,s=3)=>{const e=typeof q=='string'?$(q):q;let b=null;for(let y=1;y<innerHeight;y+=s)for(let x=1;x<innerWidth;x+=s){const h=document.elementFromPoint(x,y);if(h&&e.contains(h)){b??=[x,y,x,y];b[0]=Math.min(b[0],x);b[1]=Math.min(b[1],y);b[2]=Math.max(b[2],x);b[3]=Math.max(b[3],y)}}return b};
const check=()=>{const bad={};let pts=0;
 for(let y=2;y<innerHeight;y+=6)for(let x=2;x<innerWidth;x+=6){const e=document.elementFromPoint(x,y);if(!e||e==document.body||e==document.documentElement||e instanceof SVGElement)continue;pts++;
  const r=e.getBoundingClientRect(),d=Math.max(r.left-x,x-r.right,r.top-y,y-r.bottom);/* some things can be held a little beside what is drawn */if(d>32){const k=nm(e);bad[k]=Math.max(bad[k]||0,Math.round(d))}}
 /* nothing in the effects' column may leave its own box */
 const out=[];for(const b of $$('.fxbox,#master')){if(!shown(b))continue;const o=b.getBoundingClientRect();for(const k of b.querySelectorAll('.knob,.k,.v,.db')){if(!shown(k))continue;const r=k.getBoundingClientRect();if(r.bottom>o.bottom+1.5||r.right>o.right+1.5||r.left<o.left-1.5||r.top<o.top-1.5)out.push(nm(b)+' '+k.textContent.slice(0,14))}}
 /* words of buttons stay inside */
 for(const b of $$('.btn,.mode button,.far')){if(!shown(b))continue;if(b.scrollWidth>b.clientWidth+2||b.scrollHeight>b.clientHeight+3)out.push('words '+(b.textContent||'').slice(0,16))}
 /* the same for every word in a button, a menu or a window: nothing is wider than the box it is in */
 for(const b of $$('.sm,.combo,.out,.lb,.ld,.learn,.topb,.kseg button,.map .r,.map .ph,.pop .ph,.pop .top,.dfoot,.mod .dknobs')){if(!shown(b)||b.scrollWidth<1)continue;const o=b.getBoundingClientRect();
  for(const k of b.querySelectorAll('span,button,.lbl,b')){if(!shown(k)||k.closest('.mb'))continue;const r=k.getBoundingClientRect();if(r.right>o.right+2||r.left<o.left-2)out.push('sticks out '+nm(k)+' '+k.textContent.trim().slice(0,14))}
  if(b.scrollWidth>b.clientWidth+2&&getComputedStyle(b).overflowX!='hidden')out.push('words '+nm(b)+' '+(b.textContent||'').trim().slice(0,14))}
 /* the value of a menu, as wide as it is drawn */
 for(const s of $$('select')){if(!shown(s)||s.id=='kit'||s.id=='picker')continue;const c=getComputedStyle(s),t=document.createElement('span');t.style.cssText='position:absolute;white-space:pre;visibility:hidden';for(const k of ['fontFamily','fontSize','fontWeight','letterSpacing','fontSizeAdjust'])t.style[k]=c[k];
  t.textContent=s.options[s.selectedIndex]?.text||'';s.parentElement.append(t);const have=s.offsetWidth-parseFloat(c.paddingLeft)-parseFloat(c.paddingRight),w=t.offsetWidth;t.remove();if(w>have+1.5)out.push(`menu ${Object.keys(s.dataset)[0]||s.id} "${s.options[s.selectedIndex]?.text}" ${w} in ${have}`)}
 /* SETTINGS starts at the line of FX 1, the counter ends where FX 1 ends */
 const se=$('#setupb').getBoundingClientRect(),fx=$('#fxb0').getBoundingClientRect(),ct=$('#count').parentNode.getBoundingClientRect();if(Math.abs(se.left-fx.left)>1.5||Math.abs(ct.right-fx.right)>1.5)out.push(`SETTINGS ${se.left.toFixed(1)}, FX 1 ${fx.left.toFixed(1)}; counter ends ${ct.right.toFixed(1)}, FX 1 ${fx.right.toFixed(1)}`);
 /* bars at the window's edge cover a part of it, and the Mac shows them with every mouse */
 const r=document.body,bar=[innerWidth-r.clientWidth,innerHeight-r.clientHeight];if(bar[0]>0||bar[1]>0)out.push('scroll bars '+bar);
 return {pts,wrong:bad,out:[...new Set(out)].slice(0,8)}};
const wins=()=>[...$$('.pop,.map,.gal')].filter(shown);
/* every kind of menu that can be seen: a press opens the page's own list, inside the window; a choice arrives, a gray one does not */
const menus=async()=>{const top=wins().pop(),did={},out=[],key=e=>e.id?'#'+e.id:(a=>`[${a.name}="${a.value}"]`)([...e.attributes].find(a=>a.name.startsWith('data-')));
 for(const q of [...(top||document).querySelectorAll('select')].filter(shown).map(key)){const kind=q.replace(/[\d.]+/g,'');if(did[kind]||/kit|fxt|setsel|picker|data-au|data-sk/.test(q))continue;did[kind]=1;const e=()=>[...$$(q)].filter(shown).pop(),was=e().selectedIndex;if(e().options.length<2)continue;
  if(e().dispatchEvent(new MouseEvent('mousedown',{bubbles:true,cancelable:true,button:0,clientX:5,clientY:5})))out.push(q+': the system would open its own list');await W(60);if(q=='#kfrom'||q=='#kto'){e().showPicker();await W(60)}
  const d=$('#ownlist');if(!d){out.push(q+': no list');continue}
  const r=d.getBoundingClientRect(),rows=[...d.querySelectorAll('.oo')];if(r.left<0||r.top<0||r.right>innerWidth||r.bottom>innerHeight)out.push(q+' list outside the window');if(rows.length!=e().options.length)out.push(q+' rows '+rows.length);if(rows.some(x=>x.scrollWidth>x.clientWidth+1))out.push(q+' words cut in the list');
  const no=rows.find(x=>x.classList.contains('no'));if(no){no.click();await W(40);if(!$('#ownlist')||e().selectedIndex!=was)out.push(q+' a gray one was taken')}
  const t=rows.findIndex((x,i)=>i!=was&&!x.classList.contains('no'));if(t<0){document.body.dispatchEvent(new KeyboardEvent('keydown',{key:'Escape',bubbles:true}));await W(40);if($('#ownlist'))out.push(q+' Esc');continue}
  rows[t].click();await W(120);if($('#ownlist'))out.push(q+' stays open');if(e()&&e().selectedIndex!=t)out.push(`${q} chose ${t}, is ${e().selectedIndex}`);if(e()){e().selectedIndex=was;e().dispatchEvent(new Event('change',{bubbles:true}));await W(60)}}
 return {menus:Object.keys(did).join(' '),out}};
/* a click and a drag made by the page itself, at the place that the screen gave */
const ev=(t,x,y)=>(document.elementFromPoint(x,y)||document.body).dispatchEvent(new PointerEvent(t,{bubbles:true,cancelable:true,pointerId:1,pointerType:'mouse',isPrimary:true,button:0,buttons:t=='pointerup'?0:1,clientX:x,clientY:y}));
try{
if(__DO__=='start'){$('[data-lay=inst]').click();await W(400);for(let i=0;i<3&&$$('.hs').length<4;i++){$('#addbar').click();await W(300)}await say({agent:navigator.userAgent,strips:$$('.hs').length})}
else if(__DO__=='size'){await ask('size',{w:__ARG__[0],h:__ARG__[1]});await W(900);await say({w:innerWidth,h:innerHeight,screen:[screen.width,screen.height]})}
else if(__DO__=='click'){for(const q of __ARG__){$(q).click();await W(450)}await say({})}
else if(__DO__=='check')await say(check());
else if(__DO__=='menus')await say(await menus());
else if(__DO__=='open'){for(const q of __ARG__){$(q).click();await W(350)}await say({shown:wins().map(nm)})}
else if(__DO__=='close'){for(let i=0;i<4&&wins().length;i++){wins().pop().querySelector('.x').click();await W(200)}await say({left:wins().length})}
else if(__DO__=='pick0'){const e=$('[data-mch="0"]');e.value='0';e.dispatchEvent(new Event('change',{bubbles:true}));await say({})}
else if(__DO__=='where'){const e=[...$$(__ARG__[0])].filter(shown)[__ARG__[1]||0];await say({a:e&&__ARG__[2]!="no"?area(e,5):null,list:!!$('#ownlist'),value:$('[data-mch="0"]')?.value})}
else if(__DO__=='fader'){const a=area('.hs .hf .fader'),y=(a[1]+a[3])/2,at=f=>a[0]+(a[2]-a[0])*f,v=[db()];ev('pointerdown',at(.3),y);v.push(db());ev('pointermove',at(.5),y);v.push(db());ev('pointermove',at(.75),y);v.push(db());ev('pointerup',at(.75),y);await say({v,a})}
else if(__DO__=='target'){const a=area('.hs .hf .fader');await say({a,db:db()})}
else if(__DO__=='mouse')await say({at:window.__places.at||null,db:db()});
}catch(e){await say({error:e.message+' '+(e.stack||'').slice(0,200)})}
})()
