/* The page in its real window: this runs inside the standalone app (see window.sh). STEP comes from window.sh:
   1 a new copy, 2 after the page was opened again, 3 after the app was started again, 4 (open-window.py) only the page, for machines without a sound card */
(async()=>{
const B=__JUCE__.backend,open=new Map();let n=9e6;B.addEventListener('gab',t=>{const {k,v}=JSON.parse(t);if(k=='done')open.get(v.i)?.(v.r)});
const ask=(f,a=null)=>new Promise(r=>{open.set(++n,r);B.emitEvent('gab',JSON.stringify({i:n,f,a}).replace(/[^\x00-\x7f]/g,c=>'\\u'+c.charCodeAt(0).toString(16).padStart(4,'0')))}),W=t=>new Promise(r=>setTimeout(r,t)),$=q=>document.querySelector(q),$$=q=>[...document.querySelectorAll(q)];
const t0=performance.now(),log=x=>ask('log',((performance.now()-t0)/1000).toFixed(1).padStart(5)+' '+x);let bad=0;const ok=(c,m)=>{if(!c)bad++;return log((c?'ok     ':'FAILED ')+m)};
window.addEventListener('error',e=>ok(false,'page error: '+e.message+' '+e.lineno));window.addEventListener('unhandledrejection',e=>ok(false,'page error: '+(e.reason?.message||e.reason)));
const ev=(e,t,x,y,o)=>e.dispatchEvent(new PointerEvent(t,{bubbles:true,cancelable:true,pointerId:1,isPrimary:true,button:0,buttons:t=='pointerup'?0:1,clientX:x,clientY:y,...o}));
const mid=e=>{const r=e.getBoundingClientRect();return [r.left+r.width/2,r.top+r.height/2]};
const click=q=>{const e=$(q);if(!e)return ok(false,'nothing to click: '+q);const [x,y]=mid(e);ev(e,'pointerdown',x,y);ev(e,'pointerup',x,y);e.dispatchEvent(new MouseEvent('click',{bubbles:true,cancelable:true,clientX:x,clientY:y}));return W(150)};
const T=q=>$(q)?.innerText||'',shown=q=>{const e=$(q);return !!e&&!!e.offsetWidth},pickKit=async v=>{const e=$('#kit');e.value=v;e.dispatchEvent(new Event('change',{bubbles:true}));await W(700)};
const key=async k=>{document.dispatchEvent(new KeyboardEvent('keydown',{key:k,bubbles:true}));await W(200)};
const midi=async(...d)=>{await ask('midi',d);await W(60)},level=async i=>{let m=0;for(let k=0;k<14;k++){m=Math.max(m,+$(`#strips .meter[data-lv="${i}"]`)?.style.getPropertyValue('--m')||0);await W(25)}return m};
const state=()=>ask('state'),V=k=>T(`.hs[data-i="0"] [data-k=${k}] .v`);
const straight=async m=>{const r=q=>$(q).getBoundingClientRect(),a=r('.sarea'),b=r('#master');await ok(a.bottom<=b.bottom+.6&&a.bottom>b.bottom-24,m+': strips end with the master box, or above their scroll bar ('+a.bottom.toFixed(1)+', '+b.bottom.toFixed(1)+')')};
const inside=async m=>{const w=$('.head').getBoundingClientRect(),l=[...$('.head').children].filter(e=>e.offsetWidth).map(e=>e.getBoundingClientRect());await ok(l.every((r,i)=>r.right<=w.right+.6&&(!i||r.left>=l[i-1].right+3)),m+': the top row fits')};
try{
if(STEP==1){
 await log(navigator.userAgent+', '+innerWidth+' x '+innerHeight);
 await ok($$('.strip').length==11,'a new copy starts with 11 drum strips');await inside('drums');await straight('drums');
 let s=await state();await ok(s.lay=='drum','the engine is in the drum layout');
 await midi(0x90,36,110);await ok(await level(0)==0,'the empty kick is silent');
 await ask('dropped',{files:['a tone.wav'],x:mid($('.strip'))[0],y:mid($('.strip'))[1]});await W(900);await midi(0x90,36,120);await ok(await level(0)>.2,'a dropped sample plays with C1: '+T('#toast'));
 await click('[data-ms=mute][data-c="0"]');await midi(0x90,36,120);await W(2500);await midi(0x90,36,120);await ok(await level(0)<.05,'mute silences it');await click('[data-ms=mute][data-c="0"]');
 await click('[data-voice="1"]');await ok(shown('#pop'),'VOICE opens');await ask('picked',['b tone.wav']);await click('#slots [data-load="0"]');await W(700);await ok(/b tone/.test(T('#slots')),'a picked sample is in the list');
 await ask('picked',['broken.wav']);await click('#slots [data-load="1"]');await W(700);await ok(/broken/.test(T('#toast')),'an unreadable file is named: '+T('#toast'));await key('Escape');
 await midi(0x90,38,120);await ok(await level(1)>.2,'and play');
 await click('#ksaveas');$('#askname').value='Test Kit \u00e4\u0436';$('#askname').dispatchEvent(new Event('input',{bubbles:true}));await click('#ask .btn');await W(500);await ok($('#kit').value=='=Test Kit \u00e4\u0436','kit saved: '+$('#kit').value);
 await pickKit('');await midi(0x90,36,120);await ok(await level(0)>.2,'the built-in kit plays');await pickKit('=Test Kit \u00e4\u0436');await midi(0x90,38,120);await ok(await level(1)>.2,'the saved kit comes back');
 /* instruments */
 await click('[data-lay=inst]');await inside('instruments');s=await state();await ok(s.lay=='inst','the engine follows into the instrument layout');
 await midi(0x90,60,110);await ok(await level(0)>.05,'the first instrument plays');await midi(0x80,60,0);
 await ask('picked',['sfz/piano.sfz']);await click('[data-voice="0"]');await click('#sfzopen');await click('#picksfz');await W(900);await ok(/2 samples|2 regions/.test(T('#sfz')),'the SFZ file finds its samples by itself: '+T('#sfz .stat').replace(/\s+/g,' '));await click('#sload');await W(900);
 await key('Escape');await W(200);await midi(0x90,64,110);await ok(await level(0)>.05,'and plays');await midi(0x80,64,0);
 await click('#addbar');if(shown('#gal'))await click('#ggrid [data-g]');await W(200);await ask('picked',['test.sf2']);await click('[data-voice="1"]');await click('#sf2open');await click('#picksf2');await W(900);
 await ok($$('[data-f2]').length==3,'three instruments in the SoundFont file');const t=performance.now();await click('[data-f2]');await click('#f2load');await W(1200);await key('Escape');await W(200);await midi(0x90,60,110);await ok(await level(1)>.05,'and the chosen one plays');await midi(0x80,60,0);
 /* a folder of samples, spread over the keys */
 await click('#addbar');if(shown('#gal'))await click('#ggrid [data-g]');await W(200);await ask('picked',['keys']);await click('[data-voice="2"]');await click('#folder');await click('#pickdir');await W(600);await ok(/2 samples/.test(T('#map')),'a folder is read');await click('#mload');await W(900);await key('Escape');await key('Escape');
 await midi(0x90,60,110);await ok(await level(2)>.05,'and plays');await midi(0x80,60,0);
 /* MIDI LEARN on the strip */
 await click('[data-slearn="0"]');const v=V('cut');let cc=20;for(const c of ['cut','pan','fv','mute','edit']){await click(`.hs [data-mid="0.${c}"]`);await midi(0xb0,cc,100);await midi(0xb0,cc++,0)}
 await ok($$('.hs .mb:not(.none)').length==5,'five controls learned: '+$$('.hs .mb:not(.none)').map(e=>e.textContent).join(' '));await ok(V('cut')==v,'nothing moved while learning');await click('[data-slearn="0"]');
 await midi(0xb0,20,0);await ok(V('cut')=='20 Hz','the controller turns the cutoff: '+V('cut'));await midi(0xb0,20,127);await midi(0xb0,21,64);await ok(V('pan')=='C','pan centre is exact');
 await midi(0xb0,24,127);await midi(0xb0,24,0);await W(150);await ok(shown('#pop'),'EDIT opens with a press');await midi(0xb0,24,127);await midi(0xb0,24,0);await W(150);await ok(!shown('#pop'),'and closes with the next');
 await midi(0xb0,22,0);await midi(0x90,64,110);await ok(await level(0)<.02,'the fader at the bottom is silent');await midi(0x80,64,0);await midi(0xb0,22,95);
 await click('#mixbtn');await ok(shown('#mix'),'LIVE VIEW opens');await key('Escape');await W(900);
 s=await state();window.__s=0;await log('strips known to the engine: '+(s.strips?Object.keys(s.strips).length:JSON.stringify(Object.keys(s))));0
}else if(STEP==4){
 await log(navigator.userAgent+', '+innerWidth+' x '+innerHeight+', '+T('#ssnd'));
 await ok($$('.strip').length==11,'a new copy starts with 11 drum strips');await inside('drums');await straight('drums');const s=await state();await ok(s.lay=='drum'&&Object.keys(s.strips).length>=11,'the engine knows them');
 await ask('dropped',{files:['a tone.wav'],x:mid($('.strip'))[0],y:mid($('.strip'))[1]});await W(1500);await click('[data-voice="0"]');await ok(/a tone/.test(T('#slots')),'a dropped sample is in the list');
 await ask('picked',['b tone.wav']);await click('#slots [data-load="1"]');await W(1500);await ok(/b tone/.test(T('#slots')),'a picked one too');await key('Escape');
 await click('#ksaveas');$('#askname').value='Test Kit \u00e4\u0436';$('#askname').dispatchEvent(new Event('input',{bubbles:true}));await click('#ask .btn');await W(700);await ok($('#kit').value=='=Test Kit \u00e4\u0436','kit saved: '+$('#kit').value);
 await click('[data-lay=inst]');await inside('instruments');await ask('picked',['test.sf2']);await click('[data-voice="0"]');await click('#sf2open');await click('#picksf2');await W(1500);await ok($$('[data-f2]').length==3,'a SoundFont file is read');await key('Escape');await key('Escape');
 await click('[data-slearn="0"]');await ok(T('[data-slearn="0"]').includes('DONE'),'MIDI LEARN starts');await click('[data-slearn="0"]');await click('[data-lay=drum]');await ask('size',{w:1200,h:700});await W(800);await ok(Math.abs(innerWidth-1200)<3,'the window can be resized: '+innerWidth+' x '+innerHeight);await straight('resized');
 const hits=async m=>{const l=['#reset','#ksave','.strip [data-ms=mute]','#master .mk'].filter(q=>{const e=$(q),h=document.elementFromPoint(...mid(e));return !(h&&e.contains(h))}).map(q=>q+' '+mid($(q)).map(Math.round)+' '+document.elementFromPoint(...mid($(q)))?.outerHTML.slice(0,60));await ok(!l.length,m+': everything is where it is measured '+l)};await hits('small');await ask('size',{w:1360,h:900});await W(800);await straight('large');await hits('large')
}else{
 await log(innerWidth+' x '+innerHeight);
 await ok($$('.hs').length==3,'all three instruments are still there');await inside('instruments');await midi(0x90,64,110);await ok(await level(0)>.05,'the SFZ piano still plays');await midi(0x80,64,0);await midi(0x90,60,110);await ok(await level(1)>.05,'the SoundFont too');await midi(0x80,60,0);
 await midi(0xb0,20,0);await ok(V('cut')=='20 Hz','links are still there');await midi(0xb0,20,127);
 await click('[data-lay=drum]');await midi(0x90,36,120);await ok(await level(0)>.2,'the drums too');await straight('drums');await ok([...$('#kit').options].some(o=>o.value=='=Test Kit \u00e4\u0436'),'the kit is in the list');
 if(STEP==3){await pickKit('=Test Kit \u00e4\u0436');await click('#kfiles');await W(300);await click('[data-fd^="Test Kit"]');await click('[data-qa="0"]');await W(300);await key('Escape');await ok(![...$('#kit').options].some(o=>o.value=='=Test Kit \u00e4\u0436'),'the kit can be deleted')}
 await click('[data-lay=inst]');await W(300)}
}catch(e){await ok(false,'stopped: '+e.message)}
await log(bad?bad+' FAILED, END '+STEP:'all fine, END '+STEP);
})()
