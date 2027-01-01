/* The page in its real window: this runs inside the standalone app (see window.sh). STEP comes from window.sh:
   1 a new copy, 2 after the page was opened again, 3 after the app was started again, 4 (open-window.py) only the page, for machines without a sound card */
(async()=>{
const B=__JUCE__.backend,open=new Map();let n=9e6;B.addEventListener('gab',t=>{const {k,v}=JSON.parse(t.replace(/~[0-3]/g,x=>'~\\\'"'[x[1]]));if(k=='done')open.get(v.i)?.(v.r)});
const ask=(f,a=null)=>new Promise(r=>{open.set(++n,r);B.emitEvent('gab',JSON.stringify({i:n,f,a}).replace(/[^\x00-\x7f]/g,c=>'\\u'+c.charCodeAt(0).toString(16).padStart(4,'0')))}),W=t=>new Promise(r=>setTimeout(r,t)),$=q=>document.querySelector(q),$$=q=>[...document.querySelectorAll(q)];
const t0=performance.now(),log=x=>ask('log',((performance.now()-t0)/1000).toFixed(1).padStart(5)+' '+x);let bad=0;const ok=(c,m)=>{if(!c)bad++;return log((c?'ok     ':'FAILED ')+m)};
window.addEventListener('error',e=>ok(false,'page error: '+e.message+' '+e.lineno));window.addEventListener('unhandledrejection',e=>ok(false,'page error: '+(e.reason?.message||e.reason)));
const ev=(e,t,x,y,o)=>e.dispatchEvent(new PointerEvent(t,{bubbles:true,cancelable:true,pointerId:1,isPrimary:true,button:0,buttons:t=='pointerup'?0:1,clientX:x,clientY:y,...o}));
const mid=e=>{const r=e.getBoundingClientRect();return [r.left+r.width/2,r.top+r.height/2]};
const click=q=>{const e=$(q);if(!e)return ok(false,'nothing to click: '+q);const [x,y]=mid(e);ev(e,'pointerdown',x,y);ev(e,'pointerup',x,y);e.dispatchEvent(new MouseEvent('click',{bubbles:true,cancelable:true,detail:1,clientX:x,clientY:y}));return W(150)};
const T=q=>$(q)?.innerText||'',shown=q=>{const e=$(q);return !!e&&!!e.offsetWidth},pickKit=async v=>{const e=$('#kit');e.value=v;e.dispatchEvent(new Event('change',{bubbles:true}));await W(700)};
const key=async k=>{document.dispatchEvent(new KeyboardEvent('keydown',{key:k,bubbles:true}));await W(200)};
const midi=async(...d)=>{await ask('midi',d);await W(60)},level=async i=>{let m=0;for(let k=0;k<14;k++){m=Math.max(m,+$(`${shown('#mix')?'#mix':'#strips'} .meter[data-lv="${i}"]`)?.style.getPropertyValue('--m')||0);await W(25)}return m};
const state=()=>ask('state'),V=k=>T(`.hs[data-i="0"] [data-k=${k}] .v`);
const straight=async m=>{const r=q=>$(q).getBoundingClientRect(),a=r('.sarea'),b=r('#master');await ok(a.bottom<=b.bottom+.6&&a.bottom>b.bottom-28,m+': strips end with the master box, or above their scroll bar ('+a.bottom.toFixed(1)+', '+b.bottom.toFixed(1)+')')};
const inside=async m=>{const w=$('.head').getBoundingClientRect(),l=[...$('.hl').children,...$('.hr').children].filter(e=>e.offsetWidth).map(e=>e.getBoundingClientRect());await ok(l.length>5&&l.every((r,i)=>r.right<=w.right+.6&&(!i||r.left>=l[i-1].right+3)),m+': the top row fits');await ok(!/V\.\d|\d\.\d\.\d/.test(document.body.innerText),m+': no version number to be seen')};
/* the question before anything is copied: 0 only play, 1 keep a copy, in the folder that is picked */
const copyQ=async(a,dir)=>{for(let i=0;i<20&&!shown('#qask');i++)await W(100);await ok(/KEEP A COPY/.test(T('#qask')),'it asks before it copies: '+T('#qtext').replace(/\s+/g,' '));if(a)await ask('picked',[dir]);await click(`[data-qa="${a}"]`);await W(900)};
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
 await ok($$('[data-f2]').length==3,'three instruments in the SoundFont file');const t=performance.now();await click('[data-f2]');await click('#f2load');await copyQ(1,'copies');await W(600);await ok(/copies.SoundCrate Samples/.test(JSON.stringify((await state()).files)),'the copies are in the chosen folder');await key('Escape');await W(200);await midi(0x90,60,110);await ok(await level(1)>.05,'and the chosen one plays');await midi(0x80,60,0);
 /* a folder of samples, spread over the keys */
 await click('#addbar');if(shown('#gal'))await click('#ggrid [data-g]');await W(200);await ask('picked',['keys']);await click('[data-voice="2"]');await click('#folder');await click('#pickdir');await W(600);await ok(/2 samples/.test(T('#map')),'a folder is read');await click('#mload');await W(900);await key('Escape');await key('Escape');
 await midi(0x90,60,110);await ok(await level(2)>.05,'and plays');await midi(0x80,60,0);
 /* MIDI LEARN on the strip */
 await click('#glearn');const v=V('cut');let cc=20;for(const c of ['cut','pan','fv','mute','edit']){await click(`.hs [data-mid="0.${c}"]`);await midi(0xb0,cc,100);await midi(0xb0,cc++,0)}
 await ok($$('.hs .mb:not(.none)').length==5,'five controls learned: '+$$('.hs .mb:not(.none)').map(e=>e.textContent).join(' '));await ok(V('cut')==v,'nothing moved while learning');await click('#glearn');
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
 const say=async(t,v)=>{await click(t);$('#askname').value=v;$('#askname').dispatchEvent(new Event('input',{bubbles:true}));await click('#ask .btn');await W(700)};await say('#ksaveas','Pad');
 await click('.hs [data-modo=pad]');await ok(shown('#mod'),'the PAD HOLD window opens');await key('Escape');await click('#mixbtn');await ok(shown('#mix'),'LIVE VIEW opens');await key('Escape');
 await click('[data-lay=drum]');await click('#kfiles');await W(500);await ask('picked',['out.scpreset']);await click('[data-fex]');await W(500);await click('[data-qa="1"]');await W(1500);await ok(/^Exported "out.scpreset"/.test(T('#toast')),'a kit is exported: '+T('#toast'));
 await click('[data-fimp]');await W(1500);await ok(/already, exactly the same/.test(T('#toast')),'and read again: '+T('#toast'));await key('Escape');await click('[data-lay=inst]');
 await click('#setupb');await W(1000);await ok(/AUDIO/.test(T('#setup')),'the setup window: '+$$('[data-au]').map(e=>e.dataset.au+' '+(e.selectedOptions[0]?.textContent||'')).join(', '));await key('Escape');
 await click('#glearn');await ok($$('.hs .mb').length>9,'MIDI LEARN starts');await click('#glearn');
 await ok($$('[data-out="0"] option').length==16&&$$('[data-out="0"] option:disabled').length<16,'16 output pairs, those that are not there are gray: '+$$('[data-out="0"] option:disabled').length);
 {const c=$('#skb .kd'),[x,y]=mid(c),o=$('#kfrom').value;ev(c,'pointerdown',x,y,{pointerType:'mouse'});for(const d of [4,20,40]){ev(window,'pointermove',x,y-d,{pointerType:'mouse'})}ev(window,'pointerup',x,y-40,{pointerType:'mouse'});await W(200);await ok($('#kfrom').value!=o,'FROM is dragged: '+o+' to '+$('#kfrom').value)}await click('[data-lay=drum]');await ask('size',{w:1200,h:700});await W(800);await ok(Math.abs(innerWidth-1200)<3,'the window can be resized: '+innerWidth+' x '+innerHeight);await straight('resized');
 const hits=async m=>{const l=['#reset','#ksave','.strip [data-ms=mute]','#master .mk'].filter(q=>{const e=$(q),h=document.elementFromPoint(...mid(e));return !(h&&e.contains(h))}).map(q=>q+' '+mid($(q)).map(Math.round)+' '+document.elementFromPoint(...mid($(q)))?.outerHTML.slice(0,60));await ok(!l.length,m+': everything is where it is measured '+l)};await hits('small');await ask('size',{w:1360,h:900});await W(800);await straight('large');await hits('large')
}else if(STEP==5){ /* preset and backup files going out; see files.sh */
 const save=async(what,file,n)=>{await ask('picked',[file]);await click(what);await W(300);if(shown('#qask')){await log(T('#qask').replace(/\s+/g,' '));await click(`[data-qa="${n}"]`)}await W(1200);return T('#toast')};
 await click('[data-lay=inst]');await ask('picked',['sfz/piano.sfz']);await click('[data-voice="0"]');await click('#sfzopen');await click('#picksfz');await W(900);await click('#sload');await W(900);await key('Escape');await key('Escape');
 await click('[data-modt=rot]');await W(200);
 const name=async(b,t)=>{await click(b);$('#askname').value=t;$('#askname').dispatchEvent(new Event('input',{bubbles:true}));await click('#ask .btn');await W(500)};await name('#ksaveas','Piano \u00e4');
 await click('[data-lay=drum]');await ask('dropped',{files:['b tone.wav'],x:mid($('.strip'))[0],y:mid($('.strip'))[1]});await W(900);await name('#ksaveas','Drums');await click('[data-lay=inst]');
 await click('#kfiles');await W(600);await ok(/files on this computer/.test(T('#pfiles')),'the window says where presets are: '+T('.where').replace(/\s+/g,' '));await ok(/With your samples/.test(T('#pfiles')),'and that there are samples: '+T('#pfiles .sr').replace(/\s+/g,' '));
 let t=await save('[data-fex]','full.scpreset',1);await ok(/^Exported "full.scpreset"/.test(t),t);t=await save('[data-fex]','bare.scpreset',0);await ok(/without its samples/.test(t),t);t=await save('[data-fback]','all.scbackup',1);await ok(/^Backup saved/.test(t)&&/1 preset and 1 kit/.test(t),t);
 await ask('picked',['full.scpreset']);await click('[data-fimp]');await W(1200);await ok(/already, exactly the same/.test(T('#toast')),'the same preset again: '+T('#toast'))
}else if(STEP==6||STEP==7||STEP==8){ /* and coming in, each time in a new copy that knows none of the samples: 6 whole, 7 without samples, 8 a backup */
 await click('[data-lay=inst]');await click('#kfiles');await ask('picked',[STEP==6?'full.scpreset':STEP==7?'bare.scpreset':'all.scbackup']);await click(STEP==8?'[data-frest]':'[data-fimp]');for(let i=0;i<20&&(STEP==7?!shown('#gaps'):!shown('#qask'));i++)await W(200);if(STEP!=7)await copyQ(STEP==8?1:0,'copies');for(let i=0;i<20&&STEP!=7&&!/mported/.test(T('#toast'));i++)await W(200);await W(300);
 await log(T('#toast'));await ok(shown('#gaps')==(STEP==7),STEP==7?'the missing samples are listed: '+T('#gaps').replace(/\s+/g,' '):'nothing is missing');
 if(STEP==7){await ask('picked',['keys']);await click('[data-gpd]');await W(1500);await ok(/MISSING/.test(T('#gptitle')),'not in this folder: '+T('.gs'));await ask('picked',['moved']);await click('[data-gpd]');await W(2000);await ok(/ALL SAMPLES FOUND/.test(T('#gptitle')),'found in the other one, under other names: '+T('#gaps').replace(/\s+/g,' '))}
 await key('Escape');await key('Escape');await pickKit('=Piano \u00e4');await W(700);await midi(0x90,64,110);await ok(await level(0)>.05,'the preset plays');await midi(0x80,64,0);
 if(STEP==8){await click('[data-lay=drum]');await pickKit('=Drums');await midi(0x90,36,120);await ok(await level(0)>.2,'and the kit')}
 const s=await state();await log(JSON.stringify(s.files));await ok(Object.keys(s.files).length>=2&&Object.values(s.files).every(f=>STEP==7?/moved/.test(f):STEP==6?/full\.scpreset\n\d+\n\d+$/.test(f):/copies.SoundCrate Samples/.test(f)),STEP==7?'they stay where they were found':STEP==6?'they play out of the preset file':'the samples are in the chosen folder')
}else if(STEP==9){ /* LIVE VIEW, scenes, pads, controllers */
 const add=async t=>{await click('#ksaveas');$('#askname').value=t;$('#askname').dispatchEvent(new Event('input',{bubbles:true}));await click('#ask .btn');await W(400);await click('#toast .btn');await W(200)};
 await click('[data-lay=inst]');await add('Scene A');await ok(/as scene 1/.test(T('#toast')),T('#toast'));
 await click('.hs[data-i="0"] [data-modt=pad]');await W(2200);await ok(await level(0)>.02,'the pad sounds by itself');
 await click('#mixbtn');await click('[data-step="tr|1"]');await W(300);let s=await state();await ok(s.strips.find(x=>x.p.lay=='inst').p.tr==1,'TRANSPOSE for all reaches the engine: '+T('[data-tr0]').replace(/\s+/g,' '));await key('Escape');
 await add('Scene B');await ok(/as scene 2/.test(T('#toast')),T('#toast'));await click('#mixbtn');await click('[data-setopen]');await click('[data-pedal="s.next"]');await midi(0xb0,80,127,'Pedal');await midi(0xb0,80,0,'Pedal');await click('[data-pedal="s.prev"]');await midi(0xb0,81,127,'Pedal');await midi(0xb0,81,0,'Pedal');await key('Escape');
 await midi(0xb0,81,127,'Pedal');await midi(0xb0,81,0,'Pedal');await W(700);await ok($('#kit').value=='=Scene A','a pedal calls up the previous scene: '+$('#kit').value);s=await state();await ok(s.strips.find(x=>x.p.lay=='inst').p.tr==1,'with the transpose it had');await midi(0x90,60,110);await ok(await level(0)>.05,'it plays');await midi(0x80,60,0);
 await midi(0xb0,80,127,'Pedal');await midi(0xb0,80,0,'Pedal');await W(3500);await ok($('#kit').value=='=Scene B','and the next: '+$('#kit').value);await log('strips known to the engine: '+(await state()).strips.length);
 ev($('[data-panic]'),'pointerdown',...mid($('[data-panic]')));await W(400);await ok(await level(0)<.01,'PANIC ends everything');await key('Escape');
 await click('.hs[data-i="0"] [data-modt=rot]');const f=()=>T('[data-rotf="0"]');const a=f();await click('[data-rotf="0"]');await ok(f()!=a,'Rotary goes from '+a+' to '+f());
 await click('.hs[data-i="0"] [data-modt=pad]');await W(1500);await ok(await level(0)>.01,'the pad again')
}else if(STEP==10){ /* the page was opened again while a pad was held */
 await W(700);await ok(await level(0)>.02,'the pad goes on while the window is closed');await ok($$('.hs[data-i="0"] .fast').length>0,'and the button knows it');
 await click('#mixbtn');await ok($$('[data-go]').length==2&&/Scene/.test(T('#mix')),'the set list is still there');await key('Escape');
 await click('#setupb');await W(900);await ok(/OUTPUT/.test(T('#setup'))&&$('[data-au=buf]').options.length>1,'AUDIO / MIDI SETUP shows the sound card: '+$$('[data-au]').map(e=>e.dataset.au+' '+e.selectedOptions[0]?.textContent).join(', '));
 const e=$('[data-au=buf]'),was=e.value;e.value=[...e.options].map(o=>o.value).find(v=>+v>=512);e.dispatchEvent(new Event('change',{bubbles:true}));await W(900);await ok($('[data-au=buf]').value!=was,'the buffer can be changed: '+was+' to '+$('[data-au=buf]').value);await key('Escape')
}else{
 for(let i=0;i<40&&$$('.hs').length<3;i++)await W(250); /* the page may still be loading */
 await W(500);await log(innerWidth+' x '+innerHeight);
 await ok($$('.hs').length==3,'all three instruments are still there');await inside('instruments');await midi(0x90,64,110);await ok(await level(0)>.05,'the SFZ piano still plays');await midi(0x80,64,0);await midi(0x90,60,110);await ok(await level(1)>.05,'the SoundFont too');await midi(0x80,60,0);
 await midi(0xb0,20,0);await ok(V('cut')=='20 Hz','links are still there');await midi(0xb0,20,127);
 await click('[data-lay=drum]');await midi(0x90,36,120);await ok(await level(0)>.2,'the drums too');await straight('drums');await ok([...$('#kit').options].some(o=>o.value=='=Test Kit \u00e4\u0436'),'the kit is in the list');
 if(STEP==3){await pickKit('=Test Kit \u00e4\u0436');await click('#kfiles');await W(300);await click('[data-fd^="Test Kit"]');await click('[data-qa="0"]');await W(300);await key('Escape');await ok(![...$('#kit').options].some(o=>o.value=='=Test Kit \u00e4\u0436'),'the kit can be deleted')}
 await click('[data-lay=inst]');await W(300)}
}catch(e){await ok(false,'stopped: '+e.message)}
await log(bad?bad+' FAILED, END '+STEP:'all fine, END '+STEP);
})()
